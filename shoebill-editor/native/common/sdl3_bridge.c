// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Process Bridge
 *
 * Standard: C17
 * Platforms: macOS, Linux, FreeBSD, Windows
 *
 * Copyright (c) Vitte Foundation
 */

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <time.h>

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#else

#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <pthread.h>

extern char **environ;

#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_PROCESS_ABI_VERSION 1
#define SHOEBILL_PROCESS_MAX_ARGUMENTS 4096
#define SHOEBILL_PROCESS_MAX_ARGUMENT_LENGTH 1048576
#define SHOEBILL_PROCESS_DEFAULT_BUFFER_SIZE 8192
#define SHOEBILL_PROCESS_ERROR_CAPACITY 512

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_OK = 0,
    SHOEBILL_PROCESS_EOF = 1,

    SHOEBILL_PROCESS_ERROR = -1,
    SHOEBILL_PROCESS_INVALID = -2,
    SHOEBILL_PROCESS_NO_MEMORY = -3,
    SHOEBILL_PROCESS_NOT_FOUND = -4,
    SHOEBILL_PROCESS_PERMISSION = -5,
    SHOEBILL_PROCESS_TIMEOUT = -6,
    SHOEBILL_PROCESS_WOULD_BLOCK = -7,
    SHOEBILL_PROCESS_INTERRUPTED = -8,
    SHOEBILL_PROCESS_UNSUPPORTED = -9,
    SHOEBILL_PROCESS_BUSY = -10,
    SHOEBILL_PROCESS_CLOSED = -11,
    SHOEBILL_PROCESS_OVERFLOW = -12,
    SHOEBILL_PROCESS_BROKEN_PIPE = -13
};

/* ============================================================
 * Process states
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_CREATED = 0,
    SHOEBILL_PROCESS_RUNNING = 1,
    SHOEBILL_PROCESS_EXITED = 2,
    SHOEBILL_PROCESS_SIGNALED = 3,
    SHOEBILL_PROCESS_FAILED = 4
};

/* ============================================================
 * Process streams
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_STDIN = 0,
    SHOEBILL_PROCESS_STDOUT = 1,
    SHOEBILL_PROCESS_STDERR = 2
};

/* ============================================================
 * Process flags
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_CAPTURE_STDOUT = 1,
    SHOEBILL_PROCESS_CAPTURE_STDERR = 2,
    SHOEBILL_PROCESS_REDIRECT_STDIN = 4,
    SHOEBILL_PROCESS_MERGE_STDERR = 8,
    SHOEBILL_PROCESS_NEW_GROUP = 16,
    SHOEBILL_PROCESS_NO_WINDOW = 32
};

/* ============================================================
 * Portable signal identifiers
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_SIGNAL_INTERRUPT = 1,
    SHOEBILL_PROCESS_SIGNAL_TERMINATE = 2,
    SHOEBILL_PROCESS_SIGNAL_KILL = 3,
    SHOEBILL_PROCESS_SIGNAL_STOP = 4,
    SHOEBILL_PROCESS_SIGNAL_CONTINUE = 5
};

/* ============================================================
 * Process structures
 * ============================================================ */

typedef struct {
    char *executable;
    char *working_directory;

    char **arguments;

    uint32_t argument_count;
    uint32_t argument_capacity;

    char **environment;

    uint32_t environment_count;
    uint32_t environment_capacity;

    uint32_t flags;

    bool inherit_environment;
} ShoebillProcessOptions;

typedef struct {
    uint64_t pid;

    int32_t state;
    int32_t exit_code;
    int32_t termination_signal;

    uint32_t flags;

    int64_t started_ns;
    int64_t finished_ns;

    uint64_t stdin_bytes;
    uint64_t stdout_bytes;
    uint64_t stderr_bytes;

    bool stdin_closed;
    bool stdout_closed;
    bool stderr_closed;

#if defined(_WIN32)

    HANDLE process;
    HANDLE thread;

    HANDLE stdin_handle;
    HANDLE stdout_handle;
    HANDLE stderr_handle;

#else

    pid_t native_pid;

    int stdin_fd;
    int stdout_fd;
    int stderr_fd;

#endif

} ShoebillProcess;

typedef struct {
    uint64_t pid;

    int32_t state;
    int32_t exit_code;
    int32_t termination_signal;

    int64_t elapsed_ns;

    uint64_t stdin_bytes;
    uint64_t stdout_bytes;
    uint64_t stderr_bytes;

    bool running;
    bool exited;
    bool successful;

    bool stdin_closed;
    bool stdout_closed;
    bool stderr_closed;
} ShoebillProcessInformation;

typedef struct {
    uint8_t *stdout_data;
    uint64_t stdout_length;
    uint64_t stdout_capacity;

    uint8_t *stderr_data;
    uint64_t stderr_length;
    uint64_t stderr_capacity;

    int32_t exit_code;
    int32_t termination_signal;
    int32_t status;

    int64_t elapsed_ns;

    bool timed_out;
    bool truncated;
} ShoebillProcessResult;

/* ============================================================
 * Thread-local errors
 * ============================================================ */

static _Thread_local int32_t process_last_status =
    SHOEBILL_PROCESS_OK;

static _Thread_local int64_t process_last_native_error = 0;

static _Thread_local char
    process_last_error[SHOEBILL_PROCESS_ERROR_CAPACITY];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t process_set_error(
    int32_t status,
    int64_t native_error,
    const char *message
)
{
    process_last_status = status;
    process_last_native_error = native_error;

    snprintf(
        process_last_error,
        sizeof(process_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t process_success(void)
{
    return process_set_error(
        SHOEBILL_PROCESS_OK,
        0,
        ""
    );
}

int32_t shoebill_process_last_status(void)
{
    return process_last_status;
}

int64_t shoebill_process_last_native_error(void)
{
    return process_last_native_error;
}

const char *shoebill_process_last_error(void)
{
    return process_last_error;
}

void shoebill_process_clear_error(void)
{
    process_success();
}

int64_t shoebill_process_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(process_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity <= length ||
        capacity > SIZE_MAX) {

        return SHOEBILL_PROCESS_INVALID;
    }

    memcpy(
        destination,
        process_last_error,
        length + 1
    );

    return (int64_t)length;
}

const char *shoebill_process_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_PROCESS_OK:
            return "OK";

        case SHOEBILL_PROCESS_EOF:
            return "EOF";

        case SHOEBILL_PROCESS_ERROR:
            return "ERROR";

        case SHOEBILL_PROCESS_INVALID:
            return "INVALID";

        case SHOEBILL_PROCESS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_PROCESS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_PROCESS_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_PROCESS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_PROCESS_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_PROCESS_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_PROCESS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_PROCESS_BUSY:
            return "BUSY";

        case SHOEBILL_PROCESS_CLOSED:
            return "CLOSED";

        case SHOEBILL_PROCESS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_PROCESS_BROKEN_PIPE:
            return "BROKEN_PIPE";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Native errors
 * ============================================================ */

#if defined(_WIN32)

static int32_t process_native_error(DWORD error)
{
    int32_t status = SHOEBILL_PROCESS_ERROR;

    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            status = SHOEBILL_PROCESS_NOT_FOUND;
            break;

        case ERROR_ACCESS_DENIED:
            status = SHOEBILL_PROCESS_PERMISSION;
            break;

        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            status = SHOEBILL_PROCESS_NO_MEMORY;
            break;

        case ERROR_BROKEN_PIPE:
        case ERROR_NO_DATA:
            status = SHOEBILL_PROCESS_BROKEN_PIPE;
            break;

        case ERROR_INVALID_PARAMETER:
            status = SHOEBILL_PROCESS_INVALID;
            break;

        case ERROR_TIMEOUT:
            status = SHOEBILL_PROCESS_TIMEOUT;
            break;
    }

    char message[SHOEBILL_PROCESS_ERROR_CAPACITY];

    DWORD length = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        error,
        0,
        message,
        sizeof(message),
        NULL
    );

    if (length == 0) {
        snprintf(
            message,
            sizeof(message),
            "Windows error %lu",
            (unsigned long)error
        );
    }

    return process_set_error(
        status,
        error,
        message
    );
}

#else

static int32_t process_native_error(int error)
{
    int32_t status = SHOEBILL_PROCESS_ERROR;

    switch (error) {
        case ENOENT:
        case ESRCH:
            status = SHOEBILL_PROCESS_NOT_FOUND;
            break;

        case EACCES:
        case EPERM:
            status = SHOEBILL_PROCESS_PERMISSION;
            break;

        case ENOMEM:
            status = SHOEBILL_PROCESS_NO_MEMORY;
            break;

        case EINVAL:
            status = SHOEBILL_PROCESS_INVALID;
            break;

        case EINTR:
            status = SHOEBILL_PROCESS_INTERRUPTED;
            break;

        case EAGAIN:
            status = SHOEBILL_PROCESS_WOULD_BLOCK;
            break;

#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
            status = SHOEBILL_PROCESS_WOULD_BLOCK;
            break;
#endif

        case EPIPE:
            status = SHOEBILL_PROCESS_BROKEN_PIPE;
            break;

        case EBADF:
            status = SHOEBILL_PROCESS_CLOSED;
            break;

        case ETIMEDOUT:
            status = SHOEBILL_PROCESS_TIMEOUT;
            break;
    }

    return process_set_error(
        status,
        error,
        strerror(error)
    );
}

#endif

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t process_now_ns(void)
{
#if defined(_WIN32)

    LARGE_INTEGER frequency;
    LARGE_INTEGER counter;

    if (!QueryPerformanceFrequency(&frequency) ||
        !QueryPerformanceCounter(&counter) ||
        frequency.QuadPart <= 0) {

        return -1;
    }

    long double result =
        (long double)counter.QuadPart *
        1000000000.0L /
        (long double)frequency.QuadPart;

    if (result > INT64_MAX) {
        return -1;
    }

    return (int64_t)result;

#else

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
        (int64_t)value.tv_sec * INT64_C(1000000000);

    if (value.tv_nsec > INT64_MAX - seconds) {
        return -1;
    }

    return seconds + value.tv_nsec;

#endif
}

static void process_sleep_ms(uint32_t milliseconds)
{
#if defined(_WIN32)

    Sleep(milliseconds);

#else

    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec =
        (long)(milliseconds % 1000) * 1000000L;

    while (nanosleep(&delay, &delay) != 0 &&
           errno == EINTR) {
    }

#endif
}

