// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Linux debugger backend
 *
 * File: native/linux/debugger.c
 * Standard: C17
 *
 * Copyright (c) Vitte Foundation
 */

#if defined(__linux__)

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <dirent.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/ptrace.h>
#include <sys/uio.h>
#include <sys/user.h>

#include <elf.h>

#if defined(__aarch64__)
#include <asm/ptrace.h>
#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DBG_ABI_VERSION       1
#define SB_DBG_MAX_SESSIONS      32
#define SB_DBG_MAX_BREAKPOINTS   256
#define SB_DBG_MAX_EVENTS        4096
#define SB_DBG_MAX_THREADS       4096
#define SB_DBG_MAX_ARGUMENTS     256
#define SB_DBG_MAX_PATH          4096
#define SB_DBG_MAX_REGISTERS     64
#define SB_DBG_MAX_TRANSFER      (16U * 1024U * 1024U)

#define SB_DBG_INVALID_ID        (-1)
#define SB_DBG_DEFAULT_TIMEOUT   5000

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_DBG_OK = 0,
    SB_DBG_ERROR = -1,
    SB_DBG_INVALID = -2,
    SB_DBG_NOT_FOUND = -3,
    SB_DBG_PERMISSION = -4,
    SB_DBG_NO_MEMORY = -5,
    SB_DBG_BUSY = -6,
    SB_DBG_UNSUPPORTED = -7,
    SB_DBG_NOT_READY = -8,
    SB_DBG_OVERFLOW = -9,
    SB_DBG_TIMEOUT = -10,
    SB_DBG_INTERRUPTED = -11,
    SB_DBG_LIMIT = -12,
    SB_DBG_PROCESS_EXITED = -13,
    SB_DBG_BUFFER_SMALL = -14
};

/* ============================================================
 * Session states
 * ============================================================ */

enum {
    SB_DBG_STATE_FREE = 0,
    SB_DBG_STATE_STARTING = 1,
    SB_DBG_STATE_STOPPED = 2,
    SB_DBG_STATE_RUNNING = 3,
    SB_DBG_STATE_EXITED = 4,
    SB_DBG_STATE_SIGNALED = 5,
    SB_DBG_STATE_DETACHED = 6,
    SB_DBG_STATE_ERROR = 7
};

/* ============================================================
 * Debugger events
 * ============================================================ */

enum {
    SB_DBG_EVENT_NONE = 0,
    SB_DBG_EVENT_STARTED = 1,
    SB_DBG_EVENT_ATTACHED = 2,
    SB_DBG_EVENT_STOPPED = 3,
    SB_DBG_EVENT_CONTINUED = 4,
    SB_DBG_EVENT_BREAKPOINT = 5,
    SB_DBG_EVENT_STEP = 6,
    SB_DBG_EVENT_SIGNAL = 7,
    SB_DBG_EVENT_EXITED = 8,
    SB_DBG_EVENT_TERMINATED = 9,
    SB_DBG_EVENT_DETACHED = 10,
    SB_DBG_EVENT_ERROR = 11,
    SB_DBG_EVENT_OVERFLOW = 12,
    SB_DBG_EVENT_EXEC = 13,
    SB_DBG_EVENT_THREAD_CREATED = 14,
    SB_DBG_EVENT_THREAD_EXITED = 15
};

/* ============================================================
 * Architectures
 * ============================================================ */

enum {
    SB_DBG_ARCH_UNKNOWN = 0,
    SB_DBG_ARCH_X86_64 = 1,
    SB_DBG_ARCH_AARCH64 = 2,
    SB_DBG_ARCH_I386 = 3,
    SB_DBG_ARCH_RISCV64 = 4,
    SB_DBG_ARCH_ARM = 5
};

/* ============================================================
 * Memory permissions
 * ============================================================ */

enum {
    SB_DBG_MEMORY_READ = 1,
    SB_DBG_MEMORY_WRITE = 2,
    SB_DBG_MEMORY_EXECUTE = 4,
    SB_DBG_MEMORY_PRIVATE = 8,
    SB_DBG_MEMORY_SHARED = 16
};

/* ============================================================
 * Register identifiers
 * ============================================================ */

enum {
    SB_DBG_REGISTER_PC = 0,
    SB_DBG_REGISTER_SP = 1,
    SB_DBG_REGISTER_FP = 2,
    SB_DBG_REGISTER_FLAGS = 3,

    SB_DBG_REGISTER_R0 = 4,
    SB_DBG_REGISTER_R1 = 5,
    SB_DBG_REGISTER_R2 = 6,
    SB_DBG_REGISTER_R3 = 7,
    SB_DBG_REGISTER_R4 = 8,
    SB_DBG_REGISTER_R5 = 9,
    SB_DBG_REGISTER_R6 = 10,
    SB_DBG_REGISTER_R7 = 11,
    SB_DBG_REGISTER_R8 = 12,
    SB_DBG_REGISTER_R9 = 13,
    SB_DBG_REGISTER_R10 = 14,
    SB_DBG_REGISTER_R11 = 15,
    SB_DBG_REGISTER_R12 = 16,
    SB_DBG_REGISTER_R13 = 17,
    SB_DBG_REGISTER_R14 = 18,
    SB_DBG_REGISTER_R15 = 19
};

/* ============================================================
 * Capability flags
 * ============================================================ */

#define SB_DBG_CAP_ATTACH          (UINT64_C(1) << 0)
#define SB_DBG_CAP_LAUNCH          (UINT64_C(1) << 1)
#define SB_DBG_CAP_MEMORY_READ     (UINT64_C(1) << 2)
#define SB_DBG_CAP_MEMORY_WRITE    (UINT64_C(1) << 3)
#define SB_DBG_CAP_REGISTERS        (UINT64_C(1) << 4)
#define SB_DBG_CAP_BREAKPOINTS      (UINT64_C(1) << 5)
#define SB_DBG_CAP_SINGLE_STEP      (UINT64_C(1) << 6)
#define SB_DBG_CAP_MEMORY_MAP       (UINT64_C(1) << 7)
#define SB_DBG_CAP_THREAD_LIST      (UINT64_C(1) << 8)
#define SB_DBG_CAP_SIGNALS          (UINT64_C(1) << 9)
#define SB_DBG_CAP_PROCESS_INFO     (UINT64_C(1) << 10)
#define SB_DBG_CAP_ELF              (UINT64_C(1) << 11)
#define SB_DBG_CAP_PROCFS           (UINT64_C(1) << 12)

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    int32_t id;

    uint64_t address;
    uint64_t hit_count;

    uint8_t original[8];
    uint8_t instruction[8];

    uint32_t instruction_size;

    bool used;
    bool enabled;
    bool installed;
    bool temporary;

} SbLinuxBreakpoint;

typedef struct {
    int32_t session_id;
    int32_t type;

    int32_t process_id;
    int32_t thread_id;

    int32_t signal_number;
    int32_t exit_code;
    int32_t breakpoint_id;
    int32_t native_error;

    uint64_t sequence;
    uint64_t address;

    int64_t timestamp_ns;

} SbLinuxDebuggerEvent;

typedef struct {
    uint64_t values[SB_DBG_MAX_REGISTERS];
    uint64_t valid_mask;

    int32_t architecture;
    uint32_t count;

} SbLinuxRegisters;

typedef struct {
    uint64_t start;
    uint64_t end;
    uint64_t offset;
    uint64_t inode;

    uint32_t permissions;

    uint32_t device_major;
    uint32_t device_minor;

    char path[SB_DBG_MAX_PATH];

} SbLinuxMemoryRegion;

typedef struct {
    int32_t pid;
    int32_t parent_pid;

    uint32_t uid;
    uint32_t gid;

    uint32_t thread_count;

    uint64_t virtual_memory;
    uint64_t resident_memory;

    char name[256];
    char executable[SB_DBG_MAX_PATH];

} SbLinuxProcessInformation;

typedef struct {
    uint64_t memory_reads;
    uint64_t memory_writes;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t register_reads;
    uint64_t register_writes;

    uint64_t breakpoint_hits;
    uint64_t single_steps;

    uint64_t resumes;
    uint64_t stops;

    uint64_t errors;

} SbLinuxDebuggerStatistics;

typedef struct {
    bool used;
    bool attached;
    bool launched;

    bool stepping;
    bool breakpoint_step;

    int32_t id;
    int32_t state;
    int32_t architecture;

    pid_t pid;

    int32_t exit_code;
    int32_t stop_signal;
    int32_t pending_signal;

    int32_t pending_breakpoint;
    int32_t last_error;

    int64_t created_ns;
    int64_t stopped_ns;

    char executable[SB_DBG_MAX_PATH];

    SbLinuxBreakpoint
        breakpoints[SB_DBG_MAX_BREAKPOINTS];

    SbLinuxDebuggerStatistics statistics;

} SbLinuxDebuggerSession;

/* ============================================================
 * Global backend state
 *
 * Access must be serialized by the application.
 * ============================================================ */

static SbLinuxDebuggerSession
    sb_sessions[SB_DBG_MAX_SESSIONS];

static SbLinuxDebuggerEvent
    sb_events[SB_DBG_MAX_EVENTS];

static uint32_t sb_event_head;
static uint32_t sb_event_tail;
static uint32_t sb_event_count;

static uint64_t sb_event_sequence;
static uint64_t sb_dropped_events;

static int32_t sb_next_session_id = 1;
static int32_t sb_next_breakpoint_id = 1;

static bool sb_initialized;
static bool sb_event_overflow;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char sb_last_message[512];

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t sb_monotonic_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        return -1;
    }

    return (int64_t)value.tv_sec * INT64_C(1000000000)
         + (int64_t)value.tv_nsec;
}

