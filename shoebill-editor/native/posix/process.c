// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * POSIX process backend
 *
 * File: native/posix/process.c
 * Standard: C17 / POSIX.1-2008
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#if defined(__unix__) || defined(__APPLE__)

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
#include <spawn.h>
#include <poll.h>
#include <pthread.h>
#include <time.h>
#include <inttypes.h>

#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <sys/stat.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_PROCESS_ABI_VERSION 1
#define SB_PROCESS_MAX_ARGUMENTS 256
#define SB_PROCESS_MAX_ENVIRONMENT 4096
#define SB_PROCESS_MAX_PATH 4096
#define SB_PROCESS_MAX_SESSIONS 256
#define SB_PROCESS_BUFFER_SIZE 65536
#define SB_PROCESS_DEFAULT_TIMEOUT_MS 30000
#define SB_PROCESS_TERMINATION_GRACE_MS 2000

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_PROCESS_OK = 0,
    SB_PROCESS_EOF = 1,

    SB_PROCESS_ERROR = -1,
    SB_PROCESS_INVALID = -2,
    SB_PROCESS_NO_MEMORY = -3,
    SB_PROCESS_NOT_FOUND = -4,
    SB_PROCESS_PERMISSION = -5,
    SB_PROCESS_TIMEOUT = -6,
    SB_PROCESS_WOULD_BLOCK = -7,
    SB_PROCESS_INTERRUPTED = -8,
    SB_PROCESS_UNSUPPORTED = -9,
    SB_PROCESS_BUSY = -10,
    SB_PROCESS_CLOSED = -11,
    SB_PROCESS_OVERFLOW = -12,
    SB_PROCESS_BROKEN_PIPE = -13
};

/* ============================================================
 * Process states
 * ============================================================ */

enum {
    SB_PROCESS_CREATED = 0,
    SB_PROCESS_RUNNING = 1,
    SB_PROCESS_EXITED = 2,
    SB_PROCESS_SIGNALED = 3,
    SB_PROCESS_FAILED = 4,
    SB_PROCESS_STOPPED = 5
};

/* ============================================================
 * Standard streams
 * ============================================================ */

enum {
    SB_PROCESS_STDIN = 0,
    SB_PROCESS_STDOUT = 1,
    SB_PROCESS_STDERR = 2
};

/* ============================================================
 * Process flags
 * ============================================================ */

#define SB_PROCESS_CAPTURE_STDOUT UINT32_C(1)
#define SB_PROCESS_CAPTURE_STDERR UINT32_C(2)
#define SB_PROCESS_REDIRECT_STDIN UINT32_C(4)
#define SB_PROCESS_MERGE_STDERR UINT32_C(8)
#define SB_PROCESS_NEW_GROUP UINT32_C(16)
#define SB_PROCESS_NO_WINDOW UINT32_C(32)
#define SB_PROCESS_CLEAR_ENVIRONMENT UINT32_C(64)
#define SB_PROCESS_SEARCH_PATH UINT32_C(128)

#define SB_PROCESS_DEFAULT_FLAGS \
    (SB_PROCESS_CAPTURE_STDOUT | \
     SB_PROCESS_CAPTURE_STDERR | \
     SB_PROCESS_REDIRECT_STDIN | \
     SB_PROCESS_NEW_GROUP | \
     SB_PROCESS_SEARCH_PATH)

#define SB_PROCESS_ALL_FLAGS UINT32_C(255)

/* ============================================================
 * Poll events
 * ============================================================ */

#define SB_PROCESS_EVENT_STDOUT UINT32_C(1)
#define SB_PROCESS_EVENT_STDERR UINT32_C(2)
#define SB_PROCESS_EVENT_STDIN UINT32_C(4)
#define SB_PROCESS_EVENT_EXIT UINT32_C(8)
#define SB_PROCESS_EVENT_ERROR UINT32_C(16)
#define SB_PROCESS_EVENT_HANGUP UINT32_C(32)
#define SB_PROCESS_EVENT_STOPPED UINT32_C(64)

/* ============================================================
 * Portable signals
 * ============================================================ */

enum {
    SB_PROCESS_SIGNAL_INTERRUPT = 1,
    SB_PROCESS_SIGNAL_TERMINATE = 2,
    SB_PROCESS_SIGNAL_KILL = 3,
    SB_PROCESS_SIGNAL_STOP = 4,
    SB_PROCESS_SIGNAL_CONTINUE = 5,
    SB_PROCESS_SIGNAL_HANGUP = 6,
    SB_PROCESS_SIGNAL_QUIT = 7,
    SB_PROCESS_SIGNAL_USER1 = 8,
    SB_PROCESS_SIGNAL_USER2 = 9
};

/* ============================================================
 * Public structures
 * ============================================================ */

typedef struct {
    uint32_t struct_size;
    uint32_t abi_version;

    const char *executable;

    const char *const *arguments;
    uint32_t argument_count;

    const char *const *environment;
    uint32_t environment_count;

    const char *working_directory;

    uint32_t flags;

    int64_t timeout_ms;

} ShoebillPosixProcessOptions;

typedef struct {
    int32_t state;
    int32_t exit_code;
    int32_t termination_signal;
    int32_t native_status;

    int64_t pid;
    int64_t process_group;

    int64_t started_ns;
    int64_t finished_ns;
    int64_t duration_ns;

    int64_t user_time_ns;
    int64_t system_time_ns;

    uint64_t stdout_bytes;
    uint64_t stderr_bytes;
    uint64_t stdin_bytes;

    bool exited_normally;
    bool signaled;
    bool timed_out;
    bool stopped;

} ShoebillPosixProcessResult;

typedef struct {
    pid_t pid;
    pid_t process_group;

    int stdin_fd;
    int stdout_fd;
    int stderr_fd;

    int32_t state;
    int32_t exit_code;
    int32_t termination_signal;
    int32_t native_status;

    uint32_t flags;

    int64_t started_ns;
    int64_t finished_ns;
    int64_t timeout_ms;

    uint64_t stdout_bytes;
    uint64_t stderr_bytes;
    uint64_t stdin_bytes;

    bool reaped;
    bool timed_out;

    bool stdout_eof;
    bool stderr_eof;

} ShoebillPosixProcess;

typedef struct {
    uint8_t *stdout_data;
    uint64_t stdout_length;

    uint8_t *stderr_data;
    uint64_t stderr_length;

    ShoebillPosixProcessResult result;

} ShoebillPosixProcessCapture;

/* ============================================================
 * Thread-local diagnostics
 * ============================================================ */

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;
static _Thread_local char sb_last_error[512];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t sb_status_from_errno(int value)
{
    switch (value) {
        case 0:
            return SB_PROCESS_OK;

        case EINVAL:
        case EBADF:
            return SB_PROCESS_INVALID;

        case ENOMEM:
            return SB_PROCESS_NO_MEMORY;

        case ENOENT:
        case ESRCH:
            return SB_PROCESS_NOT_FOUND;

        case EACCES:
        case EPERM:
            return SB_PROCESS_PERMISSION;

        case ETIMEDOUT:
            return SB_PROCESS_TIMEOUT;

        case EAGAIN:
            return SB_PROCESS_WOULD_BLOCK;

#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
            return SB_PROCESS_WOULD_BLOCK;
#endif

        case EINTR:
            return SB_PROCESS_INTERRUPTED;

        case ENOSYS:
        case ENOTSUP:
            return SB_PROCESS_UNSUPPORTED;

        case EBUSY:
            return SB_PROCESS_BUSY;

        case EOVERFLOW:
        case E2BIG:
        case ENAMETOOLONG:
            return SB_PROCESS_OVERFLOW;

        case EPIPE:
            return SB_PROCESS_BROKEN_PIPE;

        default:
            return SB_PROCESS_ERROR;
    }
}

static int32_t sb_error(
    int32_t status,
    int native_error,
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

static int32_t sb_native_error(
    int value,
    const char *operation
)
{
    char message[512];

    snprintf(
        message,
        sizeof(message),
        "%s: %s",
        operation,
        strerror(value)
    );

    return sb_error(
        sb_status_from_errno(value),
        value,
        message
    );
}

static int32_t sb_system_error(
    const char *operation
)
{
    return sb_native_error(errno, operation);
}

static void sb_clear_error(void)
{
    sb_last_status = SB_PROCESS_OK;
    sb_last_errno = 0;
    sb_last_error[0] = '\0';
}

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t sb_monotonic_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &value
        ) != 0) {

        return -1;
    }

    if (value.tv_sec >
        INT64_MAX / INT64_C(1000000000)) {

        return INT64_MAX;
    }

    return
        (int64_t)value.tv_sec *
        INT64_C(1000000000) +
        value.tv_nsec;
}

static int64_t sb_elapsed_ms(int64_t start)
{
    int64_t now = sb_monotonic_ns();

    if (now < 0 || start < 0 || now < start) {
        return -1;
    }

    return (now - start) / INT64_C(1000000);
}

