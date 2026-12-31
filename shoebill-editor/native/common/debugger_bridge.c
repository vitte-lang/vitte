// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Debugger Integration Bridge
 *
 * Language: ISO C17
 * Transport: Debug Adapter Protocol (DAP)
 * Backend: POSIX
 * ABI version: 1
 *
 * Copyright (c) Vitte Foundation
 */

#define _POSIX_C_SOURCE 200809L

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
#include <spawn.h>
#include <poll.h>
#include <time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <pthread.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_DEBUGGER_ABI_VERSION 1

#define SHOEBILL_DEBUGGER_MAX_PATH 4096
#define SHOEBILL_DEBUGGER_MAX_ERROR 1024
#define SHOEBILL_DEBUGGER_MAX_HEADER 8192
#define SHOEBILL_DEBUGGER_MAX_ARGUMENTS 128
#define SHOEBILL_DEBUGGER_READ_CHUNK 16384

#define SHOEBILL_DEBUGGER_MAX_MESSAGE \
    (16u * 1024u * 1024u)

#define SHOEBILL_DEBUGGER_MAX_QUEUE \
    (32u * 1024u * 1024u)

#define SHOEBILL_DEBUGGER_MAX_STDERR \
    (4u * 1024u * 1024u)

#define SHOEBILL_DEBUGGER_MAX_MESSAGES 4096
#define SHOEBILL_DEBUGGER_STOP_TIMEOUT_MS 2000

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_OK = 0,
    SHOEBILL_DEBUGGER_ERROR = -1,
    SHOEBILL_DEBUGGER_INVALID = -2,
    SHOEBILL_DEBUGGER_NO_MEMORY = -3,
    SHOEBILL_DEBUGGER_NOT_FOUND = -4,
    SHOEBILL_DEBUGGER_BUSY = -5,
    SHOEBILL_DEBUGGER_OVERFLOW = -6,
    SHOEBILL_DEBUGGER_NOT_READY = -7,
    SHOEBILL_DEBUGGER_TIMEOUT = -8,
    SHOEBILL_DEBUGGER_PROTOCOL_ERROR = -9,
    SHOEBILL_DEBUGGER_DISCONNECTED = -10,
    SHOEBILL_DEBUGGER_UNSUPPORTED = -11,
    SHOEBILL_DEBUGGER_WOULD_BLOCK = -12
};

/* ============================================================
 * Adapter states
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_IDLE = 0,
    SHOEBILL_DEBUGGER_STARTING = 1,
    SHOEBILL_DEBUGGER_RUNNING = 2,
    SHOEBILL_DEBUGGER_STOPPING = 3,
    SHOEBILL_DEBUGGER_EXITED = 4,
    SHOEBILL_DEBUGGER_FAILED = 5
};

/* ============================================================
 * Adapter types
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_ADAPTER_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_ADAPTER_LLDB = 1,
    SHOEBILL_DEBUGGER_ADAPTER_GDB = 2,
    SHOEBILL_DEBUGGER_ADAPTER_CUSTOM = 3
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint8_t *data;
    size_t length;
    size_t capacity;
} ShoebillDebuggerBuffer;

typedef struct ShoebillDebuggerMessage {
    uint8_t *data;
    size_t length;

    struct ShoebillDebuggerMessage *next;
} ShoebillDebuggerMessage;

typedef struct {
    ShoebillDebuggerMessage *first;
    ShoebillDebuggerMessage *last;

    uint32_t count;
    size_t bytes;
} ShoebillDebuggerQueue;

typedef struct {
    uint64_t sessions_started;
    uint64_t sessions_completed;
    uint64_t sessions_failed;

    uint64_t messages_sent;
    uint64_t messages_received;
    uint64_t messages_consumed;

    uint64_t bytes_sent;
    uint64_t bytes_received;
    uint64_t stderr_bytes;
    uint64_t stderr_discarded;

    uint64_t protocol_errors;
    uint64_t transport_errors;
    uint64_t forced_terminations;

    uint64_t started_ns;
    uint64_t completed_ns;
} ShoebillDebuggerStatistics;

typedef struct {
    bool initialized;
    bool child_reaped;
    bool kill_sent;
    bool protocol_failed;

    int32_t state;
    int32_t adapter_type;
    int32_t exit_code;
    int32_t exit_signal;

    pid_t pid;

    int stdin_fd;
    int stdout_fd;
    int stderr_fd;

    uint64_t stop_started_ns;
    uint64_t child_exited_ns;
    uint64_t next_sequence;

    size_t expected_body;
    bool reading_body;

    char executable[SHOEBILL_DEBUGGER_MAX_PATH];

    ShoebillDebuggerBuffer incoming;
    ShoebillDebuggerBuffer outgoing;
    ShoebillDebuggerBuffer stderr_buffer;

    ShoebillDebuggerQueue messages;

    ShoebillDebuggerStatistics statistics;
} ShoebillDebuggerContext;

/* ============================================================
 * Global state
 * ============================================================ */

static ShoebillDebuggerContext debugger_context = {
    .pid = -1,
    .stdin_fd = -1,
    .stdout_fd = -1,
    .stderr_fd = -1,
    .exit_code = -1
};

static _Thread_local int32_t debugger_last_status;

static _Thread_local char debugger_last_error[
    SHOEBILL_DEBUGGER_MAX_ERROR
];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t debugger_error(
    int32_t status,
    const char *message
)
{
    debugger_last_status = status;

    snprintf(
        debugger_last_error,
        sizeof(debugger_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t debugger_system_error(
    const char *operation,
    int error_code
)
{
    debugger_last_status =
        SHOEBILL_DEBUGGER_ERROR;

    snprintf(
        debugger_last_error,
        sizeof(debugger_last_error),
        "%s: %s",
        operation,
        strerror(error_code)
    );

    return debugger_last_status;
}

static int32_t debugger_success(void)
{
    return debugger_error(
        SHOEBILL_DEBUGGER_OK,
        ""
    );
}

int32_t shoebill_debugger_last_status(void)
{
    return debugger_last_status;
}

const char *shoebill_debugger_last_error(void)
{
    return debugger_last_error;
}

int64_t shoebill_debugger_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(debugger_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    memcpy(destination, debugger_last_error, length + 1);

    return (int64_t)length;
}

/* ============================================================
 * Counters
 * ============================================================ */

static void debugger_counter_add(
    uint64_t *counter,
    uint64_t amount
)
{
    if (UINT64_MAX - *counter < amount) {
        *counter = UINT64_MAX;
    } else {
        *counter += amount;
    }
}

/* ============================================================
 * Time management
 * ============================================================ */

static uint64_t debugger_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        return 0;
    }

    return (uint64_t)value.tv_sec *
           UINT64_C(1000000000) +
           (uint64_t)value.tv_nsec;
}

static uint64_t debugger_elapsed_ms(
    uint64_t start,
    uint64_t end
)
{
    if (end < start) {
        return 0;
    }

    return (end - start) / UINT64_C(1000000);
}

/* ============================================================
 * Dynamic buffers
 * ============================================================ */

static void debugger_buffer_destroy(
    ShoebillDebuggerBuffer *buffer
)
{
    free(buffer->data);
    memset(buffer, 0, sizeof(*buffer));
}

static void debugger_buffer_clear(
    ShoebillDebuggerBuffer *buffer
)
{
    buffer->length = 0;
}

static bool debugger_buffer_reserve(
    ShoebillDebuggerBuffer *buffer,
    size_t required,
    size_t limit
)
{
    if (required > limit) {
        return false;
    }

    if (required <= buffer->capacity) {
        return true;
    }

    size_t capacity =
        buffer->capacity > 0
            ? buffer->capacity
            : 4096;

    if (capacity > limit) {
        capacity = limit;
    }

    while (capacity < required) {
        if (capacity > limit / 2) {
            capacity = limit;
        } else {
            capacity *= 2;
        }
    }

    uint8_t *replacement = realloc(
        buffer->data,
        capacity
    );

    if (replacement == NULL) {
        return false;
    }

    buffer->data = replacement;
    buffer->capacity = capacity;

    return true;
}

static bool debugger_buffer_append(
    ShoebillDebuggerBuffer *buffer,
    const uint8_t *data,
    size_t length,
    size_t limit
)
{
    if (length == 0) {
        return true;
    }

    if (data == NULL ||
        buffer->length > limit ||
        length > limit - buffer->length) {

        return false;
    }

    if (!debugger_buffer_reserve(
            buffer,
            buffer->length + length,
            limit
        )) {

        return false;
    }

    memcpy(
        buffer->data + buffer->length,
        data,
        length
    );

    buffer->length += length;

    return true;
}

static void debugger_buffer_consume(
    ShoebillDebuggerBuffer *buffer,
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
 * Message queue
 * ============================================================ */

static void debugger_queue_clear(
    ShoebillDebuggerQueue *queue
)
{
    ShoebillDebuggerMessage *message =
        queue->first;

    while (message != NULL) {
        ShoebillDebuggerMessage *next =
            message->next;

        free(message->data);
        free(message);

        message = next;
    }

    memset(queue, 0, sizeof(*queue));
}

static bool debugger_queue_push(
    ShoebillDebuggerQueue *queue,
    const uint8_t *data,
    size_t length
)
{
    if (length == 0 ||
        length > SHOEBILL_DEBUGGER_MAX_MESSAGE ||
        queue->count >= SHOEBILL_DEBUGGER_MAX_MESSAGES ||
        length > SHOEBILL_DEBUGGER_MAX_QUEUE - queue->bytes) {

        return false;
    }

    ShoebillDebuggerMessage *message =
        calloc(1, sizeof(*message));

    if (message == NULL) {
        return false;
    }

    message->data = malloc(length + 1);

    if (message->data == NULL) {
        free(message);
        return false;
    }

    memcpy(message->data, data, length);

    message->data[length] = 0;
    message->length = length;

    if (queue->last != NULL) {
        queue->last->next = message;
    } else {
        queue->first = message;
    }

    queue->last = message;

    ++queue->count;
    queue->bytes += length;

    return true;
}

static void debugger_queue_pop(
    ShoebillDebuggerQueue *queue
)
{
    ShoebillDebuggerMessage *message =
        queue->first;

    if (message == NULL) {
        return;
    }

    queue->first = message->next;

    if (queue->first == NULL) {
        queue->last = NULL;
    }

    queue->bytes -= message->length;
    --queue->count;

    free(message->data);
    free(message);
}

/* ============================================================
 * Descriptor management
 * ============================================================ */

static void debugger_close_fd(int *descriptor)
{
    if (*descriptor >= 0) {
        close(*descriptor);
        *descriptor = -1;
    }
}

static bool debugger_set_nonblocking(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return false;
    }

    return fcntl(
        descriptor,
        F_SETFL,
        flags | O_NONBLOCK
    ) == 0;
}

static bool debugger_create_pipe(int descriptors[2])
{
    descriptors[0] = -1;
    descriptors[1] = -1;

    if (pipe(descriptors) != 0) {
        return false;
    }

    for (int index = 0; index < 2; ++index) {
        if (descriptors[index] <= STDERR_FILENO) {
            int replacement = fcntl(
                descriptors[index],
                F_DUPFD_CLOEXEC,
                3
            );

            if (replacement < 0) {
                goto failure;
            }

            close(descriptors[index]);
            descriptors[index] = replacement;
        }

        int flags = fcntl(
            descriptors[index],
            F_GETFD
        );

        if (flags < 0 ||
            fcntl(
                descriptors[index],
                F_SETFD,
                flags | FD_CLOEXEC
            ) < 0) {

            goto failure;
        }
    }

    return true;

failure:
    {
        int saved = errno;

        debugger_close_fd(&descriptors[0]);
        debugger_close_fd(&descriptors[1]);

        errno = saved;
    }

    return false;
}

/*
 * Prevent SIGPIPE from terminating the IDE if the
 * adapter closes its input pipe.
 *
 * The signal mask is changed only for the calling thread.
 */

static ssize_t debugger_safe_write(
    int descriptor,
    const void *data,
    size_t length
)
{
    sigset_t blocked;
    sigset_t previous;
    sigset_t pending;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGPIPE);

    int result = pthread_sigmask(
        SIG_BLOCK,
        &blocked,
        &previous
    );

    if (result != 0) {
        errno = result;
        return -1;
    }

    if (sigpending(&pending) != 0) {
        int saved = errno;

        pthread_sigmask(
            SIG_SETMASK,
            &previous,
            NULL
        );

        errno = saved;
        return -1;
    }

    bool already_pending =
        sigismember(&pending, SIGPIPE) == 1;

    ssize_t written = write(
        descriptor,
        data,
        length
    );

    int saved = errno;

    if (written < 0 &&
        saved == EPIPE &&
        !already_pending) {

        if (sigpending(&pending) == 0 &&
            sigismember(&pending, SIGPIPE) == 1) {

            int received_signal = 0;

            sigwait(
                &blocked,
                &received_signal
            );
        }
    }

    pthread_sigmask(
        SIG_SETMASK,
        &previous,
        NULL
    );

    errno = saved;

    return written;
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static bool debugger_is_executable(const char *path)
{
    struct stat information;

    return path != NULL &&
           path[0] != '\0' &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;
}

static bool debugger_copy_path(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (source == NULL ||
        destination == NULL ||
        strlen(source) >= capacity) {

        return false;
    }

    memcpy(destination, source, strlen(source) + 1);

    return true;
}

static bool debugger_find_in_path(
    const char *name,
    char *destination,
    size_t capacity
)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    if (strchr(name, '/') != NULL) {
        return debugger_is_executable(name) &&
               debugger_copy_path(
                   destination,
                   capacity,
                   name
               );
    }

    const char *path = getenv("PATH");

    if (path == NULL) {
        path = "/usr/local/bin:/usr/bin:/bin";
    }

    const char *position = path;

    while (*position != '\0') {
        const char *separator =
            strchr(position, ':');

        size_t length = separator != NULL
            ? (size_t)(separator - position)
            : strlen(position);

        if (length > 0 &&
            length < SHOEBILL_DEBUGGER_MAX_PATH) {

            char candidate[SHOEBILL_DEBUGGER_MAX_PATH];

            int written = snprintf(
                candidate,
                sizeof(candidate),
                "%.*s/%s",
                (int)length,
                position,
                name
            );

            if (written > 0 &&
                (size_t)written < sizeof(candidate) &&
                debugger_is_executable(candidate)) {

                return debugger_copy_path(
                    destination,
                    capacity,
                    candidate
                );
            }
        }

        if (separator == NULL) {
            break;
        }

        position = separator + 1;
    }

    return false;
}