static void sb_sleep_ms(uint32_t milliseconds)
{
    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec =
        (long)(milliseconds % 1000) * 1000000L;

    while (nanosleep(&delay, &delay) != 0) {
        if (errno != EINTR) {
            break;
        }
    }
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t sb_status_from_errno(int value)
{
    switch (value) {
        case 0:
            return SB_DBG_OK;

        case EINVAL:
            return SB_DBG_INVALID;

        case ESRCH:
        case ENOENT:
            return SB_DBG_NOT_FOUND;

        case EPERM:
        case EACCES:
            return SB_DBG_PERMISSION;

        case ENOMEM:
            return SB_DBG_NO_MEMORY;

        case EBUSY:
            return SB_DBG_BUSY;

        case EINTR:
            return SB_DBG_INTERRUPTED;

        case ETIMEDOUT:
            return SB_DBG_TIMEOUT;

        case ENOSYS:
        case ENOTSUP:
            return SB_DBG_UNSUPPORTED;

        case EOVERFLOW:
            return SB_DBG_OVERFLOW;

        default:
            return SB_DBG_ERROR;
    }
}

static int32_t sb_set_error(
    int32_t status,
    int native_error,
    const char *message
)
{
    sb_last_status = status;
    sb_last_errno = native_error;

    if (message) {
        snprintf(
            sb_last_message,
            sizeof(sb_last_message),
            "%s",
            message
        );
    } else {
        sb_last_message[0] = '\0';
    }

    return status;
}

static int32_t sb_system_error(const char *operation)
{
    int saved = errno;

    sb_last_errno = saved;
    sb_last_status = sb_status_from_errno(saved);

    snprintf(
        sb_last_message,
        sizeof(sb_last_message),
        "%s: %s",
        operation,
        strerror(saved)
    );

    return sb_last_status;
}

static void sb_clear_error(void)
{
    sb_last_status = SB_DBG_OK;
    sb_last_errno = 0;
    sb_last_message[0] = '\0';
}

/* ============================================================
 * Architecture detection
 * ============================================================ */

static int32_t sb_native_architecture(void)
{
#if defined(__x86_64__)
    return SB_DBG_ARCH_X86_64;

#elif defined(__i386__)
    return SB_DBG_ARCH_I386;

#elif defined(__aarch64__)
    return SB_DBG_ARCH_AARCH64;

#elif defined(__riscv) && __riscv_xlen == 64
    return SB_DBG_ARCH_RISCV64;

#elif defined(__arm__)
    return SB_DBG_ARCH_ARM;

#else
    return SB_DBG_ARCH_UNKNOWN;
#endif
}

static bool sb_register_backend_supported(void)
{
#if defined(__x86_64__) || \
    defined(__i386__) || \
    defined(__aarch64__)

    return true;

#else

    return false;

#endif
}

/* ============================================================
 * ELF architecture inspection
 * ============================================================ */

static int32_t sb_elf_architecture(const char *path)
{
    if (!path || !path[0]) {
        return SB_DBG_ARCH_UNKNOWN;
    }

    int fd = open(path, O_RDONLY | O_CLOEXEC);

    if (fd < 0) {
        return SB_DBG_ARCH_UNKNOWN;
    }

    uint8_t header[64];

    ssize_t count;

    do {
        count = read(fd, header, sizeof(header));
    } while (count < 0 && errno == EINTR);

    close(fd);

    if (count < 20) {
        return SB_DBG_ARCH_UNKNOWN;
    }

    if (memcmp(header, ELFMAG, SELFMAG) != 0) {
        return SB_DBG_ARCH_UNKNOWN;
    }

    uint16_t machine;

    if (header[EI_DATA] == ELFDATA2LSB) {
        machine =
            (uint16_t)header[18] |
            ((uint16_t)header[19] << 8);
    } else if (header[EI_DATA] == ELFDATA2MSB) {
        machine =
            ((uint16_t)header[18] << 8) |
            (uint16_t)header[19];
    } else {
        return SB_DBG_ARCH_UNKNOWN;
    }

    switch (machine) {
        case EM_X86_64:
            return SB_DBG_ARCH_X86_64;

        case EM_386:
            return SB_DBG_ARCH_I386;

        case EM_AARCH64:
            return SB_DBG_ARCH_AARCH64;

        case EM_ARM:
            return SB_DBG_ARCH_ARM;

#ifdef EM_RISCV
        case EM_RISCV:
            return header[EI_CLASS] == ELFCLASS64
                ? SB_DBG_ARCH_RISCV64
                : SB_DBG_ARCH_UNKNOWN;
#endif

        default:
            return SB_DBG_ARCH_UNKNOWN;
    }
}

/* ============================================================
 * Session management
 * ============================================================ */

static SbLinuxDebuggerSession *sb_find_session(int32_t id)
{
    if (id <= 0) {
        return NULL;
    }

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        if (sb_sessions[i].used &&
            sb_sessions[i].id == id) {

            return &sb_sessions[i];
        }
    }

    return NULL;
}

static SbLinuxDebuggerSession *sb_find_process(pid_t pid)
{
    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        if (sb_sessions[i].used &&
            sb_sessions[i].pid == pid) {

            return &sb_sessions[i];
        }
    }

    return NULL;
}

static SbLinuxDebuggerSession *sb_allocate_session(void)
{
    if (sb_next_session_id == INT32_MAX) {
        sb_set_error(
            SB_DBG_LIMIT,
            0,
            "Session identifier limit reached"
        );

        return NULL;
    }

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        if (!sb_sessions[i].used) {
            SbLinuxDebuggerSession *session =
                &sb_sessions[i];

            memset(session, 0, sizeof(*session));

            session->used = true;
            session->id = sb_next_session_id++;
            session->state = SB_DBG_STATE_STARTING;

            session->architecture =
                sb_native_architecture();

            session->pending_breakpoint = -1;
            session->created_ns = sb_monotonic_ns();

            return session;
        }
    }

    sb_set_error(
        SB_DBG_LIMIT,
        0,
        "Debugger session limit reached"
    );

    return NULL;
}

static bool sb_session_alive(
    const SbLinuxDebuggerSession *session
)
{
    return session &&
        session->used &&
        session->pid > 0 &&
        (
            session->state == SB_DBG_STATE_STARTING ||
            session->state == SB_DBG_STATE_STOPPED ||
            session->state == SB_DBG_STATE_RUNNING
        );
}

static bool sb_session_stopped(
    const SbLinuxDebuggerSession *session
)
{
    return session &&
        session->state == SB_DBG_STATE_STOPPED;
}

/* ============================================================
 * Event queue
 * ============================================================ */

static void sb_push_event(
    const SbLinuxDebuggerSession *session,
    int32_t type,
    int32_t signal_number,
    int32_t exit_code,
    int32_t breakpoint_id,
    uint64_t address,
    int32_t native_error
)
{
    if (sb_event_count == SB_DBG_MAX_EVENTS) {
        ++sb_dropped_events;
        sb_event_overflow = true;
        return;
    }

    SbLinuxDebuggerEvent *event =
        &sb_events[sb_event_tail];

    memset(event, 0, sizeof(*event));

    event->session_id = session ? session->id : 0;
    event->process_id = session ? session->pid : 0;
    event->thread_id = event->process_id;

    event->type = type;
    event->signal_number = signal_number;
    event->exit_code = exit_code;
    event->breakpoint_id = breakpoint_id;
    event->address = address;
    event->native_error = native_error;

    event->sequence = ++sb_event_sequence;
    event->timestamp_ns = sb_monotonic_ns();

    sb_event_tail =
        (sb_event_tail + 1) % SB_DBG_MAX_EVENTS;

    ++sb_event_count;
}

/* ============================================================
 * Native process utilities
 * ============================================================ */

static bool sb_process_exists(pid_t pid)
{
    if (pid <= 0) {
        return false;
    }

    if (kill(pid, 0) == 0) {
        return true;
    }

    return errno == EPERM;
}

static int32_t sb_process_executable(
    pid_t pid,
    char *output,
    size_t capacity
)
{
    if (pid <= 0 || !output || capacity < 2) {
        return SB_DBG_INVALID;
    }

    char path[128];

    snprintf(
        path,
        sizeof(path),
        "/proc/%ld/exe",
        (long)pid
    );

    ssize_t length = readlink(
        path,
        output,
        capacity - 1
    );

    if (length < 0) {
        return sb_system_error("readlink");
    }

    if ((size_t)length == capacity - 1) {
        output[0] = '\0';
        return SB_DBG_BUFFER_SMALL;
    }

    output[length] = '\0';

    return SB_DBG_OK;
}

static int32_t sb_process_thread_count(pid_t pid)
{
    char path[128];

    snprintf(
        path,
        sizeof(path),
        "/proc/%ld/task",
        (long)pid
    );

    DIR *directory = opendir(path);

    if (!directory) {
        return sb_system_error("opendir");
    }

    int32_t count = 0;
    struct dirent *entry;

    while ((entry = readdir(directory)) != NULL) {
        char *end = NULL;

        errno = 0;

        long tid = strtol(entry->d_name, &end, 10);

        if (errno == 0 &&
            end &&
            *end == '\0' &&
            tid > 0 &&
            tid <= INT32_MAX) {

            ++count;
        }
    }

    closedir(directory);

    return count;
}

/* ============================================================
 * Native memory reading
 * ============================================================ */