static void sb_sleep_ms(uint32_t milliseconds)
{
    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;

    delay.tv_nsec =
        (long)(milliseconds % 1000) * 1000000L;

    while (
        nanosleep(&delay, &delay) != 0 &&
        errno == EINTR
    ) {
    }
}

/* ============================================================
 * Descriptor utilities
 * ============================================================ */

static void sb_close_fd(int *descriptor)
{
    if (descriptor && *descriptor >= 0) {
        int saved = errno;

        close(*descriptor);

        *descriptor = -1;

        errno = saved;
    }
}

static int32_t sb_set_cloexec(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return sb_system_error("fcntl F_GETFD");
    }

    if (fcntl(
            descriptor,
            F_SETFD,
            flags | FD_CLOEXEC
        ) < 0) {

        return sb_system_error("fcntl F_SETFD");
    }

    return SB_PROCESS_OK;
}

static int32_t sb_set_nonblocking(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return sb_system_error("fcntl F_GETFL");
    }

    if (fcntl(
            descriptor,
            F_SETFL,
            flags | O_NONBLOCK
        ) < 0) {

        return sb_system_error("fcntl F_SETFL");
    }

    return SB_PROCESS_OK;
}

static int32_t sb_move_descriptor(int *descriptor)
{
    if (*descriptor >= 3) {
        return SB_PROCESS_OK;
    }

    int replacement = fcntl(
        *descriptor,
        F_DUPFD_CLOEXEC,
        3
    );

    if (replacement < 0) {
        return sb_system_error("fcntl duplicate");
    }

    close(*descriptor);

    *descriptor = replacement;

    return SB_PROCESS_OK;
}

static int32_t sb_create_pipe(int descriptors[2])
{
    descriptors[0] = -1;
    descriptors[1] = -1;

    if (pipe(descriptors) != 0) {
        return sb_system_error("pipe");
    }

    int32_t status = sb_set_cloexec(descriptors[0]);

    if (status == SB_PROCESS_OK) {
        status = sb_set_cloexec(descriptors[1]);
    }

    if (status == SB_PROCESS_OK) {
        status = sb_move_descriptor(
            &descriptors[0]
        );
    }

    if (status == SB_PROCESS_OK) {
        status = sb_move_descriptor(
            &descriptors[1]
        );
    }

    if (status != SB_PROCESS_OK) {
        sb_close_fd(&descriptors[0]);
        sb_close_fd(&descriptors[1]);
    }

    return status;
}

static void sb_close_pipe(int descriptors[2])
{
    sb_close_fd(&descriptors[0]);
    sb_close_fd(&descriptors[1]);
}

/* ============================================================
 * Safe SIGPIPE handling
 * ============================================================ */

