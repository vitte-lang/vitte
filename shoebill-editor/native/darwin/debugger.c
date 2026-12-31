// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Darwin Native Debugger Backend
 *
 * Platforms:
 *   macOS ARM64
 *   macOS x86_64
 *
 * Standard: C17
 * Backend: LLDB Debug Adapter Protocol
 */

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE

#if !defined(__APPLE__)
#error "This debugger backend requires macOS"
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <spawn.h>
#include <time.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/sysctl.h>

#include <mach/mach.h>
#include <mach/machine.h>
#include <mach-o/loader.h>
#include <mach-o/fat.h>
#include <libkern/OSByteOrder.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DARWIN_DEBUGGER_ABI 1

#define SB_DARWIN_DEBUGGER_MAX_SESSIONS 16
#define SB_DARWIN_DEBUGGER_MAX_PATH 4096
#define SB_DARWIN_DEBUGGER_MAX_ERROR 512

#define SB_DARWIN_DEBUGGER_MAX_MESSAGE \
    (16u * 1024u * 1024u)

#define SB_DARWIN_DEBUGGER_MAX_HEADER 8192
#define SB_DARWIN_DEBUGGER_MAX_BUFFER \
    (SB_DARWIN_DEBUGGER_MAX_MESSAGE + \
     SB_DARWIN_DEBUGGER_MAX_HEADER)

#define SB_DARWIN_DEBUGGER_DEFAULT_TIMEOUT 5000

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_DARWIN_DEBUG_OK = 0,
    SB_DARWIN_DEBUG_EOF = 1,

    SB_DARWIN_DEBUG_ERROR = -1,
    SB_DARWIN_DEBUG_INVALID = -2,
    SB_DARWIN_DEBUG_NOT_FOUND = -3,
    SB_DARWIN_DEBUG_NO_MEMORY = -4,
    SB_DARWIN_DEBUG_BUSY = -5,
    SB_DARWIN_DEBUG_TIMEOUT = -6,
    SB_DARWIN_DEBUG_WOULD_BLOCK = -7,
    SB_DARWIN_DEBUG_PERMISSION = -8,
    SB_DARWIN_DEBUG_OVERFLOW = -9,
    SB_DARWIN_DEBUG_CLOSED = -10,
    SB_DARWIN_DEBUG_PROTOCOL = -11,
    SB_DARWIN_DEBUG_UNSUPPORTED = -12,
    SB_DARWIN_DEBUG_LIMIT = -13
};

/* ============================================================
 * Adapter states
 * ============================================================ */

enum {
    SB_DARWIN_DEBUG_STATE_FREE = 0,
    SB_DARWIN_DEBUG_STATE_CREATED = 1,
    SB_DARWIN_DEBUG_STATE_RUNNING = 2,
    SB_DARWIN_DEBUG_STATE_EXITED = 3,
    SB_DARWIN_DEBUG_STATE_SIGNALED = 4,
    SB_DARWIN_DEBUG_STATE_FAILED = 5
};

/* ============================================================
 * Architectures
 * ============================================================ */

enum {
    SB_DARWIN_DEBUG_ARCH_UNKNOWN = 0,
    SB_DARWIN_DEBUG_ARCH_X86 = 1,
    SB_DARWIN_DEBUG_ARCH_X86_64 = 2,
    SB_DARWIN_DEBUG_ARCH_ARM = 3,
    SB_DARWIN_DEBUG_ARCH_ARM64 = 4,
    SB_DARWIN_DEBUG_ARCH_UNIVERSAL = 5
};

/* ============================================================
 * Event flags
 * ============================================================ */

enum {
    SB_DARWIN_DEBUG_EVENT_OUTPUT = 1,
    SB_DARWIN_DEBUG_EVENT_ERROR = 2,
    SB_DARWIN_DEBUG_EVENT_WRITABLE = 4,
    SB_DARWIN_DEBUG_EVENT_EXITED = 8,
    SB_DARWIN_DEBUG_EVENT_HANGUP = 16
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint8_t *data;
    size_t length;
    size_t capacity;
} ShoebillDarwinDebugBuffer;

typedef struct {
    uint64_t bytes_sent;
    uint64_t bytes_received;
    uint64_t error_bytes_received;

    uint64_t messages_sent;
    uint64_t messages_received;

    uint64_t protocol_errors;
    uint64_t read_operations;
    uint64_t write_operations;

    int64_t started_ns;
    int64_t finished_ns;
} ShoebillDarwinDebugStatistics;

typedef struct {
    bool allocated;

    int32_t id;
    int32_t state;

    pid_t pid;

    int input_fd;
    int output_fd;
    int error_fd;

    int32_t exit_code;
    int32_t termination_signal;

    bool output_eof;
    bool error_eof;
    bool protocol_failed;

    char adapter[SB_DARWIN_DEBUGGER_MAX_PATH];

    ShoebillDarwinDebugBuffer input;
    ShoebillDarwinDebugBuffer output;

    ShoebillDarwinDebugStatistics statistics;
} ShoebillDarwinDebugSession;

typedef struct {
    int32_t id;
    int32_t state;

    int64_t pid;

    int32_t exit_code;
    int32_t termination_signal;

    uint64_t pending_input;
    uint64_t pending_output;

    uint64_t bytes_sent;
    uint64_t bytes_received;

    uint64_t messages_sent;
    uint64_t messages_received;

    bool running;
    bool output_eof;
    bool protocol_failed;
} ShoebillDarwinDebugInformation;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillDarwinDebugSession
    sb_debug_sessions[SB_DARWIN_DEBUGGER_MAX_SESSIONS];

static bool sb_debug_initialized = false;

static uint32_t sb_debug_next_id = 1;

static char
    sb_debug_adapter[SB_DARWIN_DEBUGGER_MAX_PATH];

static _Thread_local int32_t
    sb_debug_last_status = SB_DARWIN_DEBUG_OK;

static _Thread_local int32_t
    sb_debug_last_errno = 0;

static _Thread_local char
    sb_debug_last_error[SB_DARWIN_DEBUGGER_MAX_ERROR];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_debug_error(
    int32_t status,
    int native_error,
    const char *message
)
{
    sb_debug_last_status = status;
    sb_debug_last_errno = native_error;

    snprintf(
        sb_debug_last_error,
        sizeof(sb_debug_last_error),
        "%s",
        message ? message : ""
    );

    return status;
}

static int32_t
sb_debug_success(void)
{
    return sb_debug_error(
        SB_DARWIN_DEBUG_OK,
        0,
        ""
    );
}

static int32_t
sb_debug_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_DARWIN_DEBUG_INVALID;
            break;

        case ENOMEM:
            status = SB_DARWIN_DEBUG_NO_MEMORY;
            break;

        case ENOENT:
        case ESRCH:
            status = SB_DARWIN_DEBUG_NOT_FOUND;
            break;

        case EACCES:
        case EPERM:
            status = SB_DARWIN_DEBUG_PERMISSION;
            break;

        case EAGAIN:
            status = SB_DARWIN_DEBUG_WOULD_BLOCK;
            break;

        case ETIMEDOUT:
            status = SB_DARWIN_DEBUG_TIMEOUT;
            break;

        case EPIPE:
        case EBADF:
            status = SB_DARWIN_DEBUG_CLOSED;
            break;

        default:
            status = SB_DARWIN_DEBUG_ERROR;
            break;
    }

    return sb_debug_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_darwin_debugger_last_status(void)
{
    return sb_debug_last_status;
}