static int64_t sb_read_memory(
    SbLinuxDebuggerSession *session,
    uint64_t address,
    uint8_t *destination,
    uint64_t length
)
{
    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if ((!destination && length != 0) ||
        length > SB_DBG_MAX_TRANSFER ||
        address > UINTPTR_MAX ||
        length > UINTPTR_MAX - address) {

        return SB_DBG_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    uint64_t transferred = 0;
    const size_t word_size = sizeof(long);

    while (transferred < length) {
        uintptr_t current =
            (uintptr_t)(address + transferred);

        uintptr_t aligned =
            current & ~((uintptr_t)word_size - 1);

        size_t offset =
            (size_t)(current - aligned);

        errno = 0;

        long word = ptrace(
            PTRACE_PEEKDATA,
            session->pid,
            (void *)aligned,
            NULL
        );

        if (word == -1 && errno != 0) {
            ++session->statistics.errors;

            return transferred != 0
                ? (int64_t)transferred
                : sb_system_error("PTRACE_PEEKDATA");
        }

        uint8_t bytes[sizeof(long)];

        memcpy(bytes, &word, sizeof(word));

        size_t count = word_size - offset;

        if ((uint64_t)count > length - transferred) {
            count = (size_t)(length - transferred);
        }

        memcpy(
            destination + transferred,
            bytes + offset,
            count
        );

        transferred += count;

        session->statistics.bytes_read += count;
    }

    ++session->statistics.memory_reads;

    return (int64_t)transferred;
}

/* ============================================================
 * Native memory writing
 *
 * Preserves surrounding bytes for unaligned writes.
 * ============================================================ */

static int64_t sb_write_memory(
    SbLinuxDebuggerSession *session,
    uint64_t address,
    const uint8_t *source,
    uint64_t length
)
{
    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if ((!source && length != 0) ||
        length > SB_DBG_MAX_TRANSFER ||
        address > UINTPTR_MAX ||
        length > UINTPTR_MAX - address) {

        return SB_DBG_INVALID;
    }

    uint64_t transferred = 0;
    const size_t word_size = sizeof(long);

    while (transferred < length) {
        uintptr_t current =
            (uintptr_t)(address + transferred);

        uintptr_t aligned =
            current & ~((uintptr_t)word_size - 1);

        size_t offset =
            (size_t)(current - aligned);

        size_t count = word_size - offset;

        if ((uint64_t)count > length - transferred) {
            count = (size_t)(length - transferred);
        }

        long word = 0;

        if (offset != 0 || count != word_size) {
            errno = 0;

            word = ptrace(
                PTRACE_PEEKDATA,
                session->pid,
                (void *)aligned,
                NULL
            );

            if (word == -1 && errno != 0) {
                ++session->statistics.errors;

                return transferred != 0
                    ? (int64_t)transferred
                    : sb_system_error("PTRACE_PEEKDATA");
            }
        }

        uint8_t bytes[sizeof(long)];

        memcpy(bytes, &word, sizeof(word));

        memcpy(
            bytes + offset,
            source + transferred,
            count
        );

        memcpy(&word, bytes, sizeof(word));

        if (ptrace(
                PTRACE_POKEDATA,
                session->pid,
                (void *)aligned,
                (void *)(uintptr_t)(unsigned long)word
            ) == -1) {

            ++session->statistics.errors;

            return transferred != 0
                ? (int64_t)transferred
                : sb_system_error("PTRACE_POKEDATA");
        }

        transferred += count;

        session->statistics.bytes_written += count;
    }

    ++session->statistics.memory_writes;

    return (int64_t)transferred;
}

/* ============================================================
 * Register access
 * ============================================================ */

static int32_t sb_read_registers(
    SbLinuxDebuggerSession *session,
    SbLinuxRegisters *output
)
{
    if (!session || !output) {
        return SB_DBG_INVALID;
    }

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (session->architecture != sb_native_architecture()) {
        return SB_DBG_UNSUPPORTED;
    }

    memset(output, 0, sizeof(*output));

    output->architecture = session->architecture;

#if defined(__x86_64__)

    struct user_regs_struct registers;

    if (ptrace(
            PTRACE_GETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_GETREGS");
    }

    output->values[0] = registers.rip;
    output->values[1] = registers.rsp;
    output->values[2] = registers.rbp;
    output->values[3] = registers.eflags;

    output->values[4] = registers.rax;
    output->values[5] = registers.rbx;
    output->values[6] = registers.rcx;
    output->values[7] = registers.rdx;

    output->values[8] = registers.rsi;
    output->values[9] = registers.rdi;

    output->values[10] = registers.r8;
    output->values[11] = registers.r9;
    output->values[12] = registers.r10;
    output->values[13] = registers.r11;
    output->values[14] = registers.r12;
    output->values[15] = registers.r13;
    output->values[16] = registers.r14;
    output->values[17] = registers.r15;

    output->values[18] = registers.orig_rax;
    output->values[19] = registers.fs_base;
    output->values[20] = registers.gs_base;

    output->count = 21;

#elif defined(__i386__)

    struct user_regs_struct registers;

    if (ptrace(
            PTRACE_GETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_GETREGS");
    }

    output->values[0] = (uint32_t)registers.eip;
    output->values[1] = (uint32_t)registers.esp;
    output->values[2] = (uint32_t)registers.ebp;
    output->values[3] = (uint32_t)registers.eflags;

    output->values[4] = (uint32_t)registers.eax;
    output->values[5] = (uint32_t)registers.ebx;
    output->values[6] = (uint32_t)registers.ecx;
    output->values[7] = (uint32_t)registers.edx;

    output->values[8] = (uint32_t)registers.esi;
    output->values[9] = (uint32_t)registers.edi;

    output->count = 10;

#elif defined(__aarch64__)

    struct user_pt_regs registers;

    struct iovec vector = {
        .iov_base = &registers,
        .iov_len = sizeof(registers)
    };

    if (ptrace(
            PTRACE_GETREGSET,
            session->pid,
            (void *)(uintptr_t)NT_PRSTATUS,
            &vector
        ) == -1) {

        return sb_system_error("PTRACE_GETREGSET");
    }

    if (vector.iov_len < sizeof(registers)) {
        return SB_DBG_UNSUPPORTED;
    }

    output->values[0] = registers.pc;
    output->values[1] = registers.sp;
    output->values[2] = registers.regs[29];
    output->values[3] = registers.pstate;

    for (uint32_t i = 0; i < 31; ++i) {
        output->values[i + 4] = registers.regs[i];
    }

    output->count = 35;

#else

    return SB_DBG_UNSUPPORTED;

#endif

    output->valid_mask =
        (UINT64_C(1) << output->count) - 1;

    ++session->statistics.register_reads;

    return SB_DBG_OK;
}

static int32_t sb_write_register(
    SbLinuxDebuggerSession *session,
    uint32_t index,
    uint64_t value
)
{
    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (session->architecture != sb_native_architecture()) {
        return SB_DBG_UNSUPPORTED;
    }

#if defined(__x86_64__)

    struct user_regs_struct registers;

    if (ptrace(
            PTRACE_GETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_GETREGS");
    }

    switch (index) {
        case 0: registers.rip = value; break;
        case 1: registers.rsp = value; break;
        case 2: registers.rbp = value; break;
        case 3: registers.eflags = value; break;

        case 4: registers.rax = value; break;
        case 5: registers.rbx = value; break;
        case 6: registers.rcx = value; break;
        case 7: registers.rdx = value; break;

        case 8: registers.rsi = value; break;
        case 9: registers.rdi = value; break;

        case 10: registers.r8 = value; break;
        case 11: registers.r9 = value; break;
        case 12: registers.r10 = value; break;
        case 13: registers.r11 = value; break;
        case 14: registers.r12 = value; break;
        case 15: registers.r13 = value; break;
        case 16: registers.r14 = value; break;
        case 17: registers.r15 = value; break;

        case 18: registers.orig_rax = value; break;
        case 19: registers.fs_base = value; break;
        case 20: registers.gs_base = value; break;

        default:
            return SB_DBG_INVALID;
    }

    if (ptrace(
            PTRACE_SETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_SETREGS");
    }

#elif defined(__i386__)

    if (value > UINT32_MAX) {
        return SB_DBG_OVERFLOW;
    }

    struct user_regs_struct registers;

    if (ptrace(
            PTRACE_GETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_GETREGS");
    }

    switch (index) {
        case 0: registers.eip = (uint32_t)value; break;
        case 1: registers.esp = (uint32_t)value; break;
        case 2: registers.ebp = (uint32_t)value; break;
        case 3: registers.eflags = (uint32_t)value; break;

        case 4: registers.eax = (uint32_t)value; break;
        case 5: registers.ebx = (uint32_t)value; break;
        case 6: registers.ecx = (uint32_t)value; break;
        case 7: registers.edx = (uint32_t)value; break;

        case 8: registers.esi = (uint32_t)value; break;
        case 9: registers.edi = (uint32_t)value; break;

        default:
            return SB_DBG_INVALID;
    }

    if (ptrace(
            PTRACE_SETREGS,
            session->pid,
            NULL,
            &registers
        ) == -1) {

        return sb_system_error("PTRACE_SETREGS");
    }

#elif defined(__aarch64__)

    struct user_pt_regs registers;

    struct iovec vector = {
        .iov_base = &registers,
        .iov_len = sizeof(registers)
    };

    if (ptrace(
            PTRACE_GETREGSET,
            session->pid,
            (void *)(uintptr_t)NT_PRSTATUS,
            &vector
        ) == -1) {

        return sb_system_error("PTRACE_GETREGSET");
    }

    if (vector.iov_len < sizeof(registers)) {
        return SB_DBG_UNSUPPORTED;
    }

    switch (index) {
        case 0:
            registers.pc = value;
            break;

        case 1:
            registers.sp = value;
            break;

        case 2:
            registers.regs[29] = value;
            break;

        case 3:
            registers.pstate = value;
            break;

        default:
            if (index >= 4 && index < 35) {
                registers.regs[index - 4] = value;
            } else {
                return SB_DBG_INVALID;
            }

            break;
    }

    vector.iov_len = sizeof(registers);

    if (ptrace(
            PTRACE_SETREGSET,
            session->pid,
            (void *)(uintptr_t)NT_PRSTATUS,
            &vector
        ) == -1) {

        return sb_system_error("PTRACE_SETREGSET");
    }

#else

    (void)index;
    (void)value;

    return SB_DBG_UNSUPPORTED;

#endif

    ++session->statistics.register_writes;

    return SB_DBG_OK;
}

/* ============================================================
 * Breakpoint utilities
 * ============================================================ */

static SbLinuxBreakpoint *sb_find_breakpoint(
    SbLinuxDebuggerSession *session,
    int32_t id
)
{
    if (!session || id <= 0) {
        return NULL;
    }

    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->used &&
            breakpoint->id == id) {

            return breakpoint;
        }
    }

    return NULL;
}

static SbLinuxBreakpoint *sb_breakpoint_at(
    SbLinuxDebuggerSession *session,
    uint64_t address
)
{
    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->used &&
            breakpoint->installed &&
            breakpoint->address == address) {

            return breakpoint;
        }
    }

    return NULL;
}

static bool sb_breakpoint_instruction(
    int32_t architecture,
    uint8_t *output,
    uint32_t *length
)
{
    if (!output || !length) {
        return false;
    }

    switch (architecture) {
        case SB_DBG_ARCH_X86_64:
        case SB_DBG_ARCH_I386:
            output[0] = 0xCC;
            *length = 1;
            return true;

        case SB_DBG_ARCH_AARCH64:
            output[0] = 0x00;
            output[1] = 0x00;
            output[2] = 0x20;
            output[3] = 0xD4;

            *length = 4;

            return true;

        default:
            return false;
    }
}

static int32_t sb_install_breakpoint(
    SbLinuxDebuggerSession *session,
    SbLinuxBreakpoint *breakpoint
)
{
    if (!session || !breakpoint) {
        return SB_DBG_INVALID;
    }

    if (breakpoint->installed) {
        return SB_DBG_OK;
    }

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (sb_process_thread_count(session->pid) != 1) {
        return SB_DBG_UNSUPPORTED;
    }

    int64_t result = sb_read_memory(
        session,
        breakpoint->address,
        breakpoint->original,
        breakpoint->instruction_size
    );

    if (result != breakpoint->instruction_size) {
        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    result = sb_write_memory(
        session,
        breakpoint->address,
        breakpoint->instruction,
        breakpoint->instruction_size
    );

    if (result != breakpoint->instruction_size) {
        if (result > 0) {
            sb_write_memory(
                session,
                breakpoint->address,
                breakpoint->original,
                (uint64_t)result
            );
        }

        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    breakpoint->installed = true;
    breakpoint->enabled = true;

    return SB_DBG_OK;
}

static int32_t sb_uninstall_breakpoint(
    SbLinuxDebuggerSession *session,
    SbLinuxBreakpoint *breakpoint
)
{
    if (!session || !breakpoint) {
        return SB_DBG_INVALID;
    }

    if (!breakpoint->installed) {
        return SB_DBG_OK;
    }

    int64_t result = sb_write_memory(
        session,
        breakpoint->address,
        breakpoint->original,
        breakpoint->instruction_size
    );

    if (result != breakpoint->instruction_size) {
        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    breakpoint->installed = false;

    return SB_DBG_OK;
}

static int32_t sb_restore_breakpoints(
    SbLinuxDebuggerSession *session
)
{
    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (!breakpoint->used ||
            !breakpoint->installed) {

            continue;
        }

        int32_t result =
            sb_uninstall_breakpoint(
                session,
                breakpoint
            );

        if (result != SB_DBG_OK) {
            return result;
        }
    }

    return SB_DBG_OK;
}

/* ============================================================
 * Breakpoint stop handling
 * ============================================================ */

static bool sb_handle_breakpoint(
    SbLinuxDebuggerSession *session
)
{
    SbLinuxRegisters registers;

    if (sb_read_registers(
            session,
            &registers
        ) != SB_DBG_OK) {

        return false;
    }

    uint64_t address = registers.values[0];

    if (session->architecture == SB_DBG_ARCH_X86_64 ||
        session->architecture == SB_DBG_ARCH_I386) {

        if (address == 0) {
            return false;
        }

        --address;
    }

    SbLinuxBreakpoint *breakpoint =
        sb_breakpoint_at(session, address);

    if (!breakpoint) {
        return false;
    }

    int32_t result = sb_uninstall_breakpoint(
        session,
        breakpoint
    );

    if (result != SB_DBG_OK) {
        sb_push_event(
            session,
            SB_DBG_EVENT_ERROR,
            SIGTRAP,
            0,
            breakpoint->id,
            address,
            sb_last_errno
        );

        return false;
    }

    result = sb_write_register(
        session,
        SB_DBG_REGISTER_PC,
        address
    );

    if (result != SB_DBG_OK) {
        sb_install_breakpoint(session, breakpoint);
        return false;
    }

    ++breakpoint->hit_count;
    ++session->statistics.breakpoint_hits;

    session->pending_breakpoint = breakpoint->id;
    session->pending_signal = 0;

    sb_push_event(
        session,
        SB_DBG_EVENT_BREAKPOINT,
        SIGTRAP,
        0,
        breakpoint->id,
        address,
        0
    );

    if (breakpoint->temporary) {
        memset(breakpoint, 0, sizeof(*breakpoint));

        session->pending_breakpoint = -1;
    }

    return true;
}

/* ============================================================
 * Process continuation
 * ============================================================ */

static int32_t sb_resume(
    SbLinuxDebuggerSession *session,
    int32_t signal_number,
    bool single_step
)
{
    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (signal_number < 0 || signal_number >= NSIG) {
        return SB_DBG_INVALID;
    }

    bool breakpoint_step =
        session->pending_breakpoint > 0;

    if (breakpoint_step &&
        sb_process_thread_count(session->pid) != 1) {

        return SB_DBG_UNSUPPORTED;
    }

    if (breakpoint_step && signal_number != 0) {
        return SB_DBG_BUSY;
    }

    enum __ptrace_request request =
        single_step || breakpoint_step
            ? PTRACE_SINGLESTEP
            : PTRACE_CONT;

    if (ptrace(
            request,
            session->pid,
            NULL,
            (void *)(intptr_t)signal_number
        ) == -1) {

        return sb_system_error("ptrace resume");
    }

    session->stepping = single_step;
    session->breakpoint_step = breakpoint_step;

    session->pending_signal = 0;
    session->state = SB_DBG_STATE_RUNNING;

    ++session->statistics.resumes;

    if (single_step || breakpoint_step) {
        ++session->statistics.single_steps;
    }

    sb_push_event(
        session,
        SB_DBG_EVENT_CONTINUED,
        signal_number,
        0,
        -1,
        0,
        0
    );

    return SB_DBG_OK;
}

/* ============================================================
 * Process wait status handling
 * ============================================================ */

static void sb_handle_wait_status(
    SbLinuxDebuggerSession *session,
    int status
)
{
    if (WIFEXITED(status)) {
        session->state = SB_DBG_STATE_EXITED;
        session->exit_code = WEXITSTATUS(status);

        session->stepping = false;
        session->breakpoint_step = false;

        sb_push_event(
            session,
            SB_DBG_EVENT_EXITED,
            0,
            session->exit_code,
            -1,
            0,
            0
        );

        return;
    }

    if (WIFSIGNALED(status)) {
        session->state = SB_DBG_STATE_SIGNALED;

        session->exit_code =
            128 + WTERMSIG(status);

        sb_push_event(
            session,
            SB_DBG_EVENT_TERMINATED,
            WTERMSIG(status),
            session->exit_code,
            -1,
            0,
            0
        );

        return;
    }

    if (!WIFSTOPPED(status)) {
        return;
    }

    int32_t signal_number = WSTOPSIG(status);

    unsigned int ptrace_event =
        (unsigned int)status >> 16;

    session->state = SB_DBG_STATE_STOPPED;
    session->stop_signal = signal_number;
    session->pending_signal = signal_number;
    session->stopped_ns = sb_monotonic_ns();

    ++session->statistics.stops;

    if (ptrace_event == PTRACE_EVENT_EXEC) {
        memset(
            session->breakpoints,
            0,
            sizeof(session->breakpoints)
        );

        session->pending_breakpoint = -1;
        session->pending_signal = 0;
        session->stepping = false;
        session->breakpoint_step = false;

        if (sb_process_executable(
                session->pid,
                session->executable,
                sizeof(session->executable)
            ) == SB_DBG_OK) {

            session->architecture =
                sb_elf_architecture(
                    session->executable
                );
        }

        sb_push_event(
            session,
            SB_DBG_EVENT_EXEC,
            SIGTRAP,
            0,
            -1,
            0,
            0
        );

        return;
    }

    if (signal_number == SIGTRAP) {
        siginfo_t information;

        bool trace_stop =
            ptrace(
                PTRACE_GETSIGINFO,
                session->pid,
                NULL,
                &information
            ) == 0 &&
            information.si_code == TRAP_TRACE;

        if (session->breakpoint_step && trace_stop) {
            bool user_step = session->stepping;

            SbLinuxBreakpoint *breakpoint =
                sb_find_breakpoint(
                    session,
                    session->pending_breakpoint
                );

            session->breakpoint_step = false;
            session->stepping = false;
            session->pending_breakpoint = -1;
            session->pending_signal = 0;

            if (breakpoint && breakpoint->enabled) {
                int32_t result =
                    sb_install_breakpoint(
                        session,
                        breakpoint
                    );

                if (result != SB_DBG_OK) {
                    sb_push_event(
                        session,
                        SB_DBG_EVENT_ERROR,
                        SIGTRAP,
                        0,
                        breakpoint->id,
                        breakpoint->address,
                        sb_last_errno
                    );

                    return;
                }
            }

            if (!user_step) {
                if (sb_resume(
                        session,
                        0,
                        false
                    ) != SB_DBG_OK) {

                    sb_push_event(
                        session,
                        SB_DBG_EVENT_ERROR,
                        0,
                        0,
                        -1,
                        0,
                        sb_last_errno
                    );
                }

                return;
            }

            sb_push_event(
                session,
                SB_DBG_EVENT_STEP,
                SIGTRAP,
                0,
                -1,
                0,
                0
            );

            return;
        }

        if (session->stepping && trace_stop) {
            session->stepping = false;
            session->pending_signal = 0;

            sb_push_event(
                session,
                SB_DBG_EVENT_STEP,
                SIGTRAP,
                0,
                -1,
                0,
                0
            );

            return;
        }

        if (sb_handle_breakpoint(session)) {
            return;
        }
    }

    session->stepping = false;
    session->breakpoint_step = false;

    sb_push_event(
        session,
        signal_number == SIGSTOP
            ? SB_DBG_EVENT_STOPPED
            : SB_DBG_EVENT_SIGNAL,
        signal_number,
        0,
        -1,
        0,
        0
    );
}

/* ============================================================
 * Public initialization
 * ============================================================ */

int32_t shoebill_linux_debugger_init(void)
{
    if (sb_initialized) {
        return SB_DBG_OK;
    }

    memset(sb_sessions, 0, sizeof(sb_sessions));
    memset(sb_events, 0, sizeof(sb_events));

    sb_event_head = 0;
    sb_event_tail = 0;
    sb_event_count = 0;

    sb_event_sequence = 0;
    sb_dropped_events = 0;
    sb_event_overflow = false;

    sb_initialized = true;

    sb_clear_error();

    return SB_DBG_OK;
}

bool shoebill_linux_debugger_initialized(void)
{
    return sb_initialized;
}

/* ============================================================
 * Public process launch
 * ============================================================ */

int32_t shoebill_linux_debugger_launch(
    const char *executable,
    const char *const *arguments,
    uint32_t argument_count,
    const char *working_directory
)
{
    if (!sb_initialized) {
        return SB_DBG_NOT_READY;
    }

    if (!executable ||
        !executable[0] ||
        executable[0] != '/' ||
        strlen(executable) >= SB_DBG_MAX_PATH ||
        argument_count >= SB_DBG_MAX_ARGUMENTS ||
        (!arguments && argument_count != 0)) {

        return SB_DBG_INVALID;
    }

    if (access(executable, X_OK) != 0) {
        return sb_system_error("access");
    }

    int32_t architecture =
        sb_elf_architecture(executable);

    if (architecture != sb_native_architecture() ||
        !sb_register_backend_supported()) {

        return SB_DBG_UNSUPPORTED;
    }

    char *argv[SB_DBG_MAX_ARGUMENTS + 2];

    argv[0] = (char *)executable;

    for (uint32_t i = 0; i < argument_count; ++i) {
        if (!arguments[i]) {
            return SB_DBG_INVALID;
        }

        argv[i + 1] = (char *)arguments[i];
    }

    argv[argument_count + 1] = NULL;

    SbLinuxDebuggerSession *session =
        sb_allocate_session();

    if (!session) {
        return sb_last_status;
    }

    int error_pipe[2];

    if (pipe2(error_pipe, O_CLOEXEC) != 0) {
        memset(session, 0, sizeof(*session));
        return sb_system_error("pipe2");
    }

    pid_t pid = fork();

    if (pid < 0) {
        int saved = errno;

        close(error_pipe[0]);
        close(error_pipe[1]);

        memset(session, 0, sizeof(*session));

        errno = saved;

        return sb_system_error("fork");
    }

    if (pid == 0) {
        close(error_pipe[0]);

        int child_error = 0;

        if (working_directory &&
            working_directory[0] &&
            chdir(working_directory) != 0) {

            child_error = errno;

        } else if (ptrace(
                PTRACE_TRACEME,
                0,
                NULL,
                NULL
            ) == -1) {

            child_error = errno;

        } else {
            execv(executable, argv);

            child_error = errno;
        }

        ssize_t ignored;

        do {
            ignored = write(
                error_pipe[1],
                &child_error,
                sizeof(child_error)
            );
        } while (ignored < 0 && errno == EINTR);

        _exit(127);
    }

    close(error_pipe[1]);

    session->pid = pid;
    session->launched = true;
    session->architecture = architecture;

    snprintf(
        session->executable,
        sizeof(session->executable),
        "%s",
        executable
    );

    int child_error = 0;
    ssize_t count;

    do {
        count = read(
            error_pipe[0],
            &child_error,
            sizeof(child_error)
        );
    } while (count < 0 && errno == EINTR);

    close(error_pipe[0]);

    int status = 0;
    pid_t waited;

    do {
        waited = waitpid(pid, &status, __WALL);
    } while (waited < 0 && errno == EINTR);

    if (count != 0 ||
        waited != pid ||
        !WIFSTOPPED(status)) {

        if (waited != pid || WIFSTOPPED(status)) {
            kill(pid, SIGKILL);

            while (waitpid(pid, NULL, __WALL) < 0 &&
                   errno == EINTR) {
            }
        }

        memset(session, 0, sizeof(*session));

        if (child_error != 0) {
            errno = child_error;
            return sb_system_error("debugger launch");
        }

        return SB_DBG_ERROR;
    }

    unsigned long options =
        PTRACE_O_TRACEEXEC |
        PTRACE_O_EXITKILL;

    if (ptrace(
            PTRACE_SETOPTIONS,
            pid,
            NULL,
            (void *)(uintptr_t)options
        ) == -1) {

        int saved = errno;

        kill(pid, SIGKILL);

        while (waitpid(pid, NULL, __WALL) < 0 &&
               errno == EINTR) {
        }

        memset(session, 0, sizeof(*session));

        errno = saved;

        return sb_system_error("PTRACE_SETOPTIONS");
    }

    session->state = SB_DBG_STATE_STOPPED;
    session->stop_signal = WSTOPSIG(status);
    session->pending_signal = 0;
    session->stopped_ns = sb_monotonic_ns();

    sb_push_event(
        session,
        SB_DBG_EVENT_STARTED,
        session->stop_signal,
        0,
        -1,
        0,
        0
    );

    return session->id;
}

/* ============================================================
 * Attach to existing process
 * ============================================================ */

int32_t shoebill_linux_debugger_attach(int32_t pid)
{
    if (!sb_initialized) {
        return SB_DBG_NOT_READY;
    }

    if (pid <= 0 || pid == getpid()) {
        return SB_DBG_INVALID;
    }

    if (sb_find_process(pid)) {
        return SB_DBG_BUSY;
    }

    if (!sb_process_exists(pid)) {
        return SB_DBG_NOT_FOUND;
    }

    if (sb_process_thread_count(pid) != 1) {
        return SB_DBG_UNSUPPORTED;
    }

    char executable[SB_DBG_MAX_PATH];

    if (sb_process_executable(
            pid,
            executable,
            sizeof(executable)
        ) != SB_DBG_OK) {

        return sb_last_status;
    }

    int32_t architecture =
        sb_elf_architecture(executable);

    if (architecture != sb_native_architecture() ||
        !sb_register_backend_supported()) {

        return SB_DBG_UNSUPPORTED;
    }

    SbLinuxDebuggerSession *session =
        sb_allocate_session();

    if (!session) {
        return sb_last_status;
    }

    if (ptrace(
            PTRACE_ATTACH,
            pid,
            NULL,
            NULL
        ) == -1) {

        memset(session, 0, sizeof(*session));

        return sb_system_error("PTRACE_ATTACH");
    }

    int status;
    pid_t waited;

    do {
        waited = waitpid(pid, &status, __WALL);
    } while (waited < 0 && errno == EINTR);

    if (waited != pid || !WIFSTOPPED(status)) {
        memset(session, 0, sizeof(*session));
        return SB_DBG_ERROR;
    }

    session->pid = pid;
    session->attached = true;
    session->architecture = architecture;

    session->state = SB_DBG_STATE_STOPPED;
    session->stop_signal = WSTOPSIG(status);
    session->pending_signal = 0;

    session->stopped_ns = sb_monotonic_ns();

    snprintf(
        session->executable,
        sizeof(session->executable),
        "%s",
        executable
    );

    if (ptrace(
            PTRACE_SETOPTIONS,
            pid,
            NULL,
            (void *)(uintptr_t)PTRACE_O_TRACEEXEC
        ) == -1) {

        int saved = errno;

        ptrace(PTRACE_DETACH, pid, NULL, NULL);

        memset(session, 0, sizeof(*session));

        errno = saved;

        return sb_system_error("PTRACE_SETOPTIONS");
    }

    sb_push_event(
        session,
        SB_DBG_EVENT_ATTACHED,
        session->stop_signal,
        0,
        -1,
        0,
        0
    );

    return session->id;
}

/* ============================================================
 * Event polling
 * ============================================================ */

int32_t shoebill_linux_debugger_poll(void)
{
    if (!sb_initialized) {
        return SB_DBG_NOT_READY;
    }

    int32_t processed = 0;

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        SbLinuxDebuggerSession *session =
            &sb_sessions[i];

        if (!sb_session_alive(session)) {
            continue;
        }

        int status = 0;

        pid_t result = waitpid(
            session->pid,
            &status,
            WNOHANG | __WALL
        );

        if (result == 0) {
            continue;
        }

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }

            int saved = errno;

            session->last_error = saved;
            session->state = SB_DBG_STATE_ERROR;

            ++session->statistics.errors;

            sb_push_event(
                session,
                SB_DBG_EVENT_ERROR,
                0,
                0,
                -1,
                0,
                saved
            );

            continue;
        }

        sb_handle_wait_status(session, status);

        ++processed;
    }

    return processed;
}

int32_t shoebill_linux_debugger_wait(
    int32_t session_id,
    int32_t timeout_ms
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session || timeout_ms < -1) {
        return SB_DBG_INVALID;
    }

    int64_t start = sb_monotonic_ns();

    if (start < 0) {
        return SB_DBG_ERROR;
    }

    for (;;) {
        int32_t result =
            shoebill_linux_debugger_poll();

        if (result < 0) {
            return result;
        }

        if (session->state == SB_DBG_STATE_STOPPED) {
            return SB_DBG_OK;
        }

        if (!sb_session_alive(session)) {
            return SB_DBG_PROCESS_EXITED;
        }

        if (timeout_ms >= 0) {
            int64_t now = sb_monotonic_ns();

            if (now < 0) {
                return SB_DBG_ERROR;
            }

            if (now - start >=
                (int64_t)timeout_ms * INT64_C(1000000)) {

                return SB_DBG_TIMEOUT;
            }
        }

        sb_sleep_ms(1);
    }
}