static ssize_t sb_write_without_sigpipe(
    int descriptor,
    const void *buffer,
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

    ssize_t written;

    do {
        written = write(
            descriptor,
            buffer,
            length
        );

    } while (written < 0 && errno == EINTR);

    int saved = errno;

    if (written < 0 &&
        saved == EPIPE &&
        !already_pending) {

        /*
         * Consume only the SIGPIPE generated by this
         * write, without changing global disposition.
         */

        if (sigpending(&pending) == 0 &&
            sigismember(&pending, SIGPIPE) == 1) {

            int received;

            sigwait(&blocked, &received);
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
 * Options
 * ============================================================ */

void shoebill_posix_process_options_init(
    ShoebillPosixProcessOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size = sizeof(*options);
    options->abi_version = SB_PROCESS_ABI_VERSION;
    options->flags = SB_PROCESS_DEFAULT_FLAGS;
    options->timeout_ms = -1;
}

static bool sb_valid_string(const char *value)
{
    return value && value[0] != '\0';
}

static bool sb_valid_environment_entry(
    const char *value
)
{
    if (!value) {
        return false;
    }

    const char *separator = strchr(value, '=');

    return separator && separator != value;
}

int32_t shoebill_posix_process_options_validate(
    const ShoebillPosixProcessOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SB_PROCESS_ABI_VERSION) {

        return SB_PROCESS_INVALID;
    }

    if (!sb_valid_string(options->executable)) {
        return SB_PROCESS_INVALID;
    }

    if (strlen(options->executable) >=
        SB_PROCESS_MAX_PATH) {

        return SB_PROCESS_OVERFLOW;
    }

    if (options->argument_count >
        SB_PROCESS_MAX_ARGUMENTS) {

        return SB_PROCESS_OVERFLOW;
    }

    if (options->environment_count >
        SB_PROCESS_MAX_ENVIRONMENT) {

        return SB_PROCESS_OVERFLOW;
    }

    if (options->argument_count &&
        !options->arguments) {

        return SB_PROCESS_INVALID;
    }

    if (options->environment_count &&
        !options->environment) {

        return SB_PROCESS_INVALID;
    }

    if (options->flags & ~SB_PROCESS_ALL_FLAGS) {
        return SB_PROCESS_INVALID;
    }

    if ((options->flags &
            SB_PROCESS_MERGE_STDERR) &&
        !(options->flags &
            SB_PROCESS_CAPTURE_STDOUT)) {

        return SB_PROCESS_INVALID;
    }

    if (options->timeout_ms < -1) {
        return SB_PROCESS_INVALID;
    }

    for (uint32_t i = 0;
         i < options->argument_count;
         ++i) {

        if (!options->arguments[i]) {
            return SB_PROCESS_INVALID;
        }
    }

    for (uint32_t i = 0;
         i < options->environment_count;
         ++i) {

        if (!sb_valid_environment_entry(
                options->environment[i]
            )) {

            return SB_PROCESS_INVALID;
        }
    }

    if (options->working_directory &&
        !options->working_directory[0]) {

        return SB_PROCESS_INVALID;
    }

    return SB_PROCESS_OK;
}

/* ============================================================
 * Argument construction
 * ============================================================ */

static char **sb_build_arguments(
    const ShoebillPosixProcessOptions *options
)
{
    size_t count =
        (size_t)options->argument_count + 2;

    char **arguments = calloc(
        count,
        sizeof(char *)
    );

    if (!arguments) {
        return NULL;
    }

    arguments[0] = (char *)options->executable;

    for (uint32_t i = 0;
         i < options->argument_count;
         ++i) {

        arguments[i + 1] =
            (char *)options->arguments[i];
    }

    arguments[count - 1] = NULL;

    return arguments;
}

/* ============================================================
 * Environment construction
 * ============================================================ */

static size_t sb_environment_name_length(
    const char *entry
)
{
    const char *separator = strchr(entry, '=');

    return separator
        ? (size_t)(separator - entry)
        : strlen(entry);
}

static bool sb_environment_same_name(
    const char *left,
    const char *right
)
{
    size_t a = sb_environment_name_length(left);
    size_t b = sb_environment_name_length(right);

    return a == b &&
        memcmp(left, right, a) == 0;
}

static char **sb_build_environment(
    const ShoebillPosixProcessOptions *options
)
{
    size_t inherited = 0;

    bool clear =
        (options->flags &
            SB_PROCESS_CLEAR_ENVIRONMENT) != 0;

    if (!clear && environ) {
        while (environ[inherited]) {
            if (inherited >=
                SB_PROCESS_MAX_ENVIRONMENT) {

                errno = E2BIG;
                return NULL;
            }

            ++inherited;
        }
    }

    size_t capacity =
        inherited +
        options->environment_count +
        1;

    char **environment = calloc(
        capacity,
        sizeof(char *)
    );

    if (!environment) {
        return NULL;
    }

    size_t count = 0;

    for (size_t i = 0; i < inherited; ++i) {
        environment[count++] = environ[i];
    }

    for (uint32_t i = 0;
         i < options->environment_count;
         ++i) {

        const char *entry =
            options->environment[i];

        bool replaced = false;

        for (size_t j = 0; j < count; ++j) {
            if (sb_environment_same_name(
                    environment[j],
                    entry
                )) {

                environment[j] = (char *)entry;

                replaced = true;

                break;
            }
        }

        if (!replaced) {
            environment[count++] = (char *)entry;
        }
    }

    environment[count] = NULL;

    return environment;
}

/* ============================================================
 * Process allocation
 * ============================================================ */

static ShoebillPosixProcess *sb_allocate_process(void)
{
    ShoebillPosixProcess *process = calloc(
        1,
        sizeof(*process)
    );

    if (!process) {
        return NULL;
    }

    process->pid = -1;
    process->process_group = -1;

    process->stdin_fd = -1;
    process->stdout_fd = -1;
    process->stderr_fd = -1;

    process->state = SB_PROCESS_CREATED;

    process->exit_code = -1;
    process->started_ns = -1;
    process->finished_ns = -1;
    process->timeout_ms = -1;

    return process;
}

/* ============================================================
 * Spawn file actions
 * ============================================================ */

static int sb_add_close(
    posix_spawn_file_actions_t *actions,
    int descriptor
)
{
    if (descriptor < 0) {
        return 0;
    }

    return posix_spawn_file_actions_addclose(
        actions,
        descriptor
    );
}

static int sb_add_pipe_actions(
    posix_spawn_file_actions_t *actions,
    int descriptors[2],
    int child_end,
    int destination
)
{
    int result =
        posix_spawn_file_actions_adddup2(
            actions,
            descriptors[child_end],
            destination
        );

    if (result != 0) {
        return result;
    }

    result = sb_add_close(
        actions,
        descriptors[0]
    );

    if (result != 0) {
        return result;
    }

    return sb_add_close(
        actions,
        descriptors[1]
    );
}

/* ============================================================
 * Process spawning
 * ============================================================ */

ShoebillPosixProcess *shoebill_posix_process_spawn(
    const ShoebillPosixProcessOptions *options
)
{
    sb_clear_error();

    int32_t validation =
        shoebill_posix_process_options_validate(
            options
        );

    if (validation != SB_PROCESS_OK) {
        sb_error(
            validation,
            EINVAL,
            "invalid process options"
        );

        return NULL;
    }

#ifndef SHOEBILL_HAVE_SPAWN_CHDIR

    if (options->working_directory) {
        sb_error(
            SB_PROCESS_UNSUPPORTED,
            ENOTSUP,
            "spawn working directory unavailable"
        );

        return NULL;
    }

#endif

    ShoebillPosixProcess *process =
        sb_allocate_process();

    if (!process) {
        sb_native_error(ENOMEM, "calloc");
        return NULL;
    }

    char **arguments = sb_build_arguments(options);

    char **environment =
        sb_build_environment(options);

    if (!arguments || !environment) {
        int saved = errno ? errno : ENOMEM;

        free(arguments);
        free(environment);
        free(process);

        sb_native_error(saved, "process arguments");

        return NULL;
    }

    int input_pipe[2] = {-1, -1};
    int output_pipe[2] = {-1, -1};
    int error_pipe[2] = {-1, -1};

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    bool actions_initialized = false;
    bool attributes_initialized = false;

    int result = 0;

    uint32_t flags = options->flags;

    if (flags & SB_PROCESS_REDIRECT_STDIN) {
        if (sb_create_pipe(input_pipe) !=
            SB_PROCESS_OK) {

            goto failure;
        }

        if (sb_set_nonblocking(input_pipe[1]) !=
            SB_PROCESS_OK) {

            goto failure;
        }
    }

    if (flags & SB_PROCESS_CAPTURE_STDOUT) {
        if (sb_create_pipe(output_pipe) !=
            SB_PROCESS_OK) {

            goto failure;
        }

        if (sb_set_nonblocking(output_pipe[0]) !=
            SB_PROCESS_OK) {

            goto failure;
        }
    }

    if ((flags & SB_PROCESS_CAPTURE_STDERR) &&
        !(flags & SB_PROCESS_MERGE_STDERR)) {

        if (sb_create_pipe(error_pipe) !=
            SB_PROCESS_OK) {

            goto failure;
        }

        if (sb_set_nonblocking(error_pipe[0]) !=
            SB_PROCESS_OK) {

            goto failure;
        }
    }

    result = posix_spawn_file_actions_init(
        &actions
    );

    if (result != 0) {
        goto spawn_failure;
    }

    actions_initialized = true;

    result = posix_spawnattr_init(&attributes);

    if (result != 0) {
        goto spawn_failure;
    }

    attributes_initialized = true;

    if (input_pipe[0] >= 0) {
        result = sb_add_pipe_actions(
            &actions,
            input_pipe,
            0,
            STDIN_FILENO
        );

        if (result != 0) {
            goto spawn_failure;
        }
    }

    if (output_pipe[1] >= 0) {
        result = sb_add_pipe_actions(
            &actions,
            output_pipe,
            1,
            STDOUT_FILENO
        );

        if (result != 0) {
            goto spawn_failure;
        }
    }

    if (flags & SB_PROCESS_MERGE_STDERR) {
        result =
            posix_spawn_file_actions_adddup2(
                &actions,
                STDOUT_FILENO,
                STDERR_FILENO
            );

        if (result != 0) {
            goto spawn_failure;
        }

    } else if (error_pipe[1] >= 0) {
        result = sb_add_pipe_actions(
            &actions,
            error_pipe,
            1,
            STDERR_FILENO
        );

        if (result != 0) {
            goto spawn_failure;
        }
    }

#ifdef SHOEBILL_HAVE_SPAWN_CHDIR

    if (options->working_directory) {
        result =
            posix_spawn_file_actions_addchdir_np(
                &actions,
                options->working_directory
            );

        if (result != 0) {
            goto spawn_failure;
        }
    }

#endif

    sigset_t signal_mask;
    sigset_t signal_defaults;

    sigemptyset(&signal_mask);
    sigemptyset(&signal_defaults);

    sigaddset(&signal_defaults, SIGPIPE);
    sigaddset(&signal_defaults, SIGINT);
    sigaddset(&signal_defaults, SIGTERM);
    sigaddset(&signal_defaults, SIGHUP);
    sigaddset(&signal_defaults, SIGQUIT);

    result = posix_spawnattr_setsigmask(
        &attributes,
        &signal_mask
    );

    if (result != 0) {
        goto spawn_failure;
    }

    result = posix_spawnattr_setsigdefault(
        &attributes,
        &signal_defaults
    );

    if (result != 0) {
        goto spawn_failure;
    }

    short spawn_flags =
        POSIX_SPAWN_SETSIGMASK |
        POSIX_SPAWN_SETSIGDEF;

    if (flags & SB_PROCESS_NEW_GROUP) {
        result = posix_spawnattr_setpgroup(
            &attributes,
            0
        );

        if (result != 0) {
            goto spawn_failure;
        }

        spawn_flags |= POSIX_SPAWN_SETPGROUP;
    }

    result = posix_spawnattr_setflags(
        &attributes,
        spawn_flags
    );

    if (result != 0) {
        goto spawn_failure;
    }

    process->started_ns = sb_monotonic_ns();

    if (flags & SB_PROCESS_SEARCH_PATH) {
        result = posix_spawnp(
            &process->pid,
            options->executable,
            &actions,
            &attributes,
            arguments,
            environment
        );

    } else {
        result = posix_spawn(
            &process->pid,
            options->executable,
            &actions,
            &attributes,
            arguments,
            environment
        );
    }

    if (result != 0) {
        goto spawn_failure;
    }

    process->state = SB_PROCESS_RUNNING;
    process->flags = flags;
    process->timeout_ms = options->timeout_ms;

    if (flags & SB_PROCESS_NEW_GROUP) {
        process->process_group = process->pid;
    }

    sb_close_fd(&input_pipe[0]);
    sb_close_fd(&output_pipe[1]);
    sb_close_fd(&error_pipe[1]);

    process->stdin_fd = input_pipe[1];
    process->stdout_fd = output_pipe[0];
    process->stderr_fd = error_pipe[0];

    process->stdout_eof =
        process->stdout_fd < 0;

    process->stderr_eof =
        process->stderr_fd < 0;

    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);

    free(arguments);
    free(environment);

    return process;

spawn_failure:

    sb_native_error(result, "posix_spawn");

failure:

    if (actions_initialized) {
        posix_spawn_file_actions_destroy(
            &actions
        );
    }

    if (attributes_initialized) {
        posix_spawnattr_destroy(&attributes);
    }

    sb_close_pipe(input_pipe);
    sb_close_pipe(output_pipe);
    sb_close_pipe(error_pipe);

    free(arguments);
    free(environment);
    free(process);

    return NULL;
}

/* ============================================================
 * Simplified spawning
 * ============================================================ */

ShoebillPosixProcess *shoebill_posix_process_start(
    const char *executable,
    const char *const *arguments,
    uint32_t argument_count
)
{
    ShoebillPosixProcessOptions options;

    shoebill_posix_process_options_init(
        &options
    );

    options.executable = executable;
    options.arguments = arguments;
    options.argument_count = argument_count;

    return shoebill_posix_process_spawn(
        &options
    );
}

/* ============================================================
 * Process status
 * ============================================================ */

static bool sb_process_active(
    const ShoebillPosixProcess *process
)
{
    return process &&
        !process->reaped &&
        (
            process->state == SB_PROCESS_RUNNING ||
            process->state == SB_PROCESS_STOPPED
        );
}

static void sb_apply_wait_status(
    ShoebillPosixProcess *process,
    int status
)
{
    process->native_status = status;

    if (WIFEXITED(status)) {
        process->state = SB_PROCESS_EXITED;
        process->exit_code = WEXITSTATUS(status);
        process->reaped = true;

    } else if (WIFSIGNALED(status)) {
        process->state = SB_PROCESS_SIGNALED;

        process->termination_signal =
            WTERMSIG(status);

        process->exit_code = -1;
        process->reaped = true;

    } else if (WIFSTOPPED(status)) {
        process->state = SB_PROCESS_STOPPED;

        process->termination_signal =
            WSTOPSIG(status);

#ifdef WIFCONTINUED

    } else if (WIFCONTINUED(status)) {
        process->state = SB_PROCESS_RUNNING;
        process->termination_signal = 0;

#endif
    }

    if (process->reaped) {
        process->finished_ns = sb_monotonic_ns();

        sb_close_fd(&process->stdin_fd);
    }
}

int32_t shoebill_posix_process_update(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    if (process->reaped) {
        return SB_PROCESS_OK;
    }

    if (process->pid <= 0) {
        return SB_PROCESS_INVALID;
    }

    int status = 0;

    int flags = WNOHANG | WUNTRACED;

#ifdef WCONTINUED
    flags |= WCONTINUED;
#endif

    pid_t result;

    do {
        result = waitpid(
            process->pid,
            &status,
            flags
        );

    } while (result < 0 && errno == EINTR);

    if (result == 0) {
        return SB_PROCESS_OK;
    }

    if (result < 0) {
        if (errno == ECHILD) {
            process->state = SB_PROCESS_FAILED;
            process->reaped = true;
            process->finished_ns =
                sb_monotonic_ns();

            sb_close_fd(&process->stdin_fd);
        }

        return sb_system_error("waitpid");
    }

    sb_apply_wait_status(process, status);

    return SB_PROCESS_OK;
}

bool shoebill_posix_process_running(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return false;
    }

    if (shoebill_posix_process_update(process) <
        0) {

        return false;
    }

    return sb_process_active(process);
}