static bool debugger_discover_lldb(
    char *destination,
    size_t capacity
)
{
    static const char *const candidates[] = {
        "/usr/bin/lldb-dap",
        "/usr/local/bin/lldb-dap",
        "/opt/local/bin/lldb-dap",
        "/opt/homebrew/bin/lldb-dap",
        "/opt/homebrew/opt/llvm/bin/lldb-dap",
        "/Library/Developer/CommandLineTools/usr/bin/lldb-dap",
        "/Applications/Xcode.app/Contents/Developer/Toolchains/"
            "XcodeDefault.xctoolchain/usr/bin/lldb-dap",
        "/usr/bin/lldb-vscode",
        "/usr/local/bin/lldb-vscode"
    };

    size_t count =
        sizeof(candidates) / sizeof(candidates[0]);

    for (size_t index = 0; index < count; ++index) {
        if (debugger_is_executable(candidates[index])) {
            return debugger_copy_path(
                destination,
                capacity,
                candidates[index]
            );
        }
    }

    if (debugger_find_in_path(
            "lldb-dap",
            destination,
            capacity
        ) ||
        debugger_find_in_path(
            "lldb-vscode",
            destination,
            capacity
        )) {

        return true;
    }

    /*
     * Linux distributions frequently install
     * version-suffixed LLVM executables.
     */

    for (int version = 30; version >= 14; --version) {
        char name[64];

        snprintf(
            name,
            sizeof(name),
            "lldb-dap-%d",
            version
        );

        if (debugger_find_in_path(
                name,
                destination,
                capacity
            )) {

            return true;
        }

        snprintf(
            name,
            sizeof(name),
            "lldb-vscode-%d",
            version
        );

        if (debugger_find_in_path(
                name,
                destination,
                capacity
            )) {

            return true;
        }
    }

    return false;
}

bool shoebill_debugger_has_lldb(void)
{
    char path[SHOEBILL_DEBUGGER_MAX_PATH];

    return debugger_find_in_path(
        "lldb",
        path,
        sizeof(path)
    );
}

bool shoebill_debugger_has_lldb_dap(void)
{
    char path[SHOEBILL_DEBUGGER_MAX_PATH];

    return debugger_discover_lldb(
        path,
        sizeof(path)
    );
}

bool shoebill_debugger_has_gdb(void)
{
    char path[SHOEBILL_DEBUGGER_MAX_PATH];

    return debugger_find_in_path(
        "gdb",
        path,
        sizeof(path)
    );
}

/* ============================================================
 * Lifecycle
 * ============================================================ */

static bool debugger_active(void)
{
    return debugger_context.state ==
               SHOEBILL_DEBUGGER_STARTING ||
           debugger_context.state ==
               SHOEBILL_DEBUGGER_RUNNING ||
           debugger_context.state ==
               SHOEBILL_DEBUGGER_STOPPING;
}

int32_t shoebill_debugger_init(void)
{
    if (debugger_context.initialized) {
        return debugger_success();
    }

    memset(
        &debugger_context,
        0,
        sizeof(debugger_context)
    );

    debugger_context.pid = -1;
    debugger_context.stdin_fd = -1;
    debugger_context.stdout_fd = -1;
    debugger_context.stderr_fd = -1;
    debugger_context.exit_code = -1;

    debugger_context.next_sequence = 1;
    debugger_context.initialized = true;
    debugger_context.state = SHOEBILL_DEBUGGER_IDLE;

    if (debugger_discover_lldb(
            debugger_context.executable,
            sizeof(debugger_context.executable)
        )) {

        debugger_context.adapter_type =
            SHOEBILL_DEBUGGER_ADAPTER_LLDB;
    }

    return debugger_success();
}

bool shoebill_debugger_is_initialized(void)
{
    return debugger_context.initialized;
}

bool shoebill_debugger_is_available(void)
{
    return debugger_context.initialized &&
           debugger_is_executable(
               debugger_context.executable
           );
}

int32_t shoebill_debugger_discover(void)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_active()) {
        return SHOEBILL_DEBUGGER_BUSY;
    }

    if (!debugger_discover_lldb(
            debugger_context.executable,
            sizeof(debugger_context.executable)
        )) {

        debugger_context.executable[0] = '\0';

        debugger_context.adapter_type =
            SHOEBILL_DEBUGGER_ADAPTER_UNKNOWN;

        return debugger_error(
            SHOEBILL_DEBUGGER_NOT_FOUND,
            "LLDB DAP adapter not found"
        );
    }

    debugger_context.adapter_type =
        SHOEBILL_DEBUGGER_ADAPTER_LLDB;

    return debugger_success();
}

int32_t shoebill_debugger_set_adapter(
    const char *executable,
    int32_t adapter_type
)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_active()) {
        return SHOEBILL_DEBUGGER_BUSY;
    }

    if (adapter_type < SHOEBILL_DEBUGGER_ADAPTER_LLDB ||
        adapter_type > SHOEBILL_DEBUGGER_ADAPTER_CUSTOM) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char resolved[SHOEBILL_DEBUGGER_MAX_PATH];

    if (!debugger_find_in_path(
            executable,
            resolved,
            sizeof(resolved)
        )) {

        return debugger_error(
            SHOEBILL_DEBUGGER_NOT_FOUND,
            "Debugger adapter not found"
        );
    }

    debugger_copy_path(
        debugger_context.executable,
        sizeof(debugger_context.executable),
        resolved
    );

    debugger_context.adapter_type = adapter_type;

    return debugger_success();
}

int32_t shoebill_debugger_set_adapter_bytes(
    const uint8_t *data,
    uint64_t length,
    int32_t adapter_type
)
{
    if (data == NULL ||
        length == 0 ||
        length >= SHOEBILL_DEBUGGER_MAX_PATH ||
        memchr(data, 0, (size_t)length) != NULL) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char path[SHOEBILL_DEBUGGER_MAX_PATH];

    memcpy(path, data, (size_t)length);
    path[length] = '\0';

    return shoebill_debugger_set_adapter(
        path,
        adapter_type
    );
}