/* ============================================================
 * Execution control
 * ============================================================ */

int32_t shoebill_linux_debugger_continue(
    int32_t session_id
)
{
    return sb_resume(
        sb_find_session(session_id),
        0,
        false
    );
}

int32_t shoebill_linux_debugger_continue_signal(
    int32_t session_id,
    int32_t signal_number
)
{
    return sb_resume(
        sb_find_session(session_id),
        signal_number,
        false
    );
}

int32_t shoebill_linux_debugger_continue_pending(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    return sb_resume(
        session,
        session->pending_signal,
        false
    );
}

int32_t shoebill_linux_debugger_step(
    int32_t session_id
)
{
    return sb_resume(
        sb_find_session(session_id),
        0,
        true
    );
}

int32_t shoebill_linux_debugger_pause(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_alive(session)) {
        return SB_DBG_NOT_FOUND;
    }

    if (sb_session_stopped(session)) {
        return SB_DBG_OK;
    }

    if (kill(session->pid, SIGSTOP) != 0) {
        return sb_system_error("SIGSTOP");
    }

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_signal(
    int32_t session_id,
    int32_t signal_number
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_alive(session) ||
        signal_number <= 0 ||
        signal_number >= NSIG) {

        return SB_DBG_INVALID;
    }

    if (kill(session->pid, signal_number) != 0) {
        return sb_system_error("kill");
    }

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_terminate(
    int32_t session_id
)
{
    return shoebill_linux_debugger_signal(
        session_id,
        SIGTERM
    );
}