int32_t
shoebill_darwin_debugger_last_errno(void)
{
    return sb_debug_last_errno;
}

const char *
shoebill_darwin_debugger_last_error(void)
{
    return sb_debug_last_error;
}

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t
sb_debug_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &value
        ) != 0) {
        return -1;
    }

    if (value.tv_sec < 0 ||
        (uint64_t)value.tv_sec >
            (uint64_t)INT64_MAX / 1000000000) {
        return -1;
    }

    int64_t seconds =
        (int64_t)value.tv_sec *
        INT64_C(1000000000);

    if (value.tv_nsec > INT64_MAX - seconds) {
        return -1;
    }

    return seconds + value.tv_nsec;
}

static void
sb_debug_sleep_ms(uint32_t milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000,
        .tv_nsec =
            (long)(milliseconds % 1000) *
            1000000L
    };

    while (nanosleep(&delay, &delay) != 0 &&
           errno == EINTR) {
    }
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_debug_copy_string(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (!destination ||
        !source ||
        capacity == 0) {
        return false;
    }

    size_t length = strlen(source);

    if (length >= capacity) {
        return false;
    }

    memcpy(
        destination,
        source,
        length + 1
    );

    return true;
}

static int64_t
sb_debug_copy_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_DARWIN_DEBUG_OVERFLOW;
    }

    memcpy(
        destination,
        source,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Descriptor management
 * ============================================================ */

static void
sb_debug_close_fd(int *descriptor)
{
    if (*descriptor >= 0) {
        close(*descriptor);
        *descriptor = -1;
    }
}

static int
sb_debug_nonblocking(int descriptor)
{
    int flags = fcntl(
        descriptor,
        F_GETFL
    );

    if (flags < 0) {
        return -1;
    }

    return fcntl(
        descriptor,
        F_SETFL,
        flags | O_NONBLOCK
    );
}

static int
sb_debug_prepare_fd(int *descriptor)
{
    if (*descriptor <= STDERR_FILENO) {
        int replacement = fcntl(
            *descriptor,
            F_DUPFD_CLOEXEC,
            STDERR_FILENO + 1
        );

        if (replacement < 0) {
            return -1;
        }

        close(*descriptor);

        *descriptor = replacement;
    }

    int flags = fcntl(
        *descriptor,
        F_GETFD
    );

    if (flags < 0) {
        return -1;
    }

    return fcntl(
        *descriptor,
        F_SETFD,
        flags | FD_CLOEXEC
    );
}

static int
sb_debug_create_pipe(int descriptors[2])
{
    descriptors[0] = -1;
    descriptors[1] = -1;

    if (pipe(descriptors) != 0) {
        return -1;
    }

    if (sb_debug_prepare_fd(
            &descriptors[0]
        ) != 0 ||
        sb_debug_prepare_fd(
            &descriptors[1]
        ) != 0) {

        int error = errno;

        sb_debug_close_fd(&descriptors[0]);
        sb_debug_close_fd(&descriptors[1]);

        errno = error;

        return -1;
    }

    return 0;
}

/* ============================================================
 * Dynamic buffers
 * ============================================================ */

static void
sb_debug_buffer_destroy(
    ShoebillDarwinDebugBuffer *buffer
)
{
    free(buffer->data);

    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

static bool
sb_debug_buffer_reserve(
    ShoebillDarwinDebugBuffer *buffer,
    size_t capacity
)
{
    if (capacity <= buffer->capacity) {
        return true;
    }

    if (capacity > SB_DARWIN_DEBUGGER_MAX_BUFFER) {
        return false;
    }

    size_t next =
        buffer->capacity
            ? buffer->capacity
            : 4096;

    while (next < capacity) {
        if (next >
            SB_DARWIN_DEBUGGER_MAX_BUFFER / 2) {

            next =
                SB_DARWIN_DEBUGGER_MAX_BUFFER;

            break;
        }

        next *= 2;
    }

    uint8_t *replacement = realloc(
        buffer->data,
        next
    );

    if (!replacement) {
        return false;
    }

    buffer->data = replacement;
    buffer->capacity = next;

    return true;
}

static bool
sb_debug_buffer_append(
    ShoebillDarwinDebugBuffer *buffer,
    const uint8_t *data,
    size_t length
)
{
    if (length == 0) {
        return true;
    }

    if (!data ||
        length >
            SB_DARWIN_DEBUGGER_MAX_BUFFER -
            buffer->length) {
        return false;
    }

    size_t required =
        buffer->length + length;

    if (!sb_debug_buffer_reserve(
            buffer,
            required
        )) {
        return false;
    }

    memcpy(
        buffer->data + buffer->length,
        data,
        length
    );

    buffer->length = required;

    return true;
}

static void
sb_debug_buffer_consume(
    ShoebillDarwinDebugBuffer *buffer,
    size_t length
)
{
    if (length >= buffer->length) {
        buffer->length = 0;
        return;
    }

    memmove(
        buffer->data,
        buffer->data + length,
        buffer->length - length
    );

    buffer->length -= length;
}

/* ============================================================
 * Architecture discovery
 * ============================================================ */

static int32_t
sb_debug_cpu_architecture(cpu_type_t type)
{
    switch (type) {
        case CPU_TYPE_X86:
            return SB_DARWIN_DEBUG_ARCH_X86;

        case CPU_TYPE_X86_64:
            return SB_DARWIN_DEBUG_ARCH_X86_64;

        case CPU_TYPE_ARM:
            return SB_DARWIN_DEBUG_ARCH_ARM;

        case CPU_TYPE_ARM64:
            return SB_DARWIN_DEBUG_ARCH_ARM64;

        default:
            return SB_DARWIN_DEBUG_ARCH_UNKNOWN;
    }
}

int32_t
shoebill_darwin_debugger_host_architecture(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return SB_DARWIN_DEBUG_ARCH_ARM64;
#elif defined(__x86_64__)
    return SB_DARWIN_DEBUG_ARCH_X86_64;
#else
    return SB_DARWIN_DEBUG_ARCH_UNKNOWN;
#endif
}

bool
shoebill_darwin_debugger_is_translated(void)
{
    int translated = 0;

    size_t size = sizeof(translated);

    if (sysctlbyname(
            "sysctl.proc_translated",
            &translated,
            &size,
            NULL,
            0
        ) != 0) {
        return false;
    }

    return translated == 1;
}

bool
shoebill_darwin_debugger_is_apple_silicon(void)
{
    int supported = 0;

    size_t size = sizeof(supported);

    if (sysctlbyname(
            "hw.optional.arm64",
            &supported,
            &size,
            NULL,
            0
        ) != 0) {
        return false;
    }

    return supported != 0;
}

const char *
shoebill_darwin_debugger_architecture_name(
    int32_t architecture
)
{
    switch (architecture) {
        case SB_DARWIN_DEBUG_ARCH_X86:
            return "i386";

        case SB_DARWIN_DEBUG_ARCH_X86_64:
            return "x86_64";

        case SB_DARWIN_DEBUG_ARCH_ARM:
            return "arm";

        case SB_DARWIN_DEBUG_ARCH_ARM64:
            return "arm64";

        case SB_DARWIN_DEBUG_ARCH_UNIVERSAL:
            return "universal";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Mach-O inspection
 * ============================================================ */

int32_t
shoebill_darwin_debugger_binary_architecture(
    const char *path
)
{
    if (!path || !path[0]) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    int descriptor = open(
        path,
        O_RDONLY | O_CLOEXEC
    );

    if (descriptor < 0) {
        return sb_debug_native_error(errno);
    }

    uint32_t header[2];

    ssize_t count;

    do {
        count = pread(
            descriptor,
            header,
            sizeof(header),
            0
        );

    } while (count < 0 && errno == EINTR);

    int error = errno;

    close(descriptor);

    if (count < 0) {
        return sb_debug_native_error(error);
    }

    if (count != sizeof(header)) {
        return SB_DARWIN_DEBUG_ARCH_UNKNOWN;
    }

    uint32_t magic = header[0];

    if (magic == FAT_MAGIC ||
        magic == FAT_CIGAM ||
        magic == FAT_MAGIC_64 ||
        magic == FAT_CIGAM_64) {

        return SB_DARWIN_DEBUG_ARCH_UNIVERSAL;
    }

    if (magic == MH_MAGIC ||
        magic == MH_MAGIC_64) {

        return sb_debug_cpu_architecture(
            (cpu_type_t)header[1]
        );
    }

    if (magic == MH_CIGAM ||
        magic == MH_CIGAM_64) {

        return sb_debug_cpu_architecture(
            (cpu_type_t)OSSwapInt32(header[1])
        );
    }

    return SB_DARWIN_DEBUG_ARCH_UNKNOWN;
}

bool
shoebill_darwin_debugger_is_macho(
    const char *path
)
{
    return
        shoebill_darwin_debugger_binary_architecture(
            path
        ) > SB_DARWIN_DEBUG_ARCH_UNKNOWN;
}

bool
shoebill_darwin_debugger_has_dsym(
    const char *path
)
{
    if (!path) {
        return false;
    }

    char dsym[SB_DARWIN_DEBUGGER_MAX_PATH];

    int length = snprintf(
        dsym,
        sizeof(dsym),
        "%s.dSYM",
        path
    );

    if (length < 0 ||
        (size_t)length >= sizeof(dsym)) {
        return false;
    }

    struct stat information;

    return stat(dsym, &information) == 0 &&
           S_ISDIR(information.st_mode);
}

/* ============================================================
 * Adapter discovery
 * ============================================================ */

static bool
sb_debug_executable(const char *path)
{
    if (!path || path[0] != '/') {
        return false;
    }

    struct stat information;

    return stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;
}

static bool
sb_debug_search_path(
    const char *name,
    char *destination,
    size_t capacity
)
{
    const char *path = getenv("PATH");

    if (!path || !name) {
        return false;
    }

    const char *start = path;

    while (*start) {
        const char *end = strchr(start, ':');

        size_t length =
            end
                ? (size_t)(end - start)
                : strlen(start);

        if (length > 0 &&
            length < SB_DARWIN_DEBUGGER_MAX_PATH &&
            start[0] == '/') {

            char candidate[
                SB_DARWIN_DEBUGGER_MAX_PATH
            ];

            int written = snprintf(
                candidate,
                sizeof(candidate),
                "%.*s/%s",
                (int)length,
                start,
                name
            );

            if (written > 0 &&
                (size_t)written < sizeof(candidate) &&
                sb_debug_executable(candidate)) {

                return sb_debug_copy_string(
                    destination,
                    capacity,
                    candidate
                );
            }
        }

        if (!end) {
            break;
        }

        start = end + 1;
    }

    return false;
}

int32_t
shoebill_darwin_debugger_set_adapter(
    const char *path
)
{
    if (!sb_debug_executable(path)) {
        return sb_debug_error(
            SB_DARWIN_DEBUG_NOT_FOUND,
            ENOENT,
            "LLDB adapter is not executable"
        );
    }

    if (!sb_debug_copy_string(
            sb_debug_adapter,
            sizeof(sb_debug_adapter),
            path
        )) {

        return SB_DARWIN_DEBUG_OVERFLOW;
    }

    return sb_debug_success();
}

int32_t
shoebill_darwin_debugger_discover(void)
{
    const char *configured =
        getenv("SHOEBILL_LLDB_DAP");

    if (configured && configured[0]) {
        return
            shoebill_darwin_debugger_set_adapter(
                configured
            );
    }

    static const char *candidates[] = {
        "/usr/bin/lldb-dap",

        "/Library/Developer/CommandLineTools/"
        "usr/bin/lldb-dap",

        "/Applications/Xcode.app/Contents/"
        "Developer/Toolchains/"
        "XcodeDefault.xctoolchain/usr/bin/lldb-dap",

        "/opt/homebrew/opt/llvm/bin/lldb-dap",
        "/usr/local/opt/llvm/bin/lldb-dap",
        "/opt/local/bin/lldb-dap",

        "/opt/homebrew/bin/lldb-dap",
        "/usr/local/bin/lldb-dap",

        "/usr/bin/lldb-vscode",

        "/Library/Developer/CommandLineTools/"
        "usr/bin/lldb-vscode",

        NULL
    };

    for (size_t index = 0;
         candidates[index];
         ++index) {

        if (sb_debug_executable(
                candidates[index]
            )) {

            return
                shoebill_darwin_debugger_set_adapter(
                    candidates[index]
                );
        }
    }

    if (sb_debug_search_path(
            "lldb-dap",
            sb_debug_adapter,
            sizeof(sb_debug_adapter)
        ) ||
        sb_debug_search_path(
            "lldb-vscode",
            sb_debug_adapter,
            sizeof(sb_debug_adapter)
        )) {

        return sb_debug_success();
    }

    return sb_debug_error(
        SB_DARWIN_DEBUG_NOT_FOUND,
        ENOENT,
        "No LLDB DAP adapter found"
    );
}

bool
shoebill_darwin_debugger_available(void)
{
    if (sb_debug_executable(sb_debug_adapter)) {
        return true;
    }

    return shoebill_darwin_debugger_discover() ==
           SB_DARWIN_DEBUG_OK;
}

int64_t
shoebill_darwin_debugger_get_adapter(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_debug_copy_output(
        sb_debug_adapter,
        destination,
        capacity
    );
}

/* ============================================================
 * Session registry
 * ============================================================ */

static ShoebillDarwinDebugSession *
sb_debug_find(int32_t id)
{
    if (id <= 0) {
        return NULL;
    }

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        ShoebillDarwinDebugSession *session =
            &sb_debug_sessions[index];

        if (session->allocated &&
            session->id == id) {
            return session;
        }
    }

    return NULL;
}

static int32_t
sb_debug_allocate_id(void)
{
    for (uint32_t attempt = 0;
         attempt <= SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++attempt) {

        if (sb_debug_next_id == 0 ||
            sb_debug_next_id > INT32_MAX) {
            sb_debug_next_id = 1;
        }

        int32_t id =
            (int32_t)sb_debug_next_id++;

        if (!sb_debug_find(id)) {
            return id;
        }
    }

    return SB_DARWIN_DEBUG_LIMIT;
}

static ShoebillDarwinDebugSession *
sb_debug_allocate(void)
{
    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        ShoebillDarwinDebugSession *session =
            &sb_debug_sessions[index];

        if (session->allocated) {
            continue;
        }

        int32_t id = sb_debug_allocate_id();

        if (id < 0) {
            return NULL;
        }

        memset(
            session,
            0,
            sizeof(*session)
        );

        session->allocated = true;
        session->id = id;

        session->state =
            SB_DARWIN_DEBUG_STATE_CREATED;

        session->pid = -1;

        session->input_fd = -1;
        session->output_fd = -1;
        session->error_fd = -1;

        session->exit_code = -1;

        session->statistics.started_ns = -1;
        session->statistics.finished_ns = -1;

        return session;
    }

    return NULL;
}

static void
sb_debug_release(
    ShoebillDarwinDebugSession *session
)
{
    if (!session) {
        return;
    }

    sb_debug_close_fd(&session->input_fd);
    sb_debug_close_fd(&session->output_fd);
    sb_debug_close_fd(&session->error_fd);

    sb_debug_buffer_destroy(&session->input);
    sb_debug_buffer_destroy(&session->output);

    memset(
        session,
        0,
        sizeof(*session)
    );

    session->pid = -1;

    session->input_fd = -1;
    session->output_fd = -1;
    session->error_fd = -1;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_darwin_debugger_init(void)
{
    if (sb_debug_initialized) {
        return SB_DARWIN_DEBUG_OK;
    }

    memset(
        sb_debug_sessions,
        0,
        sizeof(sb_debug_sessions)
    );

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        sb_debug_sessions[index].pid = -1;

        sb_debug_sessions[index].input_fd = -1;
        sb_debug_sessions[index].output_fd = -1;
        sb_debug_sessions[index].error_fd = -1;
    }

    sb_debug_initialized = true;

    return sb_debug_success();
}

bool
shoebill_darwin_debugger_initialized(void)
{
    return sb_debug_initialized;
}

/* ============================================================
 * Adapter process creation
 * ============================================================ */

int32_t
shoebill_darwin_debugger_session_create(void)
{
    if (!sb_debug_initialized) {
        shoebill_darwin_debugger_init();
    }

    if (!shoebill_darwin_debugger_available()) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    ShoebillDarwinDebugSession *session =
        sb_debug_allocate();

    if (!session) {
        return SB_DARWIN_DEBUG_LIMIT;
    }

    int input[2] = {-1, -1};
    int output[2] = {-1, -1};
    int error_output[2] = {-1, -1};

    int failure = 0;

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    bool actions_initialized = false;
    bool attributes_initialized = false;

    if (sb_debug_create_pipe(input) != 0 ||
        sb_debug_create_pipe(output) != 0 ||
        sb_debug_create_pipe(error_output) != 0) {

        failure = errno;
        goto cleanup;
    }

    if (sb_debug_nonblocking(input[1]) != 0 ||
        sb_debug_nonblocking(output[0]) != 0 ||
        sb_debug_nonblocking(error_output[0]) != 0) {

        failure = errno;
        goto cleanup;
    }

#if defined(F_SETNOSIGPIPE)

    if (fcntl(
            input[1],
            F_SETNOSIGPIPE,
            1
        ) < 0) {

        failure = errno;
        goto cleanup;
    }

#else
#error "Darwin F_SETNOSIGPIPE is required"
#endif

    failure =
        posix_spawn_file_actions_init(&actions);

    if (failure != 0) {
        goto cleanup;
    }

    actions_initialized = true;

    failure = posix_spawnattr_init(&attributes);

    if (failure != 0) {
        goto cleanup;
    }

    attributes_initialized = true;

    failure = posix_spawn_file_actions_adddup2(
        &actions,
        input[0],
        STDIN_FILENO
    );

    if (failure != 0) {
        goto cleanup;
    }

    failure = posix_spawn_file_actions_adddup2(
        &actions,
        output[1],
        STDOUT_FILENO
    );

    if (failure != 0) {
        goto cleanup;
    }

    failure = posix_spawn_file_actions_adddup2(
        &actions,
        error_output[1],
        STDERR_FILENO
    );

    if (failure != 0) {
        goto cleanup;
    }

    const int descriptors[] = {
        input[0],
        input[1],
        output[0],
        output[1],
        error_output[0],
        error_output[1]
    };

    for (size_t index = 0;
         index < sizeof(descriptors) /
                 sizeof(descriptors[0]);
         ++index) {

        failure =
            posix_spawn_file_actions_addclose(
                &actions,
                descriptors[index]
            );

        if (failure != 0) {
            goto cleanup;
        }
    }

    sigset_t empty;
    sigset_t defaults;

    sigemptyset(&empty);
    sigemptyset(&defaults);

    sigaddset(&defaults, SIGPIPE);
    sigaddset(&defaults, SIGINT);
    sigaddset(&defaults, SIGTERM);
    sigaddset(&defaults, SIGHUP);
    sigaddset(&defaults, SIGQUIT);

    failure = posix_spawnattr_setsigmask(
        &attributes,
        &empty
    );

    if (failure != 0) {
        goto cleanup;
    }

    failure = posix_spawnattr_setsigdefault(
        &attributes,
        &defaults
    );

    if (failure != 0) {
        goto cleanup;
    }

    failure = posix_spawnattr_setpgroup(
        &attributes,
        0
    );

    if (failure != 0) {
        goto cleanup;
    }

    short flags =
        POSIX_SPAWN_SETPGROUP |
        POSIX_SPAWN_SETSIGMASK |
        POSIX_SPAWN_SETSIGDEF;

#if defined(POSIX_SPAWN_CLOEXEC_DEFAULT)
    flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif

    failure = posix_spawnattr_setflags(
        &attributes,
        flags
    );

    if (failure != 0) {
        goto cleanup;
    }

    sb_debug_copy_string(
        session->adapter,
        sizeof(session->adapter),
        sb_debug_adapter
    );

    char *arguments[] = {
        session->adapter,
        NULL
    };

    pid_t pid = -1;

    failure = posix_spawn(
        &pid,
        session->adapter,
        &actions,
        &attributes,
        arguments,
        environ
    );

    if (failure != 0) {
        goto cleanup;
    }

    sb_debug_close_fd(&input[0]);
    sb_debug_close_fd(&output[1]);
    sb_debug_close_fd(&error_output[1]);

    session->pid = pid;

    session->input_fd = input[1];
    session->output_fd = output[0];
    session->error_fd = error_output[0];

    session->state =
        SB_DARWIN_DEBUG_STATE_RUNNING;

    session->statistics.started_ns =
        sb_debug_now_ns();

    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);

    sb_debug_success();

    return session->id;

cleanup:

    if (actions_initialized) {
        posix_spawn_file_actions_destroy(&actions);
    }

    if (attributes_initialized) {
        posix_spawnattr_destroy(&attributes);
    }

    sb_debug_close_fd(&input[0]);
    sb_debug_close_fd(&input[1]);

    sb_debug_close_fd(&output[0]);
    sb_debug_close_fd(&output[1]);

    sb_debug_close_fd(&error_output[0]);
    sb_debug_close_fd(&error_output[1]);

    sb_debug_release(session);

    return sb_debug_native_error(
        failure ? failure : EIO
    );
}

/* ============================================================
 * Process supervision
 * ============================================================ */

static int32_t
sb_debug_poll_process(
    ShoebillDarwinDebugSession *session
)
{
    if (!session) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    if (session->state !=
        SB_DARWIN_DEBUG_STATE_RUNNING) {

        return session->state;
    }

    int status = 0;

    pid_t result;

    do {
        result = waitpid(
            session->pid,
            &status,
            WNOHANG
        );

    } while (result < 0 && errno == EINTR);

    if (result == 0) {
        return SB_DARWIN_DEBUG_STATE_RUNNING;
    }

    if (result < 0) {
        int error = errno;

        if (error == ECHILD) {
            session->state =
                SB_DARWIN_DEBUG_STATE_FAILED;

            session->pid = -1;

            sb_debug_close_fd(
                &session->input_fd
            );
        }

        return sb_debug_native_error(error);
    }

    if (WIFEXITED(status)) {
        session->state =
            SB_DARWIN_DEBUG_STATE_EXITED;

        session->exit_code =
            WEXITSTATUS(status);

    } else if (WIFSIGNALED(status)) {
        session->state =
            SB_DARWIN_DEBUG_STATE_SIGNALED;

        session->termination_signal =
            WTERMSIG(status);

        session->exit_code =
            128 + session->termination_signal;
    }

    session->statistics.finished_ns =
        sb_debug_now_ns();

    sb_debug_close_fd(&session->input_fd);

    return session->state;
}

int32_t
shoebill_darwin_debugger_session_state(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    return sb_debug_poll_process(session);
}

bool
shoebill_darwin_debugger_session_running(
    int32_t id
)
{
    return
        shoebill_darwin_debugger_session_state(id) ==
        SB_DARWIN_DEBUG_STATE_RUNNING;
}

int64_t
shoebill_darwin_debugger_session_pid(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    return session
        ? (int64_t)session->pid
        : -1;
}

int32_t
shoebill_darwin_debugger_session_exit_code(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return -1;
    }

    sb_debug_poll_process(session);

    return session->exit_code;
}

