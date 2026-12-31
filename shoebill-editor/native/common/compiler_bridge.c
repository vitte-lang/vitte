// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Compiler Integration Bridge
 *
 * Language: ISO C17
 * Backend: POSIX
 * Compiler: Vitte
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

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_COMPILER_ABI_VERSION 1

#define SHOEBILL_COMPILER_MAX_ARGUMENTS 256
#define SHOEBILL_COMPILER_MAX_PATH 4096
#define SHOEBILL_COMPILER_MAX_ERROR 1024

#define SHOEBILL_COMPILER_MAX_OUTPUT \
    (UINT64_C(32) * 1024 * 1024)

#define SHOEBILL_COMPILER_READ_CHUNK 16384

#define SHOEBILL_COMPILER_DEFAULT_TIMEOUT_MS 120000
#define SHOEBILL_COMPILER_TERMINATION_TIMEOUT_MS 2000

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_COMPILER_OK               0
#define SHOEBILL_COMPILER_ERROR           -1
#define SHOEBILL_COMPILER_INVALID         -2
#define SHOEBILL_COMPILER_NO_MEMORY       -3
#define SHOEBILL_COMPILER_NOT_FOUND       -4
#define SHOEBILL_COMPILER_BUSY            -5
#define SHOEBILL_COMPILER_OVERFLOW        -6
#define SHOEBILL_COMPILER_NOT_READY       -7
#define SHOEBILL_COMPILER_TIMEOUT         -8
#define SHOEBILL_COMPILER_CANCELLED       -9
#define SHOEBILL_COMPILER_UNSUPPORTED    -10

/* ============================================================
 * Compiler states
 * ============================================================ */

#define SHOEBILL_COMPILER_IDLE          0
#define SHOEBILL_COMPILER_STARTING      1
#define SHOEBILL_COMPILER_RUNNING       2
#define SHOEBILL_COMPILER_COMPLETED     3
#define SHOEBILL_COMPILER_FAILED        4
#define SHOEBILL_COMPILER_STOPPING      5
#define SHOEBILL_COMPILER_TERMINATED    6
#define SHOEBILL_COMPILER_TIMED_OUT     7

/* ============================================================
 * Output streams
 * ============================================================ */

#define SHOEBILL_COMPILER_STDOUT 1
#define SHOEBILL_COMPILER_STDERR 2

/* ============================================================
 * Compiler operations
 * ============================================================ */

#define SHOEBILL_COMPILER_OPERATION_NONE       0
#define SHOEBILL_COMPILER_OPERATION_CHECK      1
#define SHOEBILL_COMPILER_OPERATION_BUILD      2
#define SHOEBILL_COMPILER_OPERATION_RUN        3
#define SHOEBILL_COMPILER_OPERATION_VERSION    4
#define SHOEBILL_COMPILER_OPERATION_HELP       5
#define SHOEBILL_COMPILER_OPERATION_CUSTOM     6

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint8_t *data;

    uint64_t length;
    uint64_t capacity;
    uint64_t read_position;
    uint64_t discarded;

    bool truncated;
} ShoebillCompilerBuffer;

typedef struct {
    uint64_t executions;
    uint64_t successful;
    uint64_t failed;
    uint64_t cancelled;
    uint64_t timed_out;

    uint64_t stdout_bytes;
    uint64_t stderr_bytes;
    uint64_t discarded_bytes;

    uint64_t total_duration_ns;
    uint64_t last_duration_ns;
} ShoebillCompilerStatistics;

typedef struct {
    bool initialized;
    bool child_reaped;
    bool cancellation_requested;
    bool timeout_requested;
    bool kill_sent;

    int32_t state;
    int32_t operation;
    int32_t exit_code;
    int32_t exit_signal;

    pid_t pid;

    int stdout_fd;
    int stderr_fd;

    uint64_t started_ns;
    uint64_t completed_ns;
    uint64_t termination_started_ns;
    uint64_t timeout_ms;

    char executable[SHOEBILL_COMPILER_MAX_PATH];

    ShoebillCompilerBuffer stdout_buffer;
    ShoebillCompilerBuffer stderr_buffer;

    ShoebillCompilerStatistics statistics;
} ShoebillCompilerContext;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillCompilerContext compiler_context = {
    .pid = -1,
    .stdout_fd = -1,
    .stderr_fd = -1,
    .exit_code = -1
};

static _Thread_local int32_t compiler_last_status;