static uint64_t process_saturating_add(
    uint64_t left,
    uint64_t right
)
{
    return right > UINT64_MAX - left
        ? UINT64_MAX
        : left + right;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static char *process_duplicate_string(
    const char *source
)
{
    if (source == NULL) {
        return NULL;
    }

    size_t length = strlen(source);

    if (length >
        SHOEBILL_PROCESS_MAX_ARGUMENT_LENGTH) {

        process_set_error(
            SHOEBILL_PROCESS_OVERFLOW,
            0,
            "String exceeds maximum length"
        );

        return NULL;
    }

    char *result = malloc(length + 1);

    if (result == NULL) {
        process_set_error(
            SHOEBILL_PROCESS_NO_MEMORY,
            0,
            "Cannot allocate string"
        );

        return NULL;
    }

    memcpy(result, source, length + 1);

    return result;
}

static bool process_valid_environment_name(
    const char *name
)
{
    return name != NULL &&
           name[0] != '\0' &&
           strchr(name, '=') == NULL;
}

static int32_t process_vector_reserve(
    char ***vector,
    uint32_t *capacity,
    uint32_t required
)
{
    if (required >
        SHOEBILL_PROCESS_MAX_ARGUMENTS + 1) {

        return process_set_error(
            SHOEBILL_PROCESS_OVERFLOW,
            0,
            "Too many process arguments"
        );
    }

    if (required <= *capacity) {
        return SHOEBILL_PROCESS_OK;
    }

    uint32_t target =
        *capacity == 0 ? 8 : *capacity;

    while (target < required) {
        target *= 2;
    }

    char **replacement = realloc(
        *vector,
        (size_t)target * sizeof(char *)
    );

    if (replacement == NULL) {
        return process_set_error(
            SHOEBILL_PROCESS_NO_MEMORY,
            0,
            "Cannot expand string vector"
        );
    }

    *vector = replacement;
    *capacity = target;

    return SHOEBILL_PROCESS_OK;
}

static void process_vector_destroy(
    char **vector,
    uint32_t count
)
{
    if (vector == NULL) {
        return;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        free(vector[index]);
    }

    free(vector);
}

/* ============================================================
 * Process options
 * ============================================================ */

ShoebillProcessOptions *shoebill_process_options_create(
    const char *executable
)
{
    if (executable == NULL ||
        executable[0] == '\0') {

        process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Executable is required"
        );

        return NULL;
    }

    ShoebillProcessOptions *options =
        calloc(1, sizeof(*options));

    if (options == NULL) {
        process_set_error(
            SHOEBILL_PROCESS_NO_MEMORY,
            0,
            "Cannot allocate process options"
        );

        return NULL;
    }

    options->executable =
        process_duplicate_string(executable);

    if (options->executable == NULL) {
        free(options);
        return NULL;
    }

    options->flags =
        SHOEBILL_PROCESS_CAPTURE_STDOUT |
        SHOEBILL_PROCESS_CAPTURE_STDERR |
        SHOEBILL_PROCESS_REDIRECT_STDIN;

    options->inherit_environment = true;

    process_success();

    return options;
}

void shoebill_process_options_destroy(
    ShoebillProcessOptions *options
)
{
    if (options == NULL) {
        return;
    }

    free(options->executable);
    free(options->working_directory);

    process_vector_destroy(
        options->arguments,
        options->argument_count
    );

    process_vector_destroy(
        options->environment,
        options->environment_count
    );

    free(options);
}

int32_t shoebill_process_options_add_argument(
    ShoebillProcessOptions *options,
    const char *argument
)
{
    if (options == NULL || argument == NULL) {
        return process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Invalid process argument"
        );
    }

    if (options->argument_count >=
        SHOEBILL_PROCESS_MAX_ARGUMENTS - 1) {

        return process_set_error(
            SHOEBILL_PROCESS_OVERFLOW,
            0,
            "Argument limit reached"
        );
    }

    char *copy =
        process_duplicate_string(argument);

    if (copy == NULL) {
        return process_last_status;
    }

    int32_t status = process_vector_reserve(
        &options->arguments,
        &options->argument_capacity,
        options->argument_count + 2
    );

    if (status != SHOEBILL_PROCESS_OK) {
        free(copy);
        return status;
    }

    options->arguments[
        options->argument_count++
    ] = copy;

    options->arguments[
        options->argument_count
    ] = NULL;

    return process_success();
}

int32_t shoebill_process_options_clear_arguments(
    ShoebillProcessOptions *options
)
{
    if (options == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    process_vector_destroy(
        options->arguments,
        options->argument_count
    );

    options->arguments = NULL;
    options->argument_count = 0;
    options->argument_capacity = 0;

    return process_success();
}

int32_t shoebill_process_options_set_directory(
    ShoebillProcessOptions *options,
    const char *directory
)
{
    if (options == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    char *replacement = NULL;

    if (directory != NULL &&
        directory[0] != '\0') {

        replacement =
            process_duplicate_string(directory);

        if (replacement == NULL) {
            return process_last_status;
        }
    }

    free(options->working_directory);

    options->working_directory = replacement;

    return process_success();
}

int32_t shoebill_process_options_set_flags(
    ShoebillProcessOptions *options,
    uint32_t flags
)
{
    const uint32_t allowed =
        SHOEBILL_PROCESS_CAPTURE_STDOUT |
        SHOEBILL_PROCESS_CAPTURE_STDERR |
        SHOEBILL_PROCESS_REDIRECT_STDIN |
        SHOEBILL_PROCESS_MERGE_STDERR |
        SHOEBILL_PROCESS_NEW_GROUP |
        SHOEBILL_PROCESS_NO_WINDOW;

    if (options == NULL ||
        (flags & ~allowed) != 0) {

        return process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Invalid process flags"
        );
    }

    if ((flags & SHOEBILL_PROCESS_MERGE_STDERR) &&
        !(flags & SHOEBILL_PROCESS_CAPTURE_STDOUT)) {

        return process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Merged stderr requires captured stdout"
        );
    }

    options->flags = flags;

    return process_success();
}

uint32_t shoebill_process_options_get_flags(
    const ShoebillProcessOptions *options
)
{
    return options != NULL
        ? options->flags
        : 0;
}

uint32_t shoebill_process_options_argument_count(
    const ShoebillProcessOptions *options
)
{
    return options != NULL
        ? options->argument_count
        : 0;
}

void shoebill_process_options_inherit_environment(
    ShoebillProcessOptions *options,
    bool enabled
)
{
    if (options != NULL) {
        options->inherit_environment = enabled;
    }
}

/* ============================================================
 * Environment management
 * ============================================================ */

static bool process_environment_matches(
    const char *entry,
    const char *name,
    size_t length
)
{
    if (entry == NULL) {
        return false;
    }

    const char *separator = strchr(entry, '=');

    if (separator == NULL ||
        (size_t)(separator - entry) != length) {

        return false;
    }

#if defined(_WIN32)

    return _strnicmp(entry, name, length) == 0;

#else

    return strncmp(entry, name, length) == 0;

#endif
}

int32_t shoebill_process_options_set_environment(
    ShoebillProcessOptions *options,
    const char *name,
    const char *value
)
{
    if (options == NULL ||
        !process_valid_environment_name(name) ||
        value == NULL) {

        return process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Invalid environment variable"
        );
    }

    size_t name_length = strlen(name);
    size_t value_length = strlen(value);

    if (name_length >
            SHOEBILL_PROCESS_MAX_ARGUMENT_LENGTH ||
        value_length >
            SHOEBILL_PROCESS_MAX_ARGUMENT_LENGTH ||
        name_length > SIZE_MAX - value_length - 2) {

        return SHOEBILL_PROCESS_OVERFLOW;
    }

    size_t length =
        name_length + value_length + 2;

    char *entry = malloc(length);

    if (entry == NULL) {
        return SHOEBILL_PROCESS_NO_MEMORY;
    }

    memcpy(entry, name, name_length);

    entry[name_length] = '=';

    memcpy(
        entry + name_length + 1,
        value,
        value_length + 1
    );

    for (uint32_t index = 0;
         index < options->environment_count;
         ++index) {

        if (process_environment_matches(
                options->environment[index],
                name,
                name_length
            )) {

            free(options->environment[index]);

            options->environment[index] = entry;

            return process_success();
        }
    }

    if (options->environment_count >=
        SHOEBILL_PROCESS_MAX_ARGUMENTS) {

        free(entry);

        return SHOEBILL_PROCESS_OVERFLOW;
    }

    int32_t status = process_vector_reserve(
        &options->environment,
        &options->environment_capacity,
        options->environment_count + 2
    );

    if (status != SHOEBILL_PROCESS_OK) {
        free(entry);
        return status;
    }

    options->environment[
        options->environment_count++
    ] = entry;

    options->environment[
        options->environment_count
    ] = NULL;

    return process_success();
}

int32_t shoebill_process_options_remove_environment(
    ShoebillProcessOptions *options,
    const char *name
)
{
    if (options == NULL ||
        !process_valid_environment_name(name)) {

        return SHOEBILL_PROCESS_INVALID;
    }

    size_t length = strlen(name);

    for (uint32_t index = 0;
         index < options->environment_count;
         ++index) {

        if (!process_environment_matches(
                options->environment[index],
                name,
                length
            )) {

            continue;
        }

        free(options->environment[index]);

        memmove(
            options->environment + index,
            options->environment + index + 1,
            (size_t)(
                options->environment_count - index
            ) * sizeof(char *)
        );

        --options->environment_count;

        return process_success();
    }

    return SHOEBILL_PROCESS_NOT_FOUND;
}

uint32_t shoebill_process_options_environment_count(
    const ShoebillProcessOptions *options
)
{
    return options != NULL
        ? options->environment_count
        : 0;
}

/* ============================================================
 * POSIX backend
 * ============================================================ */

#if !defined(_WIN32)

static void process_close_fd(int *descriptor)
{
    if (*descriptor >= 0) {
        close(*descriptor);
        *descriptor = -1;
    }
}