/* ============================================================
 * DAP framing
 *
 * Content-Length: <length>\r\n\r\n
 * <JSON payload>
 * ============================================================ */

static bool
sb_debug_ascii_equal(
    const uint8_t *source,
    const char *expected,
    size_t length
)
{
    for (size_t index = 0;
         index < length;
         ++index) {

        uint8_t left = source[index];
        uint8_t right =
            (uint8_t)expected[index];

        if (left >= 'A' && left <= 'Z') {
            left += 'a' - 'A';
        }

        if (right >= 'A' && right <= 'Z') {
            right += 'a' - 'A';
        }

        if (left != right) {
            return false;
        }
    }

    return true;
}

static int32_t
sb_debug_parse_header(
    const uint8_t *data,
    size_t length,
    size_t *header_length,
    size_t *content_length
)
{
    if (!header_length || !content_length) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    size_t boundary = 0;

    for (size_t index = 0;
         index + 3 < length;
         ++index) {

        if (data[index] == '\r' &&
            data[index + 1] == '\n' &&
            data[index + 2] == '\r' &&
            data[index + 3] == '\n') {

            boundary = index + 4;
            break;
        }
    }

    if (boundary == 0) {
        return length >=
                   SB_DARWIN_DEBUGGER_MAX_HEADER
            ? SB_DARWIN_DEBUG_PROTOCOL
            : SB_DARWIN_DEBUG_WOULD_BLOCK;
    }

    if (boundary >
        SB_DARWIN_DEBUGGER_MAX_HEADER) {
        return SB_DARWIN_DEBUG_PROTOCOL;
    }

    bool found = false;
    size_t value = 0;

    size_t position = 0;

    while (position + 1 < boundary) {
        size_t end = position;

        while (end + 1 < boundary &&
               !(data[end] == '\r' &&
                 data[end + 1] == '\n')) {
            ++end;
        }

        if (end == position) {
            break;
        }

        static const char field[] =
            "Content-Length:";

        const size_t field_length =
            sizeof(field) - 1;

        if (end - position >= field_length &&
            sb_debug_ascii_equal(
                data + position,
                field,
                field_length
            )) {

            if (found) {
                return SB_DARWIN_DEBUG_PROTOCOL;
            }

            size_t cursor =
                position + field_length;

            while (cursor < end &&
                   (data[cursor] == ' ' ||
                    data[cursor] == '\t')) {
                ++cursor;
            }

            bool digits = false;

            while (cursor < end &&
                   data[cursor] >= '0' &&
                   data[cursor] <= '9') {

                size_t digit =
                    data[cursor] - '0';

                if (value >
                    (SB_DARWIN_DEBUGGER_MAX_MESSAGE -
                     digit) / 10) {

                    return SB_DARWIN_DEBUG_OVERFLOW;
                }

                value = value * 10 + digit;

                digits = true;
                ++cursor;
            }

            while (cursor < end &&
                   (data[cursor] == ' ' ||
                    data[cursor] == '\t')) {
                ++cursor;
            }

            if (!digits ||
                cursor != end ||
                value == 0) {

                return SB_DARWIN_DEBUG_PROTOCOL;
            }

            found = true;
        }

        position = end + 2;
    }

    if (!found) {
        return SB_DARWIN_DEBUG_PROTOCOL;
    }

    *header_length = boundary;
    *content_length = value;

    return SB_DARWIN_DEBUG_OK;
}