static _Thread_local char compiler_last_error[
    SHOEBILL_COMPILER_MAX_ERROR
];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t compiler_error(
    int32_t status,
    const char *message
)
{
    compiler_last_status = status;

    snprintf(
        compiler_last_error,
        sizeof(compiler_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t compiler_errno_error(
    int32_t status,
    const char *operation,
    int error_code
)
{
    compiler_last_status = status;

    snprintf(
        compiler_last_error,
        sizeof(compiler_last_error),
        "%s: %s",
        operation,
        strerror(error_code)
    );

    return status;
}

static int32_t compiler_success(void)
{
    return compiler_error(
        SHOEBILL_COMPILER_OK,
        ""
    );
}

int32_t shoebill_compiler_last_status(void)
{
    return compiler_last_status;
}

const char *shoebill_compiler_last_error(void)
{
    return compiler_last_error;
}

int64_t shoebill_compiler_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(compiler_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_COMPILER_OVERFLOW;
    }

    memcpy(destination, compiler_last_error, length + 1);

    return (int64_t)length;
}

/* ============================================================
 * Counters
 * ============================================================ */

static void compiler_counter_add(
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
 * Monotonic time
 * ============================================================ */

static uint64_t compiler_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
        return 0;
    }

    return (uint64_t)value.tv_sec *
           UINT64_C(1000000000) +
           (uint64_t)value.tv_nsec;
}

static uint64_t compiler_elapsed_ms(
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
 * Descriptor management
 * ============================================================ */

static void compiler_close_descriptor(int *descriptor)
{
    if (*descriptor >= 0) {
        close(*descriptor);
        *descriptor = -1;
    }
}

static bool compiler_set_cloexec(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return false;
    }

    return fcntl(
        descriptor,
        F_SETFD,
        flags | FD_CLOEXEC
    ) == 0;
}

static bool compiler_set_nonblocking(int descriptor)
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

static bool compiler_create_pipe(int descriptors[2])
{
    descriptors[0] = -1;
    descriptors[1] = -1;

    if (pipe(descriptors) != 0) {
        return false;
    }

    /*
     * Keep internal descriptors away from stdin,
     * stdout and stderr.
     */

    for (int index = 0; index < 2; ++index) {
        if (descriptors[index] <= STDERR_FILENO) {
            int replacement = fcntl(
                descriptors[index],
                F_DUPFD_CLOEXEC,
                3
            );

            if (replacement < 0) {
                int saved = errno;

                compiler_close_descriptor(&descriptors[0]);
                compiler_close_descriptor(&descriptors[1]);

                errno = saved;
                return false;
            }

            close(descriptors[index]);
            descriptors[index] = replacement;
        }
    }

    if (!compiler_set_cloexec(descriptors[0]) ||
        !compiler_set_cloexec(descriptors[1])) {

        int saved = errno;

        compiler_close_descriptor(&descriptors[0]);
        compiler_close_descriptor(&descriptors[1]);

        errno = saved;
        return false;
    }

    return true;
}

/* ============================================================
 * Dynamic output buffers
 * ============================================================ */

static void compiler_buffer_destroy(
    ShoebillCompilerBuffer *buffer
)
{
    free(buffer->data);
    memset(buffer, 0, sizeof(*buffer));
}

static void compiler_buffer_reset(
    ShoebillCompilerBuffer *buffer
)
{
    buffer->length = 0;
    buffer->read_position = 0;
    buffer->discarded = 0;
    buffer->truncated = false;

    if (buffer->data != NULL) {
        buffer->data[0] = 0;
    }
}

static bool compiler_buffer_reserve(
    ShoebillCompilerBuffer *buffer,
    uint64_t requested
)
{
    if (requested <= buffer->capacity) {
        return true;
    }

    if (requested > SHOEBILL_COMPILER_MAX_OUTPUT + 1 ||
        requested > SIZE_MAX) {

        return false;
    }

    uint64_t capacity =
        buffer->capacity != 0
            ? buffer->capacity
            : 4096;

    while (capacity < requested) {
        capacity *= 2;

        if (capacity > SHOEBILL_COMPILER_MAX_OUTPUT + 1) {
            capacity = SHOEBILL_COMPILER_MAX_OUTPUT + 1;
            break;
        }
    }

    uint8_t *replacement = realloc(
        buffer->data,
        (size_t)capacity
    );

    if (replacement == NULL) {
        return false;
    }

    buffer->data = replacement;
    buffer->capacity = capacity;

    return true;
}

static void compiler_buffer_discard(
    ShoebillCompilerBuffer *buffer,
    uint64_t length
)
{
    buffer->truncated = true;

    compiler_counter_add(
        &buffer->discarded,
        length
    );

    compiler_counter_add(
        &compiler_context.statistics.discarded_bytes,
        length
    );
}

static void compiler_buffer_append(
    ShoebillCompilerBuffer *buffer,
    const uint8_t *data,
    uint64_t length
)
{
    uint64_t available =
        SHOEBILL_COMPILER_MAX_OUTPUT -
        buffer->length;

    uint64_t accepted =
        length < available ? length : available;

    if (accepted > 0) {
        if (!compiler_buffer_reserve(
                buffer,
                buffer->length + accepted + 1
            )) {

            compiler_buffer_discard(buffer, length);
            return;
        }

        memcpy(
            buffer->data + buffer->length,
            data,
            (size_t)accepted
        );

        buffer->length += accepted;
        buffer->data[buffer->length] = 0;
    }

    if (accepted < length) {
        compiler_buffer_discard(
            buffer,
            length - accepted
        );
    }
}

static ShoebillCompilerBuffer *compiler_select_buffer(
    int32_t stream
)
{
    switch (stream) {
        case SHOEBILL_COMPILER_STDOUT:
            return &compiler_context.stdout_buffer;

        case SHOEBILL_COMPILER_STDERR:
            return &compiler_context.stderr_buffer;

        default:
            return NULL;
    }
}

/* ============================================================
 * Compiler discovery
 * ============================================================ */

static bool compiler_is_executable(const char *path)
{
    struct stat information;

    if (path == NULL || path[0] == '\0') {
        return false;
    }

    if (stat(path, &information) != 0) {
        return false;
    }

    return S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;
}

static bool compiler_copy_path(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (destination == NULL ||
        source == NULL ||
        capacity == 0) {

        return false;
    }

    size_t length = strlen(source);

    if (length >= capacity) {
        return false;
    }

    memcpy(destination, source, length + 1);

    return true;
}

static bool compiler_find_in_path(
    const char *name,
    char *destination,
    size_t capacity
)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    if (strchr(name, '/') != NULL) {
        return compiler_is_executable(name) &&
               compiler_copy_path(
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
        const char *separator = strchr(position, ':');

        size_t directory_length =
            separator != NULL
                ? (size_t)(separator - position)
                : strlen(position);

        /*
         * Ignore empty PATH components to avoid
         * implicitly searching the current directory.
         */

        if (directory_length > 0 &&
            directory_length < SHOEBILL_COMPILER_MAX_PATH) {

            char candidate[SHOEBILL_COMPILER_MAX_PATH];

            int result = snprintf(
                candidate,
                sizeof(candidate),
                "%.*s/%s",
                (int)directory_length,
                position,
                name
            );

            if (result > 0 &&
                (size_t)result < sizeof(candidate) &&
                compiler_is_executable(candidate)) {

                return compiler_copy_path(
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

static bool compiler_discover_internal(
    char *destination,
    size_t capacity
)
{
    const char *configured = getenv("VITTE_COMPILER");

    if (configured != NULL &&
        compiler_find_in_path(
            configured,
            destination,
            capacity
        )) {

        return true;
    }

    static const char *const candidates[] = {
        "/usr/local/bin/vitte",
        "/opt/local/bin/vitte",
        "/opt/homebrew/bin/vitte",
        "/usr/bin/vitte",
        "/usr/local/bin/vittec",
        "/opt/local/bin/vittec",
        "/opt/homebrew/bin/vittec",
        "/usr/bin/vittec"
    };

    size_t count =
        sizeof(candidates) / sizeof(candidates[0]);

    for (size_t index = 0; index < count; ++index) {
        if (compiler_is_executable(candidates[index])) {
            return compiler_copy_path(
                destination,
                capacity,
                candidates[index]
            );
        }
    }

    return compiler_find_in_path(
               "vitte",
               destination,
               capacity
           ) ||
           compiler_find_in_path(
               "vittec",
               destination,
               capacity
           );
}

/* ============================================================
 * Lifecycle
 * ============================================================ */

static bool compiler_active(void)
{
    return compiler_context.state ==
               SHOEBILL_COMPILER_STARTING ||
           compiler_context.state ==
               SHOEBILL_COMPILER_RUNNING ||
           compiler_context.state ==
               SHOEBILL_COMPILER_STOPPING;
}

int32_t shoebill_compiler_init(void)
{
    if (compiler_context.initialized) {
        return compiler_success();
    }

    memset(
        &compiler_context,
        0,
        sizeof(compiler_context)
    );

    compiler_context.pid = -1;
    compiler_context.stdout_fd = -1;
    compiler_context.stderr_fd = -1;
    compiler_context.exit_code = -1;

    compiler_context.state =
        SHOEBILL_COMPILER_IDLE;

    compiler_context.timeout_ms =
        SHOEBILL_COMPILER_DEFAULT_TIMEOUT_MS;

    compiler_context.initialized = true;

    compiler_discover_internal(
        compiler_context.executable,
        sizeof(compiler_context.executable)
    );

    return compiler_success();
}

bool shoebill_compiler_is_initialized(void)
{
    return compiler_context.initialized;
}

bool shoebill_compiler_is_available(void)
{
    return compiler_context.initialized &&
           compiler_is_executable(
               compiler_context.executable
           );
}

int32_t shoebill_compiler_discover(void)
{
    if (!compiler_context.initialized) {
        return compiler_error(
            SHOEBILL_COMPILER_NOT_READY,
            "Compiler bridge is not initialized"
        );
    }

    if (compiler_active()) {
        return compiler_error(
            SHOEBILL_COMPILER_BUSY,
            "Compiler is running"
        );
    }

    if (!compiler_discover_internal(
            compiler_context.executable,
            sizeof(compiler_context.executable)
        )) {

        compiler_context.executable[0] = '\0';

        return compiler_error(
            SHOEBILL_COMPILER_NOT_FOUND,
            "Vitte compiler not found"
        );
    }

    return compiler_success();
}

int32_t shoebill_compiler_set_executable(
    const char *executable
)
{
    if (!compiler_context.initialized) {
        return compiler_error(
            SHOEBILL_COMPILER_NOT_READY,
            "Compiler bridge is not initialized"
        );
    }

    if (compiler_active()) {
        return compiler_error(
            SHOEBILL_COMPILER_BUSY,
            "Cannot change a running compiler"
        );
    }

    char resolved[SHOEBILL_COMPILER_MAX_PATH];

    if (!compiler_find_in_path(
            executable,
            resolved,
            sizeof(resolved)
        )) {

        return compiler_error(
            SHOEBILL_COMPILER_NOT_FOUND,
            "Compiler executable not found"
        );
    }

    compiler_copy_path(
        compiler_context.executable,
        sizeof(compiler_context.executable),
        resolved
    );

    return compiler_success();
}

int32_t shoebill_compiler_set_executable_bytes(
    const uint8_t *data,
    uint64_t length
)
{
    if (data == NULL ||
        length == 0 ||
        length >= SHOEBILL_COMPILER_MAX_PATH ||
        memchr(data, 0, (size_t)length) != NULL) {

        return compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Invalid executable path"
        );
    }

    char path[SHOEBILL_COMPILER_MAX_PATH];

    memcpy(path, data, (size_t)length);
    path[length] = '\0';

    return shoebill_compiler_set_executable(path);
}

int64_t shoebill_compiler_get_executable(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length =
        strlen(compiler_context.executable);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_COMPILER_OVERFLOW;
    }

    memcpy(
        destination,
        compiler_context.executable,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Timeout configuration
 * ============================================================ */

int32_t shoebill_compiler_set_timeout(
    uint64_t milliseconds
)
{
    if (!compiler_context.initialized) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    if (compiler_active()) {
        return SHOEBILL_COMPILER_BUSY;
    }

    compiler_context.timeout_ms = milliseconds;

    return compiler_success();
}

uint64_t shoebill_compiler_get_timeout(void)
{
    return compiler_context.timeout_ms;
}

/* ============================================================
 * Process preparation
 * ============================================================ */

static void compiler_prepare_execution(
    int32_t operation
)
{
    compiler_close_descriptor(
        &compiler_context.stdout_fd
    );

    compiler_close_descriptor(
        &compiler_context.stderr_fd
    );

    compiler_buffer_reset(
        &compiler_context.stdout_buffer
    );

    compiler_buffer_reset(
        &compiler_context.stderr_buffer
    );

    compiler_context.pid = -1;
    compiler_context.exit_code = -1;
    compiler_context.exit_signal = 0;

    compiler_context.child_reaped = false;
    compiler_context.cancellation_requested = false;
    compiler_context.timeout_requested = false;
    compiler_context.kill_sent = false;

    compiler_context.operation = operation;

    compiler_context.started_ns = 0;
    compiler_context.completed_ns = 0;
    compiler_context.termination_started_ns = 0;

    compiler_context.state =
        SHOEBILL_COMPILER_STARTING;
}

/* ============================================================
 * Process creation
 * ============================================================ */

static int32_t compiler_spawn(
    const char *const *arguments,
    uint32_t argument_count,
    int32_t operation
)
{
    if (!compiler_context.initialized) {
        return compiler_error(
            SHOEBILL_COMPILER_NOT_READY,
            "Compiler bridge is not initialized"
        );
    }

    if (compiler_active()) {
        return compiler_error(
            SHOEBILL_COMPILER_BUSY,
            "Compiler is already running"
        );
    }

    if (argument_count >
            SHOEBILL_COMPILER_MAX_ARGUMENTS ||
        (argument_count > 0 && arguments == NULL)) {

        return compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Invalid compiler arguments"
        );
    }

    if (!shoebill_compiler_is_available()) {
        int32_t result =
            shoebill_compiler_discover();

        if (result != SHOEBILL_COMPILER_OK) {
            return result;
        }
    }

    char *argv[
        SHOEBILL_COMPILER_MAX_ARGUMENTS + 2
    ];

    argv[0] = compiler_context.executable;

    for (uint32_t index = 0;
         index < argument_count;
         ++index) {

        if (arguments[index] == NULL) {
            return compiler_error(
                SHOEBILL_COMPILER_INVALID,
                "Null compiler argument"
            );
        }

        argv[index + 1] = (char *)arguments[index];
    }

    argv[argument_count + 1] = NULL;

    compiler_prepare_execution(operation);

    int stdout_pipe[2] = {-1, -1};
    int stderr_pipe[2] = {-1, -1};

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    bool actions_initialized = false;
    bool attributes_initialized = false;

    int result = 0;

    if (!compiler_create_pipe(stdout_pipe)) {
        result = errno;
        goto failure;
    }

    if (!compiler_create_pipe(stderr_pipe)) {
        result = errno;
        goto failure;
    }

    if (!compiler_set_nonblocking(stdout_pipe[0]) ||
        !compiler_set_nonblocking(stderr_pipe[0])) {

        result = errno;
        goto failure;
    }

    result = posix_spawn_file_actions_init(&actions);

    if (result != 0) {
        goto failure;
    }

    actions_initialized = true;

    result = posix_spawnattr_init(&attributes);

    if (result != 0) {
        goto failure;
    }

    attributes_initialized = true;

    result = posix_spawn_file_actions_addopen(
        &actions,
        STDIN_FILENO,
        "/dev/null",
        O_RDONLY,
        0
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_adddup2(
        &actions,
        stdout_pipe[1],
        STDOUT_FILENO
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_adddup2(
        &actions,
        stderr_pipe[1],
        STDERR_FILENO
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_addclose(
        &actions,
        stdout_pipe[0]
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_addclose(
        &actions,
        stdout_pipe[1]
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_addclose(
        &actions,
        stderr_pipe[0]
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawn_file_actions_addclose(
        &actions,
        stderr_pipe[1]
    );

    if (result != 0) {
        goto failure;
    }

    /*
     * Isolate the compiler in a process group.
     * This permits cancellation of LLVM, the assembler,
     * the linker and other child processes that remain
     * in the same process group.
     */

    result = posix_spawnattr_setpgroup(
        &attributes,
        0
    );

    if (result != 0) {
        goto failure;
    }

    sigset_t signal_mask;
    sigset_t signal_defaults;

    sigemptyset(&signal_mask);
    sigemptyset(&signal_defaults);

    sigaddset(&signal_defaults, SIGINT);
    sigaddset(&signal_defaults, SIGTERM);
    sigaddset(&signal_defaults, SIGPIPE);
    sigaddset(&signal_defaults, SIGQUIT);

    result = posix_spawnattr_setsigmask(
        &attributes,
        &signal_mask
    );

    if (result != 0) {
        goto failure;
    }

    result = posix_spawnattr_setsigdefault(
        &attributes,
        &signal_defaults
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

    compiler_context.started_ns =
        compiler_now_ns();

    pid_t pid = -1;

    result = posix_spawn(
        &pid,
        compiler_context.executable,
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

    compiler_close_descriptor(&stdout_pipe[1]);
    compiler_close_descriptor(&stderr_pipe[1]);

    compiler_context.pid = pid;

    compiler_context.stdout_fd = stdout_pipe[0];
    compiler_context.stderr_fd = stderr_pipe[0];

    compiler_context.state =
        SHOEBILL_COMPILER_RUNNING;

    compiler_counter_add(
        &compiler_context.statistics.executions,
        1
    );

    return compiler_success();

failure:

    if (actions_initialized) {
        posix_spawn_file_actions_destroy(&actions);
    }

    if (attributes_initialized) {
        posix_spawnattr_destroy(&attributes);
    }

    compiler_close_descriptor(&stdout_pipe[0]);
    compiler_close_descriptor(&stdout_pipe[1]);
    compiler_close_descriptor(&stderr_pipe[0]);
    compiler_close_descriptor(&stderr_pipe[1]);

    compiler_context.state =
        SHOEBILL_COMPILER_FAILED;

    compiler_context.completed_ns =
        compiler_now_ns();

    return compiler_errno_error(
        SHOEBILL_COMPILER_ERROR,
        "Cannot start compiler",
        result
    );
}

/* ============================================================
 * Output collection
 * ============================================================ */

static void compiler_drain_stream(
    int *descriptor,
    ShoebillCompilerBuffer *buffer,
    uint64_t *counter
)
{
    if (*descriptor < 0) {
        return;
    }

    uint8_t data[SHOEBILL_COMPILER_READ_CHUNK];

    /*
     * Bound the work performed by each UI update.
     */

    for (uint32_t iteration = 0;
         iteration < 16;
         ++iteration) {

        ssize_t length = read(
            *descriptor,
            data,
            sizeof(data)
        );

        if (length > 0) {
            compiler_buffer_append(
                buffer,
                data,
                (uint64_t)length
            );

            compiler_counter_add(
                counter,
                (uint64_t)length
            );

            continue;
        }

        if (length == 0) {
            compiler_close_descriptor(descriptor);
            return;
        }

        if (errno == EINTR) {
            continue;
        }

        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            return;
        }

        compiler_close_descriptor(descriptor);

        compiler_errno_error(
            SHOEBILL_COMPILER_ERROR,
            "Cannot read compiler output",
            errno
        );

        return;
    }
}

/* ============================================================
 * Process termination
 * ============================================================ */

static int32_t compiler_signal_group(int signal_number)
{
    if (compiler_context.pid <= 0 ||
        compiler_context.child_reaped) {

        return SHOEBILL_COMPILER_NOT_READY;
    }

    if (kill(
            -compiler_context.pid,
            signal_number
        ) == 0) {

        return SHOEBILL_COMPILER_OK;
    }

    if (errno == ESRCH) {
        return SHOEBILL_COMPILER_OK;
    }

    return compiler_errno_error(
        SHOEBILL_COMPILER_ERROR,
        "Cannot signal compiler process group",
        errno
    );
}

static int32_t compiler_request_stop(bool timeout)
{
    if (!compiler_active()) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    if (compiler_context.state ==
        SHOEBILL_COMPILER_STOPPING) {

        return SHOEBILL_COMPILER_OK;
    }

    int32_t result = compiler_signal_group(SIGTERM);

    if (result != SHOEBILL_COMPILER_OK) {
        return result;
    }

    compiler_context.timeout_requested = timeout;

    compiler_context.cancellation_requested =
        !timeout;

    compiler_context.termination_started_ns =
        compiler_now_ns();

    compiler_context.state =
        SHOEBILL_COMPILER_STOPPING;

    return compiler_success();
}

int32_t shoebill_compiler_cancel(void)
{
    return compiler_request_stop(false);
}

int32_t shoebill_compiler_interrupt(void)
{
    return compiler_signal_group(SIGINT);
}

int32_t shoebill_compiler_kill(void)
{
    if (!compiler_active()) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    int32_t result = compiler_signal_group(SIGKILL);

    if (result != SHOEBILL_COMPILER_OK) {
        return result;
    }

    compiler_context.kill_sent = true;

    if (!compiler_context.timeout_requested) {
        compiler_context.cancellation_requested = true;
    }

    compiler_context.state =
        SHOEBILL_COMPILER_STOPPING;

    return compiler_success();
}

/* ============================================================
 * Child process status
 * ============================================================ */

static void compiler_reap_child(void)
{
    if (compiler_context.pid <= 0 ||
        compiler_context.child_reaped) {

        return;
    }

    int status = 0;

    pid_t result = waitpid(
        compiler_context.pid,
        &status,
        WNOHANG
    );

    if (result == 0) {
        return;
    }

    if (result < 0) {
        if (errno == EINTR) {
            return;
        }

        if (errno == ECHILD) {
            compiler_context.child_reaped = true;
            compiler_context.exit_code = -1;
        }

        return;
    }

    compiler_context.child_reaped = true;

    if (WIFEXITED(status)) {
        compiler_context.exit_code =
            WEXITSTATUS(status);

        compiler_context.exit_signal = 0;
    } else if (WIFSIGNALED(status)) {
        compiler_context.exit_signal =
            WTERMSIG(status);

        compiler_context.exit_code =
            128 + compiler_context.exit_signal;
    }
}

/* ============================================================
 * Execution completion
 * ============================================================ */

static void compiler_finish_execution(void)
{
    compiler_context.completed_ns =
        compiler_now_ns();

    uint64_t duration = 0;

    if (compiler_context.completed_ns >=
        compiler_context.started_ns) {

        duration =
            compiler_context.completed_ns -
            compiler_context.started_ns;
    }

    compiler_context.statistics.last_duration_ns =
        duration;

    compiler_counter_add(
        &compiler_context.statistics.total_duration_ns,
        duration
    );

    if (compiler_context.timeout_requested) {
        compiler_context.state =
            SHOEBILL_COMPILER_TIMED_OUT;

        compiler_counter_add(
            &compiler_context.statistics.timed_out,
            1
        );
    } else if (compiler_context.cancellation_requested) {
        compiler_context.state =
            SHOEBILL_COMPILER_TERMINATED;

        compiler_counter_add(
            &compiler_context.statistics.cancelled,
            1
        );
    } else if (compiler_context.exit_code == 0) {
        compiler_context.state =
            SHOEBILL_COMPILER_COMPLETED;

        compiler_counter_add(
            &compiler_context.statistics.successful,
            1
        );
    } else {
        compiler_context.state =
            SHOEBILL_COMPILER_FAILED;

        compiler_counter_add(
            &compiler_context.statistics.failed,
            1
        );
    }

    compiler_context.pid = -1;
}

/* ============================================================
 * Non-blocking update
 * ============================================================ */

int32_t shoebill_compiler_update(void)
{
    if (!compiler_context.initialized) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    if (!compiler_active()) {
        return compiler_context.state;
    }

    uint64_t now = compiler_now_ns();

    if (compiler_context.state ==
            SHOEBILL_COMPILER_RUNNING &&
        !compiler_context.child_reaped &&
        compiler_context.timeout_ms > 0 &&
        compiler_elapsed_ms(
            compiler_context.started_ns,
            now
        ) >= compiler_context.timeout_ms) {

        compiler_request_stop(true);
    }

    if (compiler_context.state ==
            SHOEBILL_COMPILER_STOPPING &&
        !compiler_context.kill_sent &&
        !compiler_context.child_reaped &&
        compiler_elapsed_ms(
            compiler_context.termination_started_ns,
            now
        ) >= SHOEBILL_COMPILER_TERMINATION_TIMEOUT_MS) {

        shoebill_compiler_kill();
    }

    compiler_drain_stream(
        &compiler_context.stdout_fd,
        &compiler_context.stdout_buffer,
        &compiler_context.statistics.stdout_bytes
    );

    compiler_drain_stream(
        &compiler_context.stderr_fd,
        &compiler_context.stderr_buffer,
        &compiler_context.statistics.stderr_bytes
    );

    compiler_reap_child();

    if (compiler_context.child_reaped) {
        /*
         * A descendant may retain a pipe descriptor.
         * Do not leave the IDE waiting indefinitely.
         */

        if (compiler_context.completed_ns == 0) {
            compiler_context.completed_ns =
                compiler_now_ns();
        }

        if (compiler_elapsed_ms(
                compiler_context.completed_ns,
                compiler_now_ns()
            ) >= 2000) {

            if (compiler_context.stdout_fd >= 0) {
                compiler_context.stdout_buffer.truncated =
                    true;
            }

            if (compiler_context.stderr_fd >= 0) {
                compiler_context.stderr_buffer.truncated =
                    true;
            }

            compiler_close_descriptor(
                &compiler_context.stdout_fd
            );

            compiler_close_descriptor(
                &compiler_context.stderr_fd
            );
        }

        if (compiler_context.stdout_fd < 0 &&
            compiler_context.stderr_fd < 0) {

            compiler_finish_execution();
        }
    }

    return compiler_context.state;
}

/* ============================================================
 * Blocking wait
 * ============================================================ */

int32_t shoebill_compiler_wait(
    uint64_t timeout_ms
)
{
    if (!compiler_context.initialized) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    uint64_t started = compiler_now_ns();

    while (compiler_active()) {
        shoebill_compiler_update();

        if (!compiler_active()) {
            break;
        }

        if (timeout_ms > 0 &&
            compiler_elapsed_ms(
                started,
                compiler_now_ns()
            ) >= timeout_ms) {

            return compiler_error(
                SHOEBILL_COMPILER_TIMEOUT,
                "Wait timeout exceeded"
            );
        }

        struct pollfd descriptors[2];

        descriptors[0].fd =
            compiler_context.stdout_fd;

        descriptors[0].events =
            POLLIN | POLLHUP | POLLERR;

        descriptors[0].revents = 0;

        descriptors[1].fd =
            compiler_context.stderr_fd;

        descriptors[1].events =
            POLLIN | POLLHUP | POLLERR;

        descriptors[1].revents = 0;

        int result = poll(descriptors, 2, 20);

        if (result < 0 && errno != EINTR) {
            return compiler_errno_error(
                SHOEBILL_COMPILER_ERROR,
                "Compiler poll failed",
                errno
            );
        }
    }

    return compiler_context.state;
}

/* ============================================================
 * Generic compiler execution
 * ============================================================ */

int32_t shoebill_compiler_execute(
    const char *const *arguments,
    uint32_t argument_count
)
{
    return compiler_spawn(
        arguments,
        argument_count,
        SHOEBILL_COMPILER_OPERATION_CUSTOM
    );
}

/* ============================================================
 * Vitte check
 * ============================================================ */

int32_t shoebill_compiler_check(
    const char *source
)
{
    if (source == NULL || source[0] == '\0') {
        return compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Missing source file"
        );
    }

    const char *arguments[] = {
        "check",
        source
    };

    return compiler_spawn(
        arguments,
        2,
        SHOEBILL_COMPILER_OPERATION_CHECK
    );
}

/* ============================================================
 * Vitte build
 * ============================================================ */

int32_t shoebill_compiler_build(
    const char *source,
    const char *output
)
{
    if (source == NULL || source[0] == '\0') {
        return compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Missing source file"
        );
    }

    if (output == NULL || output[0] == '\0') {
        const char *arguments[] = {
            "build",
            source
        };

        return compiler_spawn(
            arguments,
            2,
            SHOEBILL_COMPILER_OPERATION_BUILD
        );
    }

    const char *arguments[] = {
        "build",
        "-o",
        output,
        source
    };

    return compiler_spawn(
        arguments,
        4,
        SHOEBILL_COMPILER_OPERATION_BUILD
    );
}

/* ============================================================
 * Vitte run
 * ============================================================ */

int32_t shoebill_compiler_run(
    const char *source
)
{
    if (source == NULL || source[0] == '\0') {
        return compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Missing source file"
        );
    }

    const char *arguments[] = {
        "run",
        source
    };

    return compiler_spawn(
        arguments,
        2,
        SHOEBILL_COMPILER_OPERATION_RUN
    );
}

/* ============================================================
 * Compiler information
 * ============================================================ */

int32_t shoebill_compiler_version(void)
{
    const char *arguments[] = {
        "--version"
    };

    return compiler_spawn(
        arguments,
        1,
        SHOEBILL_COMPILER_OPERATION_VERSION
    );
}

int32_t shoebill_compiler_help(void)
{
    const char *arguments[] = {
        "--help"
    };

    return compiler_spawn(
        arguments,
        1,
        SHOEBILL_COMPILER_OPERATION_HELP
    );
}

/* ============================================================
 * FFI path conversion
 * ============================================================ */

static char *compiler_duplicate_bytes(
    const uint8_t *data,
    uint64_t length
)
{
    if (data == NULL ||
        length == 0 ||
        length >= SHOEBILL_COMPILER_MAX_PATH ||
        memchr(data, 0, (size_t)length) != NULL) {

        compiler_error(
            SHOEBILL_COMPILER_INVALID,
            "Invalid path"
        );

        return NULL;
    }

    char *result = malloc((size_t)length + 1);

    if (result == NULL) {
        compiler_error(
            SHOEBILL_COMPILER_NO_MEMORY,
            "Cannot allocate path"
        );

        return NULL;
    }

    memcpy(result, data, (size_t)length);
    result[length] = '\0';

    return result;
}

int32_t shoebill_compiler_check_bytes(
    const uint8_t *source,
    uint64_t length
)
{
    char *path =
        compiler_duplicate_bytes(source, length);

    if (path == NULL) {
        return compiler_last_status;
    }

    int32_t result =
        shoebill_compiler_check(path);

    free(path);

    return result;
}

int32_t shoebill_compiler_run_bytes(
    const uint8_t *source,
    uint64_t length
)
{
    char *path =
        compiler_duplicate_bytes(source, length);

    if (path == NULL) {
        return compiler_last_status;
    }

    int32_t result =
        shoebill_compiler_run(path);

    free(path);

    return result;
}

int32_t shoebill_compiler_build_bytes(
    const uint8_t *source,
    uint64_t source_length,
    const uint8_t *output,
    uint64_t output_length
)
{
    char *source_path = compiler_duplicate_bytes(
        source,
        source_length
    );

    if (source_path == NULL) {
        return compiler_last_status;
    }

    char *output_path = NULL;

    if (output_length > 0) {
        output_path = compiler_duplicate_bytes(
            output,
            output_length
        );

        if (output_path == NULL) {
            free(source_path);
            return compiler_last_status;
        }
    }

    int32_t result = shoebill_compiler_build(
        source_path,
        output_path
    );

    free(source_path);
    free(output_path);

    return result;
}

/* ============================================================
 * Output inspection
 * ============================================================ */

int64_t shoebill_compiler_output_length(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    return (int64_t)buffer->length;
}

int64_t shoebill_compiler_output_available(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    return (int64_t)(
        buffer->length -
        buffer->read_position
    );
}

bool shoebill_compiler_output_truncated(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    return buffer != NULL &&
           buffer->truncated;
}

uint64_t shoebill_compiler_output_discarded(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    return buffer != NULL
        ? buffer->discarded
        : 0;
}

/* ============================================================
 * Incremental output reading
 * ============================================================ */

int64_t shoebill_compiler_read_output(
    int32_t stream,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    uint64_t available =
        buffer->length -
        buffer->read_position;

    if (destination == NULL && capacity == 0) {
        return (int64_t)available;
    }

    if (destination == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    uint64_t count =
        available < capacity
            ? available
            : capacity;

    if (count > 0) {
        memcpy(
            destination,
            buffer->data + buffer->read_position,
            (size_t)count
        );

        buffer->read_position += count;
    }

    return (int64_t)count;
}

int64_t shoebill_compiler_read_stdout(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_compiler_read_output(
        SHOEBILL_COMPILER_STDOUT,
        destination,
        capacity
    );
}

int64_t shoebill_compiler_read_stderr(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_compiler_read_output(
        SHOEBILL_COMPILER_STDERR,
        destination,
        capacity
    );
}

/* ============================================================
 * Complete output snapshot
 * ============================================================ */

int64_t shoebill_compiler_copy_output(
    int32_t stream,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    if (destination == NULL && capacity == 0) {
        return (int64_t)buffer->length;
    }

    if (destination == NULL ||
        capacity <= buffer->length) {

        return SHOEBILL_COMPILER_OVERFLOW;
    }

    if (buffer->length > 0) {
        memcpy(
            destination,
            buffer->data,
            (size_t)buffer->length
        );
    }

    destination[buffer->length] = 0;

    return (int64_t)buffer->length;
}

int64_t shoebill_compiler_copy_stdout(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_compiler_copy_output(
        SHOEBILL_COMPILER_STDOUT,
        destination,
        capacity
    );
}

int64_t shoebill_compiler_copy_stderr(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_compiler_copy_output(
        SHOEBILL_COMPILER_STDERR,
        destination,
        capacity
    );
}

int64_t shoebill_compiler_stdout_length(void)
{
    return shoebill_compiler_output_length(
        SHOEBILL_COMPILER_STDOUT
    );
}

int64_t shoebill_compiler_stderr_length(void)
{
    return shoebill_compiler_output_length(
        SHOEBILL_COMPILER_STDERR
    );
}

/* ============================================================
 * Output navigation
 * ============================================================ */

int32_t shoebill_compiler_rewind_output(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    buffer->read_position = 0;

    return SHOEBILL_COMPILER_OK;
}

int32_t shoebill_compiler_clear_output(void)
{
    if (compiler_active()) {
        return SHOEBILL_COMPILER_BUSY;
    }

    compiler_buffer_reset(
        &compiler_context.stdout_buffer
    );

    compiler_buffer_reset(
        &compiler_context.stderr_buffer
    );

    return compiler_success();
}

int64_t shoebill_compiler_output_line_count(
    int32_t stream
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    if (buffer->length == 0) {
        return 0;
    }

    uint64_t lines = 0;

    for (uint64_t index = 0;
         index < buffer->length;
         ++index) {

        if (buffer->data[index] == '\n') {
            ++lines;
        }
    }

    if (buffer->data[buffer->length - 1] != '\n') {
        ++lines;
    }

    return (int64_t)lines;
}

int64_t shoebill_compiler_output_line(
    int32_t stream,
    uint64_t line,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillCompilerBuffer *buffer =
        compiler_select_buffer(stream);

    if (buffer == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    uint64_t current_line = 0;
    uint64_t start = 0;

    while (start < buffer->length &&
           current_line < line) {

        if (buffer->data[start++] == '\n') {
            ++current_line;
        }
    }

    if (current_line != line ||
        start >= buffer->length) {

        return SHOEBILL_COMPILER_NOT_FOUND;
    }

    uint64_t end = start;

    while (end < buffer->length &&
           buffer->data[end] != '\n') {

        ++end;
    }

    if (end > start &&
        buffer->data[end - 1] == '\r') {

        --end;
    }

    uint64_t length = end - start;

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_COMPILER_OVERFLOW;
    }

    memcpy(
        destination,
        buffer->data + start,
        (size_t)length
    );

    destination[length] = 0;

    return (int64_t)length;
}

/* ============================================================
 * Execution state
 * ============================================================ */

int32_t shoebill_compiler_state(void)
{
    return compiler_context.state;
}

int32_t shoebill_compiler_operation(void)
{
    return compiler_context.operation;
}

bool shoebill_compiler_running(void)
{
    return compiler_active();
}

bool shoebill_compiler_finished(void)
{
    return compiler_context.state ==
               SHOEBILL_COMPILER_COMPLETED ||
           compiler_context.state ==
               SHOEBILL_COMPILER_FAILED ||
           compiler_context.state ==
               SHOEBILL_COMPILER_TERMINATED ||
           compiler_context.state ==
               SHOEBILL_COMPILER_TIMED_OUT;
}

bool shoebill_compiler_succeeded(void)
{
    return compiler_context.state ==
           SHOEBILL_COMPILER_COMPLETED;
}

bool shoebill_compiler_failed(void)
{
    return compiler_context.state ==
           SHOEBILL_COMPILER_FAILED;
}

bool shoebill_compiler_cancelled(void)
{
    return compiler_context.state ==
           SHOEBILL_COMPILER_TERMINATED;
}

bool shoebill_compiler_timed_out(void)
{
    return compiler_context.state ==
           SHOEBILL_COMPILER_TIMED_OUT;
}

int32_t shoebill_compiler_exit_code(void)
{
    return compiler_context.exit_code;
}

int32_t shoebill_compiler_exit_signal(void)
{
    return compiler_context.exit_signal;
}

int64_t shoebill_compiler_pid(void)
{
    return (int64_t)compiler_context.pid;
}

/* ============================================================
 * Execution timing
 * ============================================================ */

uint64_t shoebill_compiler_started_ns(void)
{
    return compiler_context.started_ns;
}

uint64_t shoebill_compiler_completed_ns(void)
{
    return compiler_context.completed_ns;
}

uint64_t shoebill_compiler_duration_ns(void)
{
    if (compiler_context.started_ns == 0) {
        return 0;
    }

    uint64_t end =
        compiler_active()
            ? compiler_now_ns()
            : compiler_context.completed_ns;

    if (end < compiler_context.started_ns) {
        return 0;
    }

    return end - compiler_context.started_ns;
}

uint64_t shoebill_compiler_duration_ms(void)
{
    return shoebill_compiler_duration_ns() /
           UINT64_C(1000000);
}

/* ============================================================
 * Backend tool discovery
 * ============================================================ */

bool shoebill_compiler_has_llvm(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "llvm-config",
        path,
        sizeof(path)
    );
}

bool shoebill_compiler_has_cc(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "cc",
        path,
        sizeof(path)
    );
}

bool shoebill_compiler_has_clang(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "clang",
        path,
        sizeof(path)
    );
}

bool shoebill_compiler_has_gcc(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "gcc",
        path,
        sizeof(path)
    );
}

bool shoebill_compiler_has_assembler(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "as",
        path,
        sizeof(path)
    );
}

bool shoebill_compiler_has_linker(void)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    return compiler_find_in_path(
        "ld",
        path,
        sizeof(path)
    );
}

int64_t shoebill_compiler_find_tool(
    const char *name,
    uint8_t *destination,
    uint64_t capacity
)
{
    char path[SHOEBILL_COMPILER_MAX_PATH];

    if (!compiler_find_in_path(
            name,
            path,
            sizeof(path)
        )) {

        return SHOEBILL_COMPILER_NOT_FOUND;
    }

    size_t length = strlen(path);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL || capacity <= length) {
        return SHOEBILL_COMPILER_OVERFLOW;
    }

    memcpy(destination, path, length + 1);

    return (int64_t)length;
}

/* ============================================================
 * Source file inspection
 * ============================================================ */

static bool compiler_has_extension(
    const char *path,
    const char *extension
)
{
    if (path == NULL || extension == NULL) {
        return false;
    }

    size_t path_length = strlen(path);
    size_t extension_length = strlen(extension);

    if (path_length < extension_length) {
        return false;
    }

    return strcmp(
        path + path_length - extension_length,
        extension
    ) == 0;
}

bool shoebill_compiler_is_vitte_source(
    const char *path
)
{
    return compiler_has_extension(path, ".vit");
}

bool shoebill_compiler_is_vitte_library(
    const char *path
)
{
    return compiler_has_extension(path, ".vitl");
}

bool shoebill_compiler_is_vitte_file(
    const char *path
)
{
    return shoebill_compiler_is_vitte_source(path) ||
           shoebill_compiler_is_vitte_library(path);
}

bool shoebill_compiler_source_exists(
    const char *path
)
{
    struct stat information;

    return path != NULL &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, R_OK) == 0;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_compiler_statistics(
    ShoebillCompilerStatistics *destination
)
{
    if (destination == NULL) {
        return SHOEBILL_COMPILER_INVALID;
    }

    *destination = compiler_context.statistics;

    return SHOEBILL_COMPILER_OK;
}

int32_t shoebill_compiler_reset_statistics(void)
{
    if (compiler_active()) {
        return SHOEBILL_COMPILER_BUSY;
    }

    memset(
        &compiler_context.statistics,
        0,
        sizeof(compiler_context.statistics)
    );

    return SHOEBILL_COMPILER_OK;
}

uint64_t shoebill_compiler_total_executions(void)
{
    return compiler_context.statistics.executions;
}

uint64_t shoebill_compiler_total_successful(void)
{
    return compiler_context.statistics.successful;
}

uint64_t shoebill_compiler_total_failed(void)
{
    return compiler_context.statistics.failed;
}

uint64_t shoebill_compiler_total_cancelled(void)
{
    return compiler_context.statistics.cancelled;
}

uint64_t shoebill_compiler_total_timeouts(void)
{
    return compiler_context.statistics.timed_out;
}

uint64_t shoebill_compiler_total_stdout_bytes(void)
{
    return compiler_context.statistics.stdout_bytes;
}

uint64_t shoebill_compiler_total_stderr_bytes(void)
{
    return compiler_context.statistics.stderr_bytes;
}

uint64_t shoebill_compiler_average_duration_ns(void)
{
    uint64_t completed =
        compiler_context.statistics.successful +
        compiler_context.statistics.failed +
        compiler_context.statistics.cancelled +
        compiler_context.statistics.timed_out;

    if (completed == 0) {
        return 0;
    }

    return compiler_context.statistics.total_duration_ns /
           completed;
}

/* ============================================================
 * Reset
 * ============================================================ */

int32_t shoebill_compiler_reset(void)
{
    if (!compiler_context.initialized) {
        return SHOEBILL_COMPILER_NOT_READY;
    }

    if (compiler_active()) {
        return SHOEBILL_COMPILER_BUSY;
    }

    compiler_prepare_execution(
        SHOEBILL_COMPILER_OPERATION_NONE
    );

    compiler_context.state =
        SHOEBILL_COMPILER_IDLE;

    return compiler_success();
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t shoebill_compiler_shutdown(void)
{
    if (!compiler_context.initialized) {
        return SHOEBILL_COMPILER_OK;
    }

    if (compiler_active()) {
        if (!compiler_context.child_reaped) {
            shoebill_compiler_cancel();

            shoebill_compiler_wait(
                SHOEBILL_COMPILER_TERMINATION_TIMEOUT_MS
                + 1000
            );
        }

        if (compiler_active() &&
            !compiler_context.child_reaped) {

            shoebill_compiler_kill();
            shoebill_compiler_wait(3000);
        }

        if (compiler_active() &&
            !compiler_context.child_reaped) {

            return compiler_error(
                SHOEBILL_COMPILER_BUSY,
                "Compiler process has not terminated"
            );
        }
    }

    compiler_close_descriptor(
        &compiler_context.stdout_fd
    );

    compiler_close_descriptor(
        &compiler_context.stderr_fd
    );

    compiler_buffer_destroy(
        &compiler_context.stdout_buffer
    );

    compiler_buffer_destroy(
        &compiler_context.stderr_buffer
    );

    memset(
        &compiler_context,
        0,
        sizeof(compiler_context)
    );

    compiler_context.pid = -1;
    compiler_context.stdout_fd = -1;
    compiler_context.stderr_fd = -1;
    compiler_context.exit_code = -1;

    return compiler_success();
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_compiler_platform(void)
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

const char *shoebill_compiler_architecture(void)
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

const char *shoebill_compiler_backend(void)
{
    return "POSIX spawn";
}

uint32_t shoebill_compiler_abi_version(void)
{
    return SHOEBILL_COMPILER_ABI_VERSION;
}

uint32_t shoebill_compiler_max_arguments(void)
{
    return SHOEBILL_COMPILER_MAX_ARGUMENTS;
}

uint64_t shoebill_compiler_max_output(void)
{
    return SHOEBILL_COMPILER_MAX_OUTPUT;
}

uint64_t shoebill_compiler_statistics_size(void)
{
    return sizeof(ShoebillCompilerStatistics);
}

/* ============================================================
 * State names
 * ============================================================ */

const char *shoebill_compiler_state_name(
    int32_t state
)
{
    switch (state) {
        case SHOEBILL_COMPILER_IDLE:
            return "IDLE";

        case SHOEBILL_COMPILER_STARTING:
            return "STARTING";

        case SHOEBILL_COMPILER_RUNNING:
            return "RUNNING";

        case SHOEBILL_COMPILER_COMPLETED:
            return "COMPLETED";

        case SHOEBILL_COMPILER_FAILED:
            return "FAILED";

        case SHOEBILL_COMPILER_STOPPING:
            return "STOPPING";

        case SHOEBILL_COMPILER_TERMINATED:
            return "TERMINATED";

        case SHOEBILL_COMPILER_TIMED_OUT:
            return "TIMED_OUT";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_compiler_operation_name(
    int32_t operation
)
{
    switch (operation) {
        case SHOEBILL_COMPILER_OPERATION_NONE:
            return "NONE";

        case SHOEBILL_COMPILER_OPERATION_CHECK:
            return "CHECK";

        case SHOEBILL_COMPILER_OPERATION_BUILD:
            return "BUILD";

        case SHOEBILL_COMPILER_OPERATION_RUN:
            return "RUN";

        case SHOEBILL_COMPILER_OPERATION_VERSION:
            return "VERSION";

        case SHOEBILL_COMPILER_OPERATION_HELP:
            return "HELP";

        case SHOEBILL_COMPILER_OPERATION_CUSTOM:
            return "CUSTOM";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool compiler_test_buffer(void)
{
    ShoebillCompilerBuffer buffer = {0};

    static const uint8_t text[] = "Vitte";

    compiler_buffer_append(
        &buffer,
        text,
        sizeof(text) - 1
    );

    bool result =
        buffer.length == 5 &&
        buffer.data != NULL &&
        memcmp(buffer.data, text, 5) == 0 &&
        buffer.data[5] == 0;

    compiler_buffer_destroy(&buffer);

    return result;
}

static bool compiler_test_buffer_append(void)
{
    ShoebillCompilerBuffer buffer = {0};

    compiler_buffer_append(
        &buffer,
        (const uint8_t *)"Vit",
        3
    );

    compiler_buffer_append(
        &buffer,
        (const uint8_t *)"te",
        2
    );

    bool result =
        buffer.length == 5 &&
        buffer.data != NULL &&
        strcmp(
            (const char *)buffer.data,
            "Vitte"
        ) == 0;

    compiler_buffer_destroy(&buffer);

    return result;
}

static bool compiler_test_buffer_reset(void)
{
    ShoebillCompilerBuffer buffer = {0};

    compiler_buffer_append(
        &buffer,
        (const uint8_t *)"Vitte",
        5
    );

    compiler_buffer_reset(&buffer);

    bool result =
        buffer.length == 0 &&
        buffer.read_position == 0 &&
        !buffer.truncated;

    compiler_buffer_destroy(&buffer);

    return result;
}

static bool compiler_test_buffer_reserve(void)
{
    ShoebillCompilerBuffer buffer = {0};

    bool result =
        compiler_buffer_reserve(&buffer, 8192) &&
        buffer.capacity >= 8192;

    compiler_buffer_destroy(&buffer);

    return result;
}

static bool compiler_test_buffer_overflow(void)
{
    ShoebillCompilerBuffer buffer = {0};

    bool result = !compiler_buffer_reserve(
        &buffer,
        SHOEBILL_COMPILER_MAX_OUTPUT + 2
    );

    compiler_buffer_destroy(&buffer);

    return result;
}

static bool compiler_test_path_copy(void)
{
    char destination[32];

    return compiler_copy_path(
               destination,
               sizeof(destination),
               "/usr/bin/vitte"
           ) &&
           strcmp(
               destination,
               "/usr/bin/vitte"
           ) == 0;
}

static bool compiler_test_path_overflow(void)
{
    char destination[4];

    return !compiler_copy_path(
        destination,
        sizeof(destination),
        "Vitte"
    );
}

static bool compiler_test_source_extension(void)
{
    return shoebill_compiler_is_vitte_source(
               "main.vit"
           ) &&
           !shoebill_compiler_is_vitte_source(
               "main.c"
           );
}

static bool compiler_test_library_extension(void)
{
    return shoebill_compiler_is_vitte_library(
               "core.vitl"
           ) &&
           !shoebill_compiler_is_vitte_library(
               "core.vit"
           );
}

static bool compiler_test_vitte_file(void)
{
    return shoebill_compiler_is_vitte_file(
               "main.vit"
           ) &&
           shoebill_compiler_is_vitte_file(
               "core.vitl"
           ) &&
           !shoebill_compiler_is_vitte_file(
               "main.rs"
           );
}

static bool compiler_test_counter(void)
{
    uint64_t value = UINT64_MAX - 1;

    compiler_counter_add(&value, 100);

    return value == UINT64_MAX;
}

static bool compiler_test_time(void)
{
    return compiler_elapsed_ms(
        UINT64_C(1000000000),
        UINT64_C(2000000000)
    ) == 1000;
}

static bool compiler_test_time_order(void)
{
    return compiler_elapsed_ms(100, 50) == 0;
}

static bool compiler_test_state_name(void)
{
    return strcmp(
        shoebill_compiler_state_name(
            SHOEBILL_COMPILER_RUNNING
        ),
        "RUNNING"
    ) == 0;
}

static bool compiler_test_operation_name(void)
{
    return strcmp(
        shoebill_compiler_operation_name(
            SHOEBILL_COMPILER_OPERATION_BUILD
        ),
        "BUILD"
    ) == 0;
}

static bool compiler_test_pipe(void)
{
    int descriptors[2];

    if (!compiler_create_pipe(descriptors)) {
        return false;
    }

    bool result =
        descriptors[0] > STDERR_FILENO &&
        descriptors[1] > STDERR_FILENO &&
        (fcntl(descriptors[0], F_GETFD) &
         FD_CLOEXEC) != 0 &&
        (fcntl(descriptors[1], F_GETFD) &
         FD_CLOEXEC) != 0;

    compiler_close_descriptor(&descriptors[0]);
    compiler_close_descriptor(&descriptors[1]);

    return result;
}

static bool compiler_test_nonblocking(void)
{
    int descriptors[2];

    if (!compiler_create_pipe(descriptors)) {
        return false;
    }

    bool result =
        compiler_set_nonblocking(descriptors[0]) &&
        (fcntl(descriptors[0], F_GETFL) &
         O_NONBLOCK) != 0;

    compiler_close_descriptor(&descriptors[0]);
    compiler_close_descriptor(&descriptors[1]);

    return result;
}

static bool compiler_test_bytes(void)
{
    static const uint8_t data[] = {
        'm', 'a', 'i', 'n', '.', 'v', 'i', 't'
    };

    char *path = compiler_duplicate_bytes(
        data,
        sizeof(data)
    );

    if (path == NULL) {
        return false;
    }

    bool result = strcmp(path, "main.vit") == 0;

    free(path);

    return result;
}

static bool compiler_test_embedded_null(void)
{
    static const uint8_t data[] = {
        'a', 0, 'b'
    };

    char *path = compiler_duplicate_bytes(
        data,
        sizeof(data)
    );

    bool result = path == NULL;

    free(path);

    return result;
}

int32_t shoebill_compiler_self_test(void)
{
    int32_t failures = 0;

    failures += !compiler_test_buffer();
    failures += !compiler_test_buffer_append();
    failures += !compiler_test_buffer_reset();
    failures += !compiler_test_buffer_reserve();
    failures += !compiler_test_buffer_overflow();

    failures += !compiler_test_path_copy();
    failures += !compiler_test_path_overflow();

    failures += !compiler_test_source_extension();
    failures += !compiler_test_library_extension();
    failures += !compiler_test_vitte_file();

    failures += !compiler_test_counter();
    failures += !compiler_test_time();
    failures += !compiler_test_time_order();

    failures += !compiler_test_state_name();
    failures += !compiler_test_operation_name();

    failures += !compiler_test_pipe();
    failures += !compiler_test_nonblocking();

    failures += !compiler_test_bytes();
    failures += !compiler_test_embedded_null();

    compiler_success();

    return failures;
}

uint32_t shoebill_compiler_self_test_count(void)
{
    return 19;
}