static int process_make_pipe(int descriptors[2])
{
    descriptors[0] = -1;
    descriptors[1] = -1;

    if (pipe(descriptors) != 0) {
        return errno;
    }

    for (int index = 0; index < 2; ++index) {
        if (descriptors[index] <= STDERR_FILENO) {
            int replacement = fcntl(
                descriptors[index],
                F_DUPFD_CLOEXEC,
                3
            );

            if (replacement < 0) {
                int error = errno;

                process_close_fd(&descriptors[0]);
                process_close_fd(&descriptors[1]);

                return error;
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

            int error = errno;

            process_close_fd(&descriptors[0]);
            process_close_fd(&descriptors[1]);

            return error;
        }
    }

    return 0;
}

static int process_set_nonblocking(int descriptor)
{
    int flags = fcntl(
        descriptor,
        F_GETFL
    );

    if (flags < 0) {
        return errno;
    }

    if (fcntl(
            descriptor,
            F_SETFL,
            flags | O_NONBLOCK
        ) < 0) {

        return errno;
    }

    return 0;
}

static void process_close_pipe(int descriptors[2])
{
    process_close_fd(&descriptors[0]);
    process_close_fd(&descriptors[1]);
}

static char **process_build_argv(
    const ShoebillProcessOptions *options
)
{
    size_t count =
        (size_t)options->argument_count + 2;

    char **arguments = calloc(
        count,
        sizeof(char *)
    );

    if (arguments == NULL) {
        return NULL;
    }

    arguments[0] = options->executable;

    for (uint32_t index = 0;
         index < options->argument_count;
         ++index) {

        arguments[index + 1] =
            options->arguments[index];
    }

    return arguments;
}

static char **process_build_environment(
    const ShoebillProcessOptions *options
)
{
    size_t inherited_count = 0;

    if (options->inherit_environment) {
        while (environ[inherited_count] != NULL) {
            ++inherited_count;
        }
    }

    if (inherited_count >
        SIZE_MAX / sizeof(char *) -
        options->environment_count - 1) {

        return NULL;
    }

    char **environment = calloc(
        inherited_count +
        options->environment_count + 1,
        sizeof(char *)
    );

    if (environment == NULL) {
        return NULL;
    }

    size_t count = 0;

    for (size_t index = 0;
         index < inherited_count;
         ++index) {

        bool replaced = false;

        for (uint32_t custom = 0;
             custom < options->environment_count;
             ++custom) {

            const char *entry =
                options->environment[custom];

            const char *separator =
                strchr(entry, '=');

            if (separator != NULL &&
                process_environment_matches(
                    environ[index],
                    entry,
                    (size_t)(separator - entry)
                )) {

                replaced = true;
                break;
            }
        }

        if (!replaced) {
            environment[count++] = environ[index];
        }
    }

    for (uint32_t index = 0;
         index < options->environment_count;
         ++index) {

        environment[count++] =
            options->environment[index];
    }

    environment[count] = NULL;

    return environment;
}

static int process_spawn_posix(
    ShoebillProcess *process,
    const ShoebillProcessOptions *options
)
{
    int input[2] = {-1, -1};
    int output[2] = {-1, -1};
    int error_output[2] = {-1, -1};

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    bool actions_initialized = false;
    bool attributes_initialized = false;

    char **arguments = NULL;
    char **environment = NULL;

    int error = 0;

    bool capture_output =
        (options->flags &
         SHOEBILL_PROCESS_CAPTURE_STDOUT) != 0;

    bool capture_error =
        (options->flags &
         SHOEBILL_PROCESS_CAPTURE_STDERR) != 0;

    bool redirect_input =
        (options->flags &
         SHOEBILL_PROCESS_REDIRECT_STDIN) != 0;

    bool merge_error =
        (options->flags &
         SHOEBILL_PROCESS_MERGE_STDERR) != 0;

    if (redirect_input) {
        error = process_make_pipe(input);

        if (error != 0) {
            goto cleanup;
        }

        error = process_set_nonblocking(input[1]);

        if (error != 0) {
            goto cleanup;
        }
    }

    if (capture_output) {
        error = process_make_pipe(output);

        if (error != 0) {
            goto cleanup;
        }

        error = process_set_nonblocking(output[0]);

        if (error != 0) {
            goto cleanup;
        }
    }

    if (capture_error && !merge_error) {
        error = process_make_pipe(error_output);

        if (error != 0) {
            goto cleanup;
        }

        error = process_set_nonblocking(
            error_output[0]
        );

        if (error != 0) {
            goto cleanup;
        }
    }

    error = posix_spawn_file_actions_init(
        &actions
    );

    if (error != 0) {
        goto cleanup;
    }

    actions_initialized = true;

    error = posix_spawnattr_init(
        &attributes
    );

    if (error != 0) {
        goto cleanup;
    }

    attributes_initialized = true;

#define PROCESS_ACTION(expression) \
    do {                            \
        error = (expression);       \
        if (error != 0) {           \
            goto cleanup;           \
        }                           \
    } while (0)

    if (redirect_input) {
        PROCESS_ACTION(
            posix_spawn_file_actions_adddup2(
                &actions,
                input[0],
                STDIN_FILENO
            )
        );
    }

    if (capture_output) {
        PROCESS_ACTION(
            posix_spawn_file_actions_adddup2(
                &actions,
                output[1],
                STDOUT_FILENO
            )
        );
    }

    if (merge_error) {
        PROCESS_ACTION(
            posix_spawn_file_actions_adddup2(
                &actions,
                output[1],
                STDERR_FILENO
            )
        );
    } else if (capture_error) {
        PROCESS_ACTION(
            posix_spawn_file_actions_adddup2(
                &actions,
                error_output[1],
                STDERR_FILENO
            )
        );
    }

    int descriptors[] = {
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

        if (descriptors[index] >= 0) {
            PROCESS_ACTION(
                posix_spawn_file_actions_addclose(
                    &actions,
                    descriptors[index]
                )
            );
        }
    }

    /*
     * Enable SHOEBILL_HAVE_SPAWN_CHDIR only after
     * checking the target libc and deployment SDK.
     */

    if (options->working_directory != NULL) {

#if defined(SHOEBILL_HAVE_SPAWN_CHDIR)

        PROCESS_ACTION(
            posix_spawn_file_actions_addchdir_np(
                &actions,
                options->working_directory
            )
        );

#else

        error = ENOTSUP;
        goto cleanup;

#endif
    }

    short spawn_flags = 0;

    sigset_t empty_mask;
    sigset_t default_signals;

    sigemptyset(&empty_mask);
    sigemptyset(&default_signals);

    sigaddset(&default_signals, SIGPIPE);
    sigaddset(&default_signals, SIGINT);
    sigaddset(&default_signals, SIGTERM);

    PROCESS_ACTION(
        posix_spawnattr_setsigmask(
            &attributes,
            &empty_mask
        )
    );

    PROCESS_ACTION(
        posix_spawnattr_setsigdefault(
            &attributes,
            &default_signals
        )
    );

    spawn_flags |= POSIX_SPAWN_SETSIGMASK;
    spawn_flags |= POSIX_SPAWN_SETSIGDEF;

    if (options->flags &
        SHOEBILL_PROCESS_NEW_GROUP) {

        PROCESS_ACTION(
            posix_spawnattr_setpgroup(
                &attributes,
                0
            )
        );

        spawn_flags |= POSIX_SPAWN_SETPGROUP;
    }

    PROCESS_ACTION(
        posix_spawnattr_setflags(
            &attributes,
            spawn_flags
        )
    );

    arguments = process_build_argv(options);
    environment = process_build_environment(options);

    if (arguments == NULL || environment == NULL) {
        error = ENOMEM;
        goto cleanup;
    }

    pid_t pid = -1;

    error = posix_spawnp(
        &pid,
        options->executable,
        &actions,
        &attributes,
        arguments,
        environment
    );

    if (error != 0) {
        goto cleanup;
    }

    process->native_pid = pid;
    process->pid = (uint64_t)pid;

    process_close_fd(&input[0]);
    process_close_fd(&output[1]);
    process_close_fd(&error_output[1]);

    process->stdin_fd = input[1];
    process->stdout_fd = output[0];
    process->stderr_fd = error_output[0];

    input[1] = -1;
    output[0] = -1;
    error_output[0] = -1;

cleanup:

    free(arguments);
    free(environment);

    if (actions_initialized) {
        posix_spawn_file_actions_destroy(&actions);
    }

    if (attributes_initialized) {
        posix_spawnattr_destroy(&attributes);
    }

    process_close_pipe(input);
    process_close_pipe(output);
    process_close_pipe(error_output);

#undef PROCESS_ACTION

    return error;
}

#endif

/* ============================================================
 * Windows backend
 * ============================================================ */

#if defined(_WIN32)

static void process_close_handle(HANDLE *handle)
{
    if (*handle != NULL &&
        *handle != INVALID_HANDLE_VALUE) {

        CloseHandle(*handle);
    }

    *handle = NULL;
}

static wchar_t *process_utf8_to_wide(
    const char *source
)
{
    if (source == NULL) {
        return NULL;
    }

    int length = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        source,
        -1,
        NULL,
        0
    );

    if (length <= 0) {
        return NULL;
    }

    wchar_t *result = calloc(
        (size_t)length,
        sizeof(wchar_t)
    );

    if (result == NULL) {
        SetLastError(ERROR_OUTOFMEMORY);
        return NULL;
    }

    if (MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            source,
            -1,
            result,
            length
        ) == 0) {

        DWORD error = GetLastError();

        free(result);

        SetLastError(error);

        return NULL;
    }

    return result;
}

/* Windows CRT-compatible argument quoting. */

static bool process_quote_argument(
    wchar_t *destination,
    size_t capacity,
    size_t *position,
    const wchar_t *argument
)
{
#define PROCESS_APPEND(character)                  \
    do {                                           \
        if (*position >= capacity) {               \
            return false;                          \
        }                                          \
        destination[(*position)++] = (character);  \
    } while (0)

    PROCESS_APPEND(L'"');

    size_t backslashes = 0;

    for (const wchar_t *cursor = argument;
         *cursor != L'\0';
         ++cursor) {

        if (*cursor == L'\\') {
            ++backslashes;
            continue;
        }

        if (*cursor == L'"') {
            for (size_t index = 0;
                 index < backslashes * 2 + 1;
                 ++index) {

                PROCESS_APPEND(L'\\');
            }

            PROCESS_APPEND(L'"');

        } else {
            for (size_t index = 0;
                 index < backslashes;
                 ++index) {

                PROCESS_APPEND(L'\\');
            }

            PROCESS_APPEND(*cursor);
        }

        backslashes = 0;
    }

    for (size_t index = 0;
         index < backslashes * 2;
         ++index) {

        PROCESS_APPEND(L'\\');
    }

    PROCESS_APPEND(L'"');

#undef PROCESS_APPEND

    return true;
}

static wchar_t *process_windows_command_line(
    const ShoebillProcessOptions *options
)
{
    const size_t capacity = 32767;

    wchar_t *command = calloc(
        capacity,
        sizeof(wchar_t)
    );

    if (command == NULL) {
        SetLastError(ERROR_OUTOFMEMORY);
        return NULL;
    }

    size_t position = 0;

    for (uint32_t index = 0;
         index <= options->argument_count;
         ++index) {

        const char *argument =
            index == 0
                ? options->executable
                : options->arguments[index - 1];

        wchar_t *wide =
            process_utf8_to_wide(argument);

        if (wide == NULL) {
            DWORD error = GetLastError();

            free(command);
            SetLastError(error);

            return NULL;
        }

        if (index != 0) {
            if (position >= capacity - 1) {
                free(wide);
                free(command);

                SetLastError(ERROR_BUFFER_OVERFLOW);

                return NULL;
            }

            command[position++] = L' ';
        }

        bool success = process_quote_argument(
            command,
            capacity - 1,
            &position,
            wide
        );

        free(wide);

        if (!success) {
            free(command);

            SetLastError(ERROR_BUFFER_OVERFLOW);

            return NULL;
        }
    }

    command[position] = L'\0';

    return command;
}