/* ============================================================
 * Outgoing DAP messages
 * ============================================================ */

int32_t
shoebill_darwin_debugger_send_message(
    int32_t id,
    const uint8_t *json,
    uint64_t length
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (!json ||
        length == 0 ||
        length > SB_DARWIN_DEBUGGER_MAX_MESSAGE) {

        return SB_DARWIN_DEBUG_INVALID;
    }

    if (session->input_fd < 0) {
        return SB_DARWIN_DEBUG_CLOSED;
    }

    char header[128];

    int header_length = snprintf(
        header,
        sizeof(header),
        "Content-Length: %llu\r\n\r\n",
        (unsigned long long)length
    );

    if (header_length <= 0 ||
        (size_t)header_length >= sizeof(header)) {

        return SB_DARWIN_DEBUG_OVERFLOW;
    }

    size_t required =
        (size_t)header_length +
        (size_t)length;

    if (required >
        SB_DARWIN_DEBUGGER_MAX_BUFFER -
        session->input.length) {

        return SB_DARWIN_DEBUG_WOULD_BLOCK;
    }

    if (!sb_debug_buffer_reserve(
            &session->input,
            session->input.length + required
        )) {

        return SB_DARWIN_DEBUG_NO_MEMORY;
    }

    sb_debug_buffer_append(
        &session->input,
        (const uint8_t *)header,
        (size_t)header_length
    );

    sb_debug_buffer_append(
        &session->input,
        json,
        (size_t)length
    );

    ++session->statistics.messages_sent;

    return SB_DARWIN_DEBUG_OK;
}