bool shoebill_posix_process_exited(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return false;
    }

    shoebill_posix_process_update(process);

    return process->reaped;
}

int32_t shoebill_posix_process_state(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    return status < 0
        ? status
        : process->state;
}

int64_t shoebill_posix_process_pid(
    const ShoebillPosixProcess *process
)
{
    return process
        ? (int64_t)process->pid
        : -1;
}

int64_t shoebill_posix_process_group(
    const ShoebillPosixProcess *process
)
{
    return process
        ? (int64_t)process->process_group
        : -1;
}

/* ============================================================
 * Standard stream access
 * ============================================================ */

int32_t shoebill_posix_process_descriptor(
    const ShoebillPosixProcess *process,
    int32_t stream
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    switch (stream) {
        case SB_PROCESS_STDIN:
            return process->stdin_fd;

        case SB_PROCESS_STDOUT:
            return process->stdout_fd;

        case SB_PROCESS_STDERR:
            return process->stderr_fd;

        default:
            return SB_PROCESS_INVALID;
    }
}

int32_t shoebill_posix_process_close_stdin(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    sb_close_fd(&process->stdin_fd);

    return SB_PROCESS_OK;
}

int32_t shoebill_posix_process_close_stdout(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    sb_close_fd(&process->stdout_fd);

    process->stdout_eof = true;

    return SB_PROCESS_OK;
}

int32_t shoebill_posix_process_close_stderr(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    sb_close_fd(&process->stderr_fd);

    process->stderr_eof = true;

    return SB_PROCESS_OK;
}

/* ============================================================
 * Nonblocking output
 * ============================================================ */

static void sb_add_bytes(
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

int64_t shoebill_posix_process_read(
    ShoebillPosixProcess *process,
    int32_t stream,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (!process ||
        (!buffer && capacity != 0) ||
        capacity > SIZE_MAX) {

        return SB_PROCESS_INVALID;
    }

    int *descriptor;
    bool *eof;
    uint64_t *counter;

    switch (stream) {
        case SB_PROCESS_STDOUT:
            descriptor = &process->stdout_fd;
            eof = &process->stdout_eof;
            counter = &process->stdout_bytes;
            break;

        case SB_PROCESS_STDERR:
            descriptor = &process->stderr_fd;
            eof = &process->stderr_eof;
            counter = &process->stderr_bytes;
            break;

        default:
            return SB_PROCESS_INVALID;
    }

    if (*eof) {
        return 0;
    }

    if (*descriptor < 0) {
        return SB_PROCESS_CLOSED;
    }

    if (capacity == 0) {
        return 0;
    }

    size_t amount =
        capacity > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)capacity;

    ssize_t result;

    do {
        result = read(
            *descriptor,
            buffer,
            amount
        );

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("process read");
    }

    if (result == 0) {
        sb_close_fd(descriptor);

        *eof = true;

        return 0;
    }

    sb_add_bytes(counter, (uint64_t)result);

    return (int64_t)result;
}

int64_t shoebill_posix_process_read_stdout(
    ShoebillPosixProcess *process,
    uint8_t *buffer,
    uint64_t capacity
)
{
    return shoebill_posix_process_read(
        process,
        SB_PROCESS_STDOUT,
        buffer,
        capacity
    );
}

int64_t shoebill_posix_process_read_stderr(
    ShoebillPosixProcess *process,
    uint8_t *buffer,
    uint64_t capacity
)
{
    return shoebill_posix_process_read(
        process,
        SB_PROCESS_STDERR,
        buffer,
        capacity
    );
}

/* ============================================================
 * Nonblocking input
 * ============================================================ */

int64_t shoebill_posix_process_write(
    ShoebillPosixProcess *process,
    const uint8_t *buffer,
    uint64_t length
)
{
    if (!process ||
        (!buffer && length != 0) ||
        length > SIZE_MAX) {

        return SB_PROCESS_INVALID;
    }

    if (process->stdin_fd < 0) {
        return SB_PROCESS_CLOSED;
    }

    if (length == 0) {
        return 0;
    }

    size_t amount =
        length > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)length;

    ssize_t result = sb_write_without_sigpipe(
        process->stdin_fd,
        buffer,
        amount
    );

    if (result < 0) {
        int32_t status =
            sb_system_error("process write");

        if (status == SB_PROCESS_BROKEN_PIPE) {
            sb_close_fd(&process->stdin_fd);
        }

        return status;
    }

    sb_add_bytes(
        &process->stdin_bytes,
        (uint64_t)result
    );

    return (int64_t)result;
}

int64_t shoebill_posix_process_write_string(
    ShoebillPosixProcess *process,
    const char *value
)
{
    if (!value) {
        return SB_PROCESS_INVALID;
    }

    return shoebill_posix_process_write(
        process,
        (const uint8_t *)value,
        strlen(value)
    );
}

/* ============================================================
 * Polling
 * ============================================================ */

int32_t shoebill_posix_process_poll(
    ShoebillPosixProcess *process,
    int32_t timeout_ms,
    uint32_t *events
)
{
    if (!process ||
        !events ||
        timeout_ms < -1) {

        return SB_PROCESS_INVALID;
    }

    *events = 0;

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (process->reaped) {
        *events |= SB_PROCESS_EVENT_EXIT;
    }

    if (process->state == SB_PROCESS_STOPPED) {
        *events |= SB_PROCESS_EVENT_STOPPED;
    }

    struct pollfd descriptors[3];

    uint32_t event_map[3];

    nfds_t count = 0;

    if (process->stdout_fd >= 0) {
        descriptors[count].fd =
            process->stdout_fd;

        descriptors[count].events = POLLIN;
        descriptors[count].revents = 0;

        event_map[count++] =
            SB_PROCESS_EVENT_STDOUT;
    }

    if (process->stderr_fd >= 0) {
        descriptors[count].fd =
            process->stderr_fd;

        descriptors[count].events = POLLIN;
        descriptors[count].revents = 0;

        event_map[count++] =
            SB_PROCESS_EVENT_STDERR;
    }

    if (process->stdin_fd >= 0) {
        descriptors[count].fd =
            process->stdin_fd;

        descriptors[count].events = POLLOUT;
        descriptors[count].revents = 0;

        event_map[count++] =
            SB_PROCESS_EVENT_STDIN;
    }

    /*
     * Periodically check waitpid even when no
     * descriptor activity is available.
     */

    int effective_timeout = timeout_ms;

    if (!process->reaped &&
        (effective_timeout < 0 ||
         effective_timeout > 100)) {

        effective_timeout = 100;
    }

    if (*events & SB_PROCESS_EVENT_EXIT) {
        effective_timeout = 0;
    }

    int result = poll(
        descriptors,
        count,
        effective_timeout
    );

    if (result < 0) {
        return sb_system_error("poll");
    }

    for (nfds_t i = 0; i < count; ++i) {
        short ready = descriptors[i].revents;

        if (ready & (POLLIN | POLLOUT)) {
            *events |= event_map[i];
        }

        if (ready & POLLHUP) {
            *events |= SB_PROCESS_EVENT_HANGUP;

            if (event_map[i] !=
                SB_PROCESS_EVENT_STDIN) {

                *events |= event_map[i];
            }
        }

        if (ready & (POLLERR | POLLNVAL)) {
            *events |= SB_PROCESS_EVENT_ERROR;
        }
    }

    status = shoebill_posix_process_update(
        process
    );

    if (status < 0) {
        return status;
    }

    if (process->reaped) {
        *events |= SB_PROCESS_EVENT_EXIT;
    }

    return SB_PROCESS_OK;
}