int32_t shoebill_linux_debugger_kill(
    int32_t session_id
)
{
    return shoebill_linux_debugger_signal(
        session_id,
        SIGKILL
    );
}

/* ============================================================
 * Public memory API
 * ============================================================ */

int64_t shoebill_linux_debugger_read_memory(
    int32_t session_id,
    uint64_t address,
    uint8_t *destination,
    uint64_t length
)
{
    return sb_read_memory(
        sb_find_session(session_id),
        address,
        destination,
        length
    );
}

int64_t shoebill_linux_debugger_write_memory(
    int32_t session_id,
    uint64_t address,
    const uint8_t *source,
    uint64_t length
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    if (length > UINT64_MAX - address) {
        return SB_DBG_OVERFLOW;
    }

    uint64_t end = address + length;

    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (!breakpoint->used) {
            continue;
        }

        uint64_t breakpoint_end =
            breakpoint->address +
            breakpoint->instruction_size;

        if (address < breakpoint_end &&
            end > breakpoint->address) {

            return SB_DBG_BUSY;
        }
    }

    return sb_write_memory(
        session,
        address,
        source,
        length
    );
}

int32_t shoebill_linux_debugger_read_u8(
    int32_t session_id,
    uint64_t address,
    uint8_t *output
)
{
    int64_t result =
        shoebill_linux_debugger_read_memory(
            session_id,
            address,
            output,
            1
        );

    return result == 1
        ? SB_DBG_OK
        : result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
}