int32_t
shoebill_darwin_debugger_send_json(
    int32_t id,
    const char *json
)
{
    if (!json) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    return shoebill_darwin_debugger_send_message(
        id,
        (const uint8_t *)json,
        strlen(json)
    );
}

/* ============================================================
 * Flush outgoing messages
 * ============================================================ */

int64_t
shoebill_darwin_debugger_flush(int32_t id)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (session->input_fd < 0) {
        return SB_DARWIN_DEBUG_CLOSED;
    }

    if (session->input.length == 0) {
        return 0;
    }

    ssize_t count;

    do {
        count = write(
            session->input_fd,
            session->input.data,
            session->input.length
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {
            return 0;
        }

        int error = errno;

        if (error == EPIPE) {
            sb_debug_close_fd(
                &session->input_fd
            );
        }

        return sb_debug_native_error(error);
    }

    sb_debug_buffer_consume(
        &session->input,
        (size_t)count
    );

    session->statistics.bytes_sent +=
        (uint64_t)count;

    ++session->statistics.write_operations;

    return (int64_t)count;
}

/* ============================================================
 * Receive adapter output
 * ============================================================ */

int64_t
shoebill_darwin_debugger_receive(int32_t id)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (session->output_eof) {
        return 0;
    }

    if (session->output_fd < 0) {
        return SB_DARWIN_DEBUG_CLOSED;
    }

    if (session->protocol_failed) {
        return SB_DARWIN_DEBUG_PROTOCOL;
    }

    size_t available =
        SB_DARWIN_DEBUGGER_MAX_BUFFER -
        session->output.length;

    if (available == 0) {
        return SB_DARWIN_DEBUG_WOULD_BLOCK;
    }

    size_t requested =
        available > 65536
            ? 65536
            : available;

    if (!sb_debug_buffer_reserve(
            &session->output,
            session->output.length + requested
        )) {

        return SB_DARWIN_DEBUG_NO_MEMORY;
    }

    ssize_t count;

    do {
        count = read(
            session->output_fd,
            session->output.data +
                session->output.length,
            requested
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {
            return 0;
        }

        return sb_debug_native_error(errno);
    }

    if (count == 0) {
        session->output_eof = true;

        sb_debug_close_fd(
            &session->output_fd
        );

        return 0;
    }

    session->output.length +=
        (size_t)count;

    session->statistics.bytes_received +=
        (uint64_t)count;

    ++session->statistics.read_operations;

    return (int64_t)count;
}

