// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * FreeBSD Native Debugger Backend
 *
 * Language: C17
 * Platform: FreeBSD
 * Architectures: AMD64 / AArch64
 * Backend: ptrace / waitpid / sysctl
 * ABI version: 1
 */

#if !defined(__FreeBSD__)
#error "This debugger backend requires FreeBSD"
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>

#include <sys/types.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/param.h>
#include <sys/stat.h>

#include <machine/reg.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DEBUGGER_ABI_VERSION 1

#define SB_DEBUGGER_MAX_SESSIONS 32
#define SB_DEBUGGER_MAX_BREAKPOINTS 256
#define SB_DEBUGGER_MAX_EVENTS 1024
#define SB_DEBUGGER_MAX_THREADS 4096
#define SB_DEBUGGER_MAX_PATH 4096
#define SB_DEBUGGER_MAX_ERROR 1024

#define SB_DEBUGGER_MAX_TRANSFER \
    (UINT64_C(16) * 1024 * 1024)

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_DEBUGGER_OK = 0,
    SB_DEBUGGER_ERROR = -1,
    SB_DEBUGGER_INVALID = -2,
    SB_DEBUGGER_NOT_FOUND = -3,
    SB_DEBUGGER_PERMISSION = -4,
    SB_DEBUGGER_NO_MEMORY = -5,
    SB_DEBUGGER_BUSY = -6,
    SB_DEBUGGER_UNSUPPORTED = -7,
    SB_DEBUGGER_NOT_READY = -8,
    SB_DEBUGGER_OVERFLOW = -9,
    SB_DEBUGGER_TIMEOUT = -10,
    SB_DEBUGGER_INTERRUPTED = -11,
    SB_DEBUGGER_LIMIT = -12,
    SB_DEBUGGER_PROCESS_EXITED = -13,
    SB_DEBUGGER_BUFFER_SMALL = -14
};

/* ============================================================
 * Session states
 * ============================================================ */

enum {
    SB_DEBUGGER_STATE_FREE = 0,
    SB_DEBUGGER_STATE_STARTING = 1,
    SB_DEBUGGER_STATE_STOPPED = 2,
    SB_DEBUGGER_STATE_RUNNING = 3,
    SB_DEBUGGER_STATE_EXITED = 4,
    SB_DEBUGGER_STATE_SIGNALED = 5,
    SB_DEBUGGER_STATE_DETACHED = 6,
    SB_DEBUGGER_STATE_ERROR = 7
};

/* ============================================================
 * Debugger events
 * ============================================================ */

enum {
    SB_DEBUGGER_EVENT_NONE = 0,
    SB_DEBUGGER_EVENT_STARTED = 1,
    SB_DEBUGGER_EVENT_ATTACHED = 2,
    SB_DEBUGGER_EVENT_STOPPED = 3,
    SB_DEBUGGER_EVENT_CONTINUED = 4,
    SB_DEBUGGER_EVENT_BREAKPOINT = 5,
    SB_DEBUGGER_EVENT_STEP = 6,
    SB_DEBUGGER_EVENT_SIGNAL = 7,
    SB_DEBUGGER_EVENT_EXITED = 8,
    SB_DEBUGGER_EVENT_TERMINATED = 9,
    SB_DEBUGGER_EVENT_DETACHED = 10,
    SB_DEBUGGER_EVENT_ERROR = 11,
    SB_DEBUGGER_EVENT_OVERFLOW = 12
};

/* ============================================================
 * Execution modes
 * ============================================================ */

enum {
    SB_DEBUGGER_EXECUTION_NONE = 0,
    SB_DEBUGGER_EXECUTION_CONTINUE = 1,
    SB_DEBUGGER_EXECUTION_STEP = 2,
    SB_DEBUGGER_EXECUTION_SYSCALL = 3
};

/* ============================================================
 * Architectures
 * ============================================================ */

enum {
    SB_DEBUGGER_ARCH_UNKNOWN = 0,
    SB_DEBUGGER_ARCH_X86_64 = 1,
    SB_DEBUGGER_ARCH_AARCH64 = 2,
    SB_DEBUGGER_ARCH_I386 = 3
};

/* ============================================================
 * Breakpoint structure
 * ============================================================ */

typedef struct {
    uint32_t id;

    uint64_t address;
    uint64_t hit_count;

    uint8_t original[8];
    uint8_t instruction[8];

    uint32_t instruction_size;

    bool occupied;
    bool enabled;
    bool installed;
    bool temporary;
} ShoebillFreeBSDBreakpoint;

/* ============================================================
 * Debugger event
 * ============================================================ */

typedef struct {
    int32_t session_id;
    int32_t event_type;

    int32_t process_id;
    int32_t thread_id;

    int32_t signal_number;
    int32_t exit_code;

    uint32_t breakpoint_id;

    uint64_t address;
    uint64_t sequence;

    int64_t timestamp_ns;
} ShoebillFreeBSDDebugEvent;

/* ============================================================
 * Register information
 * ============================================================ */

typedef struct {
    uint64_t pc;
    uint64_t sp;
    uint64_t fp;
    uint64_t flags;

    uint64_t general[32];

    uint32_t general_count;
    uint32_t architecture;
} ShoebillFreeBSDRegisters;

/* ============================================================
 * Thread information
 * ============================================================ */

typedef struct {
    int32_t thread_id;
    int32_t process_id;

    bool selected;

    char name[64];
} ShoebillFreeBSDThread;

/* ============================================================
 * Process information
 * ============================================================ */

typedef struct {
    int32_t process_id;
    int32_t parent_id;

    uint32_t user_id;
    uint32_t group_id;

    uint64_t virtual_memory;
    uint64_t resident_memory;

    uint32_t thread_count;

    char name[64];
    char executable[SB_DEBUGGER_MAX_PATH];
} ShoebillFreeBSDProcessInformation;

/* ============================================================
 * Memory region
 * ============================================================ */

typedef struct {
    uint64_t start;
    uint64_t end;
    uint64_t offset;

    uint32_t protection;

    bool readable;
    bool writable;
    bool executable;

    char path[SB_DEBUGGER_MAX_PATH];
} ShoebillFreeBSDMemoryRegion;

/* ============================================================
 * Session statistics
 * ============================================================ */

typedef struct {
    uint64_t continue_count;
    uint64_t step_count;

    uint64_t breakpoint_hits;
    uint64_t signal_count;

    uint64_t memory_reads;
    uint64_t memory_writes;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t register_reads;
    uint64_t register_writes;

    uint64_t events;
    uint64_t dropped_events;

    uint64_t failures;

    int64_t started_ns;
    int64_t stopped_ns;
    int64_t completed_ns;
} ShoebillFreeBSDDebugStatistics;

/* ============================================================
 * Debugger session
 * ============================================================ */

typedef struct {
    bool occupied;
    bool attached;
    bool launched;
    bool reaped;

    int32_t id;
    int32_t state;
    int32_t execution_mode;

    pid_t pid;
    lwpid_t selected_thread;

    int32_t stop_signal;
    int32_t exit_code;
    int32_t exit_signal;

    uint32_t next_breakpoint_id;
    uint32_t pending_breakpoint_id;

    bool internal_step;
    bool continue_after_step;

    char executable[SB_DEBUGGER_MAX_PATH];

    ShoebillFreeBSDBreakpoint
        breakpoints[SB_DEBUGGER_MAX_BREAKPOINTS];

    ShoebillFreeBSDDebugStatistics statistics;
} ShoebillFreeBSDDebugSession;

/* ============================================================
 * Global context
 * ============================================================ */

typedef struct {
    bool initialized;
    bool overflow_pending;

    uint32_t next_session_id;

    uint32_t event_head;
    uint32_t event_tail;
    uint32_t event_count;

    uint64_t sequence;

    ShoebillFreeBSDDebugSession
        sessions[SB_DEBUGGER_MAX_SESSIONS];

    ShoebillFreeBSDDebugEvent
        events[SB_DEBUGGER_MAX_EVENTS];
} ShoebillFreeBSDDebuggerContext;

static ShoebillFreeBSDDebuggerContext sb_debugger;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char
    sb_last_error[SB_DEBUGGER_MAX_ERROR];

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t
sb_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &value
        ) != 0) {

        return 0;
    }

    return
        (int64_t)value.tv_sec *
        INT64_C(1000000000) +
        value.tv_nsec;
}

static void
sb_sleep_ms(uint32_t milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec =
            (long)(milliseconds % 1000) *
            1000000L
    };

    while (
        nanosleep(&delay, &delay) < 0 &&
        errno == EINTR
    ) {
    }
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    sb_last_status = status;
    sb_last_errno = native_error;

    snprintf(
        sb_last_error,
        sizeof(sb_last_error),
        "%s",
        message ? message : ""
    );

    return status;
}

static int32_t
sb_success(void)
{
    return sb_error(
        SB_DEBUGGER_OK,
        0,
        ""
    );
}

static int32_t
sb_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_DEBUGGER_INVALID;
            break;

        case ESRCH:
        case ENOENT:
            status = SB_DEBUGGER_NOT_FOUND;
            break;

        case EPERM:
        case EACCES:
            status = SB_DEBUGGER_PERMISSION;
            break;

        case ENOMEM:
            status = SB_DEBUGGER_NO_MEMORY;
            break;

        case EBUSY:
            status = SB_DEBUGGER_BUSY;
            break;

        case EINTR:
            status = SB_DEBUGGER_INTERRUPTED;
            break;

        case ETIMEDOUT:
            status = SB_DEBUGGER_TIMEOUT;
            break;

        case ENOSYS:
        case ENOTSUP:
            status = SB_DEBUGGER_UNSUPPORTED;
            break;

        default:
            status = SB_DEBUGGER_ERROR;
            break;
    }

    return sb_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_freebsd_debugger_last_status(void)
{
    return sb_last_status;
}

int32_t
shoebill_freebsd_debugger_last_errno(void)
{
    return sb_last_errno;
}