int64_t shoebill_debugger_get_adapter(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length =
        strlen(debugger_context.executable);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    memcpy(
        destination,
        debugger_context.executable,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Session preparation
 * ============================================================ */

static void debugger_prepare_session(void)
{
    debugger_close_fd(&debugger_context.stdin_fd);
    debugger_close_fd(&debugger_context.stdout_fd);
    debugger_close_fd(&debugger_context.stderr_fd);

    debugger_buffer_clear(&debugger_context.incoming);
    debugger_buffer_clear(&debugger_context.outgoing);
    debugger_buffer_clear(&debugger_context.stderr_buffer);

    debugger_queue_clear(&debugger_context.messages);

    debugger_context.pid = -1;
    debugger_context.exit_code = -1;
    debugger_context.exit_signal = 0;

    debugger_context.child_reaped = false;
    debugger_context.kill_sent = false;
    debugger_context.protocol_failed = false;

    debugger_context.expected_body = 0;
    debugger_context.reading_body = false;

    debugger_context.stop_started_ns = 0;
    debugger_context.child_exited_ns = 0;
    debugger_context.next_sequence = 1;

    debugger_context.statistics.started_ns = 0;
    debugger_context.statistics.completed_ns = 0;
}

/* ============================================================
 * Adapter process creation
 * ============================================================ */

int32_t shoebill_debugger_start_with_arguments(
    const char *const *arguments,
    uint32_t argument_count
)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_active()) {
        return SHOEBILL_DEBUGGER_BUSY;
    }

    if (argument_count > SHOEBILL_DEBUGGER_MAX_ARGUMENTS ||
        (argument_count > 0 && arguments == NULL)) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    if (!shoebill_debugger_is_available()) {
        int32_t result =
            shoebill_debugger_discover();

        if (result != SHOEBILL_DEBUGGER_OK) {
            return result;
        }
    }

    char *argv[SHOEBILL_DEBUGGER_MAX_ARGUMENTS + 2];

    argv[0] = debugger_context.executable;

    for (uint32_t index = 0;
         index < argument_count;
         ++index) {

        if (arguments[index] == NULL) {
            return SHOEBILL_DEBUGGER_INVALID;
        }

        argv[index + 1] = (char *)arguments[index];
    }

    argv[argument_count + 1] = NULL;

    debugger_prepare_session();

    debugger_context.state =
        SHOEBILL_DEBUGGER_STARTING;

    int input_pipe[2] = {-1, -1};
    int output_pipe[2] = {-1, -1};
    int error_pipe[2] = {-1, -1};

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    bool actions_ready = false;
    bool attributes_ready = false;

    int result = 0;

    if (!debugger_create_pipe(input_pipe) ||
        !debugger_create_pipe(output_pipe) ||
        !debugger_create_pipe(error_pipe)) {

        result = errno;
        goto failure;
    }

    if (!debugger_set_nonblocking(input_pipe[1]) ||
        !debugger_set_nonblocking(output_pipe[0]) ||
        !debugger_set_nonblocking(error_pipe[0])) {

        result = errno;
        goto failure;
    }

    result = posix_spawn_file_actions_init(&actions);

    if (result != 0) {
        goto failure;
    }

    actions_ready = true;

    result = posix_spawnattr_init(&attributes);

    if (result != 0) {
        goto failure;
    }

    attributes_ready = true;

    result = posix_spawn_file_actions_adddup2(
        &actions,
        input_pipe[0],
        STDIN_FILENO
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_adddup2(
        &actions,
        output_pipe[1],
        STDOUT_FILENO
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_adddup2(
        &actions,
        error_pipe[1],
        STDERR_FILENO
    );

    if (result != 0) {
        goto failure;
    }

    int descriptors[] = {
        input_pipe[0],
        input_pipe[1],
        output_pipe[0],
        output_pipe[1],
        error_pipe[0],
        error_pipe[1]
    };

    for (size_t index = 0;
         index < sizeof(descriptors) / sizeof(descriptors[0]);
         ++index) {

        result = posix_spawn_file_actions_addclose(
            &actions,
            descriptors[index]
        );

        if (result != 0) {
            goto failure;
        }
    }

    result = posix_spawnattr_setpgroup(
        &attributes,
        0
    );

    if (result != 0) {
        goto failure;
    }

    sigset_t mask;
    sigset_t defaults;

    sigemptyset(&mask);
    sigemptyset(&defaults);

    sigaddset(&defaults, SIGPIPE);
    sigaddset(&defaults, SIGINT);
    sigaddset(&defaults, SIGTERM);
    sigaddset(&defaults, SIGQUIT);

    result = posix_spawnattr_setsigmask(
        &attributes,
        &mask
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawnattr_setsigdefault(
        &attributes,
        &defaults
    );

    if (result != 0) {
        goto failure;
    }

    short flags =
        POSIX_SPAWN_SETPGROUP |
        POSIX_SPAWN_SETSIGMASK |
        POSIX_SPAWN_SETSIGDEF;

    result = posix_spawnattr_setflags(
        &attributes,
        flags
    );

    if (result != 0) {
        goto failure;
    }

    pid_t pid = -1;

    result = posix_spawn(
        &pid,
        debugger_context.executable,
        &actions,
        &attributes,
        argv,
        environ
    );

    if (result != 0) {
        goto failure;
    }

    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);

    debugger_close_fd(&input_pipe[0]);
    debugger_close_fd(&output_pipe[1]);
    debugger_close_fd(&error_pipe[1]);

    debugger_context.pid = pid;

    debugger_context.stdin_fd = input_pipe[1];
    debugger_context.stdout_fd = output_pipe[0];
    debugger_context.stderr_fd = error_pipe[0];

    debugger_context.state =
        SHOEBILL_DEBUGGER_RUNNING;

    debugger_context.statistics.started_ns =
        debugger_now_ns();

    debugger_counter_add(
        &debugger_context.statistics.sessions_started,
        1
    );

    return debugger_success();

failure:

    if (actions_ready) {
        posix_spawn_file_actions_destroy(&actions);
    }

    if (attributes_ready) {
        posix_spawnattr_destroy(&attributes);
    }

    debugger_close_fd(&input_pipe[0]);
    debugger_close_fd(&input_pipe[1]);
    debugger_close_fd(&output_pipe[0]);
    debugger_close_fd(&output_pipe[1]);
    debugger_close_fd(&error_pipe[0]);
    debugger_close_fd(&error_pipe[1]);

    debugger_context.state =
        SHOEBILL_DEBUGGER_FAILED;

    debugger_counter_add(
        &debugger_context.statistics.sessions_failed,
        1
    );

    return debugger_system_error(
        "Cannot start debugger adapter",
        result
    );
}

int32_t shoebill_debugger_start(void)
{
    if (debugger_context.adapter_type ==
        SHOEBILL_DEBUGGER_ADAPTER_GDB) {

        const char *arguments[] = {
            "--interpreter=dap"
        };

        return shoebill_debugger_start_with_arguments(
            arguments,
            1
        );
    }

    return shoebill_debugger_start_with_arguments(
        NULL,
        0
    );
}

/* ============================================================
 * DAP header parsing
 * ============================================================ */

static uint8_t debugger_ascii_lower(uint8_t value)
{
    if (value >= 'A' && value <= 'Z') {
        return (uint8_t)(value + ('a' - 'A'));
    }

    return value;
}

static bool debugger_ascii_equal(
    const uint8_t *data,
    size_t length,
    const char *expected
)
{
    if (strlen(expected) != length) {
        return false;
    }

    for (size_t index = 0; index < length; ++index) {
        if (debugger_ascii_lower(data[index]) !=
            debugger_ascii_lower(
                (uint8_t)expected[index]
            )) {

            return false;
        }
    }

    return true;
}

static size_t debugger_find_header_end(
    const uint8_t *data,
    size_t length
)
{
    if (length < 4) {
        return SIZE_MAX;
    }

    for (size_t index = 0;
         index <= length - 4;
         ++index) {

        if (data[index] == '\r' &&
            data[index + 1] == '\n' &&
            data[index + 2] == '\r' &&
            data[index + 3] == '\n') {

            return index + 4;
        }
    }

    return SIZE_MAX;
}

static bool debugger_parse_decimal(
    const uint8_t *data,
    size_t length,
    size_t *output
)
{
    size_t value = 0;
    size_t index = 0;

    while (index < length &&
           (data[index] == ' ' ||
            data[index] == '\t')) {

        ++index;
    }

    size_t digits = 0;

    while (index < length &&
           data[index] >= '0' &&
           data[index] <= '9') {

        size_t digit =
            (size_t)(data[index] - '0');

        if (value >
            (SHOEBILL_DEBUGGER_MAX_MESSAGE - digit) / 10) {

            return false;
        }

        value = value * 10 + digit;

        ++index;
        ++digits;
    }

    while (index < length &&
           (data[index] == ' ' ||
            data[index] == '\t')) {

        ++index;
    }

    if (digits == 0 ||
        index != length ||
        value == 0 ||
        value > SHOEBILL_DEBUGGER_MAX_MESSAGE) {

        return false;
    }

    *output = value;

    return true;
}

static bool debugger_parse_header(
    const uint8_t *data,
    size_t length,
    size_t *content_length
)
{
    size_t position = 0;
    bool found_length = false;

    while (position + 1 < length) {
        size_t end = position;

        while (end + 1 < length &&
               !(data[end] == '\r' &&
                 data[end + 1] == '\n')) {

            ++end;
        }

        if (end + 1 >= length) {
            return false;
        }

        if (end == position) {
            return found_length &&
                   end + 2 == length;
        }

        size_t separator = position;

        while (separator < end &&
               data[separator] != ':') {

            ++separator;
        }

        if (separator == position ||
            separator == end) {

            return false;
        }

        if (debugger_ascii_equal(
                data + position,
                separator - position,
                "Content-Length"
            )) {

            if (found_length) {
                return false;
            }

            if (!debugger_parse_decimal(
                    data + separator + 1,
                    end - separator - 1,
                    content_length
                )) {

                return false;
            }

            found_length = true;
        }

        position = end + 2;
    }

    return false;
}

/* ============================================================
 * Process signaling
 * ============================================================ */

static int32_t debugger_signal_group(int signal_number)
{
    if (debugger_context.pid <= 0 ||
        debugger_context.child_reaped) {

        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (kill(
            -debugger_context.pid,
            signal_number
        ) == 0 ||
        errno == ESRCH) {

        return SHOEBILL_DEBUGGER_OK;
    }

    return debugger_system_error(
        "Cannot signal debugger process group",
        errno
    );
}

int32_t shoebill_debugger_stop(void)
{
    if (!debugger_active()) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_context.state ==
        SHOEBILL_DEBUGGER_STOPPING) {

        return SHOEBILL_DEBUGGER_OK;
    }

    if (!debugger_context.child_reaped) {
        int32_t result =
            debugger_signal_group(SIGTERM);

        if (result != SHOEBILL_DEBUGGER_OK) {
            return result;
        }
    }

    debugger_context.stop_started_ns =
        debugger_now_ns();

    debugger_context.state =
        SHOEBILL_DEBUGGER_STOPPING;

    debugger_close_fd(
        &debugger_context.stdin_fd
    );

    return debugger_success();
}

int32_t shoebill_debugger_kill(void)
{
    int32_t result =
        debugger_signal_group(SIGKILL);

    if (result != SHOEBILL_DEBUGGER_OK) {
        return result;
    }

    if (!debugger_context.kill_sent) {
        debugger_counter_add(
            &debugger_context.statistics.forced_terminations,
            1
        );
    }

    debugger_context.kill_sent = true;

    debugger_context.state =
        SHOEBILL_DEBUGGER_STOPPING;

    debugger_context.stop_started_ns =
        debugger_now_ns();

    debugger_close_fd(
        &debugger_context.stdin_fd
    );

    return debugger_success();
}

/* ============================================================
 * Protocol failure
 * ============================================================ */

static int32_t debugger_protocol_failure(
    const char *message
)
{
    debugger_context.protocol_failed = true;

    debugger_counter_add(
        &debugger_context.statistics.protocol_errors,
        1
    );

    debugger_close_fd(
        &debugger_context.stdout_fd
    );

    shoebill_debugger_stop();

    return debugger_error(
        SHOEBILL_DEBUGGER_PROTOCOL_ERROR,
        message
    );
}

/* ============================================================
 * DAP frame decoder
 * ============================================================ */

static int32_t debugger_parse_messages(void)
{
    ShoebillDebuggerBuffer *buffer =
        &debugger_context.incoming;

    for (;;) {
        if (!debugger_context.reading_body) {
            size_t header_end =
                debugger_find_header_end(
                    buffer->data,
                    buffer->length
                );

            if (header_end == SIZE_MAX) {
                if (buffer->length >
                    SHOEBILL_DEBUGGER_MAX_HEADER) {

                    return debugger_protocol_failure(
                        "DAP header exceeds size limit"
                    );
                }

                return SHOEBILL_DEBUGGER_OK;
            }

            if (header_end >
                SHOEBILL_DEBUGGER_MAX_HEADER) {

                return debugger_protocol_failure(
                    "DAP header exceeds size limit"
                );
            }

            size_t body_length = 0;

            if (!debugger_parse_header(
                    buffer->data,
                    header_end,
                    &body_length
                )) {

                return debugger_protocol_failure(
                    "Invalid DAP Content-Length header"
                );
            }

            debugger_buffer_consume(
                buffer,
                header_end
            );

            debugger_context.expected_body =
                body_length;

            debugger_context.reading_body = true;
        }

        if (buffer->length <
            debugger_context.expected_body) {

            return SHOEBILL_DEBUGGER_OK;
        }

        size_t body_length =
            debugger_context.expected_body;

        /*
         * Apply backpressure instead of dropping
         * complete protocol messages.
         */

        if (debugger_context.messages.count >=
                SHOEBILL_DEBUGGER_MAX_MESSAGES ||
            body_length >
                SHOEBILL_DEBUGGER_MAX_QUEUE -
                debugger_context.messages.bytes) {

            return SHOEBILL_DEBUGGER_WOULD_BLOCK;
        }

        if (!debugger_queue_push(
                &debugger_context.messages,
                buffer->data,
                body_length
            )) {

            return debugger_error(
                SHOEBILL_DEBUGGER_NO_MEMORY,
                "Cannot allocate DAP message"
            );
        }

        debugger_buffer_consume(
            buffer,
            body_length
        );

        debugger_context.expected_body = 0;
        debugger_context.reading_body = false;

        debugger_counter_add(
            &debugger_context.statistics.messages_received,
            1
        );
    }
}

/* ============================================================
 * Outgoing DAP messages
 * ============================================================ */

int32_t shoebill_debugger_send(
    const uint8_t *json,
    uint64_t length
)
{
    if (debugger_context.state !=
            SHOEBILL_DEBUGGER_RUNNING ||
        debugger_context.stdin_fd < 0) {

        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (json == NULL ||
        length == 0 ||
        length > SHOEBILL_DEBUGGER_MAX_MESSAGE) {

        return SHOEBILL_DEBUGGER_INVALID;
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

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    ShoebillDebuggerBuffer *buffer =
        &debugger_context.outgoing;

    size_t frame_length =
        (size_t)header_length + (size_t)length;

    if (frame_length >
        SHOEBILL_DEBUGGER_MAX_QUEUE - buffer->length) {

        return SHOEBILL_DEBUGGER_WOULD_BLOCK;
    }

    /*
     * Reserve the complete frame before appending
     * either its header or its body.
     */

    if (!debugger_buffer_reserve(
            buffer,
            buffer->length + frame_length,
            SHOEBILL_DEBUGGER_MAX_QUEUE
        )) {

        return SHOEBILL_DEBUGGER_NO_MEMORY;
    }

    memcpy(
        buffer->data + buffer->length,
        header,
        (size_t)header_length
    );

    buffer->length += (size_t)header_length;

    memcpy(
        buffer->data + buffer->length,
        json,
        (size_t)length
    );

    buffer->length += (size_t)length;

    debugger_counter_add(
        &debugger_context.statistics.messages_sent,
        1
    );

    return debugger_success();
}

uint64_t shoebill_debugger_pending_output(void)
{
    return debugger_context.outgoing.length;
}

static int32_t debugger_flush_output(void)
{
    ShoebillDebuggerBuffer *buffer =
        &debugger_context.outgoing;

    if (debugger_context.stdin_fd < 0) {
        return buffer->length == 0
            ? SHOEBILL_DEBUGGER_OK
            : SHOEBILL_DEBUGGER_DISCONNECTED;
    }

    for (unsigned int iteration = 0;
         iteration < 16 && buffer->length > 0;
         ++iteration) {

        size_t chunk =
            buffer->length < SHOEBILL_DEBUGGER_READ_CHUNK
                ? buffer->length
                : SHOEBILL_DEBUGGER_READ_CHUNK;

        ssize_t written = debugger_safe_write(
            debugger_context.stdin_fd,
            buffer->data,
            chunk
        );

        if (written > 0) {
            debugger_buffer_consume(
                buffer,
                (size_t)written
            );

            debugger_counter_add(
                &debugger_context.statistics.bytes_sent,
                (uint64_t)written
            );

            continue;
        }

        if (written == 0) {
            break;
        }

        if (errno == EINTR) {
            continue;
        }

        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            return SHOEBILL_DEBUGGER_WOULD_BLOCK;
        }

        int saved = errno;

        debugger_close_fd(
            &debugger_context.stdin_fd
        );

        debugger_counter_add(
            &debugger_context.statistics.transport_errors,
            1
        );

        return debugger_system_error(
            "Cannot write to debugger adapter",
            saved
        );
    }

    return SHOEBILL_DEBUGGER_OK;
}

/* ============================================================
 * Incoming DAP messages
 * ============================================================ */

static int32_t debugger_read_protocol(void)
{
    int32_t result = debugger_parse_messages();

    if (result != SHOEBILL_DEBUGGER_OK) {
        return result;
    }

    if (debugger_context.stdout_fd < 0) {
        return SHOEBILL_DEBUGGER_OK;
    }

    uint8_t data[SHOEBILL_DEBUGGER_READ_CHUNK];

    for (unsigned int iteration = 0;
         iteration < 16;
         ++iteration) {

        ssize_t length = read(
            debugger_context.stdout_fd,
            data,
            sizeof(data)
        );

        if (length > 0) {
            if (!debugger_buffer_append(
                    &debugger_context.incoming,
                    data,
                    (size_t)length,
                    SHOEBILL_DEBUGGER_MAX_MESSAGE +
                    SHOEBILL_DEBUGGER_MAX_HEADER +
                    SHOEBILL_DEBUGGER_READ_CHUNK
                )) {

                return debugger_protocol_failure(
                    "Cannot buffer incoming DAP frame"
                );
            }

            debugger_counter_add(
                &debugger_context.statistics.bytes_received,
                (uint64_t)length
            );

            result = debugger_parse_messages();

            if (result != SHOEBILL_DEBUGGER_OK) {
                return result;
            }

            continue;
        }

        if (length == 0) {
            debugger_close_fd(
                &debugger_context.stdout_fd
            );

            if (debugger_context.incoming.length > 0 ||
                debugger_context.reading_body) {

                return debugger_protocol_failure(
                    "Incomplete DAP frame at end of stream"
                );
            }

            return SHOEBILL_DEBUGGER_OK;
        }

        if (errno == EINTR) {
            continue;
        }

        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            return SHOEBILL_DEBUGGER_OK;
        }

        int saved = errno;

        debugger_close_fd(
            &debugger_context.stdout_fd
        );

        debugger_counter_add(
            &debugger_context.statistics.transport_errors,
            1
        );

        return debugger_system_error(
            "Cannot read debugger protocol",
            saved
        );
    }

    return SHOEBILL_DEBUGGER_OK;
}

/* ============================================================
 * Adapter diagnostic output
 * ============================================================ */

static void debugger_read_stderr(void)
{
    if (debugger_context.stderr_fd < 0) {
        return;
    }

    uint8_t data[SHOEBILL_DEBUGGER_READ_CHUNK];

    for (unsigned int iteration = 0;
         iteration < 16;
         ++iteration) {

        ssize_t length = read(
            debugger_context.stderr_fd,
            data,
            sizeof(data)
        );

        if (length > 0) {
            size_t available =
                SHOEBILL_DEBUGGER_MAX_STDERR -
                debugger_context.stderr_buffer.length;

            size_t accepted =
                (size_t)length < available
                    ? (size_t)length
                    : available;

            if (!debugger_buffer_append(
                    &debugger_context.stderr_buffer,
                    data,
                    accepted,
                    SHOEBILL_DEBUGGER_MAX_STDERR
                )) {

                accepted = 0;
            }

            debugger_counter_add(
                &debugger_context.statistics.stderr_bytes,
                (uint64_t)length
            );

            debugger_counter_add(
                &debugger_context.statistics.stderr_discarded,
                (uint64_t)length - accepted
            );

            continue;
        }

        if (length == 0) {
            debugger_close_fd(
                &debugger_context.stderr_fd
            );

            return;
        }

        if (errno == EINTR) {
            continue;
        }

        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            return;
        }

        debugger_close_fd(
            &debugger_context.stderr_fd
        );

        debugger_counter_add(
            &debugger_context.statistics.transport_errors,
            1
        );

        return;
    }
}

int64_t shoebill_debugger_stderr_length(void)
{
    return (int64_t)
        debugger_context.stderr_buffer.length;
}

int64_t shoebill_debugger_read_stderr(
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillDebuggerBuffer *buffer =
        &debugger_context.stderr_buffer;

    if (destination == NULL && capacity == 0) {
        return (int64_t)buffer->length;
    }

    if (destination == NULL) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    size_t count =
        capacity < buffer->length
            ? (size_t)capacity
            : buffer->length;

    if (count > 0) {
        memcpy(destination, buffer->data, count);

        debugger_buffer_consume(buffer, count);
    }

    return (int64_t)count;
}

/* ============================================================
 * Incoming message interface
 * ============================================================ */

uint32_t shoebill_debugger_message_count(void)
{
    return debugger_context.messages.count;
}

uint64_t shoebill_debugger_message_bytes(void)
{
    return debugger_context.messages.bytes;
}

bool shoebill_debugger_has_message(void)
{
    return debugger_context.messages.first != NULL;
}

int64_t shoebill_debugger_message_length(void)
{
    ShoebillDebuggerMessage *message =
        debugger_context.messages.first;

    return message != NULL
        ? (int64_t)message->length
        : 0;
}

int64_t shoebill_debugger_peek_message(
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillDebuggerMessage *message =
        debugger_context.messages.first;

    if (message == NULL) {
        return 0;
    }

    if (destination == NULL && capacity == 0) {
        return (int64_t)message->length;
    }

    if (destination == NULL ||
        capacity <= message->length) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    memcpy(
        destination,
        message->data,
        message->length + 1
    );

    return (int64_t)message->length;
}

int32_t shoebill_debugger_discard_message(void)
{
    if (debugger_context.messages.first == NULL) {
        return SHOEBILL_DEBUGGER_NOT_FOUND;
    }

    debugger_queue_pop(
        &debugger_context.messages
    );

    debugger_counter_add(
        &debugger_context.statistics.messages_consumed,
        1
    );

    return SHOEBILL_DEBUGGER_OK;
}

int64_t shoebill_debugger_read_message(
    uint8_t *destination,
    uint64_t capacity
)
{
    int64_t result =
        shoebill_debugger_peek_message(
            destination,
            capacity
        );

    if (result > 0 && destination != NULL) {
        shoebill_debugger_discard_message();
    }

    return result;
}

/* ============================================================
 * JSON request construction
 *
 * The arguments parameter must contain a complete
 * JSON object generated by the Vitte JSON module.
 * Full JSON validation belongs to that module.
 * ============================================================ */

static bool debugger_valid_command(
    const char *command
)
{
    if (command == NULL ||
        command[0] == '\0') {

        return false;
    }

    size_t length = strlen(command);

    if (length > 128) {
        return false;
    }

    for (size_t index = 0; index < length; ++index) {
        unsigned char value =
            (unsigned char)command[index];

        if (!(
            (value >= 'a' && value <= 'z') ||
            (value >= 'A' && value <= 'Z') ||
            (value >= '0' && value <= '9') ||
            value == '_' ||
            value == '-' ||
            value == '.'
        )) {

            return false;
        }
    }

    return true;
}

static bool debugger_json_object_shape(
    const uint8_t *data,
    size_t length
)
{
    if (data == NULL || length == 0) {
        return false;
    }

    size_t start = 0;
    size_t end = length;

    while (start < end &&
           (data[start] == ' ' ||
            data[start] == '\t' ||
            data[start] == '\r' ||
            data[start] == '\n')) {

        ++start;
    }

    while (end > start &&
           (data[end - 1] == ' ' ||
            data[end - 1] == '\t' ||
            data[end - 1] == '\r' ||
            data[end - 1] == '\n')) {

        --end;
    }

    return end - start >= 2 &&
           data[start] == '{' &&
           data[end - 1] == '}' &&
           memchr(data, 0, length) == NULL;
}

int64_t shoebill_debugger_next_sequence(void)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_context.next_sequence > INT32_MAX) {
        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    return (int64_t)
        debugger_context.next_sequence++;
}