/* ============================================================
 * Incoming DAP messages
 * ============================================================ */

static int32_t
sb_debug_next_message(
    ShoebillDarwinDebugSession *session,
    size_t *header_length,
    size_t *content_length
)
{
    if (session->protocol_failed) {
        return SB_DARWIN_DEBUG_PROTOCOL;
    }

    if (session->output.length == 0 &&
        session->output_eof) {
        return SB_DARWIN_DEBUG_EOF;
    }

    int32_t status = sb_debug_parse_header(
        session->output.data,
        session->output.length,
        header_length,
        content_length
    );

    if (status == SB_DARWIN_DEBUG_OK &&
        session->output.length <
            *header_length + *content_length) {

        status = SB_DARWIN_DEBUG_WOULD_BLOCK;
    }

    if (status == SB_DARWIN_DEBUG_WOULD_BLOCK &&
        session->output_eof) {

        status = SB_DARWIN_DEBUG_PROTOCOL;
    }

    if (status == SB_DARWIN_DEBUG_PROTOCOL ||
        status == SB_DARWIN_DEBUG_OVERFLOW) {

        session->protocol_failed = true;

        ++session->statistics.protocol_errors;
    }

    return status;
}

int64_t
shoebill_darwin_debugger_message_length(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    size_t header_length = 0;
    size_t content_length = 0;

    int32_t status = sb_debug_next_message(
        session,
        &header_length,
        &content_length
    );

    if (status == SB_DARWIN_DEBUG_EOF) {
        return 0;
    }

    if (status != SB_DARWIN_DEBUG_OK) {
        return status;
    }

    return (int64_t)content_length;
}

bool
shoebill_darwin_debugger_has_message(
    int32_t id
)
{
    return
        shoebill_darwin_debugger_message_length(id) >
        0;
}

int64_t
shoebill_darwin_debugger_read_message(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    size_t header_length = 0;
    size_t content_length = 0;

    int32_t status = sb_debug_next_message(
        session,
        &header_length,
        &content_length
    );

    if (status == SB_DARWIN_DEBUG_EOF) {
        return 0;
    }

    if (status != SB_DARWIN_DEBUG_OK) {
        return status;
    }

    if (!destination && capacity == 0) {
        return (int64_t)content_length;
    }

    if (!destination ||
        capacity <= content_length) {

        return SB_DARWIN_DEBUG_OVERFLOW;
    }

    memcpy(
        destination,
        session->output.data + header_length,
        content_length
    );

    destination[content_length] = '\0';

    sb_debug_buffer_consume(
        &session->output,
        header_length + content_length
    );

    ++session->statistics.messages_received;

    return (int64_t)content_length;
}

/* ============================================================
 * Adapter stderr
 * ============================================================ */