int32_t shoebill_linux_debugger_read_u16(
    int32_t session_id,
    uint64_t address,
    uint16_t *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    uint8_t bytes[2];

    int64_t result =
        shoebill_linux_debugger_read_memory(
            session_id,
            address,
            bytes,
            sizeof(bytes)
        );

    if (result != sizeof(bytes)) {
        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    memcpy(output, bytes, sizeof(bytes));

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_read_u32(
    int32_t session_id,
    uint64_t address,
    uint32_t *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    uint8_t bytes[4];

    int64_t result =
        shoebill_linux_debugger_read_memory(
            session_id,
            address,
            bytes,
            sizeof(bytes)
        );

    if (result != sizeof(bytes)) {
        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    memcpy(output, bytes, sizeof(bytes));

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_read_u64(
    int32_t session_id,
    uint64_t address,
    uint64_t *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    uint8_t bytes[8];

    int64_t result =
        shoebill_linux_debugger_read_memory(
            session_id,
            address,
            bytes,
            sizeof(bytes)
        );

    if (result != sizeof(bytes)) {
        return result < 0
            ? (int32_t)result
            : SB_DBG_ERROR;
    }

    memcpy(output, bytes, sizeof(bytes));

    return SB_DBG_OK;
}

int64_t shoebill_linux_debugger_read_string(
    int32_t session_id,
    uint64_t address,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!output ||
        capacity == 0 ||
        capacity > SB_DBG_MAX_TRANSFER ||
        capacity > UINT64_MAX - address) {

        return SB_DBG_INVALID;
    }

    output[0] = 0;

    uint64_t length = 0;

    while (length + 1 < capacity) {
        uint8_t byte;

        int32_t result =
            shoebill_linux_debugger_read_u8(
                session_id,
                address + length,
                &byte
            );

        if (result != SB_DBG_OK) {
            output[length] = 0;
            return result;
        }

        output[length] = byte;

        if (byte == 0) {
            return (int64_t)length;
        }

        ++length;
    }

    output[length] = 0;

    return SB_DBG_BUFFER_SMALL;
}

/* ============================================================
 * Public register API
 * ============================================================ */

int32_t shoebill_linux_debugger_registers(
    int32_t session_id,
    SbLinuxRegisters *output
)
{
    return sb_read_registers(
        sb_find_session(session_id),
        output
    );
}

int32_t shoebill_linux_debugger_read_register(
    int32_t session_id,
    uint32_t index,
    uint64_t *output
)
{
    if (!output || index >= SB_DBG_MAX_REGISTERS) {
        return SB_DBG_INVALID;
    }

    SbLinuxRegisters registers;

    int32_t result =
        shoebill_linux_debugger_registers(
            session_id,
            &registers
        );

    if (result != SB_DBG_OK) {
        return result;
    }

    if (!(registers.valid_mask &
          (UINT64_C(1) << index))) {

        return SB_DBG_NOT_FOUND;
    }

    *output = registers.values[index];

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_write_register(
    int32_t session_id,
    uint32_t index,
    uint64_t value
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    if (index == SB_DBG_REGISTER_PC &&
        session->pending_breakpoint > 0) {

        return SB_DBG_BUSY;
    }

    return sb_write_register(
        session,
        index,
        value
    );
}

int32_t shoebill_linux_debugger_program_counter(
    int32_t session_id,
    uint64_t *output
)
{
    return shoebill_linux_debugger_read_register(
        session_id,
        SB_DBG_REGISTER_PC,
        output
    );
}

int32_t shoebill_linux_debugger_stack_pointer(
    int32_t session_id,
    uint64_t *output
)
{
    return shoebill_linux_debugger_read_register(
        session_id,
        SB_DBG_REGISTER_SP,
        output
    );
}

int32_t shoebill_linux_debugger_frame_pointer(
    int32_t session_id,
    uint64_t *output
)
{
    return shoebill_linux_debugger_read_register(
        session_id,
        SB_DBG_REGISTER_FP,
        output
    );
}

/* ============================================================
 * Public breakpoint API
 * ============================================================ */

int32_t shoebill_linux_debugger_breakpoint_add(
    int32_t session_id,
    uint64_t address,
    bool temporary
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (session->architecture == SB_DBG_ARCH_AARCH64 &&
        address % 4 != 0) {

        return SB_DBG_INVALID;
    }

    if (address > UINTPTR_MAX - 8) {
        return SB_DBG_OVERFLOW;
    }

    if (sb_next_breakpoint_id == INT32_MAX) {
        return SB_DBG_LIMIT;
    }

    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *existing =
            &session->breakpoints[i];

        if (existing->used &&
            existing->address == address) {

            return SB_DBG_BUSY;
        }
    }

    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        SbLinuxBreakpoint *breakpoint =
            &session->breakpoints[i];

        if (breakpoint->used) {
            continue;
        }

        memset(breakpoint, 0, sizeof(*breakpoint));

        breakpoint->used = true;
        breakpoint->temporary = temporary;

        breakpoint->id = sb_next_breakpoint_id++;
        breakpoint->address = address;

        if (!sb_breakpoint_instruction(
                session->architecture,
                breakpoint->instruction,
                &breakpoint->instruction_size
            )) {

            memset(breakpoint, 0, sizeof(*breakpoint));

            return SB_DBG_UNSUPPORTED;
        }

        int32_t result =
            sb_install_breakpoint(
                session,
                breakpoint
            );

        if (result != SB_DBG_OK) {
            memset(breakpoint, 0, sizeof(*breakpoint));
            return result;
        }

        return breakpoint->id;
    }

    return SB_DBG_LIMIT;
}

int32_t shoebill_linux_debugger_breakpoint_remove(
    int32_t session_id,
    int32_t breakpoint_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    SbLinuxBreakpoint *breakpoint =
        sb_find_breakpoint(
            session,
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DBG_NOT_FOUND;
    }

    int32_t result =
        sb_uninstall_breakpoint(
            session,
            breakpoint
        );

    if (result != SB_DBG_OK) {
        return result;
    }

    if (session->pending_breakpoint == breakpoint_id) {
        session->pending_breakpoint = -1;
    }

    memset(breakpoint, 0, sizeof(*breakpoint));

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_breakpoint_enable(
    int32_t session_id,
    int32_t breakpoint_id,
    bool enabled
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    SbLinuxBreakpoint *breakpoint =
        sb_find_breakpoint(
            session,
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DBG_NOT_FOUND;
    }

    if (session->pending_breakpoint == breakpoint_id) {
        breakpoint->enabled = enabled;

        if (!enabled) {
            session->pending_breakpoint = -1;
        }

        return SB_DBG_OK;
    }

    int32_t result = enabled
        ? sb_install_breakpoint(session, breakpoint)
        : sb_uninstall_breakpoint(session, breakpoint);

    if (result == SB_DBG_OK) {
        breakpoint->enabled = enabled;
    }

    return result;
}

int32_t shoebill_linux_debugger_breakpoint_clear(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    int32_t result = sb_restore_breakpoints(session);

    if (result != SB_DBG_OK) {
        return result;
    }

    memset(
        session->breakpoints,
        0,
        sizeof(session->breakpoints)
    );

    session->pending_breakpoint = -1;

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_breakpoint_count(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    int32_t count = 0;

    for (size_t i = 0;
         i < SB_DBG_MAX_BREAKPOINTS;
         ++i) {

        if (session->breakpoints[i].used) {
            ++count;
        }
    }

    return count;
}

int32_t shoebill_linux_debugger_breakpoint_information(
    int32_t session_id,
    int32_t breakpoint_id,
    SbLinuxBreakpoint *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    SbLinuxBreakpoint *breakpoint =
        sb_find_breakpoint(
            sb_find_session(session_id),
            breakpoint_id
        );

    if (!breakpoint) {
        return SB_DBG_NOT_FOUND;
    }

    *output = *breakpoint;

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_run_until(
    int32_t session_id,
    uint64_t address
)
{
    int32_t breakpoint =
        shoebill_linux_debugger_breakpoint_add(
            session_id,
            address,
            true
        );

    if (breakpoint < 0) {
        return breakpoint;
    }

    int32_t result =
        shoebill_linux_debugger_continue(session_id);

    if (result != SB_DBG_OK) {
        shoebill_linux_debugger_breakpoint_remove(
            session_id,
            breakpoint
        );
    }

    return result;
}

/* ============================================================
 * Memory mapping
 * ============================================================ */

static bool sb_parse_memory_region(
    const char *line,
    SbLinuxMemoryRegion *output
)
{
    if (!line || !output) {
        return false;
    }

    unsigned long long start;
    unsigned long long end;
    unsigned long long offset;
    unsigned long long inode;

    unsigned int major;
    unsigned int minor;

    char permissions[5] = {0};

    int consumed = 0;

    int fields = sscanf(
        line,
        "%llx-%llx %4s %llx %x:%x %llu %n",
        &start,
        &end,
        permissions,
        &offset,
        &major,
        &minor,
        &inode,
        &consumed
    );

    if (fields != 7 || start >= end) {
        return false;
    }

    memset(output, 0, sizeof(*output));

    output->start = start;
    output->end = end;
    output->offset = offset;
    output->inode = inode;

    output->device_major = major;
    output->device_minor = minor;

    if (permissions[0] == 'r') {
        output->permissions |= SB_DBG_MEMORY_READ;
    }

    if (permissions[1] == 'w') {
        output->permissions |= SB_DBG_MEMORY_WRITE;
    }

    if (permissions[2] == 'x') {
        output->permissions |= SB_DBG_MEMORY_EXECUTE;
    }

    if (permissions[3] == 'p') {
        output->permissions |= SB_DBG_MEMORY_PRIVATE;
    }

    if (permissions[3] == 's') {
        output->permissions |= SB_DBG_MEMORY_SHARED;
    }

    const char *path = line + consumed;

    while (*path == ' ' || *path == '\t') {
        ++path;
    }

    size_t length = strcspn(path, "\r\n");

    if (length >= sizeof(output->path)) {
        length = sizeof(output->path) - 1;
    }

    memcpy(output->path, path, length);

    output->path[length] = '\0';

    return true;
}

static FILE *sb_open_maps(
    const SbLinuxDebuggerSession *session
)
{
    if (!sb_session_alive(session)) {
        return NULL;
    }

    char path[128];

    snprintf(
        path,
        sizeof(path),
        "/proc/%ld/maps",
        (long)session->pid
    );

    return fopen(path, "r");
}

int32_t shoebill_linux_debugger_memory_region_count(
    int32_t session_id
)
{
    FILE *file =
        sb_open_maps(sb_find_session(session_id));

    if (!file) {
        return SB_DBG_NOT_FOUND;
    }

    char *line = NULL;
    size_t capacity = 0;

    int32_t count = 0;

    SbLinuxMemoryRegion region;

    while (getline(&line, &capacity, file) >= 0) {
        if (sb_parse_memory_region(line, &region)) {
            if (count == INT32_MAX) {
                free(line);
                fclose(file);

                return SB_DBG_OVERFLOW;
            }

            ++count;
        }
    }

    bool failed = ferror(file) != 0;

    free(line);
    fclose(file);

    return failed ? SB_DBG_ERROR : count;
}

int32_t shoebill_linux_debugger_memory_region(
    int32_t session_id,
    uint32_t index,
    SbLinuxMemoryRegion *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    FILE *file =
        sb_open_maps(sb_find_session(session_id));

    if (!file) {
        return SB_DBG_NOT_FOUND;
    }

    char *line = NULL;
    size_t capacity = 0;

    uint32_t current = 0;

    int32_t result = SB_DBG_NOT_FOUND;

    SbLinuxMemoryRegion region;

    while (getline(&line, &capacity, file) >= 0) {
        if (!sb_parse_memory_region(line, &region)) {
            continue;
        }

        if (current++ == index) {
            *output = region;
            result = SB_DBG_OK;
            break;
        }
    }

    if (ferror(file)) {
        result = SB_DBG_ERROR;
    }

    free(line);
    fclose(file);

    return result;
}

int32_t shoebill_linux_debugger_memory_region_at(
    int32_t session_id,
    uint64_t address,
    SbLinuxMemoryRegion *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    FILE *file =
        sb_open_maps(sb_find_session(session_id));

    if (!file) {
        return SB_DBG_NOT_FOUND;
    }

    char *line = NULL;
    size_t capacity = 0;

    int32_t result = SB_DBG_NOT_FOUND;

    SbLinuxMemoryRegion region;

    while (getline(&line, &capacity, file) >= 0) {
        if (!sb_parse_memory_region(line, &region)) {
            continue;
        }

        if (address >= region.start &&
            address < region.end) {

            *output = region;

            result = SB_DBG_OK;
            break;
        }
    }

    if (ferror(file)) {
        result = SB_DBG_ERROR;
    }

    free(line);
    fclose(file);

    return result;
}

/* ============================================================
 * Thread enumeration
 *
 * Enumeration does not imply per-thread tracing.
 * ============================================================ */

int32_t shoebill_linux_debugger_thread_count(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_alive(session)) {
        return SB_DBG_NOT_FOUND;
    }

    return sb_process_thread_count(session->pid);
}

int32_t shoebill_linux_debugger_threads(
    int32_t session_id,
    int32_t *output,
    uint32_t capacity
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_alive(session) ||
        (!output && capacity != 0) ||
        capacity > SB_DBG_MAX_THREADS) {

        return SB_DBG_INVALID;
    }

    if (capacity == 0) {
        return sb_process_thread_count(session->pid);
    }

    char path[128];

    snprintf(
        path,
        sizeof(path),
        "/proc/%ld/task",
        (long)session->pid
    );

    DIR *directory = opendir(path);

    if (!directory) {
        return sb_system_error("opendir");
    }

    uint32_t count = 0;
    struct dirent *entry;

    while ((entry = readdir(directory)) != NULL) {
        char *end = NULL;

        errno = 0;

        long tid = strtol(entry->d_name, &end, 10);

        if (errno != 0 ||
            !end ||
            *end != '\0' ||
            tid <= 0 ||
            tid > INT32_MAX) {

            continue;
        }

        if (count == capacity) {
            closedir(directory);
            return SB_DBG_BUFFER_SMALL;
        }

        output[count++] = (int32_t)tid;
    }

    closedir(directory);

    return (int32_t)count;
}

/* ============================================================
 * Process information
 * ============================================================ */

int32_t shoebill_linux_debugger_process_information(
    int32_t session_id,
    SbLinuxProcessInformation *output
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_alive(session) || !output) {
        return SB_DBG_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->pid = session->pid;

    char path[128];

    snprintf(
        path,
        sizeof(path),
        "/proc/%ld/status",
        (long)session->pid
    );

    FILE *file = fopen(path, "r");

    if (!file) {
        return sb_system_error("fopen");
    }

    char *line = NULL;
    size_t capacity = 0;

    while (getline(&line, &capacity, file) >= 0) {
        unsigned long long value;
        unsigned int integer;

        if (strncmp(line, "Name:", 5) == 0) {
            const char *name = line + 5;

            while (*name == ' ' || *name == '\t') {
                ++name;
            }

            size_t length = strcspn(name, "\r\n");

            if (length >= sizeof(output->name)) {
                length = sizeof(output->name) - 1;
            }

            memcpy(output->name, name, length);

            output->name[length] = '\0';

        } else if (sscanf(
                line,
                "PPid: %u",
                &integer
            ) == 1) {

            output->parent_pid = (int32_t)integer;

        } else if (sscanf(
                line,
                "Uid: %u",
                &integer
            ) == 1) {

            output->uid = integer;

        } else if (sscanf(
                line,
                "Gid: %u",
                &integer
            ) == 1) {

            output->gid = integer;

        } else if (sscanf(
                line,
                "Threads: %u",
                &integer
            ) == 1) {

            output->thread_count = integer;

        } else if (sscanf(
                line,
                "VmSize: %llu",
                &value
            ) == 1) {

            if (value <= UINT64_MAX / 1024) {
                output->virtual_memory =
                    (uint64_t)value * 1024;
            }

        } else if (sscanf(
                line,
                "VmRSS: %llu",
                &value
            ) == 1) {

            if (value <= UINT64_MAX / 1024) {
                output->resident_memory =
                    (uint64_t)value * 1024;
            }
        }
    }

    bool failed = ferror(file) != 0;

    free(line);
    fclose(file);

    if (failed) {
        return SB_DBG_ERROR;
    }

    return sb_process_executable(
        session->pid,
        output->executable,
        sizeof(output->executable)
    );
}

/* ============================================================
 * Detachment
 * ============================================================ */

int32_t shoebill_linux_debugger_detach(
    int32_t session_id,
    int32_t signal_number
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!sb_session_stopped(session)) {
        return SB_DBG_NOT_READY;
    }

    if (signal_number < 0 || signal_number >= NSIG) {
        return SB_DBG_INVALID;
    }

    int32_t result = sb_restore_breakpoints(session);

    if (result != SB_DBG_OK) {
        return result;
    }

    if (ptrace(
            PTRACE_DETACH,
            session->pid,
            NULL,
            (void *)(intptr_t)signal_number
        ) == -1) {

        return sb_system_error("PTRACE_DETACH");
    }

    session->state = SB_DBG_STATE_DETACHED;

    session->pending_breakpoint = -1;
    session->pending_signal = 0;

    session->stepping = false;
    session->breakpoint_step = false;

    sb_push_event(
        session,
        SB_DBG_EVENT_DETACHED,
        signal_number,
        0,
        -1,
        0,
        0
    );

    return SB_DBG_OK;
}

/* ============================================================
 * Session destruction
 * ============================================================ */

int32_t shoebill_linux_debugger_destroy(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    if (sb_session_alive(session)) {
        return SB_DBG_BUSY;
    }

    if (session->state == SB_DBG_STATE_ERROR &&
        sb_process_exists(session->pid)) {

        return SB_DBG_BUSY;
    }

    /*
     * A detached child still belongs to the IDE.
     * Do not discard its PID before it has been reaped.
     */

    if (session->launched &&
        session->state == SB_DBG_STATE_DETACHED) {

        pid_t result = waitpid(
            session->pid,
            NULL,
            WNOHANG
        );

        if (result == 0) {
            return SB_DBG_BUSY;
        }

        if (result < 0 && errno != ECHILD) {
            return sb_system_error("waitpid");
        }
    }

    memset(session, 0, sizeof(*session));

    return SB_DBG_OK;
}

/* ============================================================
 * Event consumption
 * ============================================================ */

uint32_t shoebill_linux_debugger_pending_events(void)
{
    return sb_event_count;
}

bool shoebill_linux_debugger_has_events(void)
{
    return sb_event_count != 0;
}

bool shoebill_linux_debugger_event_overflow(void)
{
    return sb_event_overflow;
}

uint64_t shoebill_linux_debugger_dropped_events(void)
{
    return sb_dropped_events;
}

int32_t shoebill_linux_debugger_next_event(
    SbLinuxDebuggerEvent *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    if (sb_event_count == 0) {
        return 0;
    }

    *output = sb_events[sb_event_head];

    sb_event_head =
        (sb_event_head + 1) % SB_DBG_MAX_EVENTS;

    --sb_event_count;

    return 1;
}

int32_t shoebill_linux_debugger_peek_event(
    SbLinuxDebuggerEvent *output
)
{
    if (!output) {
        return SB_DBG_INVALID;
    }

    if (sb_event_count == 0) {
        return 0;
    }

    *output = sb_events[sb_event_head];

    return 1;
}

int32_t shoebill_linux_debugger_next_event_fields(
    int32_t *session_id,
    int32_t *type,
    int32_t *process_id,
    int32_t *thread_id,
    int32_t *signal_number,
    int32_t *exit_code,
    int32_t *breakpoint_id,
    uint64_t *address,
    uint64_t *sequence,
    int64_t *timestamp_ns
)
{
    SbLinuxDebuggerEvent event;

    int32_t result =
        shoebill_linux_debugger_next_event(&event);

    if (result != 1) {
        return result;
    }

    if (session_id) {
        *session_id = event.session_id;
    }

    if (type) {
        *type = event.type;
    }

    if (process_id) {
        *process_id = event.process_id;
    }

    if (thread_id) {
        *thread_id = event.thread_id;
    }

    if (signal_number) {
        *signal_number = event.signal_number;
    }

    if (exit_code) {
        *exit_code = event.exit_code;
    }

    if (breakpoint_id) {
        *breakpoint_id = event.breakpoint_id;
    }

    if (address) {
        *address = event.address;
    }

    if (sequence) {
        *sequence = event.sequence;
    }

    if (timestamp_ns) {
        *timestamp_ns = event.timestamp_ns;
    }

    return 1;
}

void shoebill_linux_debugger_clear_events(void)
{
    sb_event_head = 0;
    sb_event_tail = 0;
    sb_event_count = 0;
    sb_event_overflow = false;
}

/* ============================================================
 * Session queries
 * ============================================================ */

bool shoebill_linux_debugger_exists(
    int32_t session_id
)
{
    return sb_find_session(session_id) != NULL;
}

bool shoebill_linux_debugger_alive(
    int32_t session_id
)
{
    return sb_session_alive(
        sb_find_session(session_id)
    );
}

bool shoebill_linux_debugger_running(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session &&
        session->state == SB_DBG_STATE_RUNNING;
}

bool shoebill_linux_debugger_stopped(
    int32_t session_id
)
{
    return sb_session_stopped(
        sb_find_session(session_id)
    );
}

bool shoebill_linux_debugger_attached(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return sb_session_alive(session) &&
        session->attached;
}

bool shoebill_linux_debugger_launched(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session && session->launched;
}

int32_t shoebill_linux_debugger_state(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session
        ? session->state
        : SB_DBG_STATE_FREE;
}

int32_t shoebill_linux_debugger_pid(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session
        ? (int32_t)session->pid
        : SB_DBG_NOT_FOUND;
}

int32_t shoebill_linux_debugger_architecture(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session
        ? session->architecture
        : SB_DBG_ARCH_UNKNOWN;
}

int32_t shoebill_linux_debugger_exit_code(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    if (session->state != SB_DBG_STATE_EXITED &&
        session->state != SB_DBG_STATE_SIGNALED) {

        return SB_DBG_NOT_READY;
    }

    return session->exit_code;
}

int32_t shoebill_linux_debugger_stop_signal(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session
        ? session->stop_signal
        : SB_DBG_NOT_FOUND;
}

int32_t shoebill_linux_debugger_pending_signal(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    return session
        ? session->pending_signal
        : SB_DBG_NOT_FOUND;
}

uint32_t shoebill_linux_debugger_session_count(void)
{
    uint32_t count = 0;

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        if (sb_sessions[i].used) {
            ++count;
        }
    }

    return count;
}

uint32_t shoebill_linux_debugger_active_count(void)
{
    uint32_t count = 0;

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        if (sb_session_alive(&sb_sessions[i])) {
            ++count;
        }
    }

    return count;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_linux_debugger_statistics(
    int32_t session_id,
    SbLinuxDebuggerStatistics *output
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session || !output) {
        return SB_DBG_INVALID;
    }

    *output = session->statistics;

    return SB_DBG_OK;
}