/* ============================================================
 * Signal conversion
 * ============================================================ */

static int sb_native_signal(int32_t signal_id)
{
    switch (signal_id) {
        case SB_PROCESS_SIGNAL_INTERRUPT:
            return SIGINT;

        case SB_PROCESS_SIGNAL_TERMINATE:
            return SIGTERM;

        case SB_PROCESS_SIGNAL_KILL:
            return SIGKILL;

        case SB_PROCESS_SIGNAL_STOP:
            return SIGSTOP;

        case SB_PROCESS_SIGNAL_CONTINUE:
            return SIGCONT;

        case SB_PROCESS_SIGNAL_HANGUP:
            return SIGHUP;

        case SB_PROCESS_SIGNAL_QUIT:
            return SIGQUIT;

        case SB_PROCESS_SIGNAL_USER1:
            return SIGUSR1;

        case SB_PROCESS_SIGNAL_USER2:
            return SIGUSR2;

        default:
            return -1;
    }
}

int32_t shoebill_posix_process_signal(
    ShoebillPosixProcess *process,
    int32_t signal_id,
    bool entire_group
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    int signal_number =
        sb_native_signal(signal_id);

    if (signal_number < 0) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (!sb_process_active(process)) {
        return SB_PROCESS_CLOSED;
    }

    pid_t target = process->pid;

    if (entire_group) {
        if (process->process_group <= 1) {
            return SB_PROCESS_UNSUPPORTED;
        }

        target = -process->process_group;
    }

    if (kill(target, signal_number) != 0) {
        return sb_system_error("kill");
    }

    return SB_PROCESS_OK;
}

int32_t shoebill_posix_process_interrupt(
    ShoebillPosixProcess *process
)
{
    return shoebill_posix_process_signal(
        process,
        SB_PROCESS_SIGNAL_INTERRUPT,
        process && process->process_group > 1
    );
}

int32_t shoebill_posix_process_pause(
    ShoebillPosixProcess *process
)
{
    return shoebill_posix_process_signal(
        process,
        SB_PROCESS_SIGNAL_STOP,
        false
    );
}

int32_t shoebill_posix_process_resume(
    ShoebillPosixProcess *process
)
{
    return shoebill_posix_process_signal(
        process,
        SB_PROCESS_SIGNAL_CONTINUE,
        false
    );
}

int32_t shoebill_posix_process_kill(
    ShoebillPosixProcess *process
)
{
    return shoebill_posix_process_signal(
        process,
        SB_PROCESS_SIGNAL_KILL,
        process && process->process_group > 1
    );
}

/* ============================================================
 * Waiting
 *
 * Captured output must be drained by the caller.
 * Use communicate() for automatic concurrent draining.
 * ============================================================ */

int32_t shoebill_posix_process_wait(
    ShoebillPosixProcess *process,
    int64_t timeout_ms
)
{
    if (!process || timeout_ms < -1) {
        return SB_PROCESS_INVALID;
    }

    int64_t start = sb_monotonic_ns();

    if (timeout_ms >= 0 && start < 0) {
        return SB_PROCESS_ERROR;
    }

    for (;;) {
        int32_t status =
            shoebill_posix_process_update(
                process
            );

        if (status < 0) {
            return status;
        }

        if (process->reaped) {
            return SB_PROCESS_OK;
        }

        if (timeout_ms >= 0 &&
            sb_elapsed_ms(start) >= timeout_ms) {

            return SB_PROCESS_TIMEOUT;
        }

        sb_sleep_ms(5);
    }
}

int32_t shoebill_posix_process_terminate(
    ShoebillPosixProcess *process,
    int64_t grace_ms
)
{
    if (!process || grace_ms < 0) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (process->reaped) {
        return SB_PROCESS_OK;
    }

    bool group = process->process_group > 1;

    status = shoebill_posix_process_signal(
        process,
        SB_PROCESS_SIGNAL_TERMINATE,
        group
    );

    if (status != SB_PROCESS_OK &&
        status != SB_PROCESS_CLOSED) {

        return status;
    }

    if (process->state == SB_PROCESS_STOPPED) {
        shoebill_posix_process_signal(
            process,
            SB_PROCESS_SIGNAL_CONTINUE,
            group
        );
    }

    status = shoebill_posix_process_wait(
        process,
        grace_ms
    );

    if (status != SB_PROCESS_TIMEOUT) {
        return status;
    }

    status = shoebill_posix_process_kill(
        process
    );

    if (status != SB_PROCESS_OK &&
        status != SB_PROCESS_CLOSED) {

        return status;
    }

    return shoebill_posix_process_wait(
        process,
        SB_PROCESS_TERMINATION_GRACE_MS
    );
}

/* ============================================================
 * Execution timeout
 * ============================================================ */

int32_t shoebill_posix_process_check_timeout(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (process->reaped ||
        process->timeout_ms < 0) {

        return SB_PROCESS_OK;
    }

    int64_t elapsed = sb_elapsed_ms(
        process->started_ns
    );

    if (elapsed < 0) {
        return SB_PROCESS_ERROR;
    }

    if (elapsed < process->timeout_ms) {
        return SB_PROCESS_OK;
    }

    process->timed_out = true;

    status = shoebill_posix_process_terminate(
        process,
        SB_PROCESS_TERMINATION_GRACE_MS
    );

    return status < 0
        ? status
        : SB_PROCESS_TIMEOUT;
}

/* ============================================================
 * Result extraction
 * ============================================================ */

int32_t shoebill_posix_process_result(
    ShoebillPosixProcess *process,
    ShoebillPosixProcessResult *output
)
{
    if (!process || !output) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    memset(output, 0, sizeof(*output));

    output->state = process->state;
    output->exit_code = process->exit_code;

    output->termination_signal =
        process->termination_signal;

    output->native_status =
        process->native_status;

    output->pid = process->pid;

    output->process_group =
        process->process_group;

    output->started_ns = process->started_ns;
    output->finished_ns = process->finished_ns;

    int64_t end = process->finished_ns >= 0
        ? process->finished_ns
        : sb_monotonic_ns();

    output->duration_ns =
        process->started_ns >= 0 &&
        end >= process->started_ns
            ? end - process->started_ns
            : -1;

    /*
     * Per-child resource accounting requires
     * a wait4() extension or another backend.
     */

    output->user_time_ns = -1;
    output->system_time_ns = -1;

    output->stdout_bytes = process->stdout_bytes;
    output->stderr_bytes = process->stderr_bytes;
    output->stdin_bytes = process->stdin_bytes;

    output->exited_normally =
        process->state == SB_PROCESS_EXITED;

    output->signaled =
        process->state == SB_PROCESS_SIGNALED;

    output->stopped =
        process->state == SB_PROCESS_STOPPED;

    output->timed_out = process->timed_out;

    return SB_PROCESS_OK;
}

int32_t shoebill_posix_process_exit_code(
    ShoebillPosixProcess *process,
    int32_t *output
)
{
    if (!process || !output) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (!process->reaped) {
        return SB_PROCESS_BUSY;
    }

    if (process->state != SB_PROCESS_EXITED) {
        return SB_PROCESS_ERROR;
    }

    *output = process->exit_code;

    return SB_PROCESS_OK;
}

bool shoebill_posix_process_success(
    ShoebillPosixProcess *process
)
{
    int32_t exit_code;

    return shoebill_posix_process_exit_code(
        process,
        &exit_code
    ) == SB_PROCESS_OK &&
        exit_code == 0;
}

/* ============================================================
 * Dynamic capture buffers
 * ============================================================ */

typedef struct {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
    uint64_t maximum;

} SbCaptureBuffer;

static int32_t sb_capture_append(
    SbCaptureBuffer *buffer,
    const uint8_t *data,
    uint64_t length
)
{
    if (length > buffer->maximum -
        buffer->length) {

        return SB_PROCESS_OVERFLOW;
    }

    uint64_t required =
        buffer->length + length;

    if (!buffer->data ||
        required > buffer->capacity) {

        uint64_t capacity = buffer->capacity;

        if (capacity == 0) {
            capacity = buffer->maximum < 4096
                ? buffer->maximum
                : 4096;
        }

        while (capacity < required) {
            if (capacity > buffer->maximum / 2) {
                capacity = buffer->maximum;
            } else {
                capacity *= 2;
            }
        }

        uint8_t *replacement = realloc(
            buffer->data,
            (size_t)capacity + 1
        );

        if (!replacement) {
            return SB_PROCESS_NO_MEMORY;
        }

        buffer->data = replacement;
        buffer->capacity = capacity;
    }

    if (length > 0) {
        memcpy(
            buffer->data + buffer->length,
            data,
            (size_t)length
        );
    }

    buffer->length = required;
    buffer->data[required] = 0;

    return SB_PROCESS_OK;
}