int64_t shoebill_debugger_request(
    const char *command,
    const uint8_t *arguments,
    uint64_t arguments_length
)
{
    if (!debugger_valid_command(command)) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    if (arguments_length >
        SHOEBILL_DEBUGGER_MAX_MESSAGE) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    if (arguments_length > 0 &&
        !debugger_json_object_shape(
            arguments,
            (size_t)arguments_length
        )) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    int64_t sequence =
        shoebill_debugger_next_sequence();

    if (sequence < 0) {
        return sequence;
    }

    char prefix[512];

    int prefix_length = snprintf(
        prefix,
        sizeof(prefix),
        "{\"seq\":%lld,"
        "\"type\":\"request\","
        "\"command\":\"%s\"",
        (long long)sequence,
        command
    );

    if (prefix_length <= 0 ||
        (size_t)prefix_length >= sizeof(prefix)) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    static const char arguments_key[] =
        ",\"arguments\":";

    size_t key_length =
        arguments_length > 0
            ? sizeof(arguments_key) - 1
            : 0;

    size_t total =
        (size_t)prefix_length +
        key_length +
        (size_t)arguments_length +
        1;

    if (total > SHOEBILL_DEBUGGER_MAX_MESSAGE) {
        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    uint8_t *json = malloc(total);

    if (json == NULL) {
        return SHOEBILL_DEBUGGER_NO_MEMORY;
    }

    size_t position = 0;

    memcpy(
        json + position,
        prefix,
        (size_t)prefix_length
    );

    position += (size_t)prefix_length;

    if (arguments_length > 0) {
        memcpy(
            json + position,
            arguments_key,
            key_length
        );

        position += key_length;

        memcpy(
            json + position,
            arguments,
            (size_t)arguments_length
        );

        position += (size_t)arguments_length;
    }

    json[position++] = '}';

    int32_t result = shoebill_debugger_send(
        json,
        position
    );

    free(json);

    return result == SHOEBILL_DEBUGGER_OK
        ? sequence
        : result;
}

int64_t shoebill_debugger_request_bytes(
    const uint8_t *command,
    uint64_t command_length,
    const uint8_t *arguments,
    uint64_t arguments_length
)
{
    if (command == NULL ||
        command_length == 0 ||
        command_length > 128 ||
        memchr(command, 0, (size_t)command_length) != NULL) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char name[129];

    memcpy(name, command, (size_t)command_length);
    name[command_length] = '\0';

    return shoebill_debugger_request(
        name,
        arguments,
        arguments_length
    );
}

static int64_t debugger_request_string(
    const char *command,
    const char *arguments
)
{
    return shoebill_debugger_request(
        command,
        (const uint8_t *)arguments,
        arguments != NULL
            ? strlen(arguments)
            : 0
    );
}

/* ============================================================
 * DAP initialization
 * ============================================================ */

int64_t shoebill_debugger_initialize_session(void)
{
    const char *adapter_id =
        debugger_context.adapter_type ==
            SHOEBILL_DEBUGGER_ADAPTER_GDB
                ? "gdb"
                : "lldb";

    char arguments[1024];

    int length = snprintf(
        arguments,
        sizeof(arguments),
        "{"
        "\"clientID\":\"shoebill\","
        "\"clientName\":\"Shoebill IDE\","
        "\"adapterID\":\"%s\","
        "\"locale\":\"en-US\","
        "\"linesStartAt1\":true,"
        "\"columnsStartAt1\":true,"
        "\"pathFormat\":\"path\","
        "\"supportsVariableType\":true,"
        "\"supportsVariablePaging\":true,"
        "\"supportsRunInTerminalRequest\":false,"
        "\"supportsMemoryReferences\":true,"
        "\"supportsProgressReporting\":false,"
        "\"supportsInvalidatedEvent\":true,"
        "\"supportsStartDebuggingRequest\":false"
        "}",
        adapter_id
    );

    if (length <= 0 ||
        (size_t)length >= sizeof(arguments)) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    return debugger_request_string(
        "initialize",
        arguments
    );
}

int64_t shoebill_debugger_configuration_done(void)
{
    return debugger_request_string(
        "configurationDone",
        "{}"
    );
}

/* ============================================================
 * Launch and attach
 * ============================================================ */

int64_t shoebill_debugger_launch(
    const uint8_t *arguments,
    uint64_t length
)
{
    if (length == 0) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    return shoebill_debugger_request(
        "launch",
        arguments,
        length
    );
}

int64_t shoebill_debugger_attach(
    const uint8_t *arguments,
    uint64_t length
)
{
    if (length == 0) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    return shoebill_debugger_request(
        "attach",
        arguments,
        length
    );
}

int64_t shoebill_debugger_attach_pid(
    int64_t process_id
)
{
    if (process_id <= 0) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    int length = snprintf(
        arguments,
        sizeof(arguments),
        "{\"pid\":%lld}",
        (long long)process_id
    );

    if (length <= 0 ||
        (size_t)length >= sizeof(arguments)) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    return debugger_request_string(
        "attach",
        arguments
    );
}

int64_t shoebill_debugger_disconnect(
    bool terminate_debuggee
)
{
    return debugger_request_string(
        "disconnect",
        terminate_debuggee
            ? "{\"terminateDebuggee\":true}"
            : "{\"terminateDebuggee\":false}"
    );
}

int64_t shoebill_debugger_terminate(void)
{
    return debugger_request_string(
        "terminate",
        "{}"
    );
}

int64_t shoebill_debugger_restart(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "restart",
        arguments,
        length
    );
}