static bool process_windows_pipe(
    HANDLE *read_handle,
    HANDLE *write_handle,
    bool parent_reads
)
{
    SECURITY_ATTRIBUTES security;

    memset(&security, 0, sizeof(security));

    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;

    if (!CreatePipe(
            read_handle,
            write_handle,
            &security,
            0
        )) {

        return false;
    }

    HANDLE parent_handle =
        parent_reads
            ? *read_handle
            : *write_handle;

    if (!SetHandleInformation(
            parent_handle,
            HANDLE_FLAG_INHERIT,
            0
        )) {

        DWORD error = GetLastError();

        process_close_handle(read_handle);
        process_close_handle(write_handle);

        SetLastError(error);

        return false;
    }

    return true;
}

static HANDLE process_windows_duplicate_std(
    DWORD identifier
)
{
    HANDLE source = GetStdHandle(identifier);
    HANDLE result = NULL;

    if (source != NULL &&
        source != INVALID_HANDLE_VALUE &&
        DuplicateHandle(
            GetCurrentProcess(),
            source,
            GetCurrentProcess(),
            &result,
            0,
            TRUE,
            DUPLICATE_SAME_ACCESS
        )) {

        return result;
    }

    SECURITY_ATTRIBUTES security = {
        sizeof(SECURITY_ATTRIBUTES),
        NULL,
        TRUE
    };

    DWORD access =
        identifier == STD_INPUT_HANDLE
            ? GENERIC_READ
            : GENERIC_WRITE;

    result = CreateFileW(
        L"NUL",
        access,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        &security,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        NULL
    );

    return result == INVALID_HANDLE_VALUE
        ? NULL
        : result;
}

static DWORD process_spawn_windows(
    ShoebillProcess *process,
    const ShoebillProcessOptions *options
)
{
    /*
     * Custom Windows environment blocks require
     * sorted UTF-16 entries and double-NUL termination.
     *
     * Until that implementation is available,
     * reject custom environments explicitly.
     */

    if (options->environment_count != 0 ||
        !options->inherit_environment) {

        return ERROR_NOT_SUPPORTED;
    }

    HANDLE input_read = NULL;
    HANDLE input_write = NULL;

    HANDLE output_read = NULL;
    HANDLE output_write = NULL;

    HANDLE error_read = NULL;
    HANDLE error_write = NULL;

    HANDLE inherited_input = NULL;
    HANDLE inherited_output = NULL;
    HANDLE inherited_error = NULL;

    STARTUPINFOEXW startup;
    PROCESS_INFORMATION information;

    memset(&startup, 0, sizeof(startup));
    memset(&information, 0, sizeof(information));

    startup.StartupInfo.cb = sizeof(startup);

    startup.StartupInfo.dwFlags =
        STARTF_USESTDHANDLES;

    bool attributes_initialized = false;

    wchar_t *command = NULL;
    wchar_t *directory = NULL;

    DWORD error = ERROR_SUCCESS;

    if (options->flags &
        SHOEBILL_PROCESS_REDIRECT_STDIN) {

        if (!process_windows_pipe(
                &input_read,
                &input_write,
                false
            )) {

            error = GetLastError();
            goto cleanup;
        }

        startup.StartupInfo.hStdInput = input_read;

    } else {
        inherited_input =
            process_windows_duplicate_std(
                STD_INPUT_HANDLE
            );

        startup.StartupInfo.hStdInput =
            inherited_input;
    }

    if (options->flags &
        SHOEBILL_PROCESS_CAPTURE_STDOUT) {

        if (!process_windows_pipe(
                &output_read,
                &output_write,
                true
            )) {

            error = GetLastError();
            goto cleanup;
        }

        startup.StartupInfo.hStdOutput =
            output_write;

    } else {
        inherited_output =
            process_windows_duplicate_std(
                STD_OUTPUT_HANDLE
            );

        startup.StartupInfo.hStdOutput =
            inherited_output;
    }

    if (options->flags &
        SHOEBILL_PROCESS_MERGE_STDERR) {

        startup.StartupInfo.hStdError =
            startup.StartupInfo.hStdOutput;

    } else if (options->flags &
               SHOEBILL_PROCESS_CAPTURE_STDERR) {

        if (!process_windows_pipe(
                &error_read,
                &error_write,
                true
            )) {

            error = GetLastError();
            goto cleanup;
        }

        startup.StartupInfo.hStdError =
            error_write;

    } else {
        inherited_error =
            process_windows_duplicate_std(
                STD_ERROR_HANDLE
            );

        startup.StartupInfo.hStdError =
            inherited_error;
    }

    if (startup.StartupInfo.hStdInput == NULL ||
        startup.StartupInfo.hStdOutput == NULL ||
        startup.StartupInfo.hStdError == NULL) {

        error = ERROR_INVALID_HANDLE;
        goto cleanup;
    }

    HANDLE inherited_handles[3];

    SIZE_T handle_count = 0;

    HANDLE candidates[] = {
        startup.StartupInfo.hStdInput,
        startup.StartupInfo.hStdOutput,
        startup.StartupInfo.hStdError
    };

    for (size_t index = 0; index < 3; ++index) {
        bool duplicate = false;

        for (SIZE_T previous = 0;
             previous < handle_count;
             ++previous) {

            if (inherited_handles[previous] ==
                candidates[index]) {

                duplicate = true;
                break;
            }
        }

        if (!duplicate) {
            inherited_handles[handle_count++] =
                candidates[index];
        }
    }

    SIZE_T attribute_size = 0;

    InitializeProcThreadAttributeList(
        NULL,
        1,
        0,
        &attribute_size
    );

    startup.lpAttributeList =
        malloc(attribute_size);

    if (startup.lpAttributeList == NULL) {
        error = ERROR_OUTOFMEMORY;
        goto cleanup;
    }

    if (!InitializeProcThreadAttributeList(
            startup.lpAttributeList,
            1,
            0,
            &attribute_size
        )) {

        error = GetLastError();
        goto cleanup;
    }

    attributes_initialized = true;

    if (!UpdateProcThreadAttribute(
            startup.lpAttributeList,
            0,
            PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
            inherited_handles,
            handle_count * sizeof(HANDLE),
            NULL,
            NULL
        )) {

        error = GetLastError();
        goto cleanup;
    }

    command = process_windows_command_line(options);

    if (command == NULL) {
        error = GetLastError();
        goto cleanup;
    }

    if (options->working_directory != NULL) {
        directory = process_utf8_to_wide(
            options->working_directory
        );

        if (directory == NULL) {
            error = GetLastError();
            goto cleanup;
        }
    }

    DWORD flags =
        EXTENDED_STARTUPINFO_PRESENT |
        CREATE_UNICODE_ENVIRONMENT;

    if (options->flags &
        SHOEBILL_PROCESS_NEW_GROUP) {

        flags |= CREATE_NEW_PROCESS_GROUP;
    }

    if (options->flags &
        SHOEBILL_PROCESS_NO_WINDOW) {

        flags |= CREATE_NO_WINDOW;
    }

    if (!CreateProcessW(
            NULL,
            command,
            NULL,
            NULL,
            TRUE,
            flags,
            NULL,
            directory,
            &startup.StartupInfo,
            &information
        )) {

        error = GetLastError();
        goto cleanup;
    }

    process->process = information.hProcess;
    process->thread = information.hThread;

    process->pid = information.dwProcessId;

    process->stdin_handle = input_write;
    process->stdout_handle = output_read;
    process->stderr_handle = error_read;

    input_write = NULL;
    output_read = NULL;
    error_read = NULL;

cleanup:

    if (attributes_initialized) {
        DeleteProcThreadAttributeList(
            startup.lpAttributeList
        );
    }

    free(startup.lpAttributeList);

    free(command);
    free(directory);

    process_close_handle(&input_read);
    process_close_handle(&input_write);

    process_close_handle(&output_read);
    process_close_handle(&output_write);

    process_close_handle(&error_read);
    process_close_handle(&error_write);

    process_close_handle(&inherited_input);
    process_close_handle(&inherited_output);
    process_close_handle(&inherited_error);

    return error;
}

#endif

/* ============================================================
 * Process creation
 * ============================================================ */

ShoebillProcess *shoebill_process_spawn(
    const ShoebillProcessOptions *options
)
{
    if (options == NULL ||
        options->executable == NULL) {

        process_set_error(
            SHOEBILL_PROCESS_INVALID,
            0,
            "Invalid process options"
        );

        return NULL;
    }

    ShoebillProcess *process =
        calloc(1, sizeof(*process));

    if (process == NULL) {
        process_set_error(
            SHOEBILL_PROCESS_NO_MEMORY,
            0,
            "Cannot allocate process"
        );

        return NULL;
    }

    process->state = SHOEBILL_PROCESS_CREATED;
    process->exit_code = -1;
    process->flags = options->flags;

    process->started_ns = process_now_ns();
    process->finished_ns = -1;

#if defined(_WIN32)

    DWORD error = process_spawn_windows(
        process,
        options
    );

    if (error != ERROR_SUCCESS) {
        free(process);

        if (error == ERROR_NOT_SUPPORTED) {
            process_set_error(
                SHOEBILL_PROCESS_UNSUPPORTED,
                error,
                "Custom Windows environment unsupported"
            );
        } else {
            process_native_error(error);
        }

        return NULL;
    }

    process->stdin_closed =
        process->stdin_handle == NULL;

    process->stdout_closed =
        process->stdout_handle == NULL;

    process->stderr_closed =
        process->stderr_handle == NULL;

#else

    process->stdin_fd = -1;
    process->stdout_fd = -1;
    process->stderr_fd = -1;

    int error = process_spawn_posix(
        process,
        options
    );

    if (error != 0) {
        free(process);

        if (error == ENOTSUP) {
            process_set_error(
                SHOEBILL_PROCESS_UNSUPPORTED,
                error,
                "Working directory support not enabled"
            );
        } else {
            process_native_error(error);
        }

        return NULL;
    }

    process->stdin_closed =
        process->stdin_fd < 0;

    process->stdout_closed =
        process->stdout_fd < 0;

    process->stderr_closed =
        process->stderr_fd < 0;

#endif

    process->state = SHOEBILL_PROCESS_RUNNING;

    process_success();

    return process;
}

ShoebillProcess *shoebill_process_start(
    const char *executable
)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create(
            executable
        );

    if (options == NULL) {
        return NULL;
    }

    ShoebillProcess *process =
        shoebill_process_spawn(options);

    shoebill_process_options_destroy(options);

    return process;
}