int32_t shoebill_linux_debugger_reset_statistics(
    int32_t session_id
)
{
    SbLinuxDebuggerSession *session =
        sb_find_session(session_id);

    if (!session) {
        return SB_DBG_NOT_FOUND;
    }

    memset(
        &session->statistics,
        0,
        sizeof(session->statistics)
    );

    return SB_DBG_OK;
}

/* ============================================================
 * Capability inspection
 * ============================================================ */

uint64_t shoebill_linux_debugger_capabilities(void)
{
    uint64_t capabilities =
        SB_DBG_CAP_ATTACH |
        SB_DBG_CAP_LAUNCH |
        SB_DBG_CAP_MEMORY_READ |
        SB_DBG_CAP_MEMORY_WRITE |
        SB_DBG_CAP_MEMORY_MAP |
        SB_DBG_CAP_THREAD_LIST |
        SB_DBG_CAP_SIGNALS |
        SB_DBG_CAP_PROCESS_INFO |
        SB_DBG_CAP_ELF |
        SB_DBG_CAP_PROCFS;

    if (sb_register_backend_supported()) {
        capabilities |=
            SB_DBG_CAP_REGISTERS |
            SB_DBG_CAP_BREAKPOINTS |
            SB_DBG_CAP_SINGLE_STEP;
    } else {
        capabilities &=
            ~(SB_DBG_CAP_ATTACH |
              SB_DBG_CAP_LAUNCH);
    }

    return capabilities;
}

bool shoebill_linux_debugger_available(void)
{
    return sb_register_backend_supported() &&
        access("/proc/self/status", R_OK) == 0;
}

bool shoebill_linux_debugger_supports_breakpoints(void)
{
    return sb_register_backend_supported();
}

bool shoebill_linux_debugger_supports_threads(void)
{
    /*
     * Thread enumeration is available.
     * Full multi-thread tracing is not implemented.
     */

    return false;
}

bool shoebill_linux_debugger_supports_watchpoints(void)
{
    return false;
}

bool shoebill_linux_debugger_supports_dwarf(void)
{
    return false;
}

bool shoebill_linux_debugger_supports_reverse_execution(void)
{
    return false;
}