/* ============================================================
 * Breakpoints
 * ============================================================ */

int64_t shoebill_debugger_set_breakpoints(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setBreakpoints",
        arguments,
        length
    );
}

int64_t shoebill_debugger_set_function_breakpoints(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setFunctionBreakpoints",
        arguments,
        length
    );
}

int64_t shoebill_debugger_set_exception_breakpoints(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setExceptionBreakpoints",
        arguments,
        length
    );
}

int64_t shoebill_debugger_set_instruction_breakpoints(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setInstructionBreakpoints",
        arguments,
        length
    );
}

int64_t shoebill_debugger_set_data_breakpoints(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setDataBreakpoints",
        arguments,
        length
    );
}

int64_t shoebill_debugger_breakpoint_locations(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "breakpointLocations",
        arguments,
        length
    );
}

int64_t shoebill_debugger_data_breakpoint_info(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "dataBreakpointInfo",
        arguments,
        length
    );
}

/* ============================================================
 * Execution control
 * ============================================================ */

static int64_t debugger_thread_request(
    const char *command,
    int64_t thread_id
)
{
    if (thread_id < 0 ||
        thread_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    int length = snprintf(
        arguments,
        sizeof(arguments),
        "{\"threadId\":%lld}",
        (long long)thread_id
    );

    if (length <= 0 ||
        (size_t)length >= sizeof(arguments)) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    return debugger_request_string(
        command,
        arguments
    );
}

int64_t shoebill_debugger_continue(int64_t thread_id)
{
    return debugger_thread_request(
        "continue",
        thread_id
    );
}

int64_t shoebill_debugger_pause(int64_t thread_id)
{
    return debugger_thread_request(
        "pause",
        thread_id
    );
}

int64_t shoebill_debugger_step_over(int64_t thread_id)
{
    return debugger_thread_request(
        "next",
        thread_id
    );
}

int64_t shoebill_debugger_step_into(int64_t thread_id)
{
    return debugger_thread_request(
        "stepIn",
        thread_id
    );
}

int64_t shoebill_debugger_step_out(int64_t thread_id)
{
    return debugger_thread_request(
        "stepOut",
        thread_id
    );
}

int64_t shoebill_debugger_step_back(int64_t thread_id)
{
    return debugger_thread_request(
        "stepBack",
        thread_id
    );
}

int64_t shoebill_debugger_reverse_continue(
    int64_t thread_id
)
{
    return debugger_thread_request(
        "reverseContinue",
        thread_id
    );
}

int64_t shoebill_debugger_step_instruction(
    int64_t thread_id
)
{
    if (thread_id < 0 ||
        thread_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[192];

    int length = snprintf(
        arguments,
        sizeof(arguments),
        "{\"threadId\":%lld,"
        "\"granularity\":\"instruction\"}",
        (long long)thread_id
    );

    if (length <= 0 ||
        (size_t)length >= sizeof(arguments)) {

        return SHOEBILL_DEBUGGER_OVERFLOW;
    }

    return debugger_request_string(
        "stepIn",
        arguments
    );
}

int64_t shoebill_debugger_goto(
    int64_t thread_id,
    int64_t target_id
)
{
    if (thread_id < 0 || target_id < 0 ||
        thread_id > INT32_MAX ||
        target_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[192];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"threadId\":%lld,\"targetId\":%lld}",
        (long long)thread_id,
        (long long)target_id
    );

    return debugger_request_string(
        "goto",
        arguments
    );
}

/* ============================================================
 * Threads
 * ============================================================ */

int64_t shoebill_debugger_threads(void)
{
    return debugger_request_string(
        "threads",
        "{}"
    );
}

int64_t shoebill_debugger_terminate_threads(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "terminateThreads",
        arguments,
        length
    );
}

/* ============================================================
 * Call stack
 * ============================================================ */

int64_t shoebill_debugger_stack_trace(
    int64_t thread_id,
    uint32_t start_frame,
    uint32_t levels
)
{
    if (thread_id < 0 ||
        thread_id > INT32_MAX ||
        start_frame > INT32_MAX ||
        levels > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[256];

    snprintf(
        arguments,
        sizeof(arguments),
        "{"
        "\"threadId\":%lld,"
        "\"startFrame\":%u,"
        "\"levels\":%u"
        "}",
        (long long)thread_id,
        (unsigned int)start_frame,
        (unsigned int)levels
    );

    return debugger_request_string(
        "stackTrace",
        arguments
    );
}

int64_t shoebill_debugger_restart_frame(
    int64_t frame_id
)
{
    if (frame_id < 0 ||
        frame_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"frameId\":%lld}",
        (long long)frame_id
    );

    return debugger_request_string(
        "restartFrame",
        arguments
    );
}

/* ============================================================
 * Scopes and variables
 * ============================================================ */

int64_t shoebill_debugger_scopes(
    int64_t frame_id
)
{
    if (frame_id < 0 ||
        frame_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"frameId\":%lld}",
        (long long)frame_id
    );

    return debugger_request_string(
        "scopes",
        arguments
    );
}

int64_t shoebill_debugger_variables(
    int64_t reference
)
{
    if (reference <= 0 ||
        reference > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"variablesReference\":%lld}",
        (long long)reference
    );

    return debugger_request_string(
        "variables",
        arguments
    );
}

int64_t shoebill_debugger_variables_page(
    int64_t reference,
    uint32_t start,
    uint32_t count
)
{
    if (reference <= 0 ||
        reference > INT32_MAX ||
        start > INT32_MAX ||
        count > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[256];

    snprintf(
        arguments,
        sizeof(arguments),
        "{"
        "\"variablesReference\":%lld,"
        "\"start\":%u,"
        "\"count\":%u"
        "}",
        (long long)reference,
        (unsigned int)start,
        (unsigned int)count
    );

    return debugger_request_string(
        "variables",
        arguments
    );
}

int64_t shoebill_debugger_set_variable(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setVariable",
        arguments,
        length
    );
}

int64_t shoebill_debugger_set_expression(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "setExpression",
        arguments,
        length
    );
}

int64_t shoebill_debugger_evaluate(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "evaluate",
        arguments,
        length
    );
}