const char *
shoebill_freebsd_debugger_last_error(void)
{
    return sb_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static int64_t
sb_copy_string(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_DEBUGGER_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_DEBUGGER_BUFFER_SMALL;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

int64_t
shoebill_freebsd_debugger_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_copy_string(
        sb_last_error,
        destination,
        capacity
    );
}

/* ============================================================
 * Architecture
 * ============================================================ */

uint32_t
shoebill_freebsd_debugger_architecture(void)
{
#if defined(__amd64__) || defined(__x86_64__)
    return SB_DEBUGGER_ARCH_X86_64;
#elif defined(__aarch64__)
    return SB_DEBUGGER_ARCH_AARCH64;
#elif defined(__i386__)
    return SB_DEBUGGER_ARCH_I386;
#else
    return SB_DEBUGGER_ARCH_UNKNOWN;
#endif
}

const char *
shoebill_freebsd_debugger_architecture_name(void)
{
    switch (
        shoebill_freebsd_debugger_architecture()
    ) {
        case SB_DEBUGGER_ARCH_X86_64:
            return "x86_64";

        case SB_DEBUGGER_ARCH_AARCH64:
            return "aarch64";

        case SB_DEBUGGER_ARCH_I386:
            return "i386";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Session lookup
 * ============================================================ */

static ShoebillFreeBSDDebugSession *
sb_find_session(int32_t id)
{
    if (id <= 0) {
        return NULL;
    }

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        ShoebillFreeBSDDebugSession *session =
            &sb_debugger.sessions[i];

        if (session->occupied &&
            session->id == id) {

            return session;
        }
    }

    return NULL;
}

static ShoebillFreeBSDDebugSession *
sb_find_process(pid_t pid)
{
    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        ShoebillFreeBSDDebugSession *session =
            &sb_debugger.sessions[i];

        if (session->occupied &&
            session->pid == pid &&
            !session->reaped &&
            session->state !=
                SB_DEBUGGER_STATE_DETACHED) {

            return session;
        }
    }

    return NULL;
}

static ShoebillFreeBSDDebugSession *
sb_allocate_session(void)
{
    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        ShoebillFreeBSDDebugSession *session =
            &sb_debugger.sessions[i];

        if (session->occupied) {
            continue;
        }

        memset(session, 0, sizeof(*session));

        do {
            ++sb_debugger.next_session_id;

            if (sb_debugger.next_session_id >
                INT32_MAX) {

                sb_debugger.next_session_id = 1;
            }

        } while (
            sb_find_session(
                (int32_t)sb_debugger.next_session_id
            )
        );

        session->occupied = true;

        session->id =
            (int32_t)sb_debugger.next_session_id;

        session->pid = -1;
        session->exit_code = -1;

        session->state =
            SB_DEBUGGER_STATE_STARTING;

        session->statistics.started_ns =
            sb_now_ns();

        return session;
    }

    return NULL;
}

static bool
sb_session_stopped(
    const ShoebillFreeBSDDebugSession *session
)
{
    return
        session &&
        session->occupied &&
        !session->reaped &&
        session->state ==
            SB_DEBUGGER_STATE_STOPPED;
}

/* ============================================================
 * Event queue
 * ============================================================ */

static void
sb_emit_event(
    ShoebillFreeBSDDebugSession *session,
    int32_t type,
    int32_t signal_number,
    int32_t exit_code,
    uint64_t address,
    uint32_t breakpoint_id
)
{
    if (sb_debugger.event_count >=
        SB_DEBUGGER_MAX_EVENTS) {

        sb_debugger.overflow_pending = true;

        if (session) {
            ++session->statistics.dropped_events;
        }

        return;
    }

    ShoebillFreeBSDDebugEvent *event =
        &sb_debugger.events[
            sb_debugger.event_tail
        ];

    memset(event, 0, sizeof(*event));

    event->session_id =
        session ? session->id : 0;

    event->process_id =
        session ? session->pid : 0;

    event->thread_id =
        session ? session->selected_thread : 0;

    event->event_type = type;
    event->signal_number = signal_number;
    event->exit_code = exit_code;
    event->address = address;
    event->breakpoint_id = breakpoint_id;

    event->sequence =
        ++sb_debugger.sequence;

    event->timestamp_ns = sb_now_ns();

    sb_debugger.event_tail =
        (sb_debugger.event_tail + 1) %
        SB_DEBUGGER_MAX_EVENTS;

    ++sb_debugger.event_count;

    if (session) {
        ++session->statistics.events;
    }
}

static void
sb_flush_overflow(void)
{
    if (!sb_debugger.overflow_pending ||
        sb_debugger.event_count >=
            SB_DEBUGGER_MAX_EVENTS) {

        return;
    }

    sb_debugger.overflow_pending = false;

    sb_emit_event(
        NULL,
        SB_DEBUGGER_EVENT_OVERFLOW,
        0,
        0,
        0,
        0
    );
}

uint32_t
shoebill_freebsd_debugger_pending_events(void)
{
    return sb_debugger.event_count;
}

bool
shoebill_freebsd_debugger_has_events(void)
{
    return sb_debugger.event_count != 0 ||
           sb_debugger.overflow_pending;
}

int32_t
shoebill_freebsd_debugger_next_event(
    ShoebillFreeBSDDebugEvent *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    sb_flush_overflow();

    if (sb_debugger.event_count == 0) {
        return 0;
    }

    *output =
        sb_debugger.events[
            sb_debugger.event_head
        ];

    sb_debugger.event_head =
        (sb_debugger.event_head + 1) %
        SB_DEBUGGER_MAX_EVENTS;

    --sb_debugger.event_count;

    sb_flush_overflow();

    return 1;
}

int32_t
shoebill_freebsd_debugger_peek_event(
    ShoebillFreeBSDDebugEvent *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    sb_flush_overflow();

    if (sb_debugger.event_count == 0) {
        return 0;
    }

    *output =
        sb_debugger.events[
            sb_debugger.event_head
        ];

    return 1;
}