static int32_t sb_capture_read(
    ShoebillPosixProcess *process,
    int32_t stream,
    SbCaptureBuffer *capture
)
{
    uint8_t buffer[SB_PROCESS_BUFFER_SIZE];

    /*
     * Bound work per iteration to prevent stdout
     * from starving stderr or stdin.
     */

    for (unsigned iteration = 0;
         iteration < 4;
         ++iteration) {

        int64_t count =
            shoebill_posix_process_read(
                process,
                stream,
                buffer,
                sizeof(buffer)
            );

        if (count == SB_PROCESS_WOULD_BLOCK) {
            return SB_PROCESS_OK;
        }

        if (count < 0) {
            return (int32_t)count;
        }

        if (count == 0) {
            return SB_PROCESS_OK;
        }

        int32_t status = sb_capture_append(
            capture,
            buffer,
            (uint64_t)count
        );

        if (status < 0) {
            return status;
        }
    }

    return SB_PROCESS_OK;
}

/* ============================================================
 * Concurrent process communication
 *
 * Reads stdout and stderr while writing stdin.
 * Prevents ordinary pipe-capacity deadlocks.
 * ============================================================ */

int32_t shoebill_posix_process_communicate(
    ShoebillPosixProcess *process,
    const uint8_t *input,
    uint64_t input_length,
    uint64_t maximum_output,
    int64_t timeout_ms,
    ShoebillPosixProcessCapture *output
)
{
    if (!process ||
        !output ||
        (!input && input_length != 0) ||
        input_length > SIZE_MAX ||
        maximum_output > SIZE_MAX - 1 ||
        timeout_ms < -1) {

        return SB_PROCESS_INVALID;
    }

    if (input_length &&
        process->stdin_fd < 0) {

        return SB_PROCESS_CLOSED;
    }

    memset(output, 0, sizeof(*output));

    SbCaptureBuffer standard_output = {
        .maximum = maximum_output
    };

    SbCaptureBuffer standard_error = {
        .maximum = maximum_output
    };

    int64_t start = sb_monotonic_ns();

    if (start < 0) {
        return SB_PROCESS_ERROR;
    }

    uint64_t written = 0;

    int32_t status = SB_PROCESS_OK;

    if (input_length == 0) {
        shoebill_posix_process_close_stdin(
            process
        );
    }

    for (;;) {
        status = shoebill_posix_process_update(
            process
        );

        if (status < 0) {
            break;
        }

        if (process->reaped &&
            process->stdout_eof &&
            process->stderr_eof) {

            break;
        }

        if (timeout_ms >= 0 &&
            sb_elapsed_ms(start) >= timeout_ms) {

            process->timed_out = true;
            status = SB_PROCESS_TIMEOUT;

            break;
        }

        if (process->stdout_fd >= 0) {
            status = sb_capture_read(
                process,
                SB_PROCESS_STDOUT,
                &standard_output
            );

            if (status < 0) {
                break;
            }
        }

        if (process->stderr_fd >= 0) {
            status = sb_capture_read(
                process,
                SB_PROCESS_STDERR,
                &standard_error
            );

            if (status < 0) {
                break;
            }
        }

        if (process->stdin_fd >= 0 &&
            written < input_length) {

            uint64_t remaining =
                input_length - written;

            uint64_t amount =
                remaining > SB_PROCESS_BUFFER_SIZE
                    ? SB_PROCESS_BUFFER_SIZE
                    : remaining;

            int64_t result =
                shoebill_posix_process_write(
                    process,
                    input + written,
                    amount
                );

            if (result ==
                SB_PROCESS_BROKEN_PIPE) {

                shoebill_posix_process_close_stdin(
                    process
                );

            } else if (
                result < 0 &&
                result != SB_PROCESS_WOULD_BLOCK
            ) {
                status = (int32_t)result;
                break;

            } else if (result > 0) {
                written += (uint64_t)result;
            }
        }

        if (written == input_length) {
            shoebill_posix_process_close_stdin(
                process
            );
        }

        struct pollfd descriptors[3];

        nfds_t count = 0;

        if (process->stdout_fd >= 0) {
            descriptors[count++] =
                (struct pollfd){
                    .fd = process->stdout_fd,
                    .events = POLLIN
                };
        }

        if (process->stderr_fd >= 0) {
            descriptors[count++] =
                (struct pollfd){
                    .fd = process->stderr_fd,
                    .events = POLLIN
                };
        }

        if (process->stdin_fd >= 0 &&
            written < input_length) {

            descriptors[count++] =
                (struct pollfd){
                    .fd = process->stdin_fd,
                    .events = POLLOUT
                };
        }

        int delay = 20;

        if (timeout_ms >= 0) {
            int64_t remaining =
                timeout_ms - sb_elapsed_ms(start);

            if (remaining < delay) {
                delay = remaining > 0
                    ? (int)remaining
                    : 0;
            }
        }

        int ready = poll(
            descriptors,
            count,
            delay
        );

        if (ready < 0 && errno != EINTR) {
            status = sb_system_error("poll");
            break;
        }
    }

    if (status < 0) {
        shoebill_posix_process_close_stdin(
            process
        );

        if (sb_process_active(process)) {
            shoebill_posix_process_terminate(
                process,
                SB_PROCESS_TERMINATION_GRACE_MS
            );
        }

        shoebill_posix_process_close_stdout(
            process
        );

        shoebill_posix_process_close_stderr(
            process
        );
    }

    /*
     * Return captured partial output even on error.
     * Caller always releases it with capture_free().
     */

    output->stdout_data = standard_output.data;
    output->stdout_length = standard_output.length;

    output->stderr_data = standard_error.data;
    output->stderr_length = standard_error.length;

    int32_t result_status =
        shoebill_posix_process_result(
            process,
            &output->result
        );

    return status < 0
        ? status
        : result_status;
}

/* ============================================================
 * Capture lifecycle
 * ============================================================ */

void shoebill_posix_process_capture_free(
    ShoebillPosixProcessCapture *capture
)
{
    if (!capture) {
        return;
    }

    free(capture->stdout_data);
    free(capture->stderr_data);

    memset(capture, 0, sizeof(*capture));
}

/* ============================================================
 * Process destruction
 * ============================================================ */

int32_t shoebill_posix_process_destroy(
    ShoebillPosixProcess *process
)
{
    if (!process) {
        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0 && !process->reaped) {
        return status;
    }

    sb_close_fd(&process->stdin_fd);
    sb_close_fd(&process->stdout_fd);
    sb_close_fd(&process->stderr_fd);

    if (sb_process_active(process)) {
        status = shoebill_posix_process_terminate(
            process,
            SB_PROCESS_TERMINATION_GRACE_MS
        );

        if (status < 0) {
            /*
             * Preserve the handle so the caller can
             * retry cleanup instead of losing ownership.
             */

            return status;
        }
    }

    free(process);

    return SB_PROCESS_OK;
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static bool sb_executable_file(
    const char *path
)
{
    struct stat information;

    return path &&
        stat(path, &information) == 0 &&
        S_ISREG(information.st_mode) &&
        access(path, X_OK) == 0;
}

static int64_t sb_copy_string(
    const char *value,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!value) {
        return SB_PROCESS_INVALID;
    }

    size_t length = strlen(value);

    if (!output && capacity == 0) {
        return (int64_t)length;
    }

    if (!output || capacity <= length) {
        return SB_PROCESS_OVERFLOW;
    }

    memcpy(output, value, length + 1);

    return (int64_t)length;
}

int64_t shoebill_posix_process_find_executable(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_string(name)) {
        return SB_PROCESS_INVALID;
    }

    if (strchr(name, '/')) {
        if (!sb_executable_file(name)) {
            return SB_PROCESS_NOT_FOUND;
        }

        return sb_copy_string(
            name,
            output,
            capacity
        );
    }

    const char *path = getenv("PATH");

    if (!path) {
        path = "/usr/local/bin:/usr/bin:/bin";
    }

    const char *cursor = path;

    while (*cursor) {
        const char *separator = strchr(
            cursor,
            ':'
        );

        size_t length = separator
            ? (size_t)(separator - cursor)
            : strlen(cursor);

        /*
         * Ignore relative and empty PATH entries.
         * This avoids implicit executable discovery
         * in the current project directory.
         */

        if (length > 0 &&
            cursor[0] == '/' &&
            length < SB_PROCESS_MAX_PATH) {

            char candidate[SB_PROCESS_MAX_PATH];

            int result = snprintf(
                candidate,
                sizeof(candidate),
                "%.*s/%s",
                (int)length,
                cursor,
                name
            );

            if (result >= 0 &&
                result < (int)sizeof(candidate) &&
                sb_executable_file(candidate)) {

                return sb_copy_string(
                    candidate,
                    output,
                    capacity
                );
            }
        }

        if (!separator) {
            break;
        }

        cursor = separator + 1;
    }

    return SB_PROCESS_NOT_FOUND;
}