/* ============================================================
 * Memory and disassembly
 * ============================================================ */

int64_t shoebill_debugger_read_memory(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "readMemory",
        arguments,
        length
    );
}

int64_t shoebill_debugger_write_memory(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "writeMemory",
        arguments,
        length
    );
}

int64_t shoebill_debugger_disassemble(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "disassemble",
        arguments,
        length
    );
}

/* ============================================================
 * Source and module inspection
 * ============================================================ */

int64_t shoebill_debugger_source(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "source",
        arguments,
        length
    );
}

int64_t shoebill_debugger_loaded_sources(void)
{
    return debugger_request_string(
        "loadedSources",
        "{}"
    );
}

int64_t shoebill_debugger_modules(
    uint32_t start,
    uint32_t count
)
{
    if (start > INT32_MAX ||
        count > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"startModule\":%u,\"moduleCount\":%u}",
        (unsigned int)start,
        (unsigned int)count
    );

    return debugger_request_string(
        "modules",
        arguments
    );
}

/* ============================================================
 * Additional DAP operations
 * ============================================================ */

int64_t shoebill_debugger_exception_info(
    int64_t thread_id
)
{
    return debugger_thread_request(
        "exceptionInfo",
        thread_id
    );
}

int64_t shoebill_debugger_completions(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "completions",
        arguments,
        length
    );
}

int64_t shoebill_debugger_step_in_targets(
    int64_t frame_id
)
{
    if (frame_id < 0 ||
        frame_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"frameId\":%lld}",
        (long long)frame_id
    );

    return debugger_request_string(
        "stepInTargets",
        arguments
    );
}

int64_t shoebill_debugger_goto_targets(
    const uint8_t *arguments,
    uint64_t length
)
{
    return shoebill_debugger_request(
        "gotoTargets",
        arguments,
        length
    );
}

int64_t shoebill_debugger_cancel_request(
    int64_t request_id
)
{
    if (request_id <= 0 ||
        request_id > INT32_MAX) {

        return SHOEBILL_DEBUGGER_INVALID;
    }

    char arguments[128];

    snprintf(
        arguments,
        sizeof(arguments),
        "{\"requestId\":%lld}",
        (long long)request_id
    );

    return debugger_request_string(
        "cancel",
        arguments
    );
}

/* ============================================================
 * Child process management
 * ============================================================ */

static void debugger_reap_child(void)
{
    if (debugger_context.pid <= 0 ||
        debugger_context.child_reaped) {

        return;
    }

    int status = 0;

    pid_t result = waitpid(
        debugger_context.pid,
        &status,
        WNOHANG
    );

    if (result == 0) {
        return;
    }

    if (result < 0) {
        if (errno != ECHILD) {
            return;
        }

        debugger_context.exit_code = -1;
    } else if (WIFEXITED(status)) {
        debugger_context.exit_code =
            WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        debugger_context.exit_signal =
            WTERMSIG(status);

        debugger_context.exit_code =
            128 + debugger_context.exit_signal;
    } else {
        return;
    }

    debugger_context.child_reaped = true;

    debugger_context.child_exited_ns =
        debugger_now_ns();

    debugger_close_fd(
        &debugger_context.stdin_fd
    );
}

static void debugger_finish_session(void)
{
    debugger_context.statistics.completed_ns =
        debugger_now_ns();

    if (debugger_context.protocol_failed ||
        (debugger_context.exit_code != 0 &&
         debugger_context.state !=
             SHOEBILL_DEBUGGER_STOPPING)) {

        debugger_context.state =
            SHOEBILL_DEBUGGER_FAILED;

        debugger_counter_add(
            &debugger_context.statistics.sessions_failed,
            1
        );
    } else {
        debugger_context.state =
            SHOEBILL_DEBUGGER_EXITED;

        debugger_counter_add(
            &debugger_context.statistics.sessions_completed,
            1
        );
    }

    debugger_context.pid = -1;

    debugger_close_fd(&debugger_context.stdin_fd);
    debugger_close_fd(&debugger_context.stdout_fd);
    debugger_close_fd(&debugger_context.stderr_fd);

    debugger_buffer_clear(
        &debugger_context.outgoing
    );
}

/* ============================================================
 * Non-blocking event loop
 * ============================================================ */