void
shoebill_freebsd_debugger_clear_events(void)
{
    sb_debugger.event_head = 0;
    sb_debugger.event_tail = 0;
    sb_debugger.event_count = 0;
    sb_debugger.overflow_pending = false;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_init(void)
{
    if (sb_debugger.initialized) {
        return sb_success();
    }

    memset(
        &sb_debugger,
        0,
        sizeof(sb_debugger)
    );

    sb_debugger.initialized = true;

    return sb_success();
}

bool
shoebill_freebsd_debugger_initialized(void)
{
    return sb_debugger.initialized;
}

/* ============================================================
 * Native register access
 * ============================================================ */

static pid_t
sb_register_target(
    const ShoebillFreeBSDDebugSession *session
)
{
    return session->selected_thread > 0
        ? (pid_t)session->selected_thread
        : session->pid;
}

static int32_t
sb_get_native_registers(
    ShoebillFreeBSDDebugSession *session,
    struct reg *registers
)
{
    if (!sb_session_stopped(session) ||
        !registers) {

        return SB_DEBUGGER_NOT_READY;
    }

    memset(registers, 0, sizeof(*registers));

    if (ptrace(
            PT_GETREGS,
            sb_register_target(session),
            (caddr_t)registers,
            0
        ) < 0) {

        ++session->statistics.failures;

        return sb_native_error(errno);
    }

    ++session->statistics.register_reads;

    return SB_DEBUGGER_OK;
}

static int32_t
sb_set_native_registers(
    ShoebillFreeBSDDebugSession *session,
    struct reg *registers
)
{
    if (!sb_session_stopped(session) ||
        !registers) {

        return SB_DEBUGGER_NOT_READY;
    }

    if (ptrace(
            PT_SETREGS,
            sb_register_target(session),
            (caddr_t)registers,
            0
        ) < 0) {

        ++session->statistics.failures;

        return sb_native_error(errno);
    }

    ++session->statistics.register_writes;

    return SB_DEBUGGER_OK;
}

static uint64_t
sb_native_pc(const struct reg *registers)
{
#if defined(__amd64__) || defined(__x86_64__)
    return registers->r_rip;
#elif defined(__aarch64__)
    return registers->elr;
#elif defined(__i386__)
    return registers->r_eip;
#else
    (void)registers;
    return 0;
#endif
}

static bool
sb_native_set_pc(
    struct reg *registers,
    uint64_t address
)
{
#if defined(__amd64__) || defined(__x86_64__)

    registers->r_rip = address;

    return true;

#elif defined(__aarch64__)

    if ((address & 3U) != 0) {
        return false;
    }

    registers->elr = address;

    return true;

#elif defined(__i386__)

    if (address > UINT32_MAX) {
        return false;
    }

    registers->r_eip = (uint32_t)address;

    return true;

#else

    (void)registers;
    (void)address;

    return false;

#endif
}

/* ============================================================
 * Register conversion
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_get_registers(
    int32_t id,
    ShoebillFreeBSDRegisters *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    struct reg native;

    int32_t status =
        sb_get_native_registers(
            session,
            &native
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    memset(output, 0, sizeof(*output));

    output->architecture =
        shoebill_freebsd_debugger_architecture();

#if defined(__amd64__) || defined(__x86_64__)

    output->pc = native.r_rip;
    output->sp = native.r_rsp;
    output->fp = native.r_rbp;
    output->flags = native.r_rflags;

    output->general[0] = native.r_rax;
    output->general[1] = native.r_rbx;
    output->general[2] = native.r_rcx;
    output->general[3] = native.r_rdx;
    output->general[4] = native.r_rsi;
    output->general[5] = native.r_rdi;
    output->general[6] = native.r_r8;
    output->general[7] = native.r_r9;
    output->general[8] = native.r_r10;
    output->general[9] = native.r_r11;
    output->general[10] = native.r_r12;
    output->general[11] = native.r_r13;
    output->general[12] = native.r_r14;
    output->general[13] = native.r_r15;

    output->general_count = 14;

#elif defined(__aarch64__)

    output->pc = native.elr;
    output->sp = native.sp;
    output->fp = native.x[29];
    output->flags = native.spsr;

    for (uint32_t i = 0; i < 30; ++i) {
        output->general[i] = native.x[i];
    }

    output->general[30] = native.lr;
    output->general_count = 31;

#elif defined(__i386__)

    output->pc = native.r_eip;
    output->sp = native.r_esp;
    output->fp = native.r_ebp;
    output->flags = native.r_eflags;

    output->general[0] = native.r_eax;
    output->general[1] = native.r_ebx;
    output->general[2] = native.r_ecx;
    output->general[3] = native.r_edx;
    output->general[4] = native.r_esi;
    output->general[5] = native.r_edi;

    output->general_count = 6;

#else

    return SB_DEBUGGER_UNSUPPORTED;

#endif

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Program counter
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_get_pc(
    int32_t id,
    uint64_t *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    struct reg registers;

    int32_t status =
        sb_get_native_registers(
            session,
            &registers
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    *output = sb_native_pc(&registers);

    return SB_DEBUGGER_OK;
}

int32_t
shoebill_freebsd_debugger_set_pc(
    int32_t id,
    uint64_t address
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->pending_breakpoint_id != 0) {
        return SB_DEBUGGER_BUSY;
    }

    struct reg registers;

    int32_t status =
        sb_get_native_registers(
            session,
            &registers
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    if (!sb_native_set_pc(
            &registers,
            address
        )) {

        return SB_DEBUGGER_INVALID;
    }

    return sb_set_native_registers(
        session,
        &registers
    );
}

/* ============================================================
 * Process memory
 * ============================================================ */

static int64_t
sb_memory_transfer(
    ShoebillFreeBSDDebugSession *session,
    uint64_t address,
    void *buffer,
    uint64_t length,
    int operation
)
{
    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (length == 0) {
        return 0;
    }

    if (!buffer ||
        length > SB_DEBUGGER_MAX_TRANSFER ||
        address > UINTPTR_MAX ||
        length - 1 > UINTPTR_MAX - address) {

        return SB_DEBUGGER_INVALID;
    }

    struct ptrace_io_desc descriptor = {
        .piod_op = operation,

        .piod_offs =
            (void *)(uintptr_t)address,

        .piod_addr = buffer,

        .piod_len = (size_t)length
    };

    if (ptrace(
            PT_IO,
            session->pid,
            (caddr_t)&descriptor,
            0
        ) < 0) {

        ++session->statistics.failures;

        return sb_native_error(errno);
    }

    return (int64_t)descriptor.piod_len;
}

static int64_t
sb_read_memory(
    ShoebillFreeBSDDebugSession *session,
    uint64_t address,
    uint8_t *buffer,
    uint64_t length
)
{
    int64_t result =
        sb_memory_transfer(
            session,
            address,
            buffer,
            length,
            PIOD_READ_D
        );

    if (result >= 0) {
        ++session->statistics.memory_reads;

        session->statistics.bytes_read +=
            (uint64_t)result;
    }

    return result;
}

static int64_t
sb_write_memory(
    ShoebillFreeBSDDebugSession *session,
    uint64_t address,
    const uint8_t *buffer,
    uint64_t length,
    bool instruction
)
{
    int64_t result =
        sb_memory_transfer(
            session,
            address,
            (void *)buffer,
            length,
            instruction
                ? PIOD_WRITE_I
                : PIOD_WRITE_D
        );

    if (result >= 0) {
        ++session->statistics.memory_writes;

        session->statistics.bytes_written +=
            (uint64_t)result;
    }

    return result;
}

int64_t
shoebill_freebsd_debugger_read_memory(
    int32_t id,
    uint64_t address,
    uint8_t *buffer,
    uint64_t length
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    return sb_read_memory(
        session,
        address,
        buffer,
        length
    );
}

/* ============================================================
 * Breakpoint overlap protection
 * ============================================================ */

static bool
sb_ranges_overlap(
    uint64_t first,
    uint64_t first_length,
    uint64_t second,
    uint64_t second_length
)
{
    if (first_length == 0 ||
        second_length == 0) {

        return false;
    }

    if (first <= second) {
        return second - first < first_length;
    }

    return first - second < second_length;
}

static bool
sb_overlaps_breakpoint(
    ShoebillFreeBSDDebugSession *session,
    uint64_t address,
    uint64_t length
)
{
    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        ShoebillFreeBSDBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->occupied &&
            breakpoint->enabled &&
            sb_ranges_overlap(
                address,
                length,
                breakpoint->address,
                breakpoint->instruction_size
            )) {

            return true;
        }
    }

    return false;
}

int64_t
shoebill_freebsd_debugger_write_memory(
    int32_t id,
    uint64_t address,
    const uint8_t *buffer,
    uint64_t length
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (sb_overlaps_breakpoint(
            session,
            address,
            length
        )) {

        return SB_DEBUGGER_BUSY;
    }

    return sb_write_memory(
        session,
        address,
        buffer,
        length,
        false
    );
}

/* ============================================================
 * Typed memory reads
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_read_u8(
    int32_t id,
    uint64_t address,
    uint8_t *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    int64_t result =
        shoebill_freebsd_debugger_read_memory(
            id,
            address,
            output,
            sizeof(*output)
        );

    return result == sizeof(*output)
        ? SB_DEBUGGER_OK
        : result < 0
            ? (int32_t)result
            : SB_DEBUGGER_ERROR;
}

int32_t
shoebill_freebsd_debugger_read_u32(
    int32_t id,
    uint64_t address,
    uint32_t *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    int64_t result =
        shoebill_freebsd_debugger_read_memory(
            id,
            address,
            (uint8_t *)output,
            sizeof(*output)
        );

    return result == sizeof(*output)
        ? SB_DEBUGGER_OK
        : result < 0
            ? (int32_t)result
            : SB_DEBUGGER_ERROR;
}

int32_t
shoebill_freebsd_debugger_read_u64(
    int32_t id,
    uint64_t address,
    uint64_t *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    int64_t result =
        shoebill_freebsd_debugger_read_memory(
            id,
            address,
            (uint8_t *)output,
            sizeof(*output)
        );

    return result == sizeof(*output)
        ? SB_DEBUGGER_OK
        : result < 0
            ? (int32_t)result
            : SB_DEBUGGER_ERROR;
}

/* ============================================================
 * Breakpoint instructions
 * ============================================================ */

static uint32_t
sb_breakpoint_instruction(uint8_t *output)
{
#if defined(__amd64__) || \
    defined(__x86_64__) || \
    defined(__i386__)

    output[0] = 0xCC;

    return 1;

#elif defined(__aarch64__)

    /*
     * AArch64 BRK #0
     * Encoding: 0xD4200000
     */

    output[0] = 0x00;
    output[1] = 0x00;
    output[2] = 0x20;
    output[3] = 0xD4;

    return 4;

#else

    (void)output;

    return 0;

#endif
}

/* ============================================================
 * Breakpoint lookup
 * ============================================================ */

static ShoebillFreeBSDBreakpoint *
sb_find_breakpoint(
    ShoebillFreeBSDDebugSession *session,
    uint32_t id
)
{
    if (!session || id == 0) {
        return NULL;
    }

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        ShoebillFreeBSDBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->occupied &&
            breakpoint->id == id) {

            return breakpoint;
        }
    }

    return NULL;
}

static ShoebillFreeBSDBreakpoint *
sb_find_breakpoint_address(
    ShoebillFreeBSDDebugSession *session,
    uint64_t address
)
{
    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        ShoebillFreeBSDBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->occupied &&
            breakpoint->address == address) {

            return breakpoint;
        }
    }

    return NULL;
}

/* ============================================================
 * Breakpoint installation
 * ============================================================ */

static int32_t
sb_install_breakpoint(
    ShoebillFreeBSDDebugSession *session,
    ShoebillFreeBSDBreakpoint *breakpoint
)
{
    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (breakpoint->installed) {
        return SB_DEBUGGER_OK;
    }

    int64_t result =
        sb_write_memory(
            session,
            breakpoint->address,
            breakpoint->instruction,
            breakpoint->instruction_size,
            true
        );

    if (result != breakpoint->instruction_size) {
        return result < 0
            ? (int32_t)result
            : SB_DEBUGGER_ERROR;
    }

    breakpoint->installed = true;

    return SB_DEBUGGER_OK;
}

static int32_t
sb_restore_breakpoint(
    ShoebillFreeBSDDebugSession *session,
    ShoebillFreeBSDBreakpoint *breakpoint
)
{
    if (!breakpoint->installed) {
        return SB_DEBUGGER_OK;
    }

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    int64_t result =
        sb_write_memory(
            session,
            breakpoint->address,
            breakpoint->original,
            breakpoint->instruction_size,
            true
        );

    if (result != breakpoint->instruction_size) {
        return result < 0
            ? (int32_t)result
            : SB_DEBUGGER_ERROR;
    }

    breakpoint->installed = false;

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Add breakpoint
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_add_breakpoint(
    int32_t id,
    uint64_t address,
    bool temporary
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (sb_find_breakpoint_address(
            session,
            address
        )) {

        return SB_DEBUGGER_BUSY;
    }

    uint8_t instruction[8] = {0};

    uint32_t size =
        sb_breakpoint_instruction(instruction);

    if (size == 0) {
        return SB_DEBUGGER_UNSUPPORTED;
    }

    if (size == 4 && (address & 3U) != 0) {
        return SB_DEBUGGER_INVALID;
    }

    if (sb_overlaps_breakpoint(
            session,
            address,
            size
        )) {

        return SB_DEBUGGER_BUSY;
    }

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        ShoebillFreeBSDBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->occupied) {
            continue;
        }

        memset(
            breakpoint,
            0,
            sizeof(*breakpoint)
        );

        int64_t result =
            sb_read_memory(
                session,
                address,
                breakpoint->original,
                size
            );

        if (result != size) {
            return result < 0
                ? (int32_t)result
                : SB_DEBUGGER_ERROR;
        }

        if (memcmp(
                breakpoint->original,
                instruction,
                size
            ) == 0) {

            return SB_DEBUGGER_BUSY;
        }

        do {
            ++session->next_breakpoint_id;

            if (session->next_breakpoint_id >
                INT32_MAX) {

                session->next_breakpoint_id = 1;
            }

        } while (
            sb_find_breakpoint(
                session,
                session->next_breakpoint_id
            )
        );

        breakpoint->id =
            session->next_breakpoint_id;

        breakpoint->address = address;
        breakpoint->instruction_size = size;

        breakpoint->occupied = true;
        breakpoint->enabled = true;
        breakpoint->temporary = temporary;

        memcpy(
            breakpoint->instruction,
            instruction,
            size
        );

        int32_t status =
            sb_install_breakpoint(
                session,
                breakpoint
            );

        if (status != SB_DEBUGGER_OK) {
            memset(
                breakpoint,
                0,
                sizeof(*breakpoint)
            );

            return status;
        }

        return (int32_t)breakpoint->id;
    }

    return SB_DEBUGGER_LIMIT;
}