int64_t
shoebill_darwin_debugger_read_error(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (!destination ||
        capacity == 0 ||
        capacity > SSIZE_MAX) {

        return SB_DARWIN_DEBUG_INVALID;
    }

    if (session->error_eof) {
        return 0;
    }

    if (session->error_fd < 0) {
        return SB_DARWIN_DEBUG_CLOSED;
    }

    ssize_t count;

    do {
        count = read(
            session->error_fd,
            destination,
            (size_t)capacity
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {
            return 0;
        }

        return sb_debug_native_error(errno);
    }

    if (count == 0) {
        session->error_eof = true;

        sb_debug_close_fd(
            &session->error_fd
        );

        return 0;
    }

    session->statistics.error_bytes_received +=
        (uint64_t)count;

    return (int64_t)count;
}

/* ============================================================
 * Event polling
 * ============================================================ */

int32_t
shoebill_darwin_debugger_poll(
    int32_t id,
    int32_t timeout_ms
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (timeout_ms < -1) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    int32_t state =
        sb_debug_poll_process(session);

    if (state < 0) {
        return state;
    }

    struct pollfd descriptors[3] = {
        {
            .fd = session->output_fd,
            .events = POLLIN,
            .revents = 0
        },
        {
            .fd = session->error_fd,
            .events = POLLIN,
            .revents = 0
        },
        {
            .fd = session->input.length > 0
                ? session->input_fd
                : -1,
            .events = POLLOUT,
            .revents = 0
        }
    };

    if (state != SB_DARWIN_DEBUG_STATE_RUNNING) {
        timeout_ms = 0;
    }

    int result = poll(
        descriptors,
        3,
        timeout_ms
    );

    if (result < 0) {
        if (errno == EINTR) {
            return 0;
        }

        return sb_debug_native_error(errno);
    }

    int32_t events = 0;

    if (descriptors[0].revents &
        (POLLIN | POLLHUP)) {

        int64_t received =
            shoebill_darwin_debugger_receive(id);

        if (received > 0) {
            events |=
                SB_DARWIN_DEBUG_EVENT_OUTPUT;

        } else if (received < 0 &&
                   received !=
                       SB_DARWIN_DEBUG_WOULD_BLOCK) {

            return (int32_t)received;
        }
    }

    if (descriptors[1].revents &
        (POLLIN | POLLHUP)) {

        events |= SB_DARWIN_DEBUG_EVENT_ERROR;
    }

    if (descriptors[2].revents & POLLOUT) {
        int64_t written =
            shoebill_darwin_debugger_flush(id);

        if (written < 0) {
            return (int32_t)written;
        }

        events |=
            SB_DARWIN_DEBUG_EVENT_WRITABLE;
    }

    for (size_t index = 0;
         index < 3;
         ++index) {

        if (descriptors[index].revents &
            (POLLHUP | POLLERR | POLLNVAL)) {

            events |=
                SB_DARWIN_DEBUG_EVENT_HANGUP;
        }
    }

    state = sb_debug_poll_process(session);

    if (state < 0) {
        return state;
    }

    if (state != SB_DARWIN_DEBUG_STATE_RUNNING) {
        events |= SB_DARWIN_DEBUG_EVENT_EXITED;
    }

    if (shoebill_darwin_debugger_has_message(id)) {
        events |= SB_DARWIN_DEBUG_EVENT_OUTPUT;
    }

    return events;
}

/* ============================================================
 * Session information
 * ============================================================ */

uint64_t
shoebill_darwin_debugger_pending_input(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    return session
        ? session->input.length
        : 0;
}

uint64_t
shoebill_darwin_debugger_pending_output(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    return session
        ? session->output.length
        : 0;
}

int32_t
shoebill_darwin_debugger_information(
    int32_t id,
    ShoebillDarwinDebugInformation *output
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (!output) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    sb_debug_poll_process(session);

    memset(
        output,
        0,
        sizeof(*output)
    );

    output->id = session->id;
    output->state = session->state;
    output->pid = session->pid;

    output->exit_code = session->exit_code;

    output->termination_signal =
        session->termination_signal;

    output->pending_input =
        session->input.length;

    output->pending_output =
        session->output.length;

    output->bytes_sent =
        session->statistics.bytes_sent;

    output->bytes_received =
        session->statistics.bytes_received;

    output->messages_sent =
        session->statistics.messages_sent;

    output->messages_received =
        session->statistics.messages_received;

    output->running =
        session->state ==
        SB_DARWIN_DEBUG_STATE_RUNNING;

    output->output_eof =
        session->output_eof;

    output->protocol_failed =
        session->protocol_failed;

    return SB_DARWIN_DEBUG_OK;
}

int32_t
shoebill_darwin_debugger_statistics(
    int32_t id,
    ShoebillDarwinDebugStatistics *output
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (!output) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    *output = session->statistics;

    return SB_DARWIN_DEBUG_OK;
}

/* ============================================================
 * Session waiting
 * ============================================================ */

int32_t
shoebill_darwin_debugger_wait(
    int32_t id,
    int32_t timeout_ms
)
{
    if (timeout_ms < -1) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    int64_t started = sb_debug_now_ns();

    if (started < 0 && timeout_ms >= 0) {
        return SB_DARWIN_DEBUG_ERROR;
    }

    for (;;) {
        int32_t state =
            sb_debug_poll_process(session);

        if (state < 0) {
            return state;
        }

        if (state !=
            SB_DARWIN_DEBUG_STATE_RUNNING) {

            return SB_DARWIN_DEBUG_OK;
        }

        if (timeout_ms >= 0) {
            int64_t now = sb_debug_now_ns();

            if (now < started) {
                return SB_DARWIN_DEBUG_ERROR;
            }

            if ((now - started) / 1000000 >=
                timeout_ms) {

                return SB_DARWIN_DEBUG_TIMEOUT;
            }
        }

        sb_debug_sleep_ms(2);
    }
}

/* ============================================================
 * Adapter termination
 * ============================================================ */

int32_t
shoebill_darwin_debugger_close_input(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (session->input.length != 0) {
        return SB_DARWIN_DEBUG_BUSY;
    }

    sb_debug_close_fd(&session->input_fd);

    return SB_DARWIN_DEBUG_OK;
}

int32_t
shoebill_darwin_debugger_terminate(
    int32_t id,
    int32_t grace_period_ms
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    if (grace_period_ms < 0) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    int32_t state =
        sb_debug_poll_process(session);

    if (state < 0) {
        return state;
    }

    if (state != SB_DARWIN_DEBUG_STATE_RUNNING) {
        return SB_DARWIN_DEBUG_OK;
    }

    sb_debug_close_fd(&session->input_fd);

    if (session->pid <= 1) {
        return SB_DARWIN_DEBUG_INVALID;
    }

    if (kill(session->pid, SIGTERM) != 0 &&
        errno != ESRCH) {

        return sb_debug_native_error(errno);
    }

    int32_t status =
        shoebill_darwin_debugger_wait(
            id,
            grace_period_ms
        );

    if (status == SB_DARWIN_DEBUG_OK) {
        return status;
    }

    if (status != SB_DARWIN_DEBUG_TIMEOUT) {
        return status;
    }

    if (kill(session->pid, SIGKILL) != 0 &&
        errno != ESRCH) {

        return sb_debug_native_error(errno);
    }

    return shoebill_darwin_debugger_wait(
        id,
        SB_DARWIN_DEBUGGER_DEFAULT_TIMEOUT
    );
}

int32_t
shoebill_darwin_debugger_session_destroy(
    int32_t id
)
{
    ShoebillDarwinDebugSession *session =
        sb_debug_find(id);

    if (!session) {
        return SB_DARWIN_DEBUG_NOT_FOUND;
    }

    sb_debug_poll_process(session);

    if (session->state ==
        SB_DARWIN_DEBUG_STATE_RUNNING) {

        return SB_DARWIN_DEBUG_BUSY;
    }

    sb_debug_release(session);

    return SB_DARWIN_DEBUG_OK;
}

int32_t
shoebill_darwin_debugger_session_close(
    int32_t id
)
{
    int32_t status =
        shoebill_darwin_debugger_terminate(
            id,
            500
        );

    if (status != SB_DARWIN_DEBUG_OK) {
        return status;
    }

    return
        shoebill_darwin_debugger_session_destroy(
            id
        );
}

/* ============================================================
 * Registry information
 * ============================================================ */

uint32_t
shoebill_darwin_debugger_session_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        if (sb_debug_sessions[index].allocated) {
            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_darwin_debugger_session_capacity(void)
{
    return SB_DARWIN_DEBUGGER_MAX_SESSIONS;
}

uint32_t
shoebill_darwin_debugger_running_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        ShoebillDarwinDebugSession *session =
            &sb_debug_sessions[index];

        if (session->allocated &&
            sb_debug_poll_process(session) ==
                SB_DARWIN_DEBUG_STATE_RUNNING) {

            ++count;
        }
    }

    return count;
}

int32_t
shoebill_darwin_debugger_session_at(
    uint32_t position
)
{
    uint32_t current = 0;

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        if (!sb_debug_sessions[index].allocated) {
            continue;
        }

        if (current == position) {
            return sb_debug_sessions[index].id;
        }

        ++current;
    }

    return SB_DARWIN_DEBUG_NOT_FOUND;
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t
shoebill_darwin_debugger_shutdown(void)
{
    int32_t result = SB_DARWIN_DEBUG_OK;

    for (size_t index = 0;
         index < SB_DARWIN_DEBUGGER_MAX_SESSIONS;
         ++index) {

        if (!sb_debug_sessions[index].allocated) {
            continue;
        }

        int32_t status =
            shoebill_darwin_debugger_session_close(
                sb_debug_sessions[index].id
            );

        if (status != SB_DARWIN_DEBUG_OK) {
            result = status;
        }
    }

    if (result == SB_DARWIN_DEBUG_OK) {
        sb_debug_initialized = false;
    }

    return result;
}

/* ============================================================
 * Darwin system information
 * ============================================================ */

int64_t
shoebill_darwin_debugger_os_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    char version[128];

    size_t size = sizeof(version);

    if (sysctlbyname(
            "kern.osproductversion",
            version,
            &size,
            NULL,
            0
        ) != 0) {

        return sb_debug_native_error(errno);
    }

    version[sizeof(version) - 1] = '\0';

    return sb_debug_copy_output(
        version,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_debugger_kernel_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    char version[256];

    size_t size = sizeof(version);

    if (sysctlbyname(
            "kern.osrelease",
            version,
            &size,
            NULL,
            0
        ) != 0) {

        return sb_debug_native_error(errno);
    }

    version[sizeof(version) - 1] = '\0';

    return sb_debug_copy_output(
        version,
        destination,
        capacity
    );
}

uint64_t
shoebill_darwin_debugger_page_size(void)
{
    long size = sysconf(_SC_PAGESIZE);

    return size > 0
        ? (uint64_t)size
        : 0;
}