ShoebillProcess *shoebill_process_start_arguments(
    const char *executable,
    const char *const *arguments,
    uint32_t count
)
{
    if (arguments == NULL && count != 0) {
        return NULL;
    }

    ShoebillProcessOptions *options =
        shoebill_process_options_create(
            executable
        );

    if (options == NULL) {
        return NULL;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        if (shoebill_process_options_add_argument(
                options,
                arguments[index]
            ) != SHOEBILL_PROCESS_OK) {

            shoebill_process_options_destroy(options);

            return NULL;
        }
    }

    ShoebillProcess *process =
        shoebill_process_spawn(options);

    shoebill_process_options_destroy(options);

    return process;
}

/* ============================================================
 * Process polling
 * ============================================================ */

int32_t shoebill_process_poll(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    if (process->state != SHOEBILL_PROCESS_RUNNING) {
        return process->state;
    }

#if defined(_WIN32)

    DWORD result = WaitForSingleObject(
        process->process,
        0
    );

    if (result == WAIT_TIMEOUT) {
        return SHOEBILL_PROCESS_RUNNING;
    }

    if (result != WAIT_OBJECT_0) {
        return process_native_error(
            GetLastError()
        );
    }

    DWORD exit_code;

    if (!GetExitCodeProcess(
            process->process,
            &exit_code
        )) {

        return process_native_error(
            GetLastError()
        );
    }

    process->exit_code = (int32_t)exit_code;
    process->state = SHOEBILL_PROCESS_EXITED;

#else

    int status = 0;

    pid_t result;

    do {
        result = waitpid(
            process->native_pid,
            &status,
            WNOHANG
        );

    } while (result < 0 && errno == EINTR);

    if (result == 0) {
        return SHOEBILL_PROCESS_RUNNING;
    }

    if (result < 0) {
        return process_native_error(errno);
    }

    if (WIFEXITED(status)) {
        process->exit_code =
            WEXITSTATUS(status);

        process->state =
            SHOEBILL_PROCESS_EXITED;

    } else if (WIFSIGNALED(status)) {
        process->termination_signal =
            WTERMSIG(status);

        process->exit_code =
            128 + process->termination_signal;

        process->state =
            SHOEBILL_PROCESS_SIGNALED;

    } else {
        return SHOEBILL_PROCESS_RUNNING;
    }

#endif

    process->finished_ns = process_now_ns();

    process_success();

    return process->state;
}

/* ============================================================
 * Process information
 * ============================================================ */

uint64_t shoebill_process_pid(
    const ShoebillProcess *process
)
{
    return process != NULL
        ? process->pid
        : 0;
}

int32_t shoebill_process_state(
    ShoebillProcess *process
)
{
    return shoebill_process_poll(process);
}

bool shoebill_process_running(
    ShoebillProcess *process
)
{
    return shoebill_process_poll(process) ==
           SHOEBILL_PROCESS_RUNNING;
}

bool shoebill_process_exited(
    ShoebillProcess *process
)
{
    int32_t state =
        shoebill_process_poll(process);

    return state == SHOEBILL_PROCESS_EXITED ||
           state == SHOEBILL_PROCESS_SIGNALED;
}

bool shoebill_process_successful(
    ShoebillProcess *process
)
{
    return shoebill_process_poll(process) ==
               SHOEBILL_PROCESS_EXITED &&
           process->exit_code == 0;
}

int32_t shoebill_process_exit_code(
    ShoebillProcess *process
)
{
    if (!shoebill_process_exited(process)) {
        return -1;
    }

    return process->exit_code;
}

int32_t shoebill_process_termination_signal(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return -1;
    }

    shoebill_process_poll(process);

    return process->termination_signal;
}

int64_t shoebill_process_elapsed_ns(
    const ShoebillProcess *process
)
{
    if (process == NULL ||
        process->started_ns < 0) {

        return -1;
    }

    int64_t end =
        process->finished_ns >= 0
            ? process->finished_ns
            : process_now_ns();

    return end >= process->started_ns
        ? end - process->started_ns
        : -1;
}

int64_t shoebill_process_elapsed_ms(
    const ShoebillProcess *process
)
{
    int64_t elapsed =
        shoebill_process_elapsed_ns(process);

    return elapsed >= 0
        ? elapsed / 1000000
        : -1;
}