int32_t shoebill_debugger_update(void)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (!debugger_active()) {
        return debugger_context.state;
    }

    int32_t transport_status =
        SHOEBILL_DEBUGGER_OK;

    if (debugger_context.stdin_fd >= 0) {
        int32_t result =
            debugger_flush_output();

        if (result < 0 &&
            result != SHOEBILL_DEBUGGER_WOULD_BLOCK) {

            transport_status = result;

            debugger_context.protocol_failed = true;

            shoebill_debugger_stop();
        }
    }

    if (!debugger_context.protocol_failed) {
        int32_t result =
            debugger_read_protocol();

        if (result < 0 &&
            result != SHOEBILL_DEBUGGER_WOULD_BLOCK) {

            transport_status = result;

            debugger_context.protocol_failed = true;

            debugger_close_fd(
                &debugger_context.stdout_fd
            );

            shoebill_debugger_stop();
        }
    }

    debugger_read_stderr();
    debugger_reap_child();

    uint64_t now = debugger_now_ns();

    if (debugger_context.state ==
            SHOEBILL_DEBUGGER_STOPPING &&
        !debugger_context.child_reaped &&
        !debugger_context.kill_sent &&
        debugger_elapsed_ms(
            debugger_context.stop_started_ns,
            now
        ) >= SHOEBILL_DEBUGGER_STOP_TIMEOUT_MS) {

        shoebill_debugger_kill();
    }

    if (debugger_context.child_reaped) {
        if (debugger_elapsed_ms(
                debugger_context.child_exited_ns,
                now
            ) >= SHOEBILL_DEBUGGER_STOP_TIMEOUT_MS) {

            if (debugger_context.stdout_fd >= 0 ||
                debugger_context.reading_body ||
                debugger_context.incoming.length > 0) {

                debugger_context.protocol_failed = true;

                debugger_counter_add(
                    &debugger_context.statistics.protocol_errors,
                    1
                );

                debugger_error(
                    SHOEBILL_DEBUGGER_PROTOCOL_ERROR,
                    "Debugger output was not fully drained"
                );
            }

            debugger_close_fd(
                &debugger_context.stdout_fd
            );

            debugger_close_fd(
                &debugger_context.stderr_fd
            );
        }

        if (debugger_context.stdout_fd < 0 &&
            debugger_context.stderr_fd < 0) {

            debugger_finish_session();
        }
    }

    if (transport_status < 0) {
        return transport_status;
    }

    return debugger_context.state;
}

/* ============================================================
 * Polling
 * ============================================================ */

int32_t shoebill_debugger_poll(
    int32_t timeout_ms
)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (timeout_ms < 0) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    int32_t state = shoebill_debugger_update();

    if (state < 0 ||
        !debugger_active() ||
        shoebill_debugger_has_message()) {

        return state;
    }

    struct pollfd descriptors[3];

    descriptors[0].fd =
        debugger_context.stdout_fd;

    descriptors[0].events =
        POLLIN | POLLHUP | POLLERR;

    descriptors[0].revents = 0;

    descriptors[1].fd =
        debugger_context.stderr_fd;

    descriptors[1].events =
        POLLIN | POLLHUP | POLLERR;

    descriptors[1].revents = 0;

    descriptors[2].fd =
        debugger_context.outgoing.length > 0
            ? debugger_context.stdin_fd
            : -1;

    descriptors[2].events =
        POLLOUT | POLLHUP | POLLERR;

    descriptors[2].revents = 0;

    /*
     * Bound individual poll calls so process status
     * and termination deadlines remain responsive.
     */

    int wait_ms =
        timeout_ms > 100 ? 100 : timeout_ms;

    int result = poll(
        descriptors,
        3,
        wait_ms
    );

    if (result < 0 && errno != EINTR) {
        return debugger_system_error(
            "Debugger poll failed",
            errno
        );
    }

    return shoebill_debugger_update();
}

int32_t shoebill_debugger_wait(
    uint64_t timeout_ms
)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    uint64_t start = debugger_now_ns();

    while (debugger_active()) {
        int32_t result =
            shoebill_debugger_update();

        if (result < 0 &&
            debugger_context.state !=
                SHOEBILL_DEBUGGER_STOPPING) {

            return result;
        }

        if (!debugger_active()) {
            break;
        }

        if (timeout_ms > 0 &&
            debugger_elapsed_ms(
                start,
                debugger_now_ns()
            ) >= timeout_ms) {

            return SHOEBILL_DEBUGGER_TIMEOUT;
        }

        /*
         * Avoid a busy loop while waiting for
         * process termination.
         */

        poll(NULL, 0, 10);
    }

    return debugger_context.state;
}

/* ============================================================
 * State inspection
 * ============================================================ */

int32_t shoebill_debugger_state(void)
{
    return debugger_context.state;
}

int32_t shoebill_debugger_adapter_type(void)
{
    return debugger_context.adapter_type;
}

bool shoebill_debugger_running(void)
{
    return debugger_context.state ==
               SHOEBILL_DEBUGGER_RUNNING &&
           !debugger_context.child_reaped;
}

bool shoebill_debugger_stopping(void)
{
    return debugger_context.state ==
           SHOEBILL_DEBUGGER_STOPPING;
}

bool shoebill_debugger_finished(void)
{
    return debugger_context.state ==
               SHOEBILL_DEBUGGER_EXITED ||
           debugger_context.state ==
               SHOEBILL_DEBUGGER_FAILED;
}

bool shoebill_debugger_failed(void)
{
    return debugger_context.state ==
           SHOEBILL_DEBUGGER_FAILED;
}

int64_t shoebill_debugger_pid(void)
{
    return (int64_t)debugger_context.pid;
}

int32_t shoebill_debugger_exit_code(void)
{
    return debugger_context.exit_code;
}

int32_t shoebill_debugger_exit_signal(void)
{
    return debugger_context.exit_signal;
}

bool shoebill_debugger_protocol_failed(void)
{
    return debugger_context.protocol_failed;
}

/* ============================================================
 * Timing
 * ============================================================ */

uint64_t shoebill_debugger_duration_ns(void)
{
    uint64_t start =
        debugger_context.statistics.started_ns;

    if (start == 0) {
        return 0;
    }

    uint64_t end =
        debugger_active()
            ? debugger_now_ns()
            : debugger_context.statistics.completed_ns;

    return end >= start
        ? end - start
        : 0;
}

uint64_t shoebill_debugger_duration_ms(void)
{
    return shoebill_debugger_duration_ns() /
           UINT64_C(1000000);
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_debugger_statistics(
    ShoebillDebuggerStatistics *destination
)
{
    if (destination == NULL) {
        return SHOEBILL_DEBUGGER_INVALID;
    }

    *destination =
        debugger_context.statistics;

    return SHOEBILL_DEBUGGER_OK;
}

int32_t shoebill_debugger_reset_statistics(void)
{
    if (debugger_active()) {
        return SHOEBILL_DEBUGGER_BUSY;
    }

    memset(
        &debugger_context.statistics,
        0,
        sizeof(debugger_context.statistics)
    );

    return SHOEBILL_DEBUGGER_OK;
}

uint64_t shoebill_debugger_total_messages_sent(void)
{
    return debugger_context.statistics.messages_sent;
}

uint64_t shoebill_debugger_total_messages_received(void)
{
    return debugger_context.statistics.messages_received;
}

uint64_t shoebill_debugger_total_messages_consumed(void)
{
    return debugger_context.statistics.messages_consumed;
}

uint64_t shoebill_debugger_total_bytes_sent(void)
{
    return debugger_context.statistics.bytes_sent;
}

uint64_t shoebill_debugger_total_bytes_received(void)
{
    return debugger_context.statistics.bytes_received;
}

uint64_t shoebill_debugger_total_protocol_errors(void)
{
    return debugger_context.statistics.protocol_errors;
}

uint64_t shoebill_debugger_total_transport_errors(void)
{
    return debugger_context.statistics.transport_errors;
}

uint64_t shoebill_debugger_total_stderr_discarded(void)
{
    return debugger_context.statistics.stderr_discarded;
}

uint64_t shoebill_debugger_memory_usage(void)
{
    uint64_t memory =
        debugger_context.incoming.capacity +
        debugger_context.outgoing.capacity +
        debugger_context.stderr_buffer.capacity;

    memory += debugger_context.messages.bytes;

    memory +=
        (uint64_t)debugger_context.messages.count *
        (sizeof(ShoebillDebuggerMessage) + 1);

    return memory;
}

/* ============================================================
 * Reset and shutdown
 * ============================================================ */

int32_t shoebill_debugger_reset(void)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_NOT_READY;
    }

    if (debugger_active()) {
        return SHOEBILL_DEBUGGER_BUSY;
    }

    debugger_prepare_session();

    debugger_context.state =
        SHOEBILL_DEBUGGER_IDLE;

    return debugger_success();
}