uint32_t
shoebill_darwin_debugger_pointer_size(void)
{
    return sizeof(void *);
}

uint32_t
shoebill_darwin_debugger_cpu_count(void)
{
    long count = sysconf(
        _SC_NPROCESSORS_ONLN
    );

    if (count <= 0 ||
        (uint64_t)count > UINT32_MAX) {
        return 0;
    }

    return (uint32_t)count;
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_darwin_debugger_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_DARWIN_DEBUG_OK:
            return "OK";

        case SB_DARWIN_DEBUG_EOF:
            return "EOF";

        case SB_DARWIN_DEBUG_ERROR:
            return "ERROR";

        case SB_DARWIN_DEBUG_INVALID:
            return "INVALID";

        case SB_DARWIN_DEBUG_NOT_FOUND:
            return "NOT_FOUND";

        case SB_DARWIN_DEBUG_NO_MEMORY:
            return "NO_MEMORY";

        case SB_DARWIN_DEBUG_BUSY:
            return "BUSY";

        case SB_DARWIN_DEBUG_TIMEOUT:
            return "TIMEOUT";

        case SB_DARWIN_DEBUG_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SB_DARWIN_DEBUG_PERMISSION:
            return "PERMISSION";

        case SB_DARWIN_DEBUG_OVERFLOW:
            return "OVERFLOW";

        case SB_DARWIN_DEBUG_CLOSED:
            return "CLOSED";

        case SB_DARWIN_DEBUG_PROTOCOL:
            return "PROTOCOL";

        case SB_DARWIN_DEBUG_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_DARWIN_DEBUG_LIMIT:
            return "LIMIT";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Backend capabilities
 * ============================================================ */

const char *
shoebill_darwin_debugger_backend(void)
{
    return "Darwin LLDB DAP";
}

const char *
shoebill_darwin_debugger_platform(void)
{
    return "macOS";
}

const char *
shoebill_darwin_debugger_binary_format(void)
{
    return "Mach-O";
}

const char *
shoebill_darwin_debugger_symbol_format(void)
{
    return "DWARF";
}

uint32_t
shoebill_darwin_debugger_abi_version(void)
{
    return SB_DARWIN_DEBUGGER_ABI;
}

uint64_t
shoebill_darwin_debugger_max_message_size(void)
{
    return SB_DARWIN_DEBUGGER_MAX_MESSAGE;
}

uint64_t
shoebill_darwin_debugger_information_size(void)
{
    return sizeof(
        ShoebillDarwinDebugInformation
    );
}

uint64_t
shoebill_darwin_debugger_statistics_size(void)
{
    return sizeof(
        ShoebillDarwinDebugStatistics
    );
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_debug_test_buffer(void)
{
    ShoebillDarwinDebugBuffer buffer = {0};

    const uint8_t data[] = {
        'V', 'i', 't', 't', 'e'
    };

    bool result =
        sb_debug_buffer_append(
            &buffer,
            data,
            sizeof(data)
        ) &&
        buffer.length == 5;

    sb_debug_buffer_consume(&buffer, 2);

    result =
        result &&
        buffer.length == 3 &&
        buffer.data[0] == 't';

    sb_debug_buffer_destroy(&buffer);

    return result;
}

static bool
sb_debug_test_header(void)
{
    static const uint8_t message[] =
        "Content-Length: 2\r\n\r\n{}";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_OK &&
           content == 2 &&
           header + content ==
               sizeof(message) - 1;
}

static bool
sb_debug_test_partial_header(void)
{
    static const uint8_t message[] =
        "Content-Length: 42\r\n";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_WOULD_BLOCK;
}

static bool
sb_debug_test_duplicate_header(void)
{
    static const uint8_t message[] =
        "Content-Length: 2\r\n"
        "Content-Length: 2\r\n\r\n{}";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_PROTOCOL;
}

static bool
sb_debug_test_invalid_length(void)
{
    static const uint8_t message[] =
        "Content-Length: -1\r\n\r\n";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_PROTOCOL;
}

static bool
sb_debug_test_large_message(void)
{
    static const uint8_t message[] =
        "Content-Length: 99999999999\r\n\r\n";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_OVERFLOW;
}

static bool
sb_debug_test_case_insensitive_header(void)
{
    static const uint8_t message[] =
        "content-length: 2\r\n\r\n{}";

    size_t header = 0;
    size_t content = 0;

    return sb_debug_parse_header(
               message,
               sizeof(message) - 1,
               &header,
               &content
           ) == SB_DARWIN_DEBUG_OK &&
           content == 2;
}

static bool
sb_debug_test_architecture(void)
{
    int32_t architecture =
        shoebill_darwin_debugger_host_architecture();

    return architecture ==
               SB_DARWIN_DEBUG_ARCH_ARM64 ||
           architecture ==
               SB_DARWIN_DEBUG_ARCH_X86_64;
}

static bool
sb_debug_test_clock(void)
{
    int64_t first = sb_debug_now_ns();

    sb_debug_sleep_ms(2);

    int64_t second = sb_debug_now_ns();

    return first >= 0 &&
           second >= first;
}

static bool
sb_debug_test_invalid_session(void)
{
    return
        shoebill_darwin_debugger_session_state(-1) ==
        SB_DARWIN_DEBUG_NOT_FOUND;
}

static bool
sb_debug_test_macho(void)
{
    return shoebill_darwin_debugger_is_macho(
        "/bin/sh"
    );
}

static bool
sb_debug_test_page_size(void)
{
    uint64_t size =
        shoebill_darwin_debugger_page_size();

    return size >= 4096 &&
           (size & (size - 1)) == 0;
}

/* ============================================================
 * Test registry
 * ============================================================ */

static bool (*const sb_debug_tests[])(void) = {
    sb_debug_test_buffer,
    sb_debug_test_header,
    sb_debug_test_partial_header,
    sb_debug_test_duplicate_header,
    sb_debug_test_invalid_length,
    sb_debug_test_large_message,
    sb_debug_test_case_insensitive_header,
    sb_debug_test_architecture,
    sb_debug_test_clock,
    sb_debug_test_invalid_session,
    sb_debug_test_macho,
    sb_debug_test_page_size
};

uint32_t
shoebill_darwin_debugger_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_debug_tests) /
        sizeof(sb_debug_tests[0])
    );
}

int32_t
shoebill_darwin_debugger_self_test(void)
{
    int32_t failures = 0;

    for (size_t index = 0;
         index < sizeof(sb_debug_tests) /
                 sizeof(sb_debug_tests[0]);
         ++index) {

        if (!sb_debug_tests[index]()) {
            ++failures;
        }
    }

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_DARWIN_DEBUGGER_TEST_MAIN)

int main(void)
{
    printf(
        "Shoebill Darwin Debugger\n"
        "Backend: %s\n"
        "Architecture: %s\n"
        "ABI: %u\n"
        "Maximum sessions: %u\n"
        "Tests: %u\n",
        shoebill_darwin_debugger_backend(),
        shoebill_darwin_debugger_architecture_name(
            shoebill_darwin_debugger_host_architecture()
        ),
        shoebill_darwin_debugger_abi_version(),
        shoebill_darwin_debugger_session_capacity(),
        shoebill_darwin_debugger_self_test_count()
    );

    printf(
        "LLDB DAP available: %s\n",
        shoebill_darwin_debugger_available()
            ? "yes"
            : "no"
    );

    int32_t failures =
        shoebill_darwin_debugger_self_test();

    printf("Failures: %d\n", failures);

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