/* ============================================================
 * Current process information
 * ============================================================ */

int64_t shoebill_posix_process_current_pid(void)
{
    return (int64_t)getpid();
}

int64_t shoebill_posix_process_parent_pid(void)
{
    return (int64_t)getppid();
}

int64_t shoebill_posix_process_current_group(void)
{
    return (int64_t)getpgrp();
}

int64_t shoebill_posix_process_current_session(void)
{
    pid_t session = getsid(0);

    if (session < 0) {
        return sb_system_error("getsid");
    }

    return (int64_t)session;
}

bool shoebill_posix_process_exists(int64_t pid)
{
    if (pid <= 0 ||
        (int64_t)(pid_t)pid != pid) {

        return false;
    }

    if (kill((pid_t)pid, 0) == 0) {
        return true;
    }

    return errno == EPERM;
}

uint32_t shoebill_posix_process_uid(void)
{
    return (uint32_t)getuid();
}

uint32_t shoebill_posix_process_effective_uid(void)
{
    return (uint32_t)geteuid();
}

uint32_t shoebill_posix_process_gid(void)
{
    return (uint32_t)getgid();
}

uint32_t shoebill_posix_process_effective_gid(void)
{
    return (uint32_t)getegid();
}

/* ============================================================
 * Process priorities
 * ============================================================ */

int32_t shoebill_posix_process_get_priority(
    int64_t pid,
    int32_t *output
)
{
    if (!output ||
        pid < 0 ||
        (int64_t)(id_t)pid != pid) {

        return SB_PROCESS_INVALID;
    }

    errno = 0;

    int result = getpriority(
        PRIO_PROCESS,
        (id_t)pid
    );

    if (result == -1 && errno != 0) {
        return sb_system_error("getpriority");
    }

    *output = result;

    return SB_PROCESS_OK;
}

int32_t shoebill_posix_process_set_priority(
    ShoebillPosixProcess *process,
    int32_t priority
)
{
    if (!process ||
        priority < -20 ||
        priority > 19) {

        return SB_PROCESS_INVALID;
    }

    int32_t status =
        shoebill_posix_process_update(process);

    if (status < 0) {
        return status;
    }

    if (!sb_process_active(process)) {
        return SB_PROCESS_CLOSED;
    }

    if (setpriority(
            PRIO_PROCESS,
            (id_t)process->pid,
            priority
        ) != 0) {

        return sb_system_error("setpriority");
    }

    return SB_PROCESS_OK;
}

/* ============================================================
 * CPU information
 * ============================================================ */

int64_t shoebill_posix_process_cpu_count(void)
{
    long count = sysconf(
        _SC_NPROCESSORS_ONLN
    );

    return count > 0
        ? (int64_t)count
        : SB_PROCESS_ERROR;
}

int64_t shoebill_posix_process_configured_cpu_count(
    void
)
{
    long count = sysconf(
        _SC_NPROCESSORS_CONF
    );

    return count > 0
        ? (int64_t)count
        : SB_PROCESS_ERROR;
}

int64_t shoebill_posix_process_open_file_limit(void)
{
    struct rlimit limit;

    if (getrlimit(
            RLIMIT_NOFILE,
            &limit
        ) != 0) {

        return sb_system_error("getrlimit");
    }

    if (limit.rlim_cur == RLIM_INFINITY ||
        limit.rlim_cur > INT64_MAX) {

        return INT64_MAX;
    }

    return (int64_t)limit.rlim_cur;
}

/* ============================================================
 * Stream statistics
 * ============================================================ */

uint64_t shoebill_posix_process_stdout_bytes(
    const ShoebillPosixProcess *process
)
{
    return process ? process->stdout_bytes : 0;
}

uint64_t shoebill_posix_process_stderr_bytes(
    const ShoebillPosixProcess *process
)
{
    return process ? process->stderr_bytes : 0;
}

uint64_t shoebill_posix_process_stdin_bytes(
    const ShoebillPosixProcess *process
)
{
    return process ? process->stdin_bytes : 0;
}

bool shoebill_posix_process_stdout_eof(
    const ShoebillPosixProcess *process
)
{
    return !process || process->stdout_eof;
}

bool shoebill_posix_process_stderr_eof(
    const ShoebillPosixProcess *process
)
{
    return !process || process->stderr_eof;
}

int64_t shoebill_posix_process_elapsed_ns(
    const ShoebillPosixProcess *process
)
{
    if (!process || process->started_ns < 0) {
        return SB_PROCESS_INVALID;
    }

    int64_t end = process->finished_ns >= 0
        ? process->finished_ns
        : sb_monotonic_ns();

    if (end < process->started_ns) {
        return SB_PROCESS_ERROR;
    }

    return end - process->started_ns;
}

/* ============================================================
 * Diagnostics
 * ============================================================ */

int32_t shoebill_posix_process_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_posix_process_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_posix_process_last_error(void)
{
    return sb_last_error;
}

void shoebill_posix_process_clear_error(void)
{
    sb_clear_error();
}

int64_t shoebill_posix_process_copy_error(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_string(
        sb_last_error,
        output,
        capacity
    );
}

/* ============================================================
 * Status names
 * ============================================================ */

const char *shoebill_posix_process_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_PROCESS_OK:
            return "ok";

        case SB_PROCESS_EOF:
            return "end_of_file";

        case SB_PROCESS_ERROR:
            return "error";

        case SB_PROCESS_INVALID:
            return "invalid_argument";

        case SB_PROCESS_NO_MEMORY:
            return "out_of_memory";

        case SB_PROCESS_NOT_FOUND:
            return "not_found";

        case SB_PROCESS_PERMISSION:
            return "permission_denied";

        case SB_PROCESS_TIMEOUT:
            return "timeout";

        case SB_PROCESS_WOULD_BLOCK:
            return "would_block";

        case SB_PROCESS_INTERRUPTED:
            return "interrupted";

        case SB_PROCESS_UNSUPPORTED:
            return "unsupported";

        case SB_PROCESS_BUSY:
            return "busy";

        case SB_PROCESS_CLOSED:
            return "closed";

        case SB_PROCESS_OVERFLOW:
            return "overflow";

        case SB_PROCESS_BROKEN_PIPE:
            return "broken_pipe";

        default:
            return "unknown";
    }
}

const char *shoebill_posix_process_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_PROCESS_CREATED:
            return "created";

        case SB_PROCESS_RUNNING:
            return "running";

        case SB_PROCESS_EXITED:
            return "exited";

        case SB_PROCESS_SIGNALED:
            return "signaled";

        case SB_PROCESS_FAILED:
            return "failed";

        case SB_PROCESS_STOPPED:
            return "stopped";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Backend metadata
 * ============================================================ */

const char *shoebill_posix_process_backend(void)
{
#if defined(__APPLE__)
    return "posix-spawn-darwin";
#elif defined(__linux__)
    return "posix-spawn-linux";
#elif defined(__FreeBSD__)
    return "posix-spawn-freebsd";
#else
    return "posix-spawn";
#endif
}

uint32_t shoebill_posix_process_abi_version(void)
{
    return SB_PROCESS_ABI_VERSION;
}

uint32_t shoebill_posix_process_options_size(void)
{
    return sizeof(ShoebillPosixProcessOptions);
}

uint32_t shoebill_posix_process_result_size(void)
{
    return sizeof(ShoebillPosixProcessResult);
}

uint32_t shoebill_posix_process_capture_size(void)
{
    return sizeof(ShoebillPosixProcessCapture);
}

uint32_t shoebill_posix_process_max_arguments(void)
{
    return SB_PROCESS_MAX_ARGUMENTS;
}

uint32_t shoebill_posix_process_max_environment(
    void
)
{
    return SB_PROCESS_MAX_ENVIRONMENT;
}

bool shoebill_posix_process_supports_groups(void)
{
    return true;
}

bool shoebill_posix_process_supports_signals(void)
{
    return true;
}

bool shoebill_posix_process_supports_async_io(void)
{
    return true;
}

bool shoebill_posix_process_supports_environment(
    void
)
{
    return true;
}

bool shoebill_posix_process_supports_working_directory(
    void
)
{
#ifdef SHOEBILL_HAVE_SPAWN_CHDIR
    return true;
#else
    return false;
#endif
}

/* ============================================================
 * Unit tests
 * ============================================================ */