/* ============================================================
 * Linux Yama ptrace policy
 * ============================================================ */

int32_t shoebill_linux_debugger_ptrace_scope(void)
{
    FILE *file = fopen(
        "/proc/sys/kernel/yama/ptrace_scope",
        "r"
    );

    if (!file) {
        return SB_DBG_UNSUPPORTED;
    }

    int value;

    int result = fscanf(file, "%d", &value);

    fclose(file);

    return result == 1
        ? value
        : SB_DBG_ERROR;
}

/* ============================================================
 * Human-readable names
 * ============================================================ */

const char *shoebill_linux_debugger_architecture_name(
    int32_t architecture
)
{
    switch (architecture) {
        case SB_DBG_ARCH_X86_64:
            return "x86_64";

        case SB_DBG_ARCH_I386:
            return "i386";

        case SB_DBG_ARCH_AARCH64:
            return "aarch64";

        case SB_DBG_ARCH_RISCV64:
            return "riscv64";

        case SB_DBG_ARCH_ARM:
            return "arm";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_debugger_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_DBG_STATE_FREE:
            return "free";

        case SB_DBG_STATE_STARTING:
            return "starting";

        case SB_DBG_STATE_STOPPED:
            return "stopped";

        case SB_DBG_STATE_RUNNING:
            return "running";

        case SB_DBG_STATE_EXITED:
            return "exited";

        case SB_DBG_STATE_SIGNALED:
            return "signaled";

        case SB_DBG_STATE_DETACHED:
            return "detached";

        case SB_DBG_STATE_ERROR:
            return "error";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_debugger_event_name(
    int32_t type
)
{
    switch (type) {
        case SB_DBG_EVENT_NONE:
            return "none";

        case SB_DBG_EVENT_STARTED:
            return "started";

        case SB_DBG_EVENT_ATTACHED:
            return "attached";

        case SB_DBG_EVENT_STOPPED:
            return "stopped";

        case SB_DBG_EVENT_CONTINUED:
            return "continued";

        case SB_DBG_EVENT_BREAKPOINT:
            return "breakpoint";

        case SB_DBG_EVENT_STEP:
            return "step";

        case SB_DBG_EVENT_SIGNAL:
            return "signal";

        case SB_DBG_EVENT_EXITED:
            return "exited";

        case SB_DBG_EVENT_TERMINATED:
            return "terminated";

        case SB_DBG_EVENT_DETACHED:
            return "detached";

        case SB_DBG_EVENT_ERROR:
            return "error";

        case SB_DBG_EVENT_OVERFLOW:
            return "overflow";

        case SB_DBG_EVENT_EXEC:
            return "exec";

        case SB_DBG_EVENT_THREAD_CREATED:
            return "thread_created";

        case SB_DBG_EVENT_THREAD_EXITED:
            return "thread_exited";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_debugger_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_DBG_OK:
            return "ok";

        case SB_DBG_ERROR:
            return "error";

        case SB_DBG_INVALID:
            return "invalid";

        case SB_DBG_NOT_FOUND:
            return "not_found";

        case SB_DBG_PERMISSION:
            return "permission_denied";

        case SB_DBG_NO_MEMORY:
            return "no_memory";

        case SB_DBG_BUSY:
            return "busy";

        case SB_DBG_UNSUPPORTED:
            return "unsupported";

        case SB_DBG_NOT_READY:
            return "not_ready";

        case SB_DBG_OVERFLOW:
            return "overflow";

        case SB_DBG_TIMEOUT:
            return "timeout";

        case SB_DBG_INTERRUPTED:
            return "interrupted";

        case SB_DBG_LIMIT:
            return "limit_reached";

        case SB_DBG_PROCESS_EXITED:
            return "process_exited";

        case SB_DBG_BUFFER_SMALL:
            return "buffer_too_small";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Error inspection
 * ============================================================ */

int32_t shoebill_linux_debugger_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_linux_debugger_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_linux_debugger_last_error(void)
{
    return sb_last_message;
}

void shoebill_linux_debugger_clear_error(void)
{
    sb_clear_error();
}

/* ============================================================
 * Backend metadata
 * ============================================================ */

const char *shoebill_linux_debugger_backend(void)
{
    return "linux-ptrace";
}

const char *shoebill_linux_debugger_platform(void)
{
    return "linux";
}

uint32_t shoebill_linux_debugger_abi_version(void)
{
    return SB_DBG_ABI_VERSION;
}

uint32_t shoebill_linux_debugger_max_sessions(void)
{
    return SB_DBG_MAX_SESSIONS;
}

uint32_t shoebill_linux_debugger_max_breakpoints(void)
{
    return SB_DBG_MAX_BREAKPOINTS;
}

uint32_t shoebill_linux_debugger_max_events(void)
{
    return SB_DBG_MAX_EVENTS;
}

uint32_t shoebill_linux_debugger_max_registers(void)
{
    return SB_DBG_MAX_REGISTERS;
}

uint64_t shoebill_linux_debugger_max_transfer(void)
{
    return SB_DBG_MAX_TRANSFER;
}

uint32_t shoebill_linux_debugger_event_size(void)
{
    return sizeof(SbLinuxDebuggerEvent);
}

uint32_t shoebill_linux_debugger_registers_size(void)
{
    return sizeof(SbLinuxRegisters);
}

uint32_t shoebill_linux_debugger_memory_region_size(void)
{
    return sizeof(SbLinuxMemoryRegion);
}

uint32_t shoebill_linux_debugger_breakpoint_size(void)
{
    return sizeof(SbLinuxBreakpoint);
}

uint32_t shoebill_linux_debugger_statistics_size(void)
{
    return sizeof(SbLinuxDebuggerStatistics);
}

uint32_t shoebill_linux_debugger_process_information_size(void)
{
    return sizeof(SbLinuxProcessInformation);
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t shoebill_linux_debugger_shutdown(void)
{
    if (!sb_initialized) {
        return SB_DBG_OK;
    }

    int32_t result = SB_DBG_OK;

    for (size_t i = 0; i < SB_DBG_MAX_SESSIONS; ++i) {
        SbLinuxDebuggerSession *session =
            &sb_sessions[i];

        if (!session->used) {
            continue;
        }

        if (sb_session_alive(session)) {
            if (session->launched) {
                int32_t status =
                    shoebill_linux_debugger_kill(
                        session->id
                    );

                if (status != SB_DBG_OK) {
                    result = status;
                    continue;
                }

                status =
                    shoebill_linux_debugger_wait(
                        session->id,
                        SB_DBG_DEFAULT_TIMEOUT
                    );

                if (status != SB_DBG_PROCESS_EXITED) {
                    result = SB_DBG_BUSY;
                    continue;
                }

            } else {
                if (!sb_session_stopped(session)) {
                    int32_t status =
                        shoebill_linux_debugger_pause(
                            session->id
                        );

                    if (status != SB_DBG_OK) {
                        result = status;
                        continue;
                    }

                    status =
                        shoebill_linux_debugger_wait(
                            session->id,
                            SB_DBG_DEFAULT_TIMEOUT
                        );

                    if (status != SB_DBG_OK &&
                        status != SB_DBG_PROCESS_EXITED) {

                        result = status;
                        continue;
                    }
                }

                if (sb_session_stopped(session)) {
                    int32_t status =
                        shoebill_linux_debugger_detach(
                            session->id,
                            0
                        );

                    if (status != SB_DBG_OK) {
                        result = status;
                        continue;
                    }
                }
            }
        }

        int32_t status =
            shoebill_linux_debugger_destroy(
                session->id
            );

        if (status != SB_DBG_OK) {
            result = status;
        }
    }

    if (result != SB_DBG_OK) {
        return result;
    }

    shoebill_linux_debugger_clear_events();

    sb_initialized = false;

    return SB_DBG_OK;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

uint32_t shoebill_linux_debugger_self_test_count(void)
{
    return 20;
}

int32_t shoebill_linux_debugger_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    SB_TEST(
        shoebill_linux_debugger_abi_version() == 1
    );

    SB_TEST(
        strcmp(
            shoebill_linux_debugger_backend(),
            "linux-ptrace"
        ) == 0
    );

    SB_TEST(
        sb_status_from_errno(EINVAL) ==
            SB_DBG_INVALID
    );

    SB_TEST(
        sb_status_from_errno(EPERM) ==
            SB_DBG_PERMISSION
    );

    SB_TEST(
        sb_status_from_errno(ENOMEM) ==
            SB_DBG_NO_MEMORY
    );

    SB_TEST(
        sb_status_from_errno(ESRCH) ==
            SB_DBG_NOT_FOUND
    );

    SB_TEST(
        sb_process_exists(getpid())
    );

    SB_TEST(
        !sb_process_exists(-1)
    );

    SB_TEST(
        sb_monotonic_ns() > 0
    );

    uint8_t instruction[8] = {0};
    uint32_t length = 0;

    SB_TEST(
        sb_breakpoint_instruction(
            SB_DBG_ARCH_X86_64,
            instruction,
            &length
        ) &&
        length == 1 &&
        instruction[0] == 0xCC
    );

    SB_TEST(
        sb_breakpoint_instruction(
            SB_DBG_ARCH_I386,
            instruction,
            &length
        ) &&
        length == 1
    );

    SB_TEST(
        sb_breakpoint_instruction(
            SB_DBG_ARCH_AARCH64,
            instruction,
            &length
        ) &&
        length == 4 &&
        instruction[3] == 0xD4
    );

    SB_TEST(
        !sb_breakpoint_instruction(
            SB_DBG_ARCH_UNKNOWN,
            instruction,
            &length
        )
    );

    SbLinuxMemoryRegion region;

    SB_TEST(
        sb_parse_memory_region(
            "00400000-00401000 r-xp 00000000 "
            "08:01 1234 /tmp/program\n",
            &region
        )
    );

    SB_TEST(
        region.start == UINT64_C(0x00400000)
    );

    SB_TEST(
        region.end == UINT64_C(0x00401000)
    );

    SB_TEST(
        region.permissions ==
            (SB_DBG_MEMORY_READ |
             SB_DBG_MEMORY_EXECUTE |
             SB_DBG_MEMORY_PRIVATE)
    );

    SB_TEST(
        strcmp(region.path, "/tmp/program") == 0
    );

    SB_TEST(
        !sb_parse_memory_region(
            "invalid mapping",
            &region
        )
    );

    SB_TEST(
        sb_process_thread_count(getpid()) >= 1
    );

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Optional standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_LINUX_DEBUGGER_TEST_MAIN

int main(void)
{
    int32_t result =
        shoebill_linux_debugger_init();

    if (result != SB_DBG_OK) {
        fprintf(
            stderr,
            "Debugger initialization failed: %d\n",
            result
        );

        return EXIT_FAILURE;
    }

    int32_t failures =
        shoebill_linux_debugger_self_test();

    printf(
        "Shoebill Linux debugger: %u tests, "
        "%d failures\n",
        shoebill_linux_debugger_self_test_count(),
        failures
    );

    result = shoebill_linux_debugger_shutdown();

    return failures == 0 && result == SB_DBG_OK
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif

#endif /* __linux__ */