/* ============================================================
 * Remove breakpoint
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_remove_breakpoint(
    int32_t id,
    uint32_t breakpoint_id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    ShoebillFreeBSDBreakpoint *breakpoint =
        sb_find_breakpoint(
            session,
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->internal_step) {
        return SB_DEBUGGER_BUSY;
    }

    int32_t status =
        sb_restore_breakpoint(
            session,
            breakpoint
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    if (session->pending_breakpoint_id ==
        breakpoint_id) {

        session->pending_breakpoint_id = 0;
    }

    memset(
        breakpoint,
        0,
        sizeof(*breakpoint)
    );

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Enable / disable breakpoint
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_enable_breakpoint(
    int32_t id,
    uint32_t breakpoint_id,
    bool enabled
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    ShoebillFreeBSDBreakpoint *breakpoint =
        sb_find_breakpoint(
            session,
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->pending_breakpoint_id ==
        breakpoint_id) {

        breakpoint->enabled = enabled;

        return SB_DEBUGGER_OK;
    }

    int32_t status =
        enabled
            ? sb_install_breakpoint(
                session,
                breakpoint
            )
            : sb_restore_breakpoint(
                session,
                breakpoint
            );

    if (status == SB_DEBUGGER_OK) {
        breakpoint->enabled = enabled;
    }

    return status;
}

uint32_t
shoebill_freebsd_debugger_breakpoint_count(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return 0;
    }

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        if (session->breakpoints[i].occupied) {
            ++count;
        }
    }

    return count;
}

int32_t
shoebill_freebsd_debugger_breakpoint_information(
    int32_t id,
    uint32_t breakpoint_id,
    ShoebillFreeBSDBreakpoint *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    ShoebillFreeBSDBreakpoint *breakpoint =
        sb_find_breakpoint(
            session,
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    *output = *breakpoint;

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Restore all breakpoints
 * ============================================================ */

static int32_t
sb_restore_all_breakpoints(
    ShoebillFreeBSDDebugSession *session
)
{
    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_BREAKPOINTS;
         ++i) {

        ShoebillFreeBSDBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (!breakpoint->occupied ||
            !breakpoint->installed) {

            continue;
        }

        int32_t status =
            sb_restore_breakpoint(
                session,
                breakpoint
            );

        if (status != SB_DEBUGGER_OK) {
            return status;
        }
    }

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Thread selection
 * ============================================================ */

static void
sb_update_selected_thread(
    ShoebillFreeBSDDebugSession *session
)
{
    struct ptrace_lwpinfo information;

    memset(
        &information,
        0,
        sizeof(information)
    );

    if (ptrace(
            PT_LWPINFO,
            session->pid,
            (caddr_t)&information,
            sizeof(information)
        ) == 0) {

        session->selected_thread =
            information.pl_lwpid;
    }
}

/* ============================================================
 * Native execution
 * ============================================================ */