int32_t shoebill_process_information(
    ShoebillProcess *process,
    ShoebillProcessInformation *output
)
{
    if (process == NULL || output == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    int32_t state =
        shoebill_process_poll(process);

    if (state < 0) {
        return state;
    }

    memset(output, 0, sizeof(*output));

    output->pid = process->pid;

    output->state = state;
    output->exit_code = process->exit_code;

    output->termination_signal =
        process->termination_signal;

    output->elapsed_ns =
        shoebill_process_elapsed_ns(process);

    output->stdin_bytes = process->stdin_bytes;
    output->stdout_bytes = process->stdout_bytes;
    output->stderr_bytes = process->stderr_bytes;

    output->running =
        state == SHOEBILL_PROCESS_RUNNING;

    output->exited =
        state == SHOEBILL_PROCESS_EXITED ||
        state == SHOEBILL_PROCESS_SIGNALED;

    output->successful =
        state == SHOEBILL_PROCESS_EXITED &&
        process->exit_code == 0;

    output->stdin_closed = process->stdin_closed;
    output->stdout_closed = process->stdout_closed;
    output->stderr_closed = process->stderr_closed;

    return process_success();
}

/* ============================================================
 * Stream closing
 * ============================================================ */

int32_t shoebill_process_close_stdin(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

#if defined(_WIN32)

    process_close_handle(
        &process->stdin_handle
    );

#else

    process_close_fd(&process->stdin_fd);

#endif

    process->stdin_closed = true;

    return process_success();
}

int32_t shoebill_process_close_stdout(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

#if defined(_WIN32)

    process_close_handle(
        &process->stdout_handle
    );

#else

    process_close_fd(&process->stdout_fd);

#endif

    process->stdout_closed = true;

    return process_success();
}

int32_t shoebill_process_close_stderr(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

#if defined(_WIN32)

    process_close_handle(
        &process->stderr_handle
    );

#else

    process_close_fd(&process->stderr_fd);

#endif

    process->stderr_closed = true;

    return process_success();
}

bool shoebill_process_stream_closed(
    const ShoebillProcess *process,
    int32_t stream
)
{
    if (process == NULL) {
        return true;
    }

    switch (stream) {
        case SHOEBILL_PROCESS_STDIN:
            return process->stdin_closed;

        case SHOEBILL_PROCESS_STDOUT:
            return process->stdout_closed;

        case SHOEBILL_PROCESS_STDERR:
            return process->stderr_closed;

        default:
            return true;
    }
}

/* ============================================================
 * Process output reading
 *
 * Return value:
 *   > 0 : bytes read
 *     0 : EOF or closed stream
 *    -7 : no data currently available
 *   < 0 : error
 * ============================================================ */

int64_t shoebill_process_read(
    ShoebillProcess *process,
    int32_t stream,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (process == NULL ||
        destination == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX ||
        capacity > INT64_MAX ||
        (stream != SHOEBILL_PROCESS_STDOUT &&
         stream != SHOEBILL_PROCESS_STDERR)) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (shoebill_process_stream_closed(
            process,
            stream
        )) {

        return 0;
    }

    uint64_t transferred = 0;

#if defined(_WIN32)

    HANDLE handle =
        stream == SHOEBILL_PROCESS_STDOUT
            ? process->stdout_handle
            : process->stderr_handle;

    DWORD available = 0;

    if (!PeekNamedPipe(
            handle,
            NULL,
            0,
            NULL,
            &available,
            NULL
        )) {

        DWORD error = GetLastError();

        if (error == ERROR_BROKEN_PIPE ||
            error == ERROR_NO_DATA) {

            if (stream == SHOEBILL_PROCESS_STDOUT) {
                shoebill_process_close_stdout(process);
            } else {
                shoebill_process_close_stderr(process);
            }

            return 0;
        }

        return process_native_error(error);
    }

    if (available == 0) {
        return SHOEBILL_PROCESS_WOULD_BLOCK;
    }

    DWORD requested =
        capacity < available
            ? (DWORD)capacity
            : available;

    DWORD count = 0;

    if (!ReadFile(
            handle,
            destination,
            requested,
            &count,
            NULL
        )) {

        return process_native_error(
            GetLastError()
        );
    }

    transferred = count;

#else

    int descriptor =
        stream == SHOEBILL_PROCESS_STDOUT
            ? process->stdout_fd
            : process->stderr_fd;

    size_t requested =
        capacity > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)capacity;

    ssize_t count;

    do {
        count = read(
            descriptor,
            destination,
            requested
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        return process_native_error(errno);
    }

    transferred = (uint64_t)count;

#endif

    if (transferred == 0) {
        if (stream == SHOEBILL_PROCESS_STDOUT) {
            shoebill_process_close_stdout(process);
        } else {
            shoebill_process_close_stderr(process);
        }

        return 0;
    }

    if (stream == SHOEBILL_PROCESS_STDOUT) {
        process->stdout_bytes =
            process_saturating_add(
                process->stdout_bytes,
                transferred
            );
    } else {
        process->stderr_bytes =
            process_saturating_add(
                process->stderr_bytes,
                transferred
            );
    }

    process_success();

    return (int64_t)transferred;
}

int64_t shoebill_process_read_stdout(
    ShoebillProcess *process,
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_process_read(
        process,
        SHOEBILL_PROCESS_STDOUT,
        destination,
        capacity
    );
}

int64_t shoebill_process_read_stderr(
    ShoebillProcess *process,
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_process_read(
        process,
        SHOEBILL_PROCESS_STDERR,
        destination,
        capacity
    );
}

/* ============================================================
 * POSIX SIGPIPE-safe write
 * ============================================================ */

#if !defined(_WIN32)

static ssize_t process_write_no_sigpipe(
    int descriptor,
    const void *source,
    size_t length
)
{
    sigset_t mask;
    sigset_t previous;
    sigset_t pending;

    sigemptyset(&mask);
    sigaddset(&mask, SIGPIPE);

    int mask_error = pthread_sigmask(
        SIG_BLOCK,
        &mask,
        &previous
    );

    if (mask_error != 0) {
        errno = mask_error;
        return -1;
    }

    bool already_pending = false;

    if (sigpending(&pending) == 0) {
        already_pending =
            sigismember(&pending, SIGPIPE) == 1;
    }

    ssize_t result;

    do {
        result = write(
            descriptor,
            source,
            length
        );

    } while (result < 0 && errno == EINTR);

    int saved_error = errno;

    if (result < 0 &&
        saved_error == EPIPE &&
        !already_pending) {

        /*
         * Consume only the SIGPIPE generated by
         * this operation, when it is pending.
         */

        if (sigpending(&pending) == 0 &&
            sigismember(&pending, SIGPIPE) == 1) {

            int signal_number = 0;

            sigwait(&mask, &signal_number);
        }
    }

    pthread_sigmask(
        SIG_SETMASK,
        &previous,
        NULL
    );

    errno = saved_error;

    return result;
}

#endif

/* ============================================================
 * Process input writing
 * ============================================================ */

int64_t shoebill_process_write(
    ShoebillProcess *process,
    const uint8_t *source,
    uint64_t length
)
{
    if (process == NULL ||
        (source == NULL && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    if (process->stdin_closed) {
        return SHOEBILL_PROCESS_CLOSED;
    }

    uint64_t transferred;

#if defined(_WIN32)

    /*
     * Anonymous Windows pipes are synchronous.
     * This call may block when the child stops
     * consuming stdin.
     */

    DWORD requested =
        length > 65536
            ? 65536
            : (DWORD)length;

    DWORD count = 0;

    if (!WriteFile(
            process->stdin_handle,
            source,
            requested,
            &count,
            NULL
        )) {

        DWORD error = GetLastError();

        if (error == ERROR_BROKEN_PIPE ||
            error == ERROR_NO_DATA) {

            shoebill_process_close_stdin(process);
        }

        return process_native_error(error);
    }

    transferred = count;

#else

    size_t requested =
        length > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)length;

    ssize_t count = process_write_no_sigpipe(
        process->stdin_fd,
        source,
        requested
    );

    if (count < 0) {
        int error = errno;

        if (error == EPIPE) {
            shoebill_process_close_stdin(process);
        }

        return process_native_error(error);
    }

    transferred = (uint64_t)count;

#endif

    process->stdin_bytes =
        process_saturating_add(
            process->stdin_bytes,
            transferred
        );

    process_success();

    return (int64_t)transferred;
}

int64_t shoebill_process_write_string(
    ShoebillProcess *process,
    const char *source
)
{
    if (source == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    return shoebill_process_write(
        process,
        (const uint8_t *)source,
        strlen(source)
    );
}

int64_t shoebill_process_write_byte(
    ShoebillProcess *process,
    uint8_t value
)
{
    return shoebill_process_write(
        process,
        &value,
        1
    );
}

/* ============================================================
 * Wait for readable output
 * ============================================================ */

int32_t shoebill_process_wait_readable(
    ShoebillProcess *process,
    int32_t stream,
    int32_t timeout_ms
)
{
    if (process == NULL ||
        timeout_ms < -1 ||
        (stream != SHOEBILL_PROCESS_STDOUT &&
         stream != SHOEBILL_PROCESS_STDERR)) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (shoebill_process_stream_closed(
            process,
            stream
        )) {

        return SHOEBILL_PROCESS_EOF;
    }

#if defined(_WIN32)

    HANDLE handle =
        stream == SHOEBILL_PROCESS_STDOUT
            ? process->stdout_handle
            : process->stderr_handle;

    int64_t started = process_now_ns();

    for (;;) {
        DWORD available = 0;

        if (!PeekNamedPipe(
                handle,
                NULL,
                0,
                NULL,
                &available,
                NULL
            )) {

            DWORD error = GetLastError();

            if (error == ERROR_BROKEN_PIPE ||
                error == ERROR_NO_DATA) {

                return SHOEBILL_PROCESS_EOF;
            }

            return process_native_error(error);
        }

        if (available != 0) {
            return SHOEBILL_PROCESS_OK;
        }

        if (timeout_ms >= 0) {
            int64_t now = process_now_ns();

            if (started < 0 || now < started) {
                return SHOEBILL_PROCESS_ERROR;
            }

            if ((now - started) / 1000000 >=
                timeout_ms) {

                return SHOEBILL_PROCESS_TIMEOUT;
            }
        }

        process_sleep_ms(2);
    }

#else

    struct pollfd descriptor;

    descriptor.fd =
        stream == SHOEBILL_PROCESS_STDOUT
            ? process->stdout_fd
            : process->stderr_fd;

    descriptor.events = POLLIN;
    descriptor.revents = 0;

    int result = poll(
        &descriptor,
        1,
        timeout_ms
    );

    if (result < 0) {
        return process_native_error(errno);
    }

    if (result == 0) {
        return SHOEBILL_PROCESS_TIMEOUT;
    }

    if (descriptor.revents & POLLIN) {
        return SHOEBILL_PROCESS_OK;
    }

    if (descriptor.revents & POLLHUP) {
        return SHOEBILL_PROCESS_EOF;
    }

    return SHOEBILL_PROCESS_ERROR;

#endif
}

/* ============================================================
 * Process waiting
 *
 * This function does not drain stdout or stderr.
 * Use capture for commands producing large output.
 * ============================================================ */

int32_t shoebill_process_wait(
    ShoebillProcess *process,
    int64_t timeout_ms
)
{
    if (process == NULL || timeout_ms < -1) {
        return SHOEBILL_PROCESS_INVALID;
    }

    int64_t started = process_now_ns();

    if (started < 0 && timeout_ms >= 0) {
        return SHOEBILL_PROCESS_ERROR;
    }

    for (;;) {
        int32_t state =
            shoebill_process_poll(process);

        if (state < 0) {
            return state;
        }

        if (state != SHOEBILL_PROCESS_RUNNING) {
            return process_success();
        }

        if (timeout_ms >= 0) {
            int64_t now = process_now_ns();

            if (now < started) {
                return SHOEBILL_PROCESS_ERROR;
            }

            if ((now - started) / 1000000 >=
                timeout_ms) {

                return process_set_error(
                    SHOEBILL_PROCESS_TIMEOUT,
                    0,
                    "Process wait timed out"
                );
            }
        }

        process_sleep_ms(2);
    }
}

/* ============================================================
 * Process signals
 * ============================================================ */

int32_t shoebill_process_signal(
    ShoebillProcess *process,
    int32_t signal_identifier
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    int32_t state =
        shoebill_process_poll(process);

    if (state < 0) {
        return state;
    }

    if (state != SHOEBILL_PROCESS_RUNNING) {
        return SHOEBILL_PROCESS_CLOSED;
    }

#if defined(_WIN32)

    switch (signal_identifier) {
        case SHOEBILL_PROCESS_SIGNAL_INTERRUPT:

            if (!(process->flags &
                  SHOEBILL_PROCESS_NEW_GROUP) ||
                (process->flags &
                 SHOEBILL_PROCESS_NO_WINDOW)) {

                return SHOEBILL_PROCESS_UNSUPPORTED;
            }

            if (!GenerateConsoleCtrlEvent(
                    CTRL_BREAK_EVENT,
                    (DWORD)process->pid
                )) {

                return process_native_error(
                    GetLastError()
                );
            }

            break;

        case SHOEBILL_PROCESS_SIGNAL_KILL:

            if (!TerminateProcess(
                    process->process,
                    137
                )) {

                return process_native_error(
                    GetLastError()
                );
            }

            break;

        default:
            return SHOEBILL_PROCESS_UNSUPPORTED;
    }

#else

    int native_signal;

    switch (signal_identifier) {
        case SHOEBILL_PROCESS_SIGNAL_INTERRUPT:
            native_signal = SIGINT;
            break;

        case SHOEBILL_PROCESS_SIGNAL_TERMINATE:
            native_signal = SIGTERM;
            break;

        case SHOEBILL_PROCESS_SIGNAL_KILL:
            native_signal = SIGKILL;
            break;

        case SHOEBILL_PROCESS_SIGNAL_STOP:
            native_signal = SIGSTOP;
            break;

        case SHOEBILL_PROCESS_SIGNAL_CONTINUE:
            native_signal = SIGCONT;
            break;

        default:
            return SHOEBILL_PROCESS_INVALID;
    }

    pid_t target = process->native_pid;

    if (process->flags &
        SHOEBILL_PROCESS_NEW_GROUP) {

        target = -target;
    }

    if (kill(target, native_signal) != 0) {
        return process_native_error(errno);
    }

#endif

    return process_success();
}

int32_t shoebill_process_interrupt(
    ShoebillProcess *process
)
{
    return shoebill_process_signal(
        process,
        SHOEBILL_PROCESS_SIGNAL_INTERRUPT
    );
}

int32_t shoebill_process_terminate(
    ShoebillProcess *process
)
{
    return shoebill_process_signal(
        process,
        SHOEBILL_PROCESS_SIGNAL_TERMINATE
    );
}

int32_t shoebill_process_kill(
    ShoebillProcess *process
)
{
    return shoebill_process_signal(
        process,
        SHOEBILL_PROCESS_SIGNAL_KILL
    );
}

int32_t shoebill_process_suspend(
    ShoebillProcess *process
)
{
    return shoebill_process_signal(
        process,
        SHOEBILL_PROCESS_SIGNAL_STOP
    );
}

int32_t shoebill_process_resume(
    ShoebillProcess *process
)
{
    return shoebill_process_signal(
        process,
        SHOEBILL_PROCESS_SIGNAL_CONTINUE
    );
}

int32_t shoebill_process_stop(
    ShoebillProcess *process,
    int64_t grace_period_ms
)
{
    if (process == NULL ||
        grace_period_ms < 0) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (shoebill_process_exited(process)) {
        return SHOEBILL_PROCESS_OK;
    }

    int32_t status =
        shoebill_process_terminate(process);

    if (status == SHOEBILL_PROCESS_OK) {
        status = shoebill_process_wait(
            process,
            grace_period_ms
        );

        if (status == SHOEBILL_PROCESS_OK) {
            return status;
        }

        if (status != SHOEBILL_PROCESS_TIMEOUT) {
            return status;
        }

    } else if (status != SHOEBILL_PROCESS_UNSUPPORTED) {
        return status;
    }

    status = shoebill_process_kill(process);

    if (status != SHOEBILL_PROCESS_OK &&
        status != SHOEBILL_PROCESS_CLOSED) {

        return status;
    }

    return shoebill_process_wait(
        process,
        5000
    );
}

/* ============================================================
 * Process destruction
 * ============================================================ */

int32_t shoebill_process_destroy(
    ShoebillProcess *process
)
{
    if (process == NULL) {
        return SHOEBILL_PROCESS_OK;
    }

    int32_t state =
        shoebill_process_poll(process);

    if (state < 0) {
        return state;
    }

    if (state == SHOEBILL_PROCESS_RUNNING) {
        return process_set_error(
            SHOEBILL_PROCESS_BUSY,
            0,
            "Cannot destroy a running process"
        );
    }

    shoebill_process_close_stdin(process);
    shoebill_process_close_stdout(process);
    shoebill_process_close_stderr(process);

#if defined(_WIN32)

    process_close_handle(&process->thread);
    process_close_handle(&process->process);

#endif

    free(process);

    return process_success();
}

/* ============================================================
 * Output capture
 * ============================================================ */

static int32_t process_capture_append(
    uint8_t **destination,
    uint64_t *length,
    uint64_t *capacity,
    const uint8_t *source,
    uint64_t source_length,
    uint64_t maximum,
    bool *truncated
)
{
    if (*length > maximum) {
        return SHOEBILL_PROCESS_OVERFLOW;
    }

    uint64_t available = maximum - *length;

    if (source_length > available) {
        source_length = available;
        *truncated = true;
    }

    if (source_length == 0) {
        return SHOEBILL_PROCESS_OK;
    }

    if (*length > UINT64_MAX - source_length - 1) {
        return SHOEBILL_PROCESS_OVERFLOW;
    }

    uint64_t required =
        *length + source_length + 1;

    if (required > SIZE_MAX) {
        return SHOEBILL_PROCESS_OVERFLOW;
    }

    if (required > *capacity) {
        uint64_t target =
            *capacity == 0
                ? SHOEBILL_PROCESS_DEFAULT_BUFFER_SIZE
                : *capacity;

        while (target < required) {
            if (target > SIZE_MAX / 2) {
                target = required;
                break;
            }

            target *= 2;
        }

        if (maximum < SIZE_MAX &&
            target > maximum + 1) {

            target = maximum + 1;
        }

        uint8_t *replacement = realloc(
            *destination,
            (size_t)target
        );

        if (replacement == NULL) {
            return SHOEBILL_PROCESS_NO_MEMORY;
        }

        *destination = replacement;
        *capacity = target;
    }

    memcpy(
        *destination + *length,
        source,
        (size_t)source_length
    );

    *length += source_length;

    (*destination)[*length] = '\0';

    return SHOEBILL_PROCESS_OK;
}

ShoebillProcessResult *shoebill_process_result_create(
    void
)
{
    ShoebillProcessResult *result =
        calloc(1, sizeof(*result));

    if (result != NULL) {
        result->exit_code = -1;
        result->elapsed_ns = -1;
    }

    return result;
}

void shoebill_process_result_destroy(
    ShoebillProcessResult *result
)
{
    if (result == NULL) {
        return;
    }

    free(result->stdout_data);
    free(result->stderr_data);

    free(result);
}

static int32_t process_capture_stream(
    ShoebillProcess *process,
    ShoebillProcessResult *result,
    int32_t stream,
    uint64_t maximum,
    bool *progress
)
{
    uint8_t buffer[
        SHOEBILL_PROCESS_DEFAULT_BUFFER_SIZE
    ];

    int64_t count = shoebill_process_read(
        process,
        stream,
        buffer,
        sizeof(buffer)
    );

    if (count == SHOEBILL_PROCESS_WOULD_BLOCK) {
        return SHOEBILL_PROCESS_OK;
    }

    if (count < 0) {
        return (int32_t)count;
    }

    if (count == 0) {
        return SHOEBILL_PROCESS_OK;
    }

    *progress = true;

    if (stream == SHOEBILL_PROCESS_STDOUT) {
        return process_capture_append(
            &result->stdout_data,
            &result->stdout_length,
            &result->stdout_capacity,
            buffer,
            (uint64_t)count,
            maximum,
            &result->truncated
        );
    }

    return process_capture_append(
        &result->stderr_data,
        &result->stderr_length,
        &result->stderr_capacity,
        buffer,
        (uint64_t)count,
        maximum,
        &result->truncated
    );
}

int32_t shoebill_process_capture(
    ShoebillProcess *process,
    ShoebillProcessResult *result,
    int64_t timeout_ms,
    uint64_t maximum_output
)
{
    if (process == NULL ||
        result == NULL ||
        timeout_ms < -1 ||
        maximum_output >= SIZE_MAX) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (result->stdout_length != 0 ||
        result->stderr_length != 0) {

        return SHOEBILL_PROCESS_BUSY;
    }

    shoebill_process_close_stdin(process);

    int64_t started = process_now_ns();

    if (started < 0) {
        return SHOEBILL_PROCESS_ERROR;
    }

    int32_t status = SHOEBILL_PROCESS_OK;

    for (;;) {
        bool progress = false;

        status = process_capture_stream(
            process,
            result,
            SHOEBILL_PROCESS_STDOUT,
            maximum_output,
            &progress
        );

        if (status != SHOEBILL_PROCESS_OK) {
            break;
        }

        status = process_capture_stream(
            process,
            result,
            SHOEBILL_PROCESS_STDERR,
            maximum_output,
            &progress
        );

        if (status != SHOEBILL_PROCESS_OK) {
            break;
        }

        int32_t state =
            shoebill_process_poll(process);

        if (state < 0) {
            status = state;
            break;
        }

        if (state != SHOEBILL_PROCESS_RUNNING &&
            process->stdout_closed &&
            process->stderr_closed) {

            break;
        }

        int64_t now = process_now_ns();

        if (now < started) {
            status = SHOEBILL_PROCESS_ERROR;
            break;
        }

        if (timeout_ms >= 0 &&
            (now - started) / 1000000 >= timeout_ms) {

            result->timed_out = true;

            status = SHOEBILL_PROCESS_TIMEOUT;

            break;
        }

        if (!progress) {
            process_sleep_ms(2);
        }
    }

    result->status = status;

    result->exit_code = process->exit_code;

    result->termination_signal =
        process->termination_signal;

    result->elapsed_ns =
        shoebill_process_elapsed_ns(process);

    return status;
}

/* ============================================================
 * Result accessors
 * ============================================================ */

const uint8_t *shoebill_process_result_stdout(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->stdout_data
        : NULL;
}

const uint8_t *shoebill_process_result_stderr(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->stderr_data
        : NULL;
}

uint64_t shoebill_process_result_stdout_length(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->stdout_length
        : 0;
}

uint64_t shoebill_process_result_stderr_length(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->stderr_length
        : 0;
}

int32_t shoebill_process_result_exit_code(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->exit_code
        : -1;
}

int32_t shoebill_process_result_status(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->status
        : SHOEBILL_PROCESS_INVALID;
}

bool shoebill_process_result_successful(
    const ShoebillProcessResult *result
)
{
    return result != NULL &&
           result->status == SHOEBILL_PROCESS_OK &&
           result->exit_code == 0 &&
           !result->timed_out;
}

bool shoebill_process_result_timed_out(
    const ShoebillProcessResult *result
)
{
    return result != NULL &&
           result->timed_out;
}

bool shoebill_process_result_truncated(
    const ShoebillProcessResult *result
)
{
    return result != NULL &&
           result->truncated;
}

int64_t shoebill_process_result_elapsed_ns(
    const ShoebillProcessResult *result
)
{
    return result != NULL
        ? result->elapsed_ns
        : -1;
}

static int64_t process_result_copy(
    const uint8_t *source,
    uint64_t length,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (length > INT64_MAX) {
        return SHOEBILL_PROCESS_OVERFLOW;
    }

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity <= length ||
        capacity > SIZE_MAX) {

        return SHOEBILL_PROCESS_INVALID;
    }

    if (length != 0) {
        memcpy(
            destination,
            source,
            (size_t)length
        );
    }

    destination[length] = '\0';

    return (int64_t)length;
}

int64_t shoebill_process_result_copy_stdout(
    const ShoebillProcessResult *result,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (result == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    return process_result_copy(
        result->stdout_data,
        result->stdout_length,
        destination,
        capacity
    );
}

int64_t shoebill_process_result_copy_stderr(
    const ShoebillProcessResult *result,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (result == NULL) {
        return SHOEBILL_PROCESS_INVALID;
    }

    return process_result_copy(
        result->stderr_data,
        result->stderr_length,
        destination,
        capacity
    );
}

/* ============================================================
 * Current process information
 * ============================================================ */

uint64_t shoebill_process_current_pid(void)
{
#if defined(_WIN32)

    return GetCurrentProcessId();

#else

    return (uint64_t)getpid();

#endif
}

uint64_t shoebill_process_parent_pid(void)
{
#if defined(_WIN32)

    return 0;

#else

    return (uint64_t)getppid();

#endif
}

uint32_t shoebill_process_cpu_count(void)
{
#if defined(_WIN32)

    SYSTEM_INFO information;

    GetSystemInfo(&information);

    return information.dwNumberOfProcessors;

#else

    long count = sysconf(
        _SC_NPROCESSORS_ONLN
    );

    if (count <= 0) {
        return 1;
    }

    return (uint64_t)count > UINT32_MAX
        ? UINT32_MAX
        : (uint32_t)count;

#endif
}

/* ============================================================
 * Current working directory
 * ============================================================ */

int64_t shoebill_process_current_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    if (destination == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX) {

        return SHOEBILL_PROCESS_INVALID;
    }

#if defined(_WIN32)

    DWORD required =
        GetCurrentDirectoryW(0, NULL);

    if (required == 0) {
        return process_native_error(
            GetLastError()
        );
    }

    wchar_t *directory = calloc(
        required,
        sizeof(wchar_t)
    );

    if (directory == NULL) {
        return SHOEBILL_PROCESS_NO_MEMORY;
    }

    DWORD count = GetCurrentDirectoryW(
        required,
        directory
    );

    if (count == 0 || count >= required) {
        free(directory);
        return SHOEBILL_PROCESS_ERROR;
    }

    int bytes = WideCharToMultiByte(
        CP_UTF8,
        0,
        directory,
        -1,
        NULL,
        0,
        NULL,
        NULL
    );

    if (bytes <= 0 ||
        (uint64_t)bytes > capacity) {

        free(directory);
        return SHOEBILL_PROCESS_OVERFLOW;
    }

    int converted = WideCharToMultiByte(
        CP_UTF8,
        0,
        directory,
        -1,
        (char *)destination,
        bytes,
        NULL,
        NULL
    );

    free(directory);

    return converted > 0
        ? converted - 1
        : SHOEBILL_PROCESS_ERROR;

#else

    if (getcwd(
            (char *)destination,
            (size_t)capacity
        ) == NULL) {

        return process_native_error(errno);
    }

    size_t length = strlen(
        (const char *)destination
    );

    return length <= INT64_MAX
        ? (int64_t)length
        : SHOEBILL_PROCESS_OVERFLOW;

#endif
}

/* ============================================================
 * Capability discovery
 * ============================================================ */

bool shoebill_process_supports_custom_environment(void)
{
#if defined(_WIN32)
    return false;
#else
    return true;
#endif
}

bool shoebill_process_supports_working_directory(void)
{
#if defined(_WIN32) || \
    defined(SHOEBILL_HAVE_SPAWN_CHDIR)

    return true;

#else

    return false;

#endif
}

bool shoebill_process_supports_nonblocking_read(void)
{
    return true;
}

bool shoebill_process_supports_nonblocking_write(void)
{
#if defined(_WIN32)
    return false;
#else
    return true;
#endif
}

bool shoebill_process_supports_suspend(void)
{
#if defined(_WIN32)
    return false;
#else
    return true;
#endif
}

bool shoebill_process_supports_graceful_termination(void)
{
#if defined(_WIN32)
    return false;
#else
    return true;
#endif
}

bool shoebill_process_supports_process_groups(void)
{
    return true;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t shoebill_process_abi_version(void)
{
    return SHOEBILL_PROCESS_ABI_VERSION;
}

uint32_t shoebill_process_max_arguments(void)
{
    return SHOEBILL_PROCESS_MAX_ARGUMENTS;
}

uint64_t shoebill_process_information_size(void)
{
    return sizeof(ShoebillProcessInformation);
}

const char *shoebill_process_backend(void)
{
#if defined(_WIN32)
    return "Windows CreateProcessW";
#elif defined(__APPLE__)
    return "macOS posix_spawn";
#elif defined(__linux__)
    return "Linux posix_spawn";
#elif defined(__FreeBSD__)
    return "FreeBSD posix_spawn";
#else
    return "POSIX posix_spawn";
#endif
}

const char *shoebill_process_state_name(
    int32_t state
)
{
    switch (state) {
        case SHOEBILL_PROCESS_CREATED:
            return "created";

        case SHOEBILL_PROCESS_RUNNING:
            return "running";

        case SHOEBILL_PROCESS_EXITED:
            return "exited";

        case SHOEBILL_PROCESS_SIGNALED:
            return "signaled";

        case SHOEBILL_PROCESS_FAILED:
            return "failed";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool process_test_options(void)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create("vitte");

    if (options == NULL) {
        return false;
    }

    bool result =
        strcmp(options->executable, "vitte") == 0 &&
        options->argument_count == 0 &&
        options->inherit_environment;

    shoebill_process_options_destroy(options);

    return result;
}

static bool process_test_arguments(void)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create("vitte");

    if (options == NULL) {
        return false;
    }

    bool result =
        shoebill_process_options_add_argument(
            options,
            "build"
        ) == SHOEBILL_PROCESS_OK &&

        shoebill_process_options_add_argument(
            options,
            "hello world.vit"
        ) == SHOEBILL_PROCESS_OK &&

        options->argument_count == 2 &&

        strcmp(
            options->arguments[1],
            "hello world.vit"
        ) == 0;

    shoebill_process_options_destroy(options);

    return result;
}

static bool process_test_environment(void)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create("vitte");

    if (options == NULL) {
        return false;
    }

    bool result =
        shoebill_process_options_set_environment(
            options,
            "SHOEBILL_TEST",
            "1"
        ) == SHOEBILL_PROCESS_OK &&

        shoebill_process_options_set_environment(
            options,
            "SHOEBILL_TEST",
            "2"
        ) == SHOEBILL_PROCESS_OK &&

        options->environment_count == 1 &&

        strcmp(
            options->environment[0],
            "SHOEBILL_TEST=2"
        ) == 0;

    shoebill_process_options_destroy(options);

    return result;
}

static bool process_test_remove_environment(void)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create("vitte");

    if (options == NULL) {
        return false;
    }

    bool result =
        shoebill_process_options_set_environment(
            options,
            "SHOEBILL_TEST",
            "1"
        ) == SHOEBILL_PROCESS_OK &&

        shoebill_process_options_remove_environment(
            options,
            "SHOEBILL_TEST"
        ) == SHOEBILL_PROCESS_OK &&

        options->environment_count == 0;

    shoebill_process_options_destroy(options);

    return result;
}

static bool process_test_invalid_environment(void)
{
    return !process_valid_environment_name(NULL) &&
           !process_valid_environment_name("") &&
           !process_valid_environment_name("A=B") &&
           process_valid_environment_name("PATH");
}

static bool process_test_flags(void)
{
    ShoebillProcessOptions *options =
        shoebill_process_options_create("vitte");

    if (options == NULL) {
        return false;
    }

    bool result =
        shoebill_process_options_set_flags(
            options,
            SHOEBILL_PROCESS_CAPTURE_STDOUT |
            SHOEBILL_PROCESS_MERGE_STDERR
        ) == SHOEBILL_PROCESS_OK &&

        shoebill_process_options_set_flags(
            options,
            SHOEBILL_PROCESS_MERGE_STDERR
        ) == SHOEBILL_PROCESS_INVALID;

    shoebill_process_options_destroy(options);

    return result;
}

static bool process_test_capture_buffer(void)
{
    uint8_t *data = NULL;

    uint64_t length = 0;
    uint64_t capacity = 0;

    bool truncated = false;

    const uint8_t source[] = {
        'V', 'i', 't', 't', 'e'
    };

    bool result =
        process_capture_append(
            &data,
            &length,
            &capacity,
            source,
            sizeof(source),
            1024,
            &truncated
        ) == SHOEBILL_PROCESS_OK &&

        length == 5 &&
        !truncated &&
        data != NULL &&
        strcmp((const char *)data, "Vitte") == 0;

    free(data);

    return result;
}

static bool process_test_capture_limit(void)
{
    uint8_t *data = NULL;

    uint64_t length = 0;
    uint64_t capacity = 0;

    bool truncated = false;

    bool result =
        process_capture_append(
            &data,
            &length,
            &capacity,
            (const uint8_t *)"Shoebill",
            8,
            4,
            &truncated
        ) == SHOEBILL_PROCESS_OK &&

        length == 4 &&
        truncated &&
        data != NULL &&
        strcmp((const char *)data, "Shoe") == 0;

    free(data);

    return result;
}

static bool process_test_result(void)
{
    ShoebillProcessResult *result =
        shoebill_process_result_create();

    if (result == NULL) {
        return false;
    }

    bool success =
        result->exit_code == -1 &&
        result->stdout_length == 0 &&
        result->stderr_length == 0 &&
        !result->timed_out;

    shoebill_process_result_destroy(result);

    return success;
}

static bool process_test_pid(void)
{
    return shoebill_process_current_pid() != 0;
}

static bool process_test_cpu_count(void)
{
    return shoebill_process_cpu_count() != 0;
}

static bool process_test_clock(void)
{
    int64_t first = process_now_ns();

    process_sleep_ms(2);

    int64_t second = process_now_ns();

    return first >= 0 &&
           second >= first;
}

/* ============================================================
 * Integration tests
 * ============================================================ */

static bool process_test_spawn(void)
{
#if defined(_WIN32)

    const char *arguments[] = {
        "/D",
        "/C",
        "echo Shoebill"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "cmd.exe",
            arguments,
            3
        );

#else

    const char *arguments[] = {
        "Shoebill"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "/bin/echo",
            arguments,
            1
        );

#endif

    if (process == NULL) {
        return false;
    }

    ShoebillProcessResult *result =
        shoebill_process_result_create();

    if (result == NULL) {
        shoebill_process_stop(process, 100);
        shoebill_process_destroy(process);

        return false;
    }

    int32_t status = shoebill_process_capture(
        process,
        result,
        5000,
        65536
    );

    bool success =
        status == SHOEBILL_PROCESS_OK &&
        result->exit_code == 0 &&
        result->stdout_data != NULL &&
        strstr(
            (const char *)result->stdout_data,
            "Shoebill"
        ) != NULL;

    if (shoebill_process_running(process)) {
        shoebill_process_stop(process, 100);
    }

    shoebill_process_result_destroy(result);

    if (shoebill_process_destroy(process) !=
        SHOEBILL_PROCESS_OK) {

        success = false;
    }

    return success;
}

static bool process_test_exit_code(void)
{
#if defined(_WIN32)

    const char *arguments[] = {
        "/D",
        "/C",
        "exit 7"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "cmd.exe",
            arguments,
            3
        );

#else

    const char *arguments[] = {
        "-c",
        "exit 7"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "/bin/sh",
            arguments,
            2
        );

#endif

    if (process == NULL) {
        return false;
    }

    shoebill_process_close_stdin(process);

    bool result =
        shoebill_process_wait(
            process,
            5000
        ) == SHOEBILL_PROCESS_OK &&

        shoebill_process_exit_code(process) == 7;

    if (shoebill_process_running(process)) {
        shoebill_process_stop(process, 100);
    }

    return shoebill_process_destroy(process) ==
               SHOEBILL_PROCESS_OK &&
           result;
}

static bool process_test_missing_executable(void)
{
    ShoebillProcess *process =
        shoebill_process_start(
            "shoebill_nonexistent_executable_872945"
        );

    if (process == NULL) {
        return true;
    }

    shoebill_process_stop(process, 100);
    shoebill_process_destroy(process);

    return false;
}

static bool process_test_stderr(void)
{
#if defined(_WIN32)

    const char *arguments[] = {
        "/D",
        "/C",
        "echo diagnostic 1>&2"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "cmd.exe",
            arguments,
            3
        );

#else

    const char *arguments[] = {
        "-c",
        "printf diagnostic >&2"
    };

    ShoebillProcess *process =
        shoebill_process_start_arguments(
            "/bin/sh",
            arguments,
            2
        );

#endif

    if (process == NULL) {
        return false;
    }

    ShoebillProcessResult *result =
        shoebill_process_result_create();

    if (result == NULL) {
        shoebill_process_stop(process, 100);
        shoebill_process_destroy(process);

        return false;
    }

    bool success =
        shoebill_process_capture(
            process,
            result,
            5000,
            65536
        ) == SHOEBILL_PROCESS_OK &&

        result->stderr_data != NULL &&

        strstr(
            (const char *)result->stderr_data,
            "diagnostic"
        ) != NULL;

    if (shoebill_process_running(process)) {
        shoebill_process_stop(process, 100);
    }

    shoebill_process_result_destroy(result);

    return shoebill_process_destroy(process) ==
               SHOEBILL_PROCESS_OK &&
           success;
}

/* ============================================================
 * Test runner
 * ============================================================ */

int32_t shoebill_process_self_test(void)
{
    static bool (*const tests[])(void) = {
        process_test_options,
        process_test_arguments,
        process_test_environment,
        process_test_remove_environment,
        process_test_invalid_environment,
        process_test_flags,
        process_test_capture_buffer,
        process_test_capture_limit,
        process_test_result,
        process_test_pid,
        process_test_cpu_count,
        process_test_clock,
        process_test_spawn,
        process_test_exit_code,
        process_test_missing_executable,
        process_test_stderr
    };

    int32_t failures = 0;

    for (size_t index = 0;
         index < sizeof(tests) / sizeof(tests[0]);
         ++index) {

        if (!tests[index]()) {
            ++failures;
        }
    }

    return failures;
}

uint32_t shoebill_process_self_test_count(void)
{
    return 16;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_PROCESS_TEST_MAIN)

int main(void)
{
    int32_t failures =
        shoebill_process_self_test();

    printf(
        "Shoebill Process Bridge\n"
        "Backend: %s\n"
        "ABI: %u\n"
        "PID: %llu\n"
        "CPU count: %u\n"
        "Tests: %u\n"
        "Failures: %d\n",
        shoebill_process_backend(),
        shoebill_process_abi_version(),
        (unsigned long long)
            shoebill_process_current_pid(),
        shoebill_process_cpu_count(),
        shoebill_process_self_test_count(),
        failures
    );

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