int32_t shoebill_posix_process_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    ShoebillPosixProcessOptions options;

    shoebill_posix_process_options_init(
        &options
    );

    SB_TEST(
        options.abi_version ==
            SB_PROCESS_ABI_VERSION
    );

    SB_TEST(
        options.struct_size == sizeof(options)
    );

    SB_TEST(
        options.flags == SB_PROCESS_DEFAULT_FLAGS
    );

    SB_TEST(options.timeout_ms == -1);

    SB_TEST(
        shoebill_posix_process_options_validate(
            &options
        ) == SB_PROCESS_INVALID
    );

    options.executable = "/bin/echo";

    SB_TEST(
        shoebill_posix_process_options_validate(
            &options
        ) == SB_PROCESS_OK
    );

    SB_TEST(
        sb_status_from_errno(ENOENT) ==
            SB_PROCESS_NOT_FOUND
    );

    SB_TEST(
        sb_status_from_errno(EPIPE) ==
            SB_PROCESS_BROKEN_PIPE
    );

    SB_TEST(
        sb_status_from_errno(EAGAIN) ==
            SB_PROCESS_WOULD_BLOCK
    );

    SB_TEST(
        sb_native_signal(
            SB_PROCESS_SIGNAL_TERMINATE
        ) == SIGTERM
    );

    SB_TEST(
        sb_native_signal(
            SB_PROCESS_SIGNAL_KILL
        ) == SIGKILL
    );

    SB_TEST(sb_native_signal(-1) == -1);

    SB_TEST(
        sb_valid_environment_entry("PATH=/bin")
    );

    SB_TEST(
        sb_valid_environment_entry("EMPTY=")
    );

    SB_TEST(
        !sb_valid_environment_entry("INVALID")
    );

    SB_TEST(
        !sb_valid_environment_entry("=value")
    );

    SB_TEST(
        sb_environment_same_name(
            "HOME=/tmp",
            "HOME=/home/user"
        )
    );

    SB_TEST(
        !sb_environment_same_name(
            "HOME=/tmp",
            "PATH=/bin"
        )
    );

    SB_TEST(sb_monotonic_ns() >= 0);

    SB_TEST(
        shoebill_posix_process_current_pid() > 0
    );

    SB_TEST(
        shoebill_posix_process_exists(
            shoebill_posix_process_current_pid()
        )
    );

    SB_TEST(
        !shoebill_posix_process_exists(-1)
    );

    SB_TEST(
        shoebill_posix_process_cpu_count() > 0
    );

    SB_TEST(
        shoebill_posix_process_open_file_limit()
            > 0
    );

    SbCaptureBuffer buffer = {
        .maximum = 16
    };

    SB_TEST(
        sb_capture_append(
            &buffer,
            (const uint8_t *)"Vitte",
            5
        ) == SB_PROCESS_OK
    );

    SB_TEST(buffer.length == 5);

    SB_TEST(
        buffer.data &&
        buffer.data[5] == 0
    );

    SB_TEST(
        sb_capture_append(
            &buffer,
            (const uint8_t *)"Shoebill",
            8
        ) == SB_PROCESS_OK
    );

    SB_TEST(buffer.length == 13);

    SB_TEST(
        sb_capture_append(
            &buffer,
            (const uint8_t *)"overflow",
            8
        ) == SB_PROCESS_OVERFLOW
    );

    free(buffer.data);

    uint64_t counter = UINT64_MAX - 1;

    sb_add_bytes(&counter, 2);

    SB_TEST(counter == UINT64_MAX);

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Integration test: stdout capture
 * ============================================================ */

static int32_t sb_test_echo(void)
{
    const char *arguments[] = {
        "Shoebill IDE"
    };

    ShoebillPosixProcess *process =
        shoebill_posix_process_start(
            "/bin/echo",
            arguments,
            1
        );

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            NULL,
            0,
            4096,
            5000,
            &capture
        );

    bool passed =
        status == SB_PROCESS_OK &&
        capture.result.exit_code == 0 &&
        capture.stdout_length == 13 &&
        capture.stdout_data &&
        memcmp(
            capture.stdout_data,
            "Shoebill IDE\n",
            13
        ) == 0;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test: stdin/stdout
 * ============================================================ */

static int32_t sb_test_cat(void)
{
    ShoebillPosixProcess *process =
        shoebill_posix_process_start(
            "/bin/cat",
            NULL,
            0
        );

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    const uint8_t input[] =
        "Vitte Foundation\n"
        "Shoebill IDE\n";

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            input,
            sizeof(input) - 1,
            4096,
            5000,
            &capture
        );

    bool passed =
        status == SB_PROCESS_OK &&
        capture.result.exit_code == 0 &&
        capture.stdout_length ==
            sizeof(input) - 1 &&
        capture.stdout_data &&
        memcmp(
            capture.stdout_data,
            input,
            sizeof(input) - 1
        ) == 0;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test: exit code
 * ============================================================ */

static int32_t sb_test_exit_code(void)
{
    const char *arguments[] = {
        "-c",
        "exit 42"
    };

    ShoebillPosixProcess *process =
        shoebill_posix_process_start(
            "/bin/sh",
            arguments,
            2
        );

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            NULL,
            0,
            4096,
            5000,
            &capture
        );

    bool passed =
        status == SB_PROCESS_OK &&
        capture.result.exited_normally &&
        capture.result.exit_code == 42;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test: stderr capture
 * ============================================================ */

static int32_t sb_test_stderr(void)
{
    const char *arguments[] = {
        "-c",
        "printf error >&2"
    };

    ShoebillPosixProcess *process =
        shoebill_posix_process_start(
            "/bin/sh",
            arguments,
            2
        );

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            NULL,
            0,
            4096,
            5000,
            &capture
        );

    bool passed =
        status == SB_PROCESS_OK &&
        capture.stderr_length == 5 &&
        capture.stderr_data &&
        memcmp(
            capture.stderr_data,
            "error",
            5
        ) == 0;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test: environment
 * ============================================================ */

static int32_t sb_test_environment(void)
{
    const char *arguments[] = {
        "-c",
        "printf '%s' \"$SHOEBILL_TEST\""
    };

    const char *environment[] = {
        "SHOEBILL_TEST=Vitte"
    };

    ShoebillPosixProcessOptions options;

    shoebill_posix_process_options_init(
        &options
    );

    options.executable = "/bin/sh";
    options.arguments = arguments;
    options.argument_count = 2;
    options.environment = environment;
    options.environment_count = 1;

    ShoebillPosixProcess *process =
        shoebill_posix_process_spawn(&options);

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            NULL,
            0,
            4096,
            5000,
            &capture
        );

    bool passed =
        status == SB_PROCESS_OK &&
        capture.stdout_length == 5 &&
        capture.stdout_data &&
        memcmp(
            capture.stdout_data,
            "Vitte",
            5
        ) == 0;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test: timeout
 * ============================================================ */

static int32_t sb_test_timeout(void)
{
    const char *arguments[] = {
        "10"
    };

    ShoebillPosixProcess *process =
        shoebill_posix_process_start(
            "/bin/sleep",
            arguments,
            1
        );

    if (!process) {
        return SB_PROCESS_ERROR;
    }

    ShoebillPosixProcessCapture capture;

    int32_t status =
        shoebill_posix_process_communicate(
            process,
            NULL,
            0,
            4096,
            100,
            &capture
        );

    bool passed =
        status == SB_PROCESS_TIMEOUT &&
        capture.result.timed_out;

    shoebill_posix_process_capture_free(
        &capture
    );

    int32_t destroyed =
        shoebill_posix_process_destroy(process);

    return passed && destroyed == SB_PROCESS_OK
        ? SB_PROCESS_OK
        : SB_PROCESS_ERROR;
}

/* ============================================================
 * Integration test suite
 * ============================================================ */

int32_t shoebill_posix_process_integration_test(
    void
)
{
    int32_t failures = 0;

    if (sb_test_echo() != SB_PROCESS_OK) {
        ++failures;
    }

    if (sb_test_cat() != SB_PROCESS_OK) {
        ++failures;
    }

    if (sb_test_exit_code() != SB_PROCESS_OK) {
        ++failures;
    }

    if (sb_test_stderr() != SB_PROCESS_OK) {
        ++failures;
    }

    if (sb_test_environment() != SB_PROCESS_OK) {
        ++failures;
    }

    if (sb_test_timeout() != SB_PROCESS_OK) {
        ++failures;
    }

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_POSIX_PROCESS_TEST_MAIN

int main(void)
{
    printf(
        "Shoebill POSIX process backend\n"
        "Backend: %s\n"
        "ABI: %u\n"
        "PID: %" PRId64 "\n"
        "CPU count: %" PRId64 "\n",
        shoebill_posix_process_backend(),
        shoebill_posix_process_abi_version(),
        shoebill_posix_process_current_pid(),
        shoebill_posix_process_cpu_count()
    );

    int32_t unit_failures =
        shoebill_posix_process_self_test();

    int32_t integration_failures =
        shoebill_posix_process_integration_test();

    printf(
        "Unit test failures: %d\n"
        "Integration test failures: %d\n",
        unit_failures,
        integration_failures
    );

    if (unit_failures || integration_failures) {
        fprintf(
            stderr,
            "Process backend validation failed\n"
        );

        return EXIT_FAILURE;
    }

    printf("All process tests passed\n");

    return EXIT_SUCCESS;
}

#endif

#endif /* POSIX */