static int32_t
sb_execute(
    ShoebillFreeBSDDebugSession *session,
    int request,
    int32_t signal_number
)
{
    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (signal_number < 0 ||
        signal_number >= NSIG) {

        return SB_DEBUGGER_INVALID;
    }

    pid_t target = session->pid;

    if (request == PT_STEP) {
        target = sb_register_target(session);
    }

    if (ptrace(
            request,
            target,
            (caddr_t)(uintptr_t)1,
            signal_number
        ) < 0) {

        ++session->statistics.failures;

        return sb_native_error(errno);
    }

    session->state =
        SB_DEBUGGER_STATE_RUNNING;

    session->stop_signal = 0;

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Breakpoint step-over
 * ============================================================ */

static int32_t
sb_step_pending_breakpoint(
    ShoebillFreeBSDDebugSession *session,
    bool continue_after_step
)
{
    if (session->pending_breakpoint_id == 0) {
        return SB_DEBUGGER_INVALID;
    }

    /*
     * A restored software breakpoint temporarily
     * exposes the original instruction.
     *
     * Multi-thread coordination must be handled
     * before extending this operation to non-stop
     * or concurrent execution.
     */

    int thread_count =
        ptrace(
            PT_GETNUMLWPS,
            session->pid,
            NULL,
            0
        );

    if (thread_count < 0) {
        return sb_native_error(errno);
    }

    if (thread_count != 1) {
        return SB_DEBUGGER_UNSUPPORTED;
    }

    int32_t status =
        sb_execute(
            session,
            PT_STEP,
            0
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    session->internal_step = true;

    session->continue_after_step =
        continue_after_step;

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Continue execution
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_continue(
    int32_t id,
    int32_t signal_number
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (session->pending_breakpoint_id != 0) {
        if (signal_number != 0) {
            return SB_DEBUGGER_BUSY;
        }

        return sb_step_pending_breakpoint(
            session,
            true
        );
    }

    int32_t status =
        sb_execute(
            session,
            PT_CONTINUE,
            signal_number
        );

    if (status == SB_DEBUGGER_OK) {
        session->execution_mode =
            SB_DEBUGGER_EXECUTION_CONTINUE;

        ++session->statistics.continue_count;

        sb_emit_event(
            session,
            SB_DEBUGGER_EVENT_CONTINUED,
            0,
            0,
            0,
            0
        );
    }

    return status;
}

/* ============================================================
 * Single-step
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_step(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (session->pending_breakpoint_id != 0) {
        return sb_step_pending_breakpoint(
            session,
            false
        );
    }

    int32_t status =
        sb_execute(
            session,
            PT_STEP,
            0
        );

    if (status == SB_DEBUGGER_OK) {
        session->execution_mode =
            SB_DEBUGGER_EXECUTION_STEP;

        ++session->statistics.step_count;
    }

    return status;
}

/* ============================================================
 * Pause execution
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_pause(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->state ==
        SB_DEBUGGER_STATE_STOPPED) {

        return SB_DEBUGGER_OK;
    }

    if (session->state !=
        SB_DEBUGGER_STATE_RUNNING) {

        return SB_DEBUGGER_NOT_READY;
    }

    if (kill(session->pid, SIGSTOP) < 0) {
        return sb_native_error(errno);
    }

    /*
     * The state becomes STOPPED only after
     * waitpid reports the stop.
     */

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Process stop handling
 * ============================================================ */

static void
sb_handle_stop(
    ShoebillFreeBSDDebugSession *session,
    int32_t signal_number
)
{
    session->state =
        SB_DEBUGGER_STATE_STOPPED;

    session->stop_signal = signal_number;

    session->statistics.stopped_ns =
        sb_now_ns();

    sb_update_selected_thread(session);

    struct reg registers;

    bool registers_available =
        sb_get_native_registers(
            session,
            &registers
        ) == SB_DEBUGGER_OK;

    uint64_t pc =
        registers_available
            ? sb_native_pc(&registers)
            : 0;

    /*
     * Complete the internal step used to pass
     * over a software breakpoint.
     */

    if (session->internal_step) {
        bool resume =
            session->continue_after_step;

        session->internal_step = false;
        session->continue_after_step = false;

        ShoebillFreeBSDBreakpoint *breakpoint =
            sb_find_breakpoint(
                session,
                session->pending_breakpoint_id
            );

        session->pending_breakpoint_id = 0;

        if (breakpoint &&
            breakpoint->enabled &&
            !breakpoint->temporary) {

            if (sb_install_breakpoint(
                    session,
                    breakpoint
                ) != SB_DEBUGGER_OK) {

                sb_emit_event(
                    session,
                    SB_DEBUGGER_EVENT_ERROR,
                    signal_number,
                    0,
                    pc,
                    breakpoint->id
                );

                return;
            }
        }

        if (breakpoint &&
            breakpoint->temporary) {

            memset(
                breakpoint,
                0,
                sizeof(*breakpoint)
            );
        }

        if (signal_number == SIGTRAP) {
            ++session->statistics.step_count;

            if (resume) {
                if (
                    shoebill_freebsd_debugger_continue(
                        session->id,
                        0
                    ) != SB_DEBUGGER_OK
                ) {
                    sb_emit_event(
                        session,
                        SB_DEBUGGER_EVENT_ERROR,
                        0,
                        0,
                        pc,
                        0
                    );
                }

                return;
            }

            sb_emit_event(
                session,
                SB_DEBUGGER_EVENT_STEP,
                signal_number,
                0,
                pc,
                0
            );

            return;
        }
    }

    /*
     * Identify software breakpoints.
     */

    if (signal_number == SIGTRAP &&
        registers_available) {

        uint64_t address = pc;

#if defined(__amd64__) || \
    defined(__x86_64__) || \
    defined(__i386__)

        if (address > 0) {
            --address;
        }

#endif

        ShoebillFreeBSDBreakpoint *breakpoint =
            sb_find_breakpoint_address(
                session,
                address
            );

        if (breakpoint &&
            breakpoint->installed &&
            breakpoint->enabled) {

            if (sb_restore_breakpoint(
                    session,
                    breakpoint
                ) != SB_DEBUGGER_OK) {

                sb_emit_event(
                    session,
                    SB_DEBUGGER_EVENT_ERROR,
                    signal_number,
                    0,
                    address,
                    breakpoint->id
                );

                return;
            }

            if (!sb_native_set_pc(
                    &registers,
                    address
                ) ||
                sb_set_native_registers(
                    session,
                    &registers
                ) != SB_DEBUGGER_OK) {

                /*
                 * Attempt to restore the breakpoint
                 * if the program counter cannot be
                 * corrected.
                 */

                sb_install_breakpoint(
                    session,
                    breakpoint
                );

                sb_emit_event(
                    session,
                    SB_DEBUGGER_EVENT_ERROR,
                    signal_number,
                    0,
                    address,
                    breakpoint->id
                );

                return;
            }

            session->pending_breakpoint_id =
                breakpoint->id;

            ++breakpoint->hit_count;

            ++session->statistics.breakpoint_hits;

            sb_emit_event(
                session,
                SB_DEBUGGER_EVENT_BREAKPOINT,
                signal_number,
                0,
                address,
                breakpoint->id
            );

            return;
        }
    }

    if (signal_number == SIGTRAP &&
        session->execution_mode ==
            SB_DEBUGGER_EXECUTION_STEP) {

        sb_emit_event(
            session,
            SB_DEBUGGER_EVENT_STEP,
            signal_number,
            0,
            pc,
            0
        );

        return;
    }

    ++session->statistics.signal_count;

    sb_emit_event(
        session,
        signal_number == SIGSTOP
            ? SB_DEBUGGER_EVENT_STOPPED
            : SB_DEBUGGER_EVENT_SIGNAL,
        signal_number,
        0,
        pc,
        0
    );
}

/* ============================================================
 * Wait status processing
 * ============================================================ */

static void
sb_handle_wait_status(
    ShoebillFreeBSDDebugSession *session,
    int status
)
{
    if (WIFEXITED(status)) {
        session->state =
            SB_DEBUGGER_STATE_EXITED;

        session->exit_code =
            WEXITSTATUS(status);

        session->reaped = true;

        session->statistics.completed_ns =
            sb_now_ns();

        sb_emit_event(
            session,
            SB_DEBUGGER_EVENT_EXITED,
            0,
            session->exit_code,
            0,
            0
        );

        return;
    }

    if (WIFSIGNALED(status)) {
        session->state =
            SB_DEBUGGER_STATE_SIGNALED;

        session->exit_signal =
            WTERMSIG(status);

        session->reaped = true;

        session->statistics.completed_ns =
            sb_now_ns();

        sb_emit_event(
            session,
            SB_DEBUGGER_EVENT_TERMINATED,
            session->exit_signal,
            0,
            0,
            0
        );

        return;
    }

    if (WIFSTOPPED(status)) {
        sb_handle_stop(
            session,
            WSTOPSIG(status)
        );
    }
}

/* ============================================================
 * Poll session
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_poll_session(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->reaped ||
        session->state ==
            SB_DEBUGGER_STATE_DETACHED) {

        return 0;
    }

    int status = 0;

    pid_t result =
        waitpid(
            session->pid,
            &status,
            WNOHANG | WUNTRACED
        );

    if (result == 0) {
        return 0;
    }

    if (result < 0) {
        if (errno == EINTR) {
            return 0;
        }

        ++session->statistics.failures;

        return sb_native_error(errno);
    }

    sb_handle_wait_status(
        session,
        status
    );

    return 1;
}

int32_t
shoebill_freebsd_debugger_poll(void)
{
    if (!sb_debugger.initialized) {
        return SB_DEBUGGER_NOT_READY;
    }

    int32_t processed = 0;
    int32_t first_error = 0;

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        ShoebillFreeBSDDebugSession *session =
            &sb_debugger.sessions[i];

        if (!session->occupied) {
            continue;
        }

        int32_t result =
            shoebill_freebsd_debugger_poll_session(
                session->id
            );

        if (result > 0) {
            processed += result;
        } else if (result < 0 &&
                   first_error == 0) {

            first_error = result;
        }
    }

    sb_flush_overflow();

    return first_error < 0
        ? first_error
        : processed;
}

/* ============================================================
 * Wait for stopped process
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_wait_stopped(
    int32_t id,
    int64_t timeout_ms
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session || timeout_ms < -1) {
        return SB_DEBUGGER_INVALID;
    }

    int64_t start = sb_now_ns();

    for (;;) {
        if (session->state ==
            SB_DEBUGGER_STATE_STOPPED) {

            return SB_DEBUGGER_OK;
        }

        if (session->reaped ||
            session->state ==
                SB_DEBUGGER_STATE_DETACHED) {

            return SB_DEBUGGER_PROCESS_EXITED;
        }

        int32_t result =
            shoebill_freebsd_debugger_poll_session(
                id
            );

        if (result < 0) {
            return result;
        }

        if (session->state ==
            SB_DEBUGGER_STATE_STOPPED) {

            return SB_DEBUGGER_OK;
        }

        if (timeout_ms >= 0 &&
            (sb_now_ns() - start) /
                INT64_C(1000000) >= timeout_ms) {

            return SB_DEBUGGER_TIMEOUT;
        }

        sb_sleep_ms(2);
    }
}

/* ============================================================
 * Process launch
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_launch(
    const char *executable,
    char *const arguments[],
    const char *working_directory
)
{
    if (!sb_debugger.initialized) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (!executable ||
        !executable[0] ||
        strlen(executable) >=
            SB_DEBUGGER_MAX_PATH) {

        return SB_DEBUGGER_INVALID;
    }

    /*
     * Resolve before changing the child's
     * working directory.
     */

    char resolved[SB_DEBUGGER_MAX_PATH];

    if (!realpath(executable, resolved)) {
        return sb_native_error(errno);
    }

    if (access(resolved, X_OK) < 0) {
        return sb_native_error(errno);
    }

    ShoebillFreeBSDDebugSession *session =
        sb_allocate_session();

    if (!session) {
        return SB_DEBUGGER_LIMIT;
    }

    char *default_arguments[] = {
        resolved,
        NULL
    };

    char *const *argv =
        arguments
            ? arguments
            : default_arguments;

    pid_t pid = fork();

    if (pid < 0) {
        int error = errno;

        memset(session, 0, sizeof(*session));

        return sb_native_error(error);
    }

    if (pid == 0) {
        if (working_directory &&
            chdir(working_directory) < 0) {

            _exit(126);
        }

        if (ptrace(
                PT_TRACE_ME,
                0,
                NULL,
                0
            ) < 0) {

            _exit(126);
        }

        execv(resolved, argv);

        _exit(127);
    }

    session->pid = pid;
    session->launched = true;

    snprintf(
        session->executable,
        sizeof(session->executable),
        "%s",
        resolved
    );

    sb_emit_event(
        session,
        SB_DEBUGGER_EVENT_STARTED,
        0,
        0,
        0,
        0
    );

    return session->id;
}

int32_t
shoebill_freebsd_debugger_launch_simple(
    const char *executable
)
{
    return shoebill_freebsd_debugger_launch(
        executable,
        NULL,
        NULL
    );
}

/* ============================================================
 * Attach to existing process
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_attach(
    int32_t process_id
)
{
    if (!sb_debugger.initialized) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (process_id <= 1 ||
        process_id == getpid()) {

        return SB_DEBUGGER_INVALID;
    }

    if (sb_find_process((pid_t)process_id)) {
        return SB_DEBUGGER_BUSY;
    }

    ShoebillFreeBSDDebugSession *session =
        sb_allocate_session();

    if (!session) {
        return SB_DEBUGGER_LIMIT;
    }

    if (ptrace(
            PT_ATTACH,
            (pid_t)process_id,
            NULL,
            0
        ) < 0) {

        int error = errno;

        memset(session, 0, sizeof(*session));

        return sb_native_error(error);
    }

    session->pid = (pid_t)process_id;
    session->attached = true;

    sb_emit_event(
        session,
        SB_DEBUGGER_EVENT_ATTACHED,
        0,
        0,
        0,
        0
    );

    return session->id;
}

/* ============================================================
 * Detach
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_detach(
    int32_t id,
    int32_t signal_number
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (signal_number < 0 ||
        signal_number >= NSIG) {

        return SB_DEBUGGER_INVALID;
    }

    int32_t status =
        sb_restore_all_breakpoints(session);

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    if (ptrace(
            PT_DETACH,
            session->pid,
            (caddr_t)(uintptr_t)1,
            signal_number
        ) < 0) {

        return sb_native_error(errno);
    }

    session->state =
        SB_DEBUGGER_STATE_DETACHED;

    session->pending_breakpoint_id = 0;
    session->internal_step = false;

    session->statistics.completed_ns =
        sb_now_ns();

    sb_emit_event(
        session,
        SB_DEBUGGER_EVENT_DETACHED,
        signal_number,
        0,
        0,
        0
    );

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Terminate process
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_terminate(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    if (session->reaped ||
        session->state ==
            SB_DEBUGGER_STATE_DETACHED) {

        return SB_DEBUGGER_NOT_READY;
    }

    if (kill(session->pid, SIGKILL) < 0) {
        return sb_native_error(errno);
    }

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Thread enumeration
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_thread_count(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    int result =
        ptrace(
            PT_GETNUMLWPS,
            session->pid,
            NULL,
            0
        );

    if (result < 0) {
        return sb_native_error(errno);
    }

    return result;
}

int32_t
shoebill_freebsd_debugger_threads(
    int32_t id,
    int32_t *output,
    uint32_t capacity
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session)) {
        return SB_DEBUGGER_NOT_READY;
    }

    if (!output ||
        capacity == 0 ||
        capacity > SB_DEBUGGER_MAX_THREADS) {

        return SB_DEBUGGER_INVALID;
    }

    lwpid_t *threads =
        calloc(capacity, sizeof(*threads));

    if (!threads) {
        return SB_DEBUGGER_NO_MEMORY;
    }

    int result =
        ptrace(
            PT_GETLWPLIST,
            session->pid,
            (caddr_t)threads,
            (int)capacity
        );

    if (result < 0) {
        int error = errno;

        free(threads);

        return sb_native_error(error);
    }

    for (int i = 0; i < result; ++i) {
        output[i] = (int32_t)threads[i];
    }

    free(threads);

    return result;
}

int32_t
shoebill_freebsd_debugger_select_thread(
    int32_t id,
    int32_t thread_id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!sb_session_stopped(session) ||
        thread_id <= 0) {

        return SB_DEBUGGER_INVALID;
    }

    if (session->pending_breakpoint_id != 0) {
        return SB_DEBUGGER_BUSY;
    }

    int32_t threads[SB_DEBUGGER_MAX_THREADS];

    int32_t count =
        shoebill_freebsd_debugger_threads(
            id,
            threads,
            SB_DEBUGGER_MAX_THREADS
        );

    if (count < 0) {
        return count;
    }

    for (int32_t i = 0; i < count; ++i) {
        if (threads[i] == thread_id) {
            session->selected_thread =
                (lwpid_t)thread_id;

            return SB_DEBUGGER_OK;
        }
    }

    return SB_DEBUGGER_NOT_FOUND;
}

int32_t
shoebill_freebsd_debugger_selected_thread(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->selected_thread
        : SB_DEBUGGER_NOT_FOUND;
}

/* ============================================================
 * Process executable
 * ============================================================ */

int64_t
shoebill_freebsd_debugger_process_executable(
    int32_t process_id,
    uint8_t *output,
    uint64_t capacity
)
{
    if (process_id <= 0) {
        return SB_DEBUGGER_INVALID;
    }

    int mib[] = {
        CTL_KERN,
        KERN_PROC,
        KERN_PROC_PATHNAME,
        process_id
    };

    char path[SB_DEBUGGER_MAX_PATH];

    size_t length = sizeof(path);

    if (sysctl(
            mib,
            4,
            path,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length == 0 ||
        length > sizeof(path)) {

        return SB_DEBUGGER_NOT_FOUND;
    }

    path[sizeof(path) - 1] = '\0';

    return sb_copy_string(
        path,
        output,
        capacity
    );
}

/* ============================================================
 * Process information
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_process_information(
    int32_t process_id,
    ShoebillFreeBSDProcessInformation *output
)
{
    if (process_id <= 0 || !output) {
        return SB_DEBUGGER_INVALID;
    }

    int mib[] = {
        CTL_KERN,
        KERN_PROC,
        KERN_PROC_PID,
        process_id
    };

    struct kinfo_proc information;

    memset(
        &information,
        0,
        sizeof(information)
    );

    size_t length = sizeof(information);

    if (sysctl(
            mib,
            4,
            &information,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length < sizeof(information)) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    memset(output, 0, sizeof(*output));

    output->process_id = information.ki_pid;
    output->parent_id = information.ki_ppid;

    output->user_id = information.ki_uid;

    if (information.ki_ngroups > 0) {
        output->group_id =
            information.ki_groups[0];
    }

    output->virtual_memory =
        (uint64_t)information.ki_size;

    long page_size = sysconf(_SC_PAGESIZE);

    if (page_size > 0 &&
        information.ki_rssize >= 0) {

        output->resident_memory =
            (uint64_t)information.ki_rssize *
            (uint64_t)page_size;
    }

    output->thread_count =
        (uint32_t)information.ki_numthreads;

    snprintf(
        output->name,
        sizeof(output->name),
        "%s",
        information.ki_comm
    );

    shoebill_freebsd_debugger_process_executable(
        process_id,
        (uint8_t *)output->executable,
        sizeof(output->executable)
    );

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Virtual memory map
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_memory_regions(
    int32_t id,
    ShoebillFreeBSDMemoryRegion *output,
    uint32_t capacity
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session ||
        session->reaped ||
        session->state ==
            SB_DEBUGGER_STATE_DETACHED) {

        return SB_DEBUGGER_NOT_READY;
    }

    if (!output && capacity != 0) {
        return SB_DEBUGGER_INVALID;
    }

    int mib[] = {
        CTL_KERN,
        KERN_PROC,
        KERN_PROC_VMMAP,
        session->pid
    };

    size_t length = 0;

    if (sysctl(
            mib,
            4,
            NULL,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length == 0) {
        return 0;
    }

    if (length > SB_DEBUGGER_MAX_TRANSFER) {
        return SB_DEBUGGER_OVERFLOW;
    }

    uint8_t *buffer = malloc(length);

    if (!buffer) {
        return SB_DEBUGGER_NO_MEMORY;
    }

    if (sysctl(
            mib,
            4,
            buffer,
            &length,
            NULL,
            0
        ) < 0) {

        int error = errno;

        free(buffer);

        return sb_native_error(error);
    }

    size_t offset = 0;
    uint32_t count = 0;

    while (offset < length) {
        struct kinfo_vmentry entry;

        memset(&entry, 0, sizeof(entry));

        if (length - offset <
            sizeof(entry.kve_structsize)) {

            free(buffer);

            return SB_DEBUGGER_ERROR;
        }

        memcpy(
            &entry.kve_structsize,
            buffer + offset,
            sizeof(entry.kve_structsize)
        );

        if (entry.kve_structsize <= 0 ||
            (size_t)entry.kve_structsize >
                length - offset) {

            free(buffer);

            return SB_DEBUGGER_ERROR;
        }

        size_t entry_size =
            (size_t)entry.kve_structsize;

        size_t copy_size =
            entry_size < sizeof(entry)
                ? entry_size
                : sizeof(entry);

        memcpy(
            &entry,
            buffer + offset,
            copy_size
        );

        entry.kve_path[
            sizeof(entry.kve_path) - 1
        ] = '\0';

        if (output && count < capacity) {
            ShoebillFreeBSDMemoryRegion *region =
                &output[count];

            memset(
                region,
                0,
                sizeof(*region)
            );

            region->start = entry.kve_start;
            region->end = entry.kve_end;
            region->offset = entry.kve_offset;

            region->protection =
                entry.kve_protection;

            region->readable =
                (entry.kve_protection &
                 KVME_PROT_READ) != 0;

            region->writable =
                (entry.kve_protection &
                 KVME_PROT_WRITE) != 0;

            region->executable =
                (entry.kve_protection &
                 KVME_PROT_EXEC) != 0;

            snprintf(
                region->path,
                sizeof(region->path),
                "%s",
                entry.kve_path
            );
        }

        ++count;

        offset += entry_size;
    }

    free(buffer);

    if (count > INT32_MAX) {
        return SB_DEBUGGER_OVERFLOW;
    }

    if (output && count > capacity) {
        return SB_DEBUGGER_BUFFER_SMALL;
    }

    return (int32_t)count;
}

/* ============================================================
 * Session information
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_state(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->state
        : SB_DEBUGGER_STATE_FREE;
}

int32_t
shoebill_freebsd_debugger_pid(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->pid
        : SB_DEBUGGER_NOT_FOUND;
}

bool
shoebill_freebsd_debugger_running(
    int32_t id
)
{
    return
        shoebill_freebsd_debugger_state(id) ==
        SB_DEBUGGER_STATE_RUNNING;
}

bool
shoebill_freebsd_debugger_stopped(
    int32_t id
)
{
    return sb_session_stopped(
        sb_find_session(id)
    );
}

bool
shoebill_freebsd_debugger_finished(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session &&
        (
            session->reaped ||
            session->state ==
                SB_DEBUGGER_STATE_DETACHED
        );
}

bool
shoebill_freebsd_debugger_attached(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session && session->attached &&
        !session->reaped &&
        session->state !=
            SB_DEBUGGER_STATE_DETACHED;
}

int32_t
shoebill_freebsd_debugger_exit_code(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->exit_code
        : SB_DEBUGGER_NOT_FOUND;
}

int32_t
shoebill_freebsd_debugger_exit_signal(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->exit_signal
        : SB_DEBUGGER_NOT_FOUND;
}

int32_t
shoebill_freebsd_debugger_stop_signal(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    return session
        ? session->stop_signal
        : SB_DEBUGGER_NOT_FOUND;
}

uint32_t
shoebill_freebsd_debugger_session_count(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        if (sb_debugger.sessions[i].occupied) {
            ++count;
        }
    }

    return count;
}

/* ============================================================
 * Session statistics
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_statistics(
    int32_t id,
    ShoebillFreeBSDDebugStatistics *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    *output = session->statistics;

    return SB_DEBUGGER_OK;
}

int64_t
shoebill_freebsd_debugger_duration_ns(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    int64_t end =
        session->statistics.completed_ns > 0
            ? session->statistics.completed_ns
            : sb_now_ns();

    return end -
        session->statistics.started_ns;
}

double
shoebill_freebsd_debugger_duration_ms(
    int32_t id
)
{
    int64_t duration =
        shoebill_freebsd_debugger_duration_ns(id);

    return duration < 0
        ? -1.0
        : (double)duration / 1000000.0;
}

/* ============================================================
 * Scalar FFI event interface
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_next_event_fields(
    int32_t *session_id,
    int32_t *event_type,
    int32_t *process_id,
    int32_t *thread_id,
    int32_t *signal_number,
    int32_t *exit_code,
    uint32_t *breakpoint_id,
    uint64_t *address,
    uint64_t *sequence,
    int64_t *timestamp_ns
)
{
    if (!session_id ||
        !event_type ||
        !process_id ||
        !thread_id ||
        !signal_number ||
        !exit_code ||
        !breakpoint_id ||
        !address ||
        !sequence ||
        !timestamp_ns) {

        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDDebugEvent event;

    int32_t result =
        shoebill_freebsd_debugger_next_event(
            &event
        );

    if (result <= 0) {
        return result;
    }

    *session_id = event.session_id;
    *event_type = event.event_type;
    *process_id = event.process_id;
    *thread_id = event.thread_id;

    *signal_number = event.signal_number;
    *exit_code = event.exit_code;

    *breakpoint_id = event.breakpoint_id;

    *address = event.address;
    *sequence = event.sequence;
    *timestamp_ns = event.timestamp_ns;

    return 1;
}

/* ============================================================
 * Scalar register interface
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_register_fields(
    int32_t id,
    uint64_t *pc,
    uint64_t *sp,
    uint64_t *fp,
    uint64_t *flags
)
{
    if (!pc || !sp || !fp || !flags) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDRegisters registers;

    int32_t status =
        shoebill_freebsd_debugger_get_registers(
            id,
            &registers
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    *pc = registers.pc;
    *sp = registers.sp;
    *fp = registers.fp;
    *flags = registers.flags;

    return SB_DEBUGGER_OK;
}

int32_t
shoebill_freebsd_debugger_general_register(
    int32_t id,
    uint32_t index,
    uint64_t *output
)
{
    if (!output) {
        return SB_DEBUGGER_INVALID;
    }

    ShoebillFreeBSDRegisters registers;

    int32_t status =
        shoebill_freebsd_debugger_get_registers(
            id,
            &registers
        );

    if (status != SB_DEBUGGER_OK) {
        return status;
    }

    if (index >= registers.general_count) {
        return SB_DEBUGGER_INVALID;
    }

    *output = registers.general[index];

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Session release
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_release(
    int32_t id
)
{
    ShoebillFreeBSDDebugSession *session =
        sb_find_session(id);

    if (!session) {
        return SB_DEBUGGER_NOT_FOUND;
    }

    /*
     * Never discard an active traced process.
     */

    if (!session->reaped &&
        session->state !=
            SB_DEBUGGER_STATE_DETACHED) {

        return SB_DEBUGGER_BUSY;
    }

    /*
     * A detached process launched by this debugger
     * remains its child until another component
     * takes responsibility for reaping it.
     */

    if (session->launched &&
        !session->reaped &&
        session->state ==
            SB_DEBUGGER_STATE_DETACHED) {

        int status;

        pid_t result =
            waitpid(
                session->pid,
                &status,
                WNOHANG
            );

        if (result == 0) {
            return SB_DEBUGGER_BUSY;
        }

        if (result < 0 && errno != ECHILD) {
            return sb_native_error(errno);
        }
    }

    memset(session, 0, sizeof(*session));

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t
shoebill_freebsd_debugger_shutdown(void)
{
    if (!sb_debugger.initialized) {
        return SB_DEBUGGER_OK;
    }

    int32_t first_error = 0;

    for (uint32_t i = 0;
         i < SB_DEBUGGER_MAX_SESSIONS;
         ++i) {

        ShoebillFreeBSDDebugSession *session =
            &sb_debugger.sessions[i];

        if (!session->occupied) {
            continue;
        }

        if (session->reaped ||
            session->state ==
                SB_DEBUGGER_STATE_DETACHED) {

            int32_t result =
                shoebill_freebsd_debugger_release(
                    session->id
                );

            if (result < 0 && first_error == 0) {
                first_error = result;
            }

            continue;
        }

        /*
         * Attached processes must be detached,
         * not automatically terminated.
         */

        if (session->attached) {
            if (session->state ==
                SB_DEBUGGER_STATE_RUNNING) {

                int32_t result =
                    shoebill_freebsd_debugger_pause(
                        session->id
                    );

                if (result != SB_DEBUGGER_OK) {
                    if (first_error == 0) {
                        first_error = result;
                    }

                    continue;
                }
            }

            int32_t result =
                shoebill_freebsd_debugger_wait_stopped(
                    session->id,
                    2000
                );

            if (result == SB_DEBUGGER_OK) {
                result =
                    shoebill_freebsd_debugger_detach(
                        session->id,
                        0
                    );
            }

            if (result < 0 && !session->reaped) {
                if (first_error == 0) {
                    first_error = result;
                }

                continue;
            }

        } else if (session->launched) {

            int32_t result =
                shoebill_freebsd_debugger_terminate(
                    session->id
                );

            if (result < 0) {
                if (first_error == 0) {
                    first_error = result;
                }

                continue;
            }

            int64_t start = sb_now_ns();

            while (!session->reaped) {
                result =
                    shoebill_freebsd_debugger_poll_session(
                        session->id
                    );

                if (result < 0) {
                    break;
                }

                if ((sb_now_ns() - start) /
                    INT64_C(1000000) >= 2000) {

                    result = SB_DEBUGGER_TIMEOUT;

                    break;
                }

                sb_sleep_ms(2);
            }

            if (!session->reaped) {
                if (first_error == 0) {
                    first_error = result < 0
                        ? result
                        : SB_DEBUGGER_TIMEOUT;
                }

                continue;
            }
        }

        int32_t result =
            shoebill_freebsd_debugger_release(
                session->id
            );

        if (result < 0 && first_error == 0) {
            first_error = result;
        }
    }

    /*
     * Preserve unresolved sessions so the caller
     * can retry shutdown without losing ownership.
     */

    if (first_error != 0) {
        return first_error;
    }

    memset(
        &sb_debugger,
        0,
        sizeof(sb_debugger)
    );

    return SB_DEBUGGER_OK;
}

/* ============================================================
 * Event descriptions
 * ============================================================ */

const char *
shoebill_freebsd_debugger_event_name(
    int32_t event
)
{
    switch (event) {
        case SB_DEBUGGER_EVENT_NONE:
            return "NONE";

        case SB_DEBUGGER_EVENT_STARTED:
            return "STARTED";

        case SB_DEBUGGER_EVENT_ATTACHED:
            return "ATTACHED";

        case SB_DEBUGGER_EVENT_STOPPED:
            return "STOPPED";

        case SB_DEBUGGER_EVENT_CONTINUED:
            return "CONTINUED";

        case SB_DEBUGGER_EVENT_BREAKPOINT:
            return "BREAKPOINT";

        case SB_DEBUGGER_EVENT_STEP:
            return "STEP";

        case SB_DEBUGGER_EVENT_SIGNAL:
            return "SIGNAL";

        case SB_DEBUGGER_EVENT_EXITED:
            return "EXITED";

        case SB_DEBUGGER_EVENT_TERMINATED:
            return "TERMINATED";

        case SB_DEBUGGER_EVENT_DETACHED:
            return "DETACHED";

        case SB_DEBUGGER_EVENT_ERROR:
            return "ERROR";

        case SB_DEBUGGER_EVENT_OVERFLOW:
            return "OVERFLOW";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_freebsd_debugger_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_DEBUGGER_STATE_FREE:
            return "FREE";

        case SB_DEBUGGER_STATE_STARTING:
            return "STARTING";

        case SB_DEBUGGER_STATE_STOPPED:
            return "STOPPED";

        case SB_DEBUGGER_STATE_RUNNING:
            return "RUNNING";

        case SB_DEBUGGER_STATE_EXITED:
            return "EXITED";

        case SB_DEBUGGER_STATE_SIGNALED:
            return "SIGNALED";

        case SB_DEBUGGER_STATE_DETACHED:
            return "DETACHED";

        case SB_DEBUGGER_STATE_ERROR:
            return "ERROR";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_freebsd_debugger_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_DEBUGGER_OK:
            return "OK";

        case SB_DEBUGGER_ERROR:
            return "ERROR";

        case SB_DEBUGGER_INVALID:
            return "INVALID";

        case SB_DEBUGGER_NOT_FOUND:
            return "NOT_FOUND";

        case SB_DEBUGGER_PERMISSION:
            return "PERMISSION";

        case SB_DEBUGGER_NO_MEMORY:
            return "NO_MEMORY";

        case SB_DEBUGGER_BUSY:
            return "BUSY";

        case SB_DEBUGGER_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_DEBUGGER_NOT_READY:
            return "NOT_READY";

        case SB_DEBUGGER_OVERFLOW:
            return "OVERFLOW";

        case SB_DEBUGGER_TIMEOUT:
            return "TIMEOUT";

        case SB_DEBUGGER_INTERRUPTED:
            return "INTERRUPTED";

        case SB_DEBUGGER_LIMIT:
            return "LIMIT";

        case SB_DEBUGGER_PROCESS_EXITED:
            return "PROCESS_EXITED";

        case SB_DEBUGGER_BUFFER_SMALL:
            return "BUFFER_SMALL";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Backend capabilities
 * ============================================================ */

const char *
shoebill_freebsd_debugger_backend(void)
{
    return "FreeBSD ptrace";
}

bool
shoebill_freebsd_debugger_supports_launch(void)
{
    return true;
}

bool
shoebill_freebsd_debugger_supports_attach(void)
{
    return true;
}

bool
shoebill_freebsd_debugger_supports_memory(void)
{
    return true;
}

bool
shoebill_freebsd_debugger_supports_registers(void)
{
    return
        shoebill_freebsd_debugger_architecture() !=
        SB_DEBUGGER_ARCH_UNKNOWN;
}

bool
shoebill_freebsd_debugger_supports_threads(void)
{
    return true;
}

bool
shoebill_freebsd_debugger_supports_single_step(void)
{
    return
        shoebill_freebsd_debugger_architecture() !=
        SB_DEBUGGER_ARCH_UNKNOWN;
}

bool
shoebill_freebsd_debugger_supports_breakpoints(void)
{
    uint8_t instruction[8];

    return
        sb_breakpoint_instruction(instruction) > 0;
}

bool
shoebill_freebsd_debugger_supports_memory_map(void)
{
    return true;
}

bool
shoebill_freebsd_debugger_supports_hardware_breakpoints(void)
{
    return false;
}

bool
shoebill_freebsd_debugger_supports_watchpoints(void)
{
    return false;
}

bool
shoebill_freebsd_debugger_supports_reverse_execution(void)
{
    return false;
}

bool
shoebill_freebsd_debugger_supports_source_debugging(void)
{
    /*
     * Requires DWARF parsing in a separate layer.
     */

    return false;
}

bool
shoebill_freebsd_debugger_supports_nonstop(void)
{
    return false;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t
shoebill_freebsd_debugger_abi_version(void)
{
    return SB_DEBUGGER_ABI_VERSION;
}

uint32_t
shoebill_freebsd_debugger_max_sessions(void)
{
    return SB_DEBUGGER_MAX_SESSIONS;
}

uint32_t
shoebill_freebsd_debugger_max_breakpoints(void)
{
    return SB_DEBUGGER_MAX_BREAKPOINTS;
}

uint32_t
shoebill_freebsd_debugger_max_threads(void)
{
    return SB_DEBUGGER_MAX_THREADS;
}

uint32_t
shoebill_freebsd_debugger_max_events(void)
{
    return SB_DEBUGGER_MAX_EVENTS;
}

uint64_t
shoebill_freebsd_debugger_max_transfer(void)
{
    return SB_DEBUGGER_MAX_TRANSFER;
}

uint32_t
shoebill_freebsd_debugger_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

uint64_t
shoebill_freebsd_debugger_event_size(void)
{
    return sizeof(ShoebillFreeBSDDebugEvent);
}

uint64_t
shoebill_freebsd_debugger_register_size(void)
{
    return sizeof(ShoebillFreeBSDRegisters);
}

uint64_t
shoebill_freebsd_debugger_breakpoint_size(void)
{
    return sizeof(ShoebillFreeBSDBreakpoint);
}

uint64_t
shoebill_freebsd_debugger_memory_region_size(void)
{
    return sizeof(ShoebillFreeBSDMemoryRegion);
}

uint64_t
shoebill_freebsd_debugger_statistics_size(void)
{
    return sizeof(ShoebillFreeBSDDebugStatistics);
}

uint64_t
shoebill_freebsd_debugger_memory_usage(void)
{
    return sizeof(sb_debugger);
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_test_clock(void)
{
    return sb_now_ns() > 0;
}

static bool
sb_test_architecture(void)
{
    return
        shoebill_freebsd_debugger_architecture() !=
        SB_DEBUGGER_ARCH_UNKNOWN;
}

static bool
sb_test_breakpoint_instruction(void)
{
    uint8_t instruction[8] = {0};

    uint32_t size =
        sb_breakpoint_instruction(instruction);

#if defined(__amd64__) || \
    defined(__x86_64__) || \
    defined(__i386__)

    return size == 1 &&
           instruction[0] == 0xCC;

#elif defined(__aarch64__)

    return size == 4 &&
           instruction[0] == 0x00 &&
           instruction[1] == 0x00 &&
           instruction[2] == 0x20 &&
           instruction[3] == 0xD4;

#else

    return size == 0;

#endif
}

static bool
sb_test_overlap(void)
{
    return sb_ranges_overlap(
        100,
        8,
        104,
        8
    );
}

static bool
sb_test_non_overlap(void)
{
    return !sb_ranges_overlap(
        100,
        8,
        108,
        8
    );
}

static bool
sb_test_empty_range(void)
{
    return !sb_ranges_overlap(
        100,
        0,
        100,
        8
    );
}

static bool
sb_test_copy_string(void)
{
    uint8_t buffer[32];

    return
        sb_copy_string(
            "Shoebill",
            buffer,
            sizeof(buffer)
        ) == 8 &&
        strcmp(
            (const char *)buffer,
            "Shoebill"
        ) == 0;
}

static bool
sb_test_buffer_small(void)
{
    uint8_t buffer[2];

    return
        sb_copy_string(
            "Shoebill",
            buffer,
            sizeof(buffer)
        ) == SB_DEBUGGER_BUFFER_SMALL;
}

static bool
sb_test_size_query(void)
{
    return
        sb_copy_string(
            "FreeBSD",
            NULL,
            0
        ) == 7;
}

static bool
sb_test_event_name(void)
{
    return strcmp(
        shoebill_freebsd_debugger_event_name(
            SB_DEBUGGER_EVENT_BREAKPOINT
        ),
        "BREAKPOINT"
    ) == 0;
}

static bool
sb_test_state_name(void)
{
    return strcmp(
        shoebill_freebsd_debugger_state_name(
            SB_DEBUGGER_STATE_STOPPED
        ),
        "STOPPED"
    ) == 0;
}

static bool
sb_test_status_name(void)
{
    return strcmp(
        shoebill_freebsd_debugger_status_name(
            SB_DEBUGGER_PERMISSION
        ),
        "PERMISSION"
    ) == 0;
}

static bool
sb_test_process_information(void)
{
    ShoebillFreeBSDProcessInformation information;

    return
        shoebill_freebsd_debugger_process_information(
            getpid(),
            &information
        ) == SB_DEBUGGER_OK &&
        information.process_id == getpid();
}

static bool
sb_test_abi(void)
{
    return
        shoebill_freebsd_debugger_abi_version() ==
        SB_DEBUGGER_ABI_VERSION;
}

static bool
sb_test_capabilities(void)
{
    return
        shoebill_freebsd_debugger_supports_launch() &&
        shoebill_freebsd_debugger_supports_attach() &&
        shoebill_freebsd_debugger_supports_memory() &&
        !shoebill_freebsd_debugger_supports_nonstop();
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillFreeBSDDebuggerTest;

static const ShoebillFreeBSDDebuggerTest
sb_tests[] = {
    {"clock", sb_test_clock},
    {"architecture", sb_test_architecture},
    {"breakpoint_instruction",
        sb_test_breakpoint_instruction},
    {"overlap", sb_test_overlap},
    {"non_overlap", sb_test_non_overlap},
    {"empty_range", sb_test_empty_range},
    {"copy_string", sb_test_copy_string},
    {"buffer_small", sb_test_buffer_small},
    {"size_query", sb_test_size_query},
    {"event_name", sb_test_event_name},
    {"state_name", sb_test_state_name},
    {"status_name", sb_test_status_name},
    {"process_information",
        sb_test_process_information},
    {"abi", sb_test_abi},
    {"capabilities", sb_test_capabilities}
};

uint32_t
shoebill_freebsd_debugger_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_tests) /
        sizeof(sb_tests[0])
    );
}

int32_t
shoebill_freebsd_debugger_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_debugger_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_freebsd_debugger_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_debugger_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        bool passed =
            sb_tests[i].function();

        printf(
            "[%s] %s\n",
            passed ? "PASS" : "FAIL",
            sb_tests[i].name
        );

        if (!passed) {
            ++failures;
        }
    }

    printf(
        "\nTests: %u | Passed: %u | Failed: %d\n",
        count,
        count - (uint32_t)failures,
        failures
    );

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_FREEBSD_DEBUGGER_TEST_MAIN)

int main(int argc, char **argv)
{
    printf("Shoebill FreeBSD Debugger\n");
    printf("=========================\n\n");

    printf(
        "Architecture: %s\n",
        shoebill_freebsd_debugger_architecture_name()
    );

    printf(
        "Backend: %s\n\n",
        shoebill_freebsd_debugger_backend()
    );

    if (
        shoebill_freebsd_debugger_self_test_verbose()
        != 0
    ) {
        return EXIT_FAILURE;
    }

    if (argc < 2) {
        printf(
            "\nUsage: %s <executable> [arguments]\n",
            argv[0]
        );

        return EXIT_SUCCESS;
    }

    if (
        shoebill_freebsd_debugger_init() !=
        SB_DEBUGGER_OK
    ) {
        return EXIT_FAILURE;
    }

    int32_t id =
        shoebill_freebsd_debugger_launch(
            argv[1],
            &argv[1],
            NULL
        );

    if (id < 0) {
        fprintf(
            stderr,
            "Launch failed: %s\n",
            shoebill_freebsd_debugger_last_error()
        );

        shoebill_freebsd_debugger_shutdown();

        return EXIT_FAILURE;
    }

    int32_t status =
        shoebill_freebsd_debugger_wait_stopped(
            id,
            5000
        );

    if (status != SB_DEBUGGER_OK) {
        fprintf(
            stderr,
            "Initial stop failed: %s\n",
            shoebill_freebsd_debugger_status_name(
                status
            )
        );

        shoebill_freebsd_debugger_shutdown();

        return EXIT_FAILURE;
    }

    ShoebillFreeBSDRegisters registers;

    if (
        shoebill_freebsd_debugger_get_registers(
            id,
            &registers
        ) == SB_DEBUGGER_OK
    ) {
        printf(
            "\nPC: 0x%llx\n",
            (unsigned long long)registers.pc
        );

        printf(
            "SP: 0x%llx\n",
            (unsigned long long)registers.sp
        );

        printf(
            "FP: 0x%llx\n",
            (unsigned long long)registers.fp
        );
    }

    printf(
        "Threads: %d\n",
        shoebill_freebsd_debugger_thread_count(id)
    );

    status =
        shoebill_freebsd_debugger_continue(
            id,
            0
        );

    if (status != SB_DEBUGGER_OK) {
        shoebill_freebsd_debugger_shutdown();

        return EXIT_FAILURE;
    }

    int64_t start = sb_now_ns();

    while (
        !shoebill_freebsd_debugger_finished(id)
    ) {
        status =
            shoebill_freebsd_debugger_poll();

        if (status < 0) {
            break;
        }

        ShoebillFreeBSDDebugEvent event;

        while (
            shoebill_freebsd_debugger_next_event(
                &event
            ) > 0
        ) {
            printf(
                "[%llu] [%s] pid=%d signal=%d\n",
                (unsigned long long)event.sequence,
                shoebill_freebsd_debugger_event_name(
                    event.event_type
                ),
                event.process_id,
                event.signal_number
            );
        }

        if (
            shoebill_freebsd_debugger_stopped(id)
        ) {
            printf(
                "Process stopped unexpectedly\n"
            );

            break;
        }

        if ((sb_now_ns() - start) /
            INT64_C(1000000) >= 10000) {

            printf("Execution timeout\n");

            break;
        }

        sb_sleep_ms(2);
    }

    int32_t exit_code =
        shoebill_freebsd_debugger_exit_code(id);

    printf(
        "\nExit code: %d\n",
        exit_code
    );

    status =
        shoebill_freebsd_debugger_shutdown();

    return status == SB_DEBUGGER_OK &&
           exit_code == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