int32_t shoebill_debugger_shutdown(void)
{
    if (!debugger_context.initialized) {
        return SHOEBILL_DEBUGGER_OK;
    }

    if (debugger_active()) {
        shoebill_debugger_stop();
        shoebill_debugger_wait(3000);
    }

    if (debugger_active() &&
        !debugger_context.child_reaped) {

        shoebill_debugger_kill();
        shoebill_debugger_wait(3000);
    }

    if (debugger_active()) {
        return debugger_error(
            SHOEBILL_DEBUGGER_BUSY,
            "Debugger adapter has not terminated"
        );
    }

    debugger_close_fd(&debugger_context.stdin_fd);
    debugger_close_fd(&debugger_context.stdout_fd);
    debugger_close_fd(&debugger_context.stderr_fd);

    debugger_buffer_destroy(
        &debugger_context.incoming
    );

    debugger_buffer_destroy(
        &debugger_context.outgoing
    );

    debugger_buffer_destroy(
        &debugger_context.stderr_buffer
    );

    debugger_queue_clear(
        &debugger_context.messages
    );

    memset(
        &debugger_context,
        0,
        sizeof(debugger_context)
    );

    debugger_context.pid = -1;
    debugger_context.stdin_fd = -1;
    debugger_context.stdout_fd = -1;
    debugger_context.stderr_fd = -1;
    debugger_context.exit_code = -1;

    return debugger_success();
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_debugger_platform(void)
{
#if defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#elif defined(__FreeBSD__)
    return "FreeBSD";
#elif defined(__OpenBSD__)
    return "OpenBSD";
#elif defined(__NetBSD__)
    return "NetBSD";
#else
    return "POSIX";
#endif
}

const char *shoebill_debugger_architecture(void)
{
#if defined(__aarch64__) || defined(__arm64__)
    return "aarch64";
#elif defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "i386";
#elif defined(__arm__)
    return "arm";
#elif defined(__riscv) && __riscv_xlen == 64
    return "riscv64";
#elif defined(__powerpc64__)
    return "powerpc64";
#else
    return "unknown";
#endif
}

const char *shoebill_debugger_backend(void)
{
    return "DAP/POSIX";
}

uint32_t shoebill_debugger_abi_version(void)
{
    return SHOEBILL_DEBUGGER_ABI_VERSION;
}

uint64_t shoebill_debugger_max_message_size(void)
{
    return SHOEBILL_DEBUGGER_MAX_MESSAGE;
}

uint64_t shoebill_debugger_max_queue_size(void)
{
    return SHOEBILL_DEBUGGER_MAX_QUEUE;
}

uint32_t shoebill_debugger_max_messages(void)
{
    return SHOEBILL_DEBUGGER_MAX_MESSAGES;
}

uint64_t shoebill_debugger_statistics_size(void)
{
    return sizeof(ShoebillDebuggerStatistics);
}

const char *shoebill_debugger_state_name(
    int32_t state
)
{
    switch (state) {
        case SHOEBILL_DEBUGGER_IDLE:
            return "IDLE";

        case SHOEBILL_DEBUGGER_STARTING:
            return "STARTING";

        case SHOEBILL_DEBUGGER_RUNNING:
            return "RUNNING";

        case SHOEBILL_DEBUGGER_STOPPING:
            return "STOPPING";

        case SHOEBILL_DEBUGGER_EXITED:
            return "EXITED";

        case SHOEBILL_DEBUGGER_FAILED:
            return "FAILED";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_debugger_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_DEBUGGER_OK:
            return "OK";

        case SHOEBILL_DEBUGGER_ERROR:
            return "ERROR";

        case SHOEBILL_DEBUGGER_INVALID:
            return "INVALID";

        case SHOEBILL_DEBUGGER_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_DEBUGGER_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_DEBUGGER_BUSY:
            return "BUSY";

        case SHOEBILL_DEBUGGER_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_DEBUGGER_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_DEBUGGER_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_DEBUGGER_PROTOCOL_ERROR:
            return "PROTOCOL_ERROR";

        case SHOEBILL_DEBUGGER_DISCONNECTED:
            return "DISCONNECTED";

        case SHOEBILL_DEBUGGER_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_DEBUGGER_WOULD_BLOCK:
            return "WOULD_BLOCK";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool debugger_test_buffer(void)
{
    ShoebillDebuggerBuffer buffer = {0};

    bool result = debugger_buffer_append(
        &buffer,
        (const uint8_t *)"Vitte",
        5,
        1024
    );

    result = result &&
             buffer.length == 5 &&
             memcmp(buffer.data, "Vitte", 5) == 0;

    debugger_buffer_destroy(&buffer);

    return result;
}

static bool debugger_test_buffer_consume(void)
{
    ShoebillDebuggerBuffer buffer = {0};

    if (!debugger_buffer_append(
            &buffer,
            (const uint8_t *)"abcdef",
            6,
            1024
        )) {

        return false;
    }

    debugger_buffer_consume(&buffer, 2);

    bool result =
        buffer.length == 4 &&
        memcmp(buffer.data, "cdef", 4) == 0;

    debugger_buffer_destroy(&buffer);

    return result;
}

static bool debugger_test_buffer_overflow(void)
{
    ShoebillDebuggerBuffer buffer = {0};

    bool result = !debugger_buffer_reserve(
        &buffer,
        1025,
        1024
    );

    debugger_buffer_destroy(&buffer);

    return result;
}

static bool debugger_test_queue(void)
{
    ShoebillDebuggerQueue queue = {0};

    bool result = debugger_queue_push(
        &queue,
        (const uint8_t *)"{}",
        2
    );

    result = result &&
             queue.count == 1 &&
             queue.bytes == 2 &&
             queue.first == queue.last;

    debugger_queue_clear(&queue);

    return result;
}

static bool debugger_test_queue_order(void)
{
    ShoebillDebuggerQueue queue = {0};

    bool result =
        debugger_queue_push(
            &queue,
            (const uint8_t *)"first",
            5
        ) &&
        debugger_queue_push(
            &queue,
            (const uint8_t *)"second",
            6
        );

    if (result) {
        result =
            memcmp(queue.first->data, "first", 5) == 0;

        debugger_queue_pop(&queue);

        result = result &&
                 queue.count == 1 &&
                 memcmp(
                     queue.first->data,
                     "second",
                     6
                 ) == 0;
    }

    debugger_queue_clear(&queue);

    return result;
}

static bool debugger_test_header_end(void)
{
    static const uint8_t header[] =
        "Content-Length: 2\r\n\r\n{}";

    return debugger_find_header_end(
        header,
        sizeof(header) - 1
    ) == sizeof(header) - 3;
}

static bool debugger_test_header_incomplete(void)
{
    static const uint8_t header[] =
        "Content-Length: 2\r\n";

    return debugger_find_header_end(
        header,
        sizeof(header) - 1
    ) == SIZE_MAX;
}

static bool debugger_test_header_parse(void)
{
    static const uint8_t header[] =
        "Content-Length: 42\r\n\r\n";

    size_t length = 0;

    return debugger_parse_header(
               header,
               sizeof(header) - 1,
               &length
           ) &&
           length == 42;
}

static bool debugger_test_header_case(void)
{
    static const uint8_t header[] =
        "content-length: 128\r\n\r\n";

    size_t length = 0;

    return debugger_parse_header(
               header,
               sizeof(header) - 1,
               &length
           ) &&
           length == 128;
}

static bool debugger_test_header_extra_field(void)
{
    static const uint8_t header[] =
        "Content-Type: application/json\r\n"
        "Content-Length: 64\r\n\r\n";

    size_t length = 0;

    return debugger_parse_header(
               header,
               sizeof(header) - 1,
               &length
           ) &&
           length == 64;
}

static bool debugger_test_header_duplicate(void)
{
    static const uint8_t header[] =
        "Content-Length: 2\r\n"
        "Content-Length: 3\r\n\r\n";

    size_t length = 0;

    return !debugger_parse_header(
        header,
        sizeof(header) - 1,
        &length
    );
}

static bool debugger_test_header_missing_length(void)
{
    static const uint8_t header[] =
        "Content-Type: application/json\r\n\r\n";

    size_t length = 0;

    return !debugger_parse_header(
        header,
        sizeof(header) - 1,
        &length
    );
}

static bool debugger_test_header_invalid_length(void)
{
    static const uint8_t header[] =
        "Content-Length: -42\r\n\r\n";

    size_t length = 0;

    return !debugger_parse_header(
        header,
        sizeof(header) - 1,
        &length
    );
}

static bool debugger_test_header_overflow(void)
{
    static const uint8_t header[] =
        "Content-Length: 99999999999999999999\r\n\r\n";

    size_t length = 0;

    return !debugger_parse_header(
        header,
        sizeof(header) - 1,
        &length
    );
}

static bool debugger_test_header_zero(void)
{
    static const uint8_t header[] =
        "Content-Length: 0\r\n\r\n";

    size_t length = 0;

    return !debugger_parse_header(
        header,
        sizeof(header) - 1,
        &length
    );
}

static bool debugger_test_decimal(void)
{
    static const uint8_t value[] = " 1024 ";

    size_t result = 0;

    return debugger_parse_decimal(
               value,
               sizeof(value) - 1,
               &result
           ) &&
           result == 1024;
}

static bool debugger_test_command(void)
{
    return debugger_valid_command("initialize") &&
           debugger_valid_command("setBreakpoints") &&
           debugger_valid_command("readMemory") &&
           !debugger_valid_command("") &&
           !debugger_valid_command("invalid\"command");
}

static bool debugger_test_json_shape(void)
{
    return debugger_json_object_shape(
               (const uint8_t *)"{}",
               2
           ) &&
           debugger_json_object_shape(
               (const uint8_t *)" {} ",
               4
           ) &&
           !debugger_json_object_shape(
               (const uint8_t *)"[]",
               2
           );
}

static bool debugger_test_counter(void)
{
    uint64_t value = UINT64_MAX - 1;

    debugger_counter_add(&value, 42);

    return value == UINT64_MAX;
}

static bool debugger_test_time(void)
{
    return debugger_elapsed_ms(
        UINT64_C(1000000000),
        UINT64_C(2000000000)
    ) == 1000;
}

static bool debugger_test_pipe(void)
{
    int descriptors[2];

    if (!debugger_create_pipe(descriptors)) {
        return false;
    }

    bool result =
        descriptors[0] > STDERR_FILENO &&
        descriptors[1] > STDERR_FILENO &&
        (fcntl(descriptors[0], F_GETFD) &
         FD_CLOEXEC) != 0 &&
        (fcntl(descriptors[1], F_GETFD) &
         FD_CLOEXEC) != 0;

    debugger_close_fd(&descriptors[0]);
    debugger_close_fd(&descriptors[1]);

    return result;
}

static bool debugger_test_nonblocking(void)
{
    int descriptors[2];

    if (!debugger_create_pipe(descriptors)) {
        return false;
    }

    bool result =
        debugger_set_nonblocking(descriptors[0]) &&
        (fcntl(descriptors[0], F_GETFL) &
         O_NONBLOCK) != 0;

    debugger_close_fd(&descriptors[0]);
    debugger_close_fd(&descriptors[1]);

    return result;
}

static bool debugger_test_state_name(void)
{
    return strcmp(
        shoebill_debugger_state_name(
            SHOEBILL_DEBUGGER_RUNNING
        ),
        "RUNNING"
    ) == 0;
}

static bool debugger_test_status_name(void)
{
    return strcmp(
        shoebill_debugger_status_name(
            SHOEBILL_DEBUGGER_PROTOCOL_ERROR
        ),
        "PROTOCOL_ERROR"
    ) == 0;
}

int32_t shoebill_debugger_self_test(void)
{
    int32_t failures = 0;

    failures += !debugger_test_buffer();
    failures += !debugger_test_buffer_consume();
    failures += !debugger_test_buffer_overflow();

    failures += !debugger_test_queue();
    failures += !debugger_test_queue_order();

    failures += !debugger_test_header_end();
    failures += !debugger_test_header_incomplete();
    failures += !debugger_test_header_parse();
    failures += !debugger_test_header_case();
    failures += !debugger_test_header_extra_field();
    failures += !debugger_test_header_duplicate();
    failures += !debugger_test_header_missing_length();
    failures += !debugger_test_header_invalid_length();
    failures += !debugger_test_header_overflow();
    failures += !debugger_test_header_zero();

    failures += !debugger_test_decimal();
    failures += !debugger_test_command();
    failures += !debugger_test_json_shape();

    failures += !debugger_test_counter();
    failures += !debugger_test_time();

    failures += !debugger_test_pipe();
    failures += !debugger_test_nonblocking();

    failures += !debugger_test_state_name();
    failures += !debugger_test_status_name();

    return failures;
}

uint32_t shoebill_debugger_self_test_count(void)
{
    return 24;
}
