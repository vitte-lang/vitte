// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Terminal / PTY Integration Bridge
 *
 * Language: ISO C17
 * Backend: POSIX / BSD pseudo-terminals
 * ABI version: 1
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>

#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <poll.h>
#include <termios.h>
#include <time.h>

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <sys/stat.h>

#if defined(__APPLE__)
#include <util.h>
#elif defined(__FreeBSD__)
#include <libutil.h>
#elif defined(__linux__)
#include <pty.h>
#else
#error "Unsupported Shoebill PTY platform"
#endif

#include "vitte.h"

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_TERMINAL_ABI_VERSION       1
#define SHOEBILL_TERMINAL_MAX_SESSIONS      64
#define SHOEBILL_TERMINAL_DEFAULT_ROWS      24
#define SHOEBILL_TERMINAL_DEFAULT_COLUMNS   80
#define SHOEBILL_TERMINAL_MAX_DIMENSION     65535
#define SHOEBILL_TERMINAL_PATH_CAPACITY     4096
#define SHOEBILL_TERMINAL_NAME_CAPACITY     256
#define SHOEBILL_TERMINAL_ERROR_CAPACITY    1024
#define SHOEBILL_TERMINAL_DEFAULT_TIMEOUT   1000
#define SHOEBILL_TERMINAL_BUFFER_CAPACITY   65536
#define SHOEBILL_TERMINAL_INVALID_ID        0

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_TERMINAL_OK                0
#define SHOEBILL_TERMINAL_EOF               1
#define SHOEBILL_TERMINAL_ERROR            -1
#define SHOEBILL_TERMINAL_INVALID          -2
#define SHOEBILL_TERMINAL_TIMEOUT          -3
#define SHOEBILL_TERMINAL_WOULD_BLOCK      -4
#define SHOEBILL_TERMINAL_INTERRUPTED      -5
#define SHOEBILL_TERMINAL_NOT_FOUND        -6
#define SHOEBILL_TERMINAL_LIMIT            -7
#define SHOEBILL_TERMINAL_NO_MEMORY        -8
#define SHOEBILL_TERMINAL_NOT_RUNNING      -9
#define SHOEBILL_TERMINAL_UNSUPPORTED     -10
#define SHOEBILL_TERMINAL_PERMISSION      -11
#define SHOEBILL_TERMINAL_OVERFLOW        -12
#define SHOEBILL_TERMINAL_BUSY            -13

/* ============================================================
 * Session states
 * ============================================================ */

#define SHOEBILL_TERMINAL_STATE_FREE        0
#define SHOEBILL_TERMINAL_STATE_STARTING    1
#define SHOEBILL_TERMINAL_STATE_RUNNING     2
#define SHOEBILL_TERMINAL_STATE_EXITED      3
#define SHOEBILL_TERMINAL_STATE_CLOSING     4
#define SHOEBILL_TERMINAL_STATE_FAILED      5

/* ============================================================
 * Event flags
 * ============================================================ */

#define SHOEBILL_TERMINAL_EVENT_READ        1u
#define SHOEBILL_TERMINAL_EVENT_WRITE       2u
#define SHOEBILL_TERMINAL_EVENT_HANGUP      4u
#define SHOEBILL_TERMINAL_EVENT_ERROR       8u
#define SHOEBILL_TERMINAL_EVENT_EXIT        16u

/* ============================================================
 * Signal identifiers
 * ============================================================ */

#define SHOEBILL_TERMINAL_SIGNAL_INTERRUPT  1
#define SHOEBILL_TERMINAL_SIGNAL_TERMINATE  2
#define SHOEBILL_TERMINAL_SIGNAL_KILL       3
#define SHOEBILL_TERMINAL_SIGNAL_HANGUP     4
#define SHOEBILL_TERMINAL_SIGNAL_QUIT       5
#define SHOEBILL_TERMINAL_SIGNAL_STOP       6
#define SHOEBILL_TERMINAL_SIGNAL_CONTINUE   7
#define SHOEBILL_TERMINAL_SIGNAL_RESIZE     8
#define SHOEBILL_TERMINAL_SIGNAL_USER1      9
#define SHOEBILL_TERMINAL_SIGNAL_USER2      10

/* ============================================================
 * Terminal modes
 * ============================================================ */

#define SHOEBILL_TERMINAL_MODE_CANONICAL    0
#define SHOEBILL_TERMINAL_MODE_RAW          1
#define SHOEBILL_TERMINAL_MODE_CBREAK       2

/* ============================================================
 * Flush modes
 * ============================================================ */

#define SHOEBILL_TERMINAL_FLUSH_INPUT       0
#define SHOEBILL_TERMINAL_FLUSH_OUTPUT      1
#define SHOEBILL_TERMINAL_FLUSH_BOTH        2

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    int32_t rows;
    int32_t columns;
    int32_t pixel_width;
    int32_t pixel_height;

} ShoebillTerminalSize;

typedef struct {
    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t read_calls;
    uint64_t write_calls;

    uint64_t resize_calls;
    uint64_t signal_calls;

    uint64_t poll_calls;
    uint64_t errors;

    uint64_t started_ns;
    uint64_t exited_ns;

} ShoebillTerminalStatistics;

typedef struct {
    uint64_t sessions_created;
    uint64_t sessions_destroyed;
    uint64_t sessions_failed;

    uint64_t processes_exited;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t read_calls;
    uint64_t write_calls;

    uint64_t resize_calls;
    uint64_t signal_calls;

    uint64_t poll_calls;
    uint64_t errors;

} ShoebillTerminalGlobalStatistics;

typedef struct {
    int32_t id;
    int32_t state;

    int master_fd;

    pid_t pid;

    bool occupied;
    bool child_reaped;
    bool output_eof;

    bool normal_exit;
    bool signal_exit;

    int32_t exit_code;
    int32_t exit_signal;

    int32_t rows;
    int32_t columns;

    int32_t pixel_width;
    int32_t pixel_height;

    int32_t terminal_mode;

    bool original_termios_valid;

    struct termios original_termios;

    char shell[SHOEBILL_TERMINAL_PATH_CAPACITY];

    char working_directory[
        SHOEBILL_TERMINAL_PATH_CAPACITY
    ];

    char name[
        SHOEBILL_TERMINAL_NAME_CAPACITY
    ];

    ShoebillTerminalStatistics statistics;

} ShoebillTerminalSession;

typedef struct {
    int32_t session_id;
    uint32_t events;
    uint32_t returned_events;

} ShoebillTerminalPollEntry;

typedef struct {
    int32_t id;
    int32_t state;
    int32_t process_id;

    int32_t rows;
    int32_t columns;

    int32_t exit_code;
    int32_t exit_signal;

    bool running;
    bool output_eof;
    bool child_reaped;

    uint64_t bytes_read;
    uint64_t bytes_written;
    uint64_t uptime_ns;

} ShoebillTerminalInformation;

/* ============================================================
 * Global state
 *
 * All session operations must be serialized by the caller.
 * ============================================================ */

static ShoebillTerminalSession
    terminal_sessions[SHOEBILL_TERMINAL_MAX_SESSIONS];

static ShoebillTerminalGlobalStatistics
    terminal_global_statistics;

static bool terminal_initialized = false;

static int32_t terminal_next_id = 1;

static int32_t terminal_default_session =
    SHOEBILL_TERMINAL_INVALID_ID;

static int32_t terminal_active_session =
    SHOEBILL_TERMINAL_INVALID_ID;

static _Thread_local int32_t terminal_last_status;

static _Thread_local int32_t terminal_last_errno;

static _Thread_local char
    terminal_last_error[
        SHOEBILL_TERMINAL_ERROR_CAPACITY
    ];

/* ============================================================
 * Monotonic clock
 * ============================================================ */

static uint64_t terminal_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &value
        ) != 0) {

        return 0;
    }

    return (uint64_t)value.tv_sec *
               UINT64_C(1000000000) +
           (uint64_t)value.tv_nsec;
}

static void terminal_sleep_ms(uint32_t milliseconds)
{
    struct timespec delay;

    delay.tv_sec = milliseconds / 1000;
    delay.tv_nsec =
        (long)(milliseconds % 1000) * 1000000L;

    while (nanosleep(&delay, &delay) == -1) {
        if (errno != EINTR) {
            break;
        }
    }
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t terminal_set_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    terminal_last_status = status;
    terminal_last_errno = native_error;

    snprintf(
        terminal_last_error,
        sizeof(terminal_last_error),
        "%s",
        message != NULL ? message : ""
    );

    if (status < 0 &&
        status != SHOEBILL_TERMINAL_WOULD_BLOCK &&
        status != SHOEBILL_TERMINAL_INTERRUPTED) {

        ++terminal_global_statistics.errors;
    }

    return status;
}

static int32_t terminal_success(void)
{
    return terminal_set_error(
        SHOEBILL_TERMINAL_OK,
        0,
        ""
    );
}

static int32_t terminal_invalid(const char *message)
{
    return terminal_set_error(
        SHOEBILL_TERMINAL_INVALID,
        EINVAL,
        message
    );
}

static int32_t terminal_translate_errno(int error)
{
    switch (error) {
        case EAGAIN:
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
            return SHOEBILL_TERMINAL_WOULD_BLOCK;

        case EINTR:
            return SHOEBILL_TERMINAL_INTERRUPTED;

        case ENOMEM:
            return SHOEBILL_TERMINAL_NO_MEMORY;

        case EACCES:
        case EPERM:
            return SHOEBILL_TERMINAL_PERMISSION;

        case ENOENT:
        case ESRCH:
            return SHOEBILL_TERMINAL_NOT_FOUND;

        case EMFILE:
        case ENFILE:
            return SHOEBILL_TERMINAL_LIMIT;

        case EBUSY:
            return SHOEBILL_TERMINAL_BUSY;

        case ETIMEDOUT:
            return SHOEBILL_TERMINAL_TIMEOUT;

        case EINVAL:
            return SHOEBILL_TERMINAL_INVALID;

        default:
            return SHOEBILL_TERMINAL_ERROR;
    }
}

static int32_t terminal_report_errno(int error)
{
    return terminal_set_error(
        terminal_translate_errno(error),
        error,
        strerror(error)
    );
}

static int32_t terminal_report_error(void)
{
    return terminal_report_errno(errno);
}

static int32_t terminal_session_error(
    ShoebillTerminalSession *session,
    int error
)
{
    if (session != NULL) {
        ++session->statistics.errors;
    }

    return terminal_report_errno(error);
}

/* ============================================================
 * Validation
 * ============================================================ */

static bool terminal_valid_dimension(int32_t value)
{
    return value > 0 &&
           value <= SHOEBILL_TERMINAL_MAX_DIMENSION;
}

static bool terminal_valid_pixel_dimension(int32_t value)
{
    return value >= 0 &&
           value <= SHOEBILL_TERMINAL_MAX_DIMENSION;
}

static bool terminal_valid_size(
    int32_t rows,
    int32_t columns
)
{
    return terminal_valid_dimension(rows) &&
           terminal_valid_dimension(columns);
}

static bool terminal_valid_buffer(
    const void *buffer,
    uint64_t length
)
{
    return (buffer != NULL || length == 0) &&
           length <= SIZE_MAX &&
           length <= INT64_MAX;
}

static bool terminal_valid_timeout(int32_t timeout)
{
    return timeout >= -1;
}

static bool terminal_copy_string(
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

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_terminal_library_init(void)
{
    if (terminal_initialized) {
        return terminal_success();
    }

    memset(
        terminal_sessions,
        0,
        sizeof(terminal_sessions)
    );

    memset(
        &terminal_global_statistics,
        0,
        sizeof(terminal_global_statistics)
    );

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        terminal_sessions[index].master_fd = -1;
        terminal_sessions[index].pid = -1;
    }

    terminal_default_session =
        SHOEBILL_TERMINAL_INVALID_ID;

    terminal_active_session =
        SHOEBILL_TERMINAL_INVALID_ID;

    terminal_initialized = true;

    return terminal_success();
}

bool shoebill_terminal_library_initialized(void)
{
    return terminal_initialized;
}

/* ============================================================
 * Session registry
 * ============================================================ */

static ShoebillTerminalSession *terminal_find(
    int32_t session_id
)
{
    if (session_id <= 0) {
        return NULL;
    }

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (session->occupied &&
            session->id == session_id) {

            return session;
        }
    }

    return NULL;
}

static ShoebillTerminalSession *terminal_require(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    if (session == NULL) {
        terminal_set_error(
            SHOEBILL_TERMINAL_NOT_FOUND,
            0,
            "Terminal session does not exist"
        );
    }

    return session;
}

static int32_t terminal_allocate_id(void)
{
    for (size_t attempt = 0;
         attempt <= SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++attempt) {

        int32_t candidate = terminal_next_id;

        if (terminal_next_id == INT32_MAX) {
            terminal_next_id = 1;
        } else {
            ++terminal_next_id;
        }

        if (terminal_find(candidate) == NULL) {
            return candidate;
        }
    }

    return SHOEBILL_TERMINAL_INVALID_ID;
}

static ShoebillTerminalSession *terminal_allocate(void)
{
    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (session->occupied) {
            continue;
        }

        int32_t id = terminal_allocate_id();

        if (id == SHOEBILL_TERMINAL_INVALID_ID) {
            break;
        }

        memset(session, 0, sizeof(*session));

        session->id = id;
        session->occupied = true;
        session->master_fd = -1;
        session->pid = -1;
        session->exit_code = -1;

        session->state =
            SHOEBILL_TERMINAL_STATE_STARTING;

        session->rows =
            SHOEBILL_TERMINAL_DEFAULT_ROWS;

        session->columns =
            SHOEBILL_TERMINAL_DEFAULT_COLUMNS;

        session->terminal_mode =
            SHOEBILL_TERMINAL_MODE_CANONICAL;

        return session;
    }

    terminal_set_error(
        SHOEBILL_TERMINAL_LIMIT,
        0,
        "Maximum terminal session count reached"
    );

    return NULL;
}

static void terminal_release(
    ShoebillTerminalSession *session
)
{
    if (session == NULL) {
        return;
    }

    int32_t id = session->id;

    if (terminal_default_session == id) {
        terminal_default_session =
            SHOEBILL_TERMINAL_INVALID_ID;
    }

    if (terminal_active_session == id) {
        terminal_active_session =
            SHOEBILL_TERMINAL_INVALID_ID;
    }

    memset(session, 0, sizeof(*session));

    session->master_fd = -1;
    session->pid = -1;
}

/* ============================================================
 * Descriptor management
 * ============================================================ */

static bool terminal_set_cloexec(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFD);

    if (flags == -1) {
        return false;
    }

    return fcntl(
        descriptor,
        F_SETFD,
        flags | FD_CLOEXEC
    ) != -1;
}

static bool terminal_set_nonblocking(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFL);

    if (flags == -1) {
        return false;
    }

    return fcntl(
        descriptor,
        F_SETFL,
        flags | O_NONBLOCK
    ) != -1;
}

static void terminal_close_descriptor(int *descriptor)
{
    if (descriptor != NULL && *descriptor >= 0) {
        int value = *descriptor;

        *descriptor = -1;

        close(value);
    }
}

/* ============================================================
 * Shell discovery
 * ============================================================ */

static const char *terminal_discover_shell(void)
{
    const char *shell = getenv("SHELL");

    if (shell != NULL &&
        shell[0] == '/' &&
        access(shell, X_OK) == 0) {

        return shell;
    }

#if defined(__APPLE__)

    if (access("/bin/zsh", X_OK) == 0) {
        return "/bin/zsh";
    }

#endif

    if (access("/bin/bash", X_OK) == 0) {
        return "/bin/bash";
    }

    return "/bin/sh";
}

static const char *terminal_basename(const char *path)
{
    if (path == NULL) {
        return "";
    }

    const char *separator = strrchr(path, '/');

    return separator != NULL
        ? separator + 1
        : path;
}

bool shoebill_terminal_shell_available(
    const char *path
)
{
    if (path == NULL || path[0] != '/') {
        return false;
    }

    struct stat information;

    return stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;
}

const char *shoebill_terminal_default_shell(void)
{
    return terminal_discover_shell();
}

/* ============================================================
 * Child process management
 * ============================================================ */

static void terminal_record_exit(
    ShoebillTerminalSession *session,
    int status
)
{
    if (session->child_reaped) {
        return;
    }

    session->child_reaped = true;

    session->state =
        SHOEBILL_TERMINAL_STATE_EXITED;

    session->statistics.exited_ns =
        terminal_now_ns();

    if (WIFEXITED(status)) {
        session->normal_exit = true;
        session->exit_code = WEXITSTATUS(status);
    }

    if (WIFSIGNALED(status)) {
        session->signal_exit = true;
        session->exit_signal = WTERMSIG(status);
        session->exit_code =
            128 + session->exit_signal;
    }

    ++terminal_global_statistics.processes_exited;
}

static int32_t terminal_update_process(
    ShoebillTerminalSession *session
)
{
    if (session == NULL) {
        return terminal_invalid("Invalid session");
    }

    if (session->child_reaped) {
        return SHOEBILL_TERMINAL_EOF;
    }

    if (session->pid <= 0) {
        return SHOEBILL_TERMINAL_NOT_RUNNING;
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
        return SHOEBILL_TERMINAL_OK;
    }

    if (result == session->pid) {
        terminal_record_exit(session, status);

        return SHOEBILL_TERMINAL_EOF;
    }

    if (result < 0 && errno == ECHILD) {
        /*
         * Another component may have reaped the child.
         * Its exit status is no longer available.
         */

        session->child_reaped = true;

        session->state =
            SHOEBILL_TERMINAL_STATE_EXITED;

        session->statistics.exited_ns =
            terminal_now_ns();

        session->exit_code = -1;

        return SHOEBILL_TERMINAL_EOF;
    }

    return terminal_session_error(session, errno);
}

/* ============================================================
 * Child launch configuration
 * ============================================================ */

static void terminal_child_reset_signals(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));

    action.sa_handler = SIG_DFL;

    sigemptyset(&action.sa_mask);

    const int signals[] = {
        SIGINT,
        SIGQUIT,
        SIGTERM,
        SIGHUP,
        SIGPIPE,
        SIGCHLD,
        SIGTSTP,
        SIGTTIN,
        SIGTTOU,
        SIGWINCH
    };

    for (size_t index = 0;
         index < sizeof(signals) / sizeof(signals[0]);
         ++index) {

        sigaction(
            signals[index],
            &action,
            NULL
        );
    }

    sigset_t mask;

    sigemptyset(&mask);

    sigprocmask(SIG_SETMASK, &mask, NULL);
}

static void terminal_child_fail(
    int error_descriptor,
    int error
)
{
    const uint8_t *bytes =
        (const uint8_t *)&error;

    size_t transferred = 0;

    while (transferred < sizeof(error)) {
        ssize_t result = write(
            error_descriptor,
            bytes + transferred,
            sizeof(error) - transferred
        );

        if (result < 0 && errno == EINTR) {
            continue;
        }

        if (result <= 0) {
            break;
        }

        transferred += (size_t)result;
    }

    _exit(127);
}

/* ============================================================
 * Environment construction
 *
 * Constructed in the parent before fork().
 * ============================================================ */

extern char **environ;

static bool terminal_environment_matches(
    const char *entry,
    const char *name
)
{
    size_t length = strlen(name);

    return strncmp(entry, name, length) == 0 &&
           entry[length] == '=';
}

static void terminal_environment_free(
    char **environment
)
{
    if (environment == NULL) {
        return;
    }

    for (size_t index = 0;
         environment[index] != NULL;
         ++index) {

        free(environment[index]);
    }

    free(environment);
}

static char **terminal_environment_create(
    const char *terminal_type
)
{
    size_t count = 0;

    while (environ[count] != NULL) {
        ++count;
    }

    if (count > SIZE_MAX / sizeof(char *) - 5) {
        errno = EOVERFLOW;

        return NULL;
    }

    char **result = calloc(
        count + 5,
        sizeof(char *)
    );

    if (result == NULL) {
        return NULL;
    }

    size_t position = 0;

    for (size_t index = 0;
         index < count;
         ++index) {

        const char *entry = environ[index];

        if (terminal_environment_matches(
                entry, "TERM"
            ) ||
            terminal_environment_matches(
                entry, "COLORTERM"
            ) ||
            terminal_environment_matches(
                entry, "TERM_PROGRAM"
            ) ||
            terminal_environment_matches(
                entry, "TERM_PROGRAM_VERSION"
            )) {

            continue;
        }

        result[position] = strdup(entry);

        if (result[position] == NULL) {
            terminal_environment_free(result);

            return NULL;
        }

        ++position;
    }

    size_t length = strlen(terminal_type);

    if (length > SIZE_MAX - 6) {
        terminal_environment_free(result);

        errno = EOVERFLOW;

        return NULL;
    }

    result[position] = malloc(length + 6);

    if (result[position] == NULL) {
        terminal_environment_free(result);

        return NULL;
    }

    snprintf(
        result[position],
        length + 6,
        "TERM=%s",
        terminal_type
    );

    ++position;

    const char *additional[] = {
        "COLORTERM=truecolor",
        "TERM_PROGRAM=Shoebill",
        "TERM_PROGRAM_VERSION=1.0_12.2026"
    };

    for (size_t index = 0;
         index < sizeof(additional) /
                 sizeof(additional[0]);
         ++index) {

        result[position] =
            strdup(additional[index]);

        if (result[position] == NULL) {
            terminal_environment_free(result);

            return NULL;
        }

        ++position;
    }

    result[position] = NULL;

    return result;
}

/* ============================================================
 * Launch handshake
 *
 * The error pipe is closed automatically after successful exec.
 * ============================================================ */

static int terminal_wait_exec(
    int descriptor,
    int32_t timeout
)
{
    uint64_t start = terminal_now_ns();

    uint8_t buffer[sizeof(int)];

    size_t received = 0;

    for (;;) {
        int remaining = timeout;

        if (timeout >= 0) {
            uint64_t elapsed =
                (terminal_now_ns() - start) /
                UINT64_C(1000000);

            remaining = elapsed >= (uint64_t)timeout
                ? 0
                : timeout - (int)elapsed;
        }

        struct pollfd entry = {
            .fd = descriptor,
            .events = POLLIN,
            .revents = 0
        };

        int result = poll(
            &entry,
            1,
            remaining
        );

        if (result < 0 && errno == EINTR) {
            continue;
        }

        if (result < 0) {
            return errno;
        }

        if (result == 0) {
            return ETIMEDOUT;
        }

        ssize_t length = read(
            descriptor,
            buffer + received,
            sizeof(buffer) - received
        );

        if (length < 0 && errno == EINTR) {
            continue;
        }

        if (length < 0) {
            return errno;
        }

        if (length == 0) {
            return received == 0 ? 0 : EIO;
        }

        received += (size_t)length;

        if (received == sizeof(int)) {
            int error;

            memcpy(&error, buffer, sizeof(error));

            return error != 0 ? error : EIO;
        }
    }
}

/* ============================================================
 * Session creation
 * ============================================================ */

int32_t shoebill_terminal_session_create_ex(
    const char *shell,
    const char *working_directory,
    const char *terminal_type,
    int32_t rows,
    int32_t columns,
    bool login_shell,
    const char *command
)
{
    if (!terminal_initialized) {
        shoebill_terminal_library_init();
    }

    if (!terminal_valid_size(rows, columns)) {
        return terminal_invalid(
            "Invalid terminal dimensions"
        );
    }

    if (shell == NULL || shell[0] == '\0') {
        shell = terminal_discover_shell();
    }

    if (terminal_type == NULL ||
        terminal_type[0] == '\0') {

        terminal_type = "xterm-256color";
    }

    if (!shoebill_terminal_shell_available(shell)) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_NOT_FOUND,
            ENOENT,
            "Requested shell is unavailable"
        );
    }

    ShoebillTerminalSession *session =
        terminal_allocate();

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!terminal_copy_string(
            session->shell,
            sizeof(session->shell),
            shell
        )) {

        terminal_release(session);

        return terminal_set_error(
            SHOEBILL_TERMINAL_OVERFLOW,
            ENAMETOOLONG,
            "Shell path is too long"
        );
    }

    if (working_directory != NULL &&
        working_directory[0] != '\0') {

        if (!terminal_copy_string(
                session->working_directory,
                sizeof(session->working_directory),
                working_directory
            )) {

            terminal_release(session);

            return terminal_set_error(
                SHOEBILL_TERMINAL_OVERFLOW,
                ENAMETOOLONG,
                "Working directory is too long"
            );
        }
    }

    snprintf(
        session->name,
        sizeof(session->name),
        "%s",
        terminal_basename(shell)
    );

    char **environment =
        terminal_environment_create(terminal_type);

    if (environment == NULL) {
        int error = errno;

        terminal_release(session);

        return terminal_report_errno(error);
    }

    char argument_zero[
        SHOEBILL_TERMINAL_PATH_CAPACITY + 1
    ];

    snprintf(
        argument_zero,
        sizeof(argument_zero),
        "%s%s",
        login_shell ? "-" : "",
        terminal_basename(shell)
    );

    char *arguments[5];

    arguments[0] = argument_zero;

    if (command != NULL) {
        arguments[1] = "-c";
        arguments[2] = (char *)command;
        arguments[3] = NULL;
    } else {
        arguments[1] = "-i";
        arguments[2] = NULL;
    }

    int master = -1;
    int slave = -1;

    int error_pipe[2] = {-1, -1};

    struct winsize size = {
        .ws_row = (unsigned short)rows,
        .ws_col = (unsigned short)columns,
        .ws_xpixel = 0,
        .ws_ypixel = 0
    };

    if (openpty(
            &master,
            &slave,
            NULL,
            NULL,
            &size
        ) == -1) {

        goto failure;
    }

    if (!terminal_set_cloexec(master) ||
        !terminal_set_cloexec(slave) ||
        !terminal_set_nonblocking(master)) {

        goto failure;
    }

    if (pipe(error_pipe) == -1) {
        goto failure;
    }

    if (!terminal_set_cloexec(error_pipe[0]) ||
        !terminal_set_cloexec(error_pipe[1])) {

        goto failure;
    }

    /*
     * Ensure descriptors used during child setup do not
     * overlap standard input, output or error.
     */

    if (slave <= STDERR_FILENO) {
        int replacement = fcntl(
            slave,
            F_DUPFD_CLOEXEC,
            STDERR_FILENO + 1
        );

        if (replacement < 0) {
            goto failure;
        }

        close(slave);
        slave = replacement;
    }

    if (error_pipe[1] <= STDERR_FILENO) {
        int replacement = fcntl(
            error_pipe[1],
            F_DUPFD_CLOEXEC,
            STDERR_FILENO + 1
        );

        if (replacement < 0) {
            goto failure;
        }

        close(error_pipe[1]);
        error_pipe[1] = replacement;
    }

    session->original_termios_valid =
        tcgetattr(
            slave,
            &session->original_termios
        ) == 0;

    pid_t pid = fork();

    if (pid == -1) {
        goto failure;
    }

    if (pid == 0) {
        close(master);
        close(error_pipe[0]);

        terminal_child_reset_signals();

        if (setsid() == -1) {
            terminal_child_fail(
                error_pipe[1],
                errno
            );
        }

        if (ioctl(slave, TIOCSCTTY, 0) == -1) {
            terminal_child_fail(
                error_pipe[1],
                errno
            );
        }

        if (dup2(slave, STDIN_FILENO) == -1 ||
            dup2(slave, STDOUT_FILENO) == -1 ||
            dup2(slave, STDERR_FILENO) == -1) {

            terminal_child_fail(
                error_pipe[1],
                errno
            );
        }

        close(slave);

        if (working_directory != NULL &&
            working_directory[0] != '\0') {

            if (chdir(working_directory) == -1) {
                terminal_child_fail(
                    error_pipe[1],
                    errno
                );
            }
        }

        execve(shell, arguments, environment);

        terminal_child_fail(
            error_pipe[1],
            errno
        );
    }

    terminal_close_descriptor(&slave);

    terminal_close_descriptor(&error_pipe[1]);

    int launch_error = terminal_wait_exec(
        error_pipe[0],
        5000
    );

    terminal_close_descriptor(&error_pipe[0]);

    terminal_environment_free(environment);

    environment = NULL;

    if (launch_error != 0) {
        close(master);

        kill(pid, SIGKILL);

        while (waitpid(pid, NULL, 0) < 0 &&
               errno == EINTR) {
        }

        terminal_release(session);

        ++terminal_global_statistics.sessions_failed;

        return terminal_report_errno(launch_error);
    }

    session->master_fd = master;
    session->pid = pid;

    session->rows = rows;
    session->columns = columns;

    session->state =
        SHOEBILL_TERMINAL_STATE_RUNNING;

    session->statistics.started_ns =
        terminal_now_ns();

    terminal_active_session = session->id;

    ++terminal_global_statistics.sessions_created;

    terminal_success();

    return session->id;

failure:

    {
        int error = errno;

        terminal_close_descriptor(&master);
        terminal_close_descriptor(&slave);

        terminal_close_descriptor(&error_pipe[0]);
        terminal_close_descriptor(&error_pipe[1]);

        terminal_environment_free(environment);

        terminal_release(session);

        ++terminal_global_statistics.sessions_failed;

        return terminal_report_errno(error);
    }
}

/* ============================================================
 * Session creation convenience
 * ============================================================ */

int32_t shoebill_terminal_session_create(
    const char *shell,
    const char *working_directory,
    int32_t rows,
    int32_t columns
)
{
    return shoebill_terminal_session_create_ex(
        shell,
        working_directory,
        "xterm-256color",
        rows,
        columns,
        false,
        NULL
    );
}

int32_t shoebill_terminal_session_create_default(void)
{
    return shoebill_terminal_session_create(
        NULL,
        NULL,
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS
    );
}

int32_t shoebill_terminal_session_create_login(
    const char *shell,
    const char *working_directory
)
{
    return shoebill_terminal_session_create_ex(
        shell,
        working_directory,
        "xterm-256color",
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS,
        true,
        NULL
    );
}

int32_t shoebill_terminal_session_create_command(
    const char *shell,
    const char *working_directory,
    const char *command
)
{
    if (command == NULL) {
        return terminal_invalid("Missing command");
    }

    return shoebill_terminal_session_create_ex(
        shell,
        working_directory,
        "xterm-256color",
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS,
        false,
        command
    );
}

/* ============================================================
 * Session properties
 * ============================================================ */

bool shoebill_terminal_session_exists(
    int32_t session_id
)
{
    return terminal_find(session_id) != NULL;
}

bool shoebill_terminal_session_running(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    if (session == NULL) {
        return false;
    }

    terminal_update_process(session);

    return !session->child_reaped &&
           session->state ==
               SHOEBILL_TERMINAL_STATE_RUNNING;
}

int32_t shoebill_terminal_session_state(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    terminal_update_process(session);

    return session->state;
}

int32_t shoebill_terminal_session_pid(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    return (int32_t)session->pid;
}

int32_t shoebill_terminal_session_descriptor(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    return session->master_fd;
}

bool shoebill_terminal_session_eof(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    return session != NULL &&
           session->output_eof;
}

int32_t shoebill_terminal_session_exit_code(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    terminal_update_process(session);

    if (!session->child_reaped) {
        return SHOEBILL_TERMINAL_BUSY;
    }

    return session->exit_code;
}

int32_t shoebill_terminal_session_exit_signal(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    terminal_update_process(session);

    return session->exit_signal;
}

bool shoebill_terminal_session_exited_normally(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    if (session == NULL) {
        return false;
    }

    terminal_update_process(session);

    return session->normal_exit;
}

bool shoebill_terminal_session_exited_by_signal(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    if (session == NULL) {
        return false;
    }

    terminal_update_process(session);

    return session->signal_exit;
}

/* ============================================================
 * Session enumeration
 * ============================================================ */

uint32_t shoebill_terminal_session_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (terminal_sessions[index].occupied) {
            ++count;
        }
    }

    return count;
}

uint32_t shoebill_terminal_running_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (session->occupied &&
            shoebill_terminal_session_running(
                session->id
            )) {

            ++count;
        }
    }

    return count;
}

uint32_t shoebill_terminal_session_available(void)
{
    return SHOEBILL_TERMINAL_MAX_SESSIONS -
           shoebill_terminal_session_count();
}

int32_t shoebill_terminal_session_at(
    uint32_t position
)
{
    uint32_t current = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (!terminal_sessions[index].occupied) {
            continue;
        }

        if (current == position) {
            return terminal_sessions[index].id;
        }

        ++current;
    }

    return terminal_set_error(
        SHOEBILL_TERMINAL_NOT_FOUND,
        0,
        "Terminal index is out of range"
    );
}

int32_t shoebill_terminal_session_list(
    int32_t *destination,
    uint32_t capacity
)
{
    if (destination == NULL && capacity != 0) {
        return terminal_invalid(
            "Invalid session list buffer"
        );
    }

    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS &&
         count < capacity;
         ++index) {

        if (terminal_sessions[index].occupied) {
            destination[count++] =
                terminal_sessions[index].id;
        }
    }

    terminal_success();

    return (int32_t)count;
}

/* ============================================================
 * Active terminal selection
 * ============================================================ */

int32_t shoebill_terminal_set_active(
    int32_t session_id
)
{
    if (terminal_find(session_id) == NULL) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_NOT_FOUND,
            0,
            "Terminal session does not exist"
        );
    }

    terminal_active_session = session_id;

    return terminal_success();
}

int32_t shoebill_terminal_get_active(void)
{
    return terminal_active_session;
}

int32_t shoebill_terminal_get_default(void)
{
    return terminal_default_session;
}

int32_t shoebill_terminal_activate_next(void)
{
    uint32_t count =
        shoebill_terminal_session_count();

    if (count == 0) {
        return SHOEBILL_TERMINAL_NOT_FOUND;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        if (shoebill_terminal_session_at(index) ==
            terminal_active_session) {

            terminal_active_session =
                shoebill_terminal_session_at(
                    (index + 1) % count
                );

            return terminal_active_session;
        }
    }

    terminal_active_session =
        shoebill_terminal_session_at(0);

    return terminal_active_session;
}

int32_t shoebill_terminal_activate_previous(void)
{
    uint32_t count =
        shoebill_terminal_session_count();

    if (count == 0) {
        return SHOEBILL_TERMINAL_NOT_FOUND;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        if (shoebill_terminal_session_at(index) ==
            terminal_active_session) {

            terminal_active_session =
                shoebill_terminal_session_at(
                    (index + count - 1) % count
                );

            return terminal_active_session;
        }
    }

    terminal_active_session =
        shoebill_terminal_session_at(0);

    return terminal_active_session;
}

/* ============================================================
 * Terminal input
 * ============================================================ */

int64_t shoebill_terminal_session_write(
    int32_t session_id,
    const uint8_t *data,
    uint64_t length
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!terminal_valid_buffer(data, length)) {
        return terminal_invalid(
            "Invalid terminal input buffer"
        );
    }

    if (session->master_fd < 0) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_NOT_RUNNING,
            0,
            "Terminal descriptor is closed"
        );
    }

    if (length == 0) {
        terminal_success();

        return 0;
    }

    size_t chunk = length > INT_MAX
        ? INT_MAX
        : (size_t)length;

    ++session->statistics.write_calls;
    ++terminal_global_statistics.write_calls;

    ssize_t result;

    do {
        result = write(
            session->master_fd,
            data,
            chunk
        );
    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            return terminal_set_error(
                SHOEBILL_TERMINAL_WOULD_BLOCK,
                errno,
                "Terminal input buffer is full"
            );
        }

        return terminal_session_error(
            session,
            errno
        );
    }

    session->statistics.bytes_written +=
        (uint64_t)result;

    terminal_global_statistics.bytes_written +=
        (uint64_t)result;

    terminal_success();

    return (int64_t)result;
}

int64_t shoebill_terminal_session_write_string(
    int32_t session_id,
    const char *text
)
{
    if (text == NULL) {
        return terminal_invalid(
            "Missing terminal input string"
        );
    }

    return shoebill_terminal_session_write(
        session_id,
        (const uint8_t *)text,
        strlen(text)
    );
}

int32_t shoebill_terminal_session_write_byte(
    int32_t session_id,
    uint8_t value
)
{
    return (int32_t)shoebill_terminal_session_write(
        session_id,
        &value,
        1
    );
}

/* ============================================================
 * Terminal output
 * ============================================================ */

int64_t shoebill_terminal_session_read(
    int32_t session_id,
    uint8_t *buffer,
    uint64_t capacity
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!terminal_valid_buffer(buffer, capacity)) {
        return terminal_invalid(
            "Invalid terminal output buffer"
        );
    }

    if (session->output_eof) {
        terminal_set_error(
            SHOEBILL_TERMINAL_EOF,
            0,
            "Terminal output has ended"
        );

        return 0;
    }

    if (session->master_fd < 0) {
        return SHOEBILL_TERMINAL_NOT_RUNNING;
    }

    if (capacity == 0) {
        terminal_success();

        return 0;
    }

    size_t chunk = capacity > INT_MAX
        ? INT_MAX
        : (size_t)capacity;

    ++session->statistics.read_calls;
    ++terminal_global_statistics.read_calls;

    ssize_t result;

    do {
        result = read(
            session->master_fd,
            buffer,
            chunk
        );
    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        if (errno == EAGAIN ||
            errno == EWOULDBLOCK) {

            terminal_update_process(session);

            return terminal_set_error(
                SHOEBILL_TERMINAL_WOULD_BLOCK,
                EAGAIN,
                "No terminal output available"
            );
        }

        /*
         * Linux PTY masters commonly return EIO
         * when the final slave descriptor closes.
         */

        if (errno == EIO) {
            session->output_eof = true;

            terminal_update_process(session);

            terminal_set_error(
                SHOEBILL_TERMINAL_EOF,
                EIO,
                "PTY slave has closed"
            );

            return 0;
        }

        return terminal_session_error(
            session,
            errno
        );
    }

    if (result == 0) {
        session->output_eof = true;

        terminal_update_process(session);

        terminal_set_error(
            SHOEBILL_TERMINAL_EOF,
            0,
            "Terminal output has ended"
        );

        return 0;
    }

    session->statistics.bytes_read +=
        (uint64_t)result;

    terminal_global_statistics.bytes_read +=
        (uint64_t)result;

    terminal_success();

    return (int64_t)result;
}

int32_t shoebill_terminal_session_read_byte(
    int32_t session_id,
    uint8_t *output
)
{
    if (output == NULL) {
        return terminal_invalid(
            "Missing byte output"
        );
    }

    return (int32_t)shoebill_terminal_session_read(
        session_id,
        output,
        1
    );
}

int64_t shoebill_terminal_session_read_string(
    int32_t session_id,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (buffer == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX) {

        return terminal_invalid(
            "Invalid string output buffer"
        );
    }

    buffer[0] = '\0';

    if (capacity == 1) {
        return 0;
    }

    int64_t result =
        shoebill_terminal_session_read(
            session_id,
            buffer,
            capacity - 1
        );

    if (result >= 0) {
        buffer[(size_t)result] = '\0';
    }

    return result;
}

/* ============================================================
 * Polling
 * ============================================================ */

static short terminal_native_events(uint32_t events)
{
    short result = 0;

    if (events & SHOEBILL_TERMINAL_EVENT_READ) {
        result |= POLLIN;
    }

    if (events & SHOEBILL_TERMINAL_EVENT_WRITE) {
        result |= POLLOUT;
    }

    return result;
}

static uint32_t terminal_public_events(short events)
{
    uint32_t result = 0;

    if (events & POLLIN) {
        result |= SHOEBILL_TERMINAL_EVENT_READ;
    }

    if (events & POLLOUT) {
        result |= SHOEBILL_TERMINAL_EVENT_WRITE;
    }

    if (events & POLLHUP) {
        result |= SHOEBILL_TERMINAL_EVENT_HANGUP;
    }

    if (events & (POLLERR | POLLNVAL)) {
        result |= SHOEBILL_TERMINAL_EVENT_ERROR;
    }

    return result;
}

int32_t shoebill_terminal_poll(
    ShoebillTerminalPollEntry *entries,
    uint32_t count,
    int32_t timeout
)
{
    if (entries == NULL ||
        count == 0 ||
        count > SHOEBILL_TERMINAL_MAX_SESSIONS ||
        !terminal_valid_timeout(timeout)) {

        return terminal_invalid(
            "Invalid terminal poll request"
        );
    }

    struct pollfd descriptors[
        SHOEBILL_TERMINAL_MAX_SESSIONS
    ];

    ShoebillTerminalSession *sessions[
        SHOEBILL_TERMINAL_MAX_SESSIONS
    ];

    bool immediate = false;

    for (uint32_t index = 0;
         index < count;
         ++index) {

        entries[index].returned_events = 0;

        sessions[index] =
            terminal_require(
                entries[index].session_id
            );

        if (sessions[index] == NULL) {
            return terminal_last_status;
        }

        terminal_update_process(sessions[index]);

        if (sessions[index]->child_reaped &&
            (entries[index].events &
             SHOEBILL_TERMINAL_EVENT_EXIT)) {

            immediate = true;
        }

        descriptors[index].fd =
            sessions[index]->output_eof
                ? -1
                : sessions[index]->master_fd;

        descriptors[index].events =
            terminal_native_events(
                entries[index].events
            );

        descriptors[index].revents = 0;

        ++sessions[index]->statistics.poll_calls;
    }

    ++terminal_global_statistics.poll_calls;

    int result = poll(
        descriptors,
        count,
        immediate ? 0 : timeout
    );

    if (result < 0) {
        return terminal_report_error();
    }

    int32_t ready = 0;

    for (uint32_t index = 0;
         index < count;
         ++index) {

        terminal_update_process(sessions[index]);

        uint32_t events =
            terminal_public_events(
                descriptors[index].revents
            );

        if (sessions[index]->child_reaped &&
            (entries[index].events &
             SHOEBILL_TERMINAL_EVENT_EXIT)) {

            events |= SHOEBILL_TERMINAL_EVENT_EXIT;
        }

        if (sessions[index]->output_eof) {
            events |= SHOEBILL_TERMINAL_EVENT_HANGUP;
        }

        entries[index].returned_events = events;

        if (events != 0) {
            ++ready;
        }
    }

    terminal_success();

    return ready;
}

int32_t shoebill_terminal_session_wait(
    int32_t session_id,
    uint32_t events,
    int32_t timeout
)
{
    ShoebillTerminalPollEntry entry = {
        .session_id = session_id,
        .events = events,
        .returned_events = 0
    };

    int32_t result = shoebill_terminal_poll(
        &entry,
        1,
        timeout
    );

    if (result < 0) {
        return result;
    }

    if (result == 0) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_TIMEOUT,
            0,
            "Terminal wait timed out"
        );
    }

    return (int32_t)entry.returned_events;
}

int32_t shoebill_terminal_session_wait_readable(
    int32_t session_id,
    int32_t timeout
)
{
    return shoebill_terminal_session_wait(
        session_id,
        SHOEBILL_TERMINAL_EVENT_READ,
        timeout
    );
}

int32_t shoebill_terminal_session_wait_writable(
    int32_t session_id,
    int32_t timeout
)
{
    return shoebill_terminal_session_wait(
        session_id,
        SHOEBILL_TERMINAL_EVENT_WRITE,
        timeout
    );
}

bool shoebill_terminal_session_has_output(
    int32_t session_id
)
{
    int32_t events =
        shoebill_terminal_session_wait_readable(
            session_id,
            0
        );

    return events > 0 &&
           (events & SHOEBILL_TERMINAL_EVENT_READ);
}

/* ============================================================
 * Complete input transfer
 *
 * Timeout applies to the complete transfer.
 * Partial progress is returned through transferred.
 * ============================================================ */

int32_t shoebill_terminal_session_write_all(
    int32_t session_id,
    const uint8_t *data,
    uint64_t length,
    int32_t timeout,
    uint64_t *transferred
)
{
    if (transferred == NULL) {
        return terminal_invalid(
            "Missing transfer counter"
        );
    }

    *transferred = 0;

    if (!terminal_valid_buffer(data, length) ||
        !terminal_valid_timeout(timeout)) {

        return terminal_invalid(
            "Invalid terminal transfer"
        );
    }

    uint64_t start = terminal_now_ns();

    while (*transferred < length) {
        int64_t result =
            shoebill_terminal_session_write(
                session_id,
                data + (size_t)*transferred,
                length - *transferred
            );

        if (result > 0) {
            *transferred += (uint64_t)result;

            continue;
        }

        if (result != SHOEBILL_TERMINAL_WOULD_BLOCK &&
            result != SHOEBILL_TERMINAL_INTERRUPTED &&
            result != 0) {

            return (int32_t)result;
        }

        int32_t remaining = timeout;

        if (timeout >= 0) {
            uint64_t elapsed =
                (terminal_now_ns() - start) /
                UINT64_C(1000000);

            if (elapsed >= (uint64_t)timeout) {
                return terminal_set_error(
                    SHOEBILL_TERMINAL_TIMEOUT,
                    0,
                    "Terminal transfer timed out"
                );
            }

            remaining =
                timeout - (int32_t)elapsed;
        }

        int32_t events =
            shoebill_terminal_session_wait_writable(
                session_id,
                remaining
            );

        if (events ==
            SHOEBILL_TERMINAL_INTERRUPTED) {

            continue;
        }

        if (events < 0) {
            return events;
        }

        if (events &
            (SHOEBILL_TERMINAL_EVENT_ERROR |
             SHOEBILL_TERMINAL_EVENT_HANGUP)) {

            return terminal_set_error(
                SHOEBILL_TERMINAL_NOT_RUNNING,
                0,
                "Terminal connection has closed"
            );
        }
    }

    return terminal_success();
}

/* ============================================================
 * Command input
 *
 * Writes input into the terminal.
 * Does not verify that a shell prompt is active.
 * ============================================================ */

int32_t shoebill_terminal_session_send_command(
    int32_t session_id,
    const char *command,
    int32_t timeout
)
{
    if (command == NULL) {
        return terminal_invalid(
            "Missing terminal command"
        );
    }

    size_t length = strlen(command);

    if (length == SIZE_MAX) {
        return SHOEBILL_TERMINAL_OVERFLOW;
    }

    uint8_t *buffer = malloc(length + 1);

    if (buffer == NULL) {
        return terminal_report_error();
    }

    memcpy(buffer, command, length);

    buffer[length] = '\r';

    uint64_t transferred = 0;

    int32_t status =
        shoebill_terminal_session_write_all(
            session_id,
            buffer,
            length + 1,
            timeout,
            &transferred
        );

    free(buffer);

    return status;
}

/* ============================================================
 * Terminal keyboard input
 * ============================================================ */

int32_t shoebill_terminal_session_enter(
    int32_t session_id
)
{
    return shoebill_terminal_session_write_byte(
        session_id,
        '\r'
    );
}

int32_t shoebill_terminal_session_tab(
    int32_t session_id
)
{
    return shoebill_terminal_session_write_byte(
        session_id,
        '\t'
    );
}

int32_t shoebill_terminal_session_escape(
    int32_t session_id
)
{
    return shoebill_terminal_session_write_byte(
        session_id,
        27
    );
}

int32_t shoebill_terminal_session_backspace(
    int32_t session_id
)
{
    return shoebill_terminal_session_write_byte(
        session_id,
        127
    );
}

int32_t shoebill_terminal_session_control(
    int32_t session_id,
    uint8_t character
)
{
    if (character >= 'a' && character <= 'z') {
        character -= 'a' - 'A';
    }

    if (character < '@' || character > '_') {
        return terminal_invalid(
            "Invalid control character"
        );
    }

    return shoebill_terminal_session_write_byte(
        session_id,
        character & 0x1F
    );
}

static int32_t terminal_send_sequence(
    int32_t session_id,
    const char *sequence
)
{
    uint64_t transferred = 0;

    return shoebill_terminal_session_write_all(
        session_id,
        (const uint8_t *)sequence,
        strlen(sequence),
        0,
        &transferred
    );
}

int32_t shoebill_terminal_session_arrow_up(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[A"
    );
}

int32_t shoebill_terminal_session_arrow_down(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[B"
    );
}

int32_t shoebill_terminal_session_arrow_right(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[C"
    );
}

int32_t shoebill_terminal_session_arrow_left(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[D"
    );
}

int32_t shoebill_terminal_session_home(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[H"
    );
}

int32_t shoebill_terminal_session_end(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[F"
    );
}

int32_t shoebill_terminal_session_delete(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[3~"
    );
}

int32_t shoebill_terminal_session_insert(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[2~"
    );
}

int32_t shoebill_terminal_session_page_up(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[5~"
    );
}

int32_t shoebill_terminal_session_page_down(
    int32_t session_id
)
{
    return terminal_send_sequence(
        session_id,
        "\x1b[6~"
    );
}

int32_t shoebill_terminal_session_function_key(
    int32_t session_id,
    uint32_t key
)
{
    static const char *sequences[] = {
        "\x1bOP",
        "\x1bOQ",
        "\x1bOR",
        "\x1bOS",
        "\x1b[15~",
        "\x1b[17~",
        "\x1b[18~",
        "\x1b[19~",
        "\x1b[20~",
        "\x1b[21~",
        "\x1b[23~",
        "\x1b[24~"
    };

    if (key == 0 || key > 12) {
        return terminal_invalid(
            "Invalid function key"
        );
    }

    return terminal_send_sequence(
        session_id,
        sequences[key - 1]
    );
}

/* ============================================================
 * Bracketed paste
 *
 * The caller must track DECSET 2004 in the terminal emulator.
 * ============================================================ */

int32_t shoebill_terminal_session_paste(
    int32_t session_id,
    const uint8_t *data,
    uint64_t length,
    bool bracketed,
    int32_t timeout,
    uint64_t *transferred
)
{
    if (transferred == NULL) {
        return terminal_invalid(
            "Missing paste transfer counter"
        );
    }

    *transferred = 0;

    if (!terminal_valid_buffer(data, length)) {
        return terminal_invalid(
            "Invalid paste buffer"
        );
    }

    if (!bracketed) {
        return shoebill_terminal_session_write_all(
            session_id,
            data,
            length,
            timeout,
            transferred
        );
    }

    static const uint8_t begin[] = "\x1b[200~";
    static const uint8_t end[] = "\x1b[201~";

    /*
     * Prevent embedded closing markers from terminating
     * bracketed paste before the actual end.
     */

    for (uint64_t index = 0;
         length >= sizeof(end) - 1 &&
         index <= length - (sizeof(end) - 1);
         ++index) {

        if (memcmp(
                data + (size_t)index,
                end,
                sizeof(end) - 1
            ) == 0) {

            return terminal_invalid(
                "Paste contains a bracketed-paste terminator"
            );
        }
    }

    uint64_t ignored = 0;

    int32_t status =
        shoebill_terminal_session_write_all(
            session_id,
            begin,
            sizeof(begin) - 1,
            timeout,
            &ignored
        );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    status =
        shoebill_terminal_session_write_all(
            session_id,
            data,
            length,
            timeout,
            transferred
        );

    int32_t closing_status =
        shoebill_terminal_session_write_all(
            session_id,
            end,
            sizeof(end) - 1,
            timeout,
            &ignored
        );

    return status != SHOEBILL_TERMINAL_OK
        ? status
        : closing_status;
}

/* ============================================================
 * Terminal resizing
 * ============================================================ */

int32_t shoebill_terminal_session_resize_ex(
    int32_t session_id,
    int32_t rows,
    int32_t columns,
    int32_t pixel_width,
    int32_t pixel_height
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!terminal_valid_size(rows, columns) ||
        !terminal_valid_pixel_dimension(pixel_width) ||
        !terminal_valid_pixel_dimension(pixel_height)) {

        return terminal_invalid(
            "Invalid terminal window dimensions"
        );
    }

    if (session->master_fd < 0) {
        return SHOEBILL_TERMINAL_NOT_RUNNING;
    }

    struct winsize size = {
        .ws_row = (unsigned short)rows,
        .ws_col = (unsigned short)columns,
        .ws_xpixel = (unsigned short)pixel_width,
        .ws_ypixel = (unsigned short)pixel_height
    };

    if (ioctl(
            session->master_fd,
            TIOCSWINSZ,
            &size
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    session->rows = rows;
    session->columns = columns;

    session->pixel_width = pixel_width;
    session->pixel_height = pixel_height;

    ++session->statistics.resize_calls;
    ++terminal_global_statistics.resize_calls;

    return terminal_success();
}

int32_t shoebill_terminal_session_resize(
    int32_t session_id,
    int32_t rows,
    int32_t columns
)
{
    return shoebill_terminal_session_resize_ex(
        session_id,
        rows,
        columns,
        0,
        0
    );
}

int32_t shoebill_terminal_session_get_size(
    int32_t session_id,
    ShoebillTerminalSize *output
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (output == NULL) {
        return terminal_invalid(
            "Missing terminal size output"
        );
    }

    struct winsize size;

    if (ioctl(
            session->master_fd,
            TIOCGWINSZ,
            &size
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    output->rows = size.ws_row;
    output->columns = size.ws_col;

    output->pixel_width = size.ws_xpixel;
    output->pixel_height = size.ws_ypixel;

    session->rows = output->rows;
    session->columns = output->columns;

    session->pixel_width = output->pixel_width;
    session->pixel_height = output->pixel_height;

    return terminal_success();
}

int32_t shoebill_terminal_session_rows(
    int32_t session_id
)
{
    ShoebillTerminalSize size;

    int32_t status =
        shoebill_terminal_session_get_size(
            session_id,
            &size
        );

    return status == SHOEBILL_TERMINAL_OK
        ? size.rows
        : status;
}

int32_t shoebill_terminal_session_columns(
    int32_t session_id
)
{
    ShoebillTerminalSize size;

    int32_t status =
        shoebill_terminal_session_get_size(
            session_id,
            &size
        );

    return status == SHOEBILL_TERMINAL_OK
        ? size.columns
        : status;
}

int32_t shoebill_terminal_resize_all(
    int32_t rows,
    int32_t columns
)
{
    if (!terminal_valid_size(rows, columns)) {
        return terminal_invalid(
            "Invalid terminal dimensions"
        );
    }

    int32_t resized = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (!session->occupied ||
            session->master_fd < 0) {

            continue;
        }

        if (shoebill_terminal_session_resize(
                session->id,
                rows,
                columns
            ) == SHOEBILL_TERMINAL_OK) {

            ++resized;
        }
    }

    return resized;
}

/* ============================================================
 * Signal conversion
 * ============================================================ */

static int terminal_native_signal(
    int32_t signal_id
)
{
    switch (signal_id) {
        case SHOEBILL_TERMINAL_SIGNAL_INTERRUPT:
            return SIGINT;

        case SHOEBILL_TERMINAL_SIGNAL_TERMINATE:
            return SIGTERM;

        case SHOEBILL_TERMINAL_SIGNAL_KILL:
            return SIGKILL;

        case SHOEBILL_TERMINAL_SIGNAL_HANGUP:
            return SIGHUP;

        case SHOEBILL_TERMINAL_SIGNAL_QUIT:
            return SIGQUIT;

        case SHOEBILL_TERMINAL_SIGNAL_STOP:
            return SIGSTOP;

        case SHOEBILL_TERMINAL_SIGNAL_CONTINUE:
            return SIGCONT;

        case SHOEBILL_TERMINAL_SIGNAL_RESIZE:
            return SIGWINCH;

        case SHOEBILL_TERMINAL_SIGNAL_USER1:
            return SIGUSR1;

        case SHOEBILL_TERMINAL_SIGNAL_USER2:
            return SIGUSR2;

        default:
            return -1;
    }
}

/* ============================================================
 * Process signals
 * ============================================================ */

int32_t shoebill_terminal_session_signal(
    int32_t session_id,
    int32_t signal_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    int signal_number =
        terminal_native_signal(signal_id);

    if (signal_number < 0) {
        return terminal_invalid(
            "Invalid terminal signal"
        );
    }

    terminal_update_process(session);

    if (session->child_reaped ||
        session->pid <= 0) {

        return SHOEBILL_TERMINAL_NOT_RUNNING;
    }

    if (kill(
            session->pid,
            signal_number
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    ++session->statistics.signal_calls;
    ++terminal_global_statistics.signal_calls;

    return terminal_success();
}

int32_t shoebill_terminal_session_foreground_pid(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    pid_t group = tcgetpgrp(session->master_fd);

    if (group < 0) {
        return terminal_session_error(
            session,
            errno
        );
    }

    return (int32_t)group;
}

int32_t shoebill_terminal_session_signal_foreground(
    int32_t session_id,
    int32_t signal_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    int signal_number =
        terminal_native_signal(signal_id);

    if (signal_number < 0) {
        return terminal_invalid(
            "Invalid terminal signal"
        );
    }

    pid_t group = tcgetpgrp(session->master_fd);

    if (group <= 1 || group == getpgrp()) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_INVALID,
            0,
            "Invalid terminal foreground process group"
        );
    }

    if (kill(-group, signal_number) == -1) {
        return terminal_session_error(
            session,
            errno
        );
    }

    ++session->statistics.signal_calls;
    ++terminal_global_statistics.signal_calls;

    return terminal_success();
}

int32_t shoebill_terminal_session_interrupt(
    int32_t session_id
)
{
    return shoebill_terminal_session_signal_foreground(
        session_id,
        SHOEBILL_TERMINAL_SIGNAL_INTERRUPT
    );
}

int32_t shoebill_terminal_session_terminate(
    int32_t session_id
)
{
    return shoebill_terminal_session_signal(
        session_id,
        SHOEBILL_TERMINAL_SIGNAL_TERMINATE
    );
}

int32_t shoebill_terminal_session_kill(
    int32_t session_id
)
{
    return shoebill_terminal_session_signal(
        session_id,
        SHOEBILL_TERMINAL_SIGNAL_KILL
    );
}

int32_t shoebill_terminal_session_suspend(
    int32_t session_id
)
{
    return shoebill_terminal_session_signal_foreground(
        session_id,
        SHOEBILL_TERMINAL_SIGNAL_STOP
    );
}

int32_t shoebill_terminal_session_resume(
    int32_t session_id
)
{
    return shoebill_terminal_session_signal_foreground(
        session_id,
        SHOEBILL_TERMINAL_SIGNAL_CONTINUE
    );
}

/* ============================================================
 * Terminal attributes
 * ============================================================ */

static int32_t terminal_get_attributes(
    ShoebillTerminalSession *session,
    struct termios *attributes
)
{
    if (session == NULL ||
        attributes == NULL ||
        session->master_fd < 0) {

        return terminal_invalid(
            "Invalid terminal attributes request"
        );
    }

    if (tcgetattr(
            session->master_fd,
            attributes
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    return terminal_success();
}

static int32_t terminal_set_attributes(
    ShoebillTerminalSession *session,
    const struct termios *attributes
)
{
    if (session == NULL ||
        attributes == NULL ||
        session->master_fd < 0) {

        return terminal_invalid(
            "Invalid terminal attributes"
        );
    }

    if (tcsetattr(
            session->master_fd,
            TCSANOW,
            attributes
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    return terminal_success();
}

/* ============================================================
 * Terminal echo
 * ============================================================ */

int32_t shoebill_terminal_session_set_echo(
    int32_t session_id,
    bool enabled
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    struct termios attributes;

    int32_t status = terminal_get_attributes(
        session,
        &attributes
    );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    if (enabled) {
        attributes.c_lflag |= ECHO;
    } else {
        attributes.c_lflag &= ~(tcflag_t)ECHO;
    }

    return terminal_set_attributes(
        session,
        &attributes
    );
}

bool shoebill_terminal_session_echo_enabled(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return false;
    }

    struct termios attributes;

    if (terminal_get_attributes(
            session,
            &attributes
        ) != SHOEBILL_TERMINAL_OK) {

        return false;
    }

    return (attributes.c_lflag & ECHO) != 0;
}

/* ============================================================
 * Canonical input
 * ============================================================ */

int32_t shoebill_terminal_session_set_canonical(
    int32_t session_id,
    bool enabled
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    struct termios attributes;

    int32_t status = terminal_get_attributes(
        session,
        &attributes
    );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    if (enabled) {
        attributes.c_lflag |= ICANON;
    } else {
        attributes.c_lflag &= ~(tcflag_t)ICANON;

        attributes.c_cc[VMIN] = 1;
        attributes.c_cc[VTIME] = 0;
    }

    return terminal_set_attributes(
        session,
        &attributes
    );
}

bool shoebill_terminal_session_canonical_enabled(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return false;
    }

    struct termios attributes;

    if (terminal_get_attributes(
            session,
            &attributes
        ) != SHOEBILL_TERMINAL_OK) {

        return false;
    }

    return (attributes.c_lflag & ICANON) != 0;
}

/* ============================================================
 * Terminal signal processing
 * ============================================================ */

int32_t shoebill_terminal_session_set_signal_processing(
    int32_t session_id,
    bool enabled
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    struct termios attributes;

    int32_t status = terminal_get_attributes(
        session,
        &attributes
    );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    if (enabled) {
        attributes.c_lflag |= ISIG;
    } else {
        attributes.c_lflag &= ~(tcflag_t)ISIG;
    }

    return terminal_set_attributes(
        session,
        &attributes
    );
}

/* ============================================================
 * Software flow control
 * ============================================================ */

int32_t shoebill_terminal_session_set_flow_control(
    int32_t session_id,
    bool enabled
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    struct termios attributes;

    int32_t status = terminal_get_attributes(
        session,
        &attributes
    );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    if (enabled) {
        attributes.c_iflag |= IXON | IXOFF;
    } else {
        attributes.c_iflag &=
            ~(tcflag_t)(IXON | IXOFF);
    }

    return terminal_set_attributes(
        session,
        &attributes
    );
}

/* ============================================================
 * Raw mode
 * ============================================================ */

static void terminal_make_raw(
    struct termios *attributes
)
{
    attributes->c_iflag &=
        ~(tcflag_t)(
            IGNBRK |
            BRKINT |
            PARMRK |
            ISTRIP |
            INLCR |
            IGNCR |
            ICRNL |
            IXON |
            IXOFF
        );

    attributes->c_oflag &=
        ~(tcflag_t)OPOST;

    attributes->c_lflag &=
        ~(tcflag_t)(
            ECHO |
            ECHONL |
            ICANON |
            ISIG |
            IEXTEN
        );

    attributes->c_cflag &=
        ~(tcflag_t)(CSIZE | PARENB);

    attributes->c_cflag |= CS8;

    attributes->c_cc[VMIN] = 1;
    attributes->c_cc[VTIME] = 0;
}

int32_t shoebill_terminal_session_restore_mode(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!session->original_termios_valid) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_UNSUPPORTED,
            0,
            "Original terminal mode is unavailable"
        );
    }

    int32_t status = terminal_set_attributes(
        session,
        &session->original_termios
    );

    if (status == SHOEBILL_TERMINAL_OK) {
        session->terminal_mode =
            SHOEBILL_TERMINAL_MODE_CANONICAL;
    }

    return status;
}

int32_t shoebill_terminal_session_set_mode(
    int32_t session_id,
    int32_t mode
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (mode == SHOEBILL_TERMINAL_MODE_CANONICAL) {
        return shoebill_terminal_session_restore_mode(
            session_id
        );
    }

    struct termios attributes;

    int32_t status = terminal_get_attributes(
        session,
        &attributes
    );

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    switch (mode) {
        case SHOEBILL_TERMINAL_MODE_RAW:

            terminal_make_raw(&attributes);

            break;

        case SHOEBILL_TERMINAL_MODE_CBREAK:

            attributes.c_lflag &=
                ~(tcflag_t)(ICANON | ECHO);

            attributes.c_lflag |= ISIG;

            attributes.c_cc[VMIN] = 1;
            attributes.c_cc[VTIME] = 0;

            break;

        default:
            return terminal_invalid(
                "Invalid terminal mode"
            );
    }

    status = terminal_set_attributes(
        session,
        &attributes
    );

    if (status == SHOEBILL_TERMINAL_OK) {
        session->terminal_mode = mode;
    }

    return status;
}

int32_t shoebill_terminal_session_set_raw(
    int32_t session_id,
    bool enabled
)
{
    return shoebill_terminal_session_set_mode(
        session_id,
        enabled
            ? SHOEBILL_TERMINAL_MODE_RAW
            : SHOEBILL_TERMINAL_MODE_CANONICAL
    );
}

int32_t shoebill_terminal_session_set_cbreak(
    int32_t session_id,
    bool enabled
)
{
    return shoebill_terminal_session_set_mode(
        session_id,
        enabled
            ? SHOEBILL_TERMINAL_MODE_CBREAK
            : SHOEBILL_TERMINAL_MODE_CANONICAL
    );
}

/* ============================================================
 * Input and output queues
 * ============================================================ */

int32_t shoebill_terminal_session_flush(
    int32_t session_id,
    int32_t mode
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    int selector;

    switch (mode) {
        case SHOEBILL_TERMINAL_FLUSH_INPUT:
            selector = TCIFLUSH;
            break;

        case SHOEBILL_TERMINAL_FLUSH_OUTPUT:
            selector = TCOFLUSH;
            break;

        case SHOEBILL_TERMINAL_FLUSH_BOTH:
            selector = TCIOFLUSH;
            break;

        default:
            return terminal_invalid(
                "Invalid terminal flush mode"
            );
    }

    if (tcflush(
            session->master_fd,
            selector
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    return terminal_success();
}

int32_t shoebill_terminal_session_pending_output(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

#ifdef FIONREAD

    int available = 0;

    if (ioctl(
            session->master_fd,
            FIONREAD,
            &available
        ) == -1) {

        return terminal_session_error(
            session,
            errno
        );
    }

    terminal_success();

    return available;

#else

    return terminal_set_error(
        SHOEBILL_TERMINAL_UNSUPPORTED,
        0,
        "FIONREAD is unavailable"
    );

#endif
}

int32_t shoebill_terminal_session_discard_output(
    int32_t session_id,
    uint64_t limit,
    uint64_t *discarded
)
{
    if (discarded == NULL) {
        return terminal_invalid(
            "Missing discard counter"
        );
    }

    *discarded = 0;

    uint8_t buffer[4096];

    while (*discarded < limit) {
        uint64_t remaining =
            limit - *discarded;

        uint64_t capacity =
            remaining < sizeof(buffer)
                ? remaining
                : sizeof(buffer);

        int64_t result =
            shoebill_terminal_session_read(
                session_id,
                buffer,
                capacity
            );

        if (result == SHOEBILL_TERMINAL_WOULD_BLOCK ||
            result == 0) {

            return terminal_success();
        }

        if (result < 0) {
            return (int32_t)result;
        }

        *discarded += (uint64_t)result;
    }

    return terminal_success();
}

/* ============================================================
 * Process waiting
 * ============================================================ */

int32_t shoebill_terminal_session_wait_exit(
    int32_t session_id,
    int32_t timeout
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (!terminal_valid_timeout(timeout)) {
        return terminal_invalid(
            "Invalid process wait timeout"
        );
    }

    uint64_t start = terminal_now_ns();

    for (;;) {
        int32_t status =
            terminal_update_process(session);

        if (session->child_reaped) {
            return terminal_success();
        }

        if (status < 0) {
            return status;
        }

        uint32_t delay = 10;

        if (timeout >= 0) {
            uint64_t elapsed =
                (terminal_now_ns() - start) /
                UINT64_C(1000000);

            if (elapsed >= (uint64_t)timeout) {
                return terminal_set_error(
                    SHOEBILL_TERMINAL_TIMEOUT,
                    0,
                    "Terminal process is still running"
                );
            }

            uint64_t remaining =
                (uint64_t)timeout - elapsed;

            if (remaining < delay) {
                delay = (uint32_t)remaining;
            }
        }

        terminal_sleep_ms(delay);
    }
}

/* ============================================================
 * Session destruction
 *
 * HUP -> TERM -> KILL -> waitpid
 * ============================================================ */

int32_t shoebill_terminal_session_destroy(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    terminal_update_process(session);

    if (!session->child_reaped &&
        session->pid > 0) {

        session->state =
            SHOEBILL_TERMINAL_STATE_CLOSING;

        pid_t foreground =
            tcgetpgrp(session->master_fd);

        if (foreground > 1 &&
            foreground != getpgrp()) {

            kill(-foreground, SIGHUP);
            kill(-foreground, SIGCONT);
        }

        kill(session->pid, SIGHUP);
        kill(session->pid, SIGCONT);
    }

    terminal_close_descriptor(
        &session->master_fd
    );

    session->output_eof = true;

    if (!session->child_reaped &&
        session->pid > 0) {

        shoebill_terminal_session_wait_exit(
            session_id,
            200
        );
    }

    if (!session->child_reaped &&
        session->pid > 0) {

        kill(session->pid, SIGTERM);

        shoebill_terminal_session_wait_exit(
            session_id,
            500
        );
    }

    if (!session->child_reaped &&
        session->pid > 0) {

        if (kill(session->pid, SIGKILL) == -1 &&
            errno != ESRCH) {

            return terminal_session_error(
                session,
                errno
            );
        }

        int32_t status =
            shoebill_terminal_session_wait_exit(
                session_id,
                1000
            );

        if (status != SHOEBILL_TERMINAL_OK) {
            /*
             * Retain the session so the child can
             * be reaped by a subsequent update.
             */

            return status;
        }
    }

    terminal_release(session);

    ++terminal_global_statistics.sessions_destroyed;

    if (terminal_active_session ==
        SHOEBILL_TERMINAL_INVALID_ID &&
        shoebill_terminal_session_count() > 0) {

        terminal_active_session =
            shoebill_terminal_session_at(0);
    }

    return terminal_success();
}

int32_t shoebill_terminal_destroy_all(void)
{
    int32_t failures = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (!terminal_sessions[index].occupied) {
            continue;
        }

        int32_t id =
            terminal_sessions[index].id;

        if (shoebill_terminal_session_destroy(id) !=
            SHOEBILL_TERMINAL_OK) {

            ++failures;
        }
    }

    return failures == 0
        ? terminal_success()
        : SHOEBILL_TERMINAL_BUSY;
}

int32_t shoebill_terminal_library_shutdown(void)
{
    if (!terminal_initialized) {
        return terminal_success();
    }

    int32_t status =
        shoebill_terminal_destroy_all();

    if (status != SHOEBILL_TERMINAL_OK) {
        return status;
    }

    terminal_initialized = false;

    return terminal_success();
}

/* ============================================================
 * Process update and reaping
 * ============================================================ */

int32_t shoebill_terminal_update(void)
{
    int32_t exited = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (!session->occupied ||
            session->child_reaped) {

            continue;
        }

        terminal_update_process(session);

        if (session->child_reaped) {
            ++exited;
        }
    }

    return exited;
}

int32_t shoebill_terminal_collect_exited(void)
{
    int32_t collected = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &terminal_sessions[index];

        if (!session->occupied) {
            continue;
        }

        terminal_update_process(session);

        /*
         * Preserve unread output until the PTY
         * has been drained.
         */

        if (!session->child_reaped ||
            !session->output_eof) {

            continue;
        }

        if (shoebill_terminal_session_destroy(
                session->id
            ) == SHOEBILL_TERMINAL_OK) {

            ++collected;
        }
    }

    return collected;
}

/* ============================================================
 * Session metadata
 * ============================================================ */

const char *shoebill_terminal_session_name(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    return session != NULL
        ? session->name
        : NULL;
}

int32_t shoebill_terminal_session_set_name(
    int32_t session_id,
    const char *name
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (name == NULL || name[0] == '\0') {
        return terminal_invalid(
            "Invalid terminal session name"
        );
    }

    if (!terminal_copy_string(
            session->name,
            sizeof(session->name),
            name
        )) {

        return terminal_set_error(
            SHOEBILL_TERMINAL_OVERFLOW,
            0,
            "Terminal name is too long"
        );
    }

    return terminal_success();
}

const char *shoebill_terminal_session_shell(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    return session != NULL
        ? session->shell
        : NULL;
}

const char *shoebill_terminal_session_working_directory(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    return session != NULL
        ? session->working_directory
        : NULL;
}

static int64_t terminal_copy_metadata(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (source == NULL) {
        return SHOEBILL_TERMINAL_NOT_FOUND;
    }

    size_t length = strlen(source);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return terminal_invalid(
            "Invalid metadata destination"
        );
    }

    if (capacity <= length) {
        return terminal_set_error(
            SHOEBILL_TERMINAL_OVERFLOW,
            0,
            "Metadata buffer is too small"
        );
    }

    memcpy(destination, source, length + 1);

    terminal_success();

    return (int64_t)length;
}

int64_t shoebill_terminal_session_copy_name(
    int32_t session_id,
    uint8_t *destination,
    uint64_t capacity
)
{
    return terminal_copy_metadata(
        shoebill_terminal_session_name(session_id),
        destination,
        capacity
    );
}

int64_t shoebill_terminal_session_copy_shell(
    int32_t session_id,
    uint8_t *destination,
    uint64_t capacity
)
{
    return terminal_copy_metadata(
        shoebill_terminal_session_shell(session_id),
        destination,
        capacity
    );
}

int64_t shoebill_terminal_session_copy_working_directory(
    int32_t session_id,
    uint8_t *destination,
    uint64_t capacity
)
{
    return terminal_copy_metadata(
        shoebill_terminal_session_working_directory(
            session_id
        ),
        destination,
        capacity
    );
}

/* ============================================================
 * Session uptime
 * ============================================================ */

uint64_t shoebill_terminal_session_uptime_ns(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    if (session == NULL ||
        session->statistics.started_ns == 0) {

        return 0;
    }

    terminal_update_process(session);

    uint64_t end =
        session->child_reaped
            ? session->statistics.exited_ns
            : terminal_now_ns();

    if (end < session->statistics.started_ns) {
        return 0;
    }

    return end -
           session->statistics.started_ns;
}

uint64_t shoebill_terminal_session_uptime_ms(
    int32_t session_id
)
{
    return shoebill_terminal_session_uptime_ns(
        session_id
    ) / UINT64_C(1000000);
}

uint64_t shoebill_terminal_session_uptime_seconds(
    int32_t session_id
)
{
    return shoebill_terminal_session_uptime_ns(
        session_id
    ) / UINT64_C(1000000000);
}

/* ============================================================
 * Session information
 * ============================================================ */

int32_t shoebill_terminal_session_information(
    int32_t session_id,
    ShoebillTerminalInformation *output
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (output == NULL) {
        return terminal_invalid(
            "Missing terminal information output"
        );
    }

    terminal_update_process(session);

    memset(output, 0, sizeof(*output));

    output->id = session->id;
    output->state = session->state;

    output->process_id =
        (int32_t)session->pid;

    output->rows = session->rows;
    output->columns = session->columns;

    output->exit_code = session->exit_code;
    output->exit_signal = session->exit_signal;

    output->running =
        !session->child_reaped &&
        session->state ==
            SHOEBILL_TERMINAL_STATE_RUNNING;

    output->output_eof = session->output_eof;
    output->child_reaped = session->child_reaped;

    output->bytes_read =
        session->statistics.bytes_read;

    output->bytes_written =
        session->statistics.bytes_written;

    output->uptime_ns =
        shoebill_terminal_session_uptime_ns(
            session_id
        );

    return terminal_success();
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_terminal_session_statistics(
    int32_t session_id,
    ShoebillTerminalStatistics *output
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    if (output == NULL) {
        return terminal_invalid(
            "Missing statistics output"
        );
    }

    *output = session->statistics;

    return terminal_success();
}

int32_t shoebill_terminal_session_statistics_reset(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_require(session_id);

    if (session == NULL) {
        return terminal_last_status;
    }

    uint64_t started =
        session->statistics.started_ns;

    uint64_t exited =
        session->statistics.exited_ns;

    memset(
        &session->statistics,
        0,
        sizeof(session->statistics)
    );

    session->statistics.started_ns = started;
    session->statistics.exited_ns = exited;

    return terminal_success();
}

uint64_t shoebill_terminal_session_bytes_read(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    return session != NULL
        ? session->statistics.bytes_read
        : 0;
}

uint64_t shoebill_terminal_session_bytes_written(
    int32_t session_id
)
{
    ShoebillTerminalSession *session =
        terminal_find(session_id);

    return session != NULL
        ? session->statistics.bytes_written
        : 0;
}

int32_t shoebill_terminal_global_statistics(
    ShoebillTerminalGlobalStatistics *output
)
{
    if (output == NULL) {
        return terminal_invalid(
            "Missing global statistics output"
        );
    }

    *output = terminal_global_statistics;

    return terminal_success();
}

void shoebill_terminal_global_statistics_reset(void)
{
    memset(
        &terminal_global_statistics,
        0,
        sizeof(terminal_global_statistics)
    );
}

uint64_t shoebill_terminal_total_bytes_read(void)
{
    return terminal_global_statistics.bytes_read;
}

uint64_t shoebill_terminal_total_bytes_written(void)
{
    return terminal_global_statistics.bytes_written;
}

uint64_t shoebill_terminal_total_sessions_created(void)
{
    return terminal_global_statistics.sessions_created;
}

uint64_t shoebill_terminal_total_sessions_destroyed(void)
{
    return terminal_global_statistics.sessions_destroyed;
}

uint64_t shoebill_terminal_total_processes_exited(void)
{
    return terminal_global_statistics.processes_exited;
}

uint64_t shoebill_terminal_total_errors(void)
{
    return terminal_global_statistics.errors;
}

/* ============================================================
 * Error access
 * ============================================================ */

int32_t shoebill_terminal_last_status(void)
{
    return terminal_last_status;
}

int32_t shoebill_terminal_last_native_error(void)
{
    return terminal_last_errno;
}

const char *shoebill_terminal_last_error(void)
{
    return terminal_last_error;
}

int64_t shoebill_terminal_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(terminal_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_TERMINAL_INVALID;
    }

    if (capacity <= length) {
        return SHOEBILL_TERMINAL_OVERFLOW;
    }

    memcpy(
        destination,
        terminal_last_error,
        length + 1
    );

    return (int64_t)length;
}

void shoebill_terminal_clear_error(void)
{
    terminal_success();
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *shoebill_terminal_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_TERMINAL_OK:
            return "OK";

        case SHOEBILL_TERMINAL_EOF:
            return "EOF";

        case SHOEBILL_TERMINAL_ERROR:
            return "ERROR";

        case SHOEBILL_TERMINAL_INVALID:
            return "INVALID";

        case SHOEBILL_TERMINAL_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_TERMINAL_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_TERMINAL_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_TERMINAL_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_TERMINAL_LIMIT:
            return "LIMIT";

        case SHOEBILL_TERMINAL_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_TERMINAL_NOT_RUNNING:
            return "NOT_RUNNING";

        case SHOEBILL_TERMINAL_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_TERMINAL_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_TERMINAL_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_TERMINAL_BUSY:
            return "BUSY";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_terminal_state_name(
    int32_t state
)
{
    switch (state) {
        case SHOEBILL_TERMINAL_STATE_FREE:
            return "FREE";

        case SHOEBILL_TERMINAL_STATE_STARTING:
            return "STARTING";

        case SHOEBILL_TERMINAL_STATE_RUNNING:
            return "RUNNING";

        case SHOEBILL_TERMINAL_STATE_EXITED:
            return "EXITED";

        case SHOEBILL_TERMINAL_STATE_CLOSING:
            return "CLOSING";

        case SHOEBILL_TERMINAL_STATE_FAILED:
            return "FAILED";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Original Shoebill ABI
 *
 * Preserve the six original public functions.
 * ============================================================ */

int32_t shoebill_terminal_init(void)
{
    if (terminal_find(terminal_default_session) != NULL) {
        return -1;
    }

    int32_t session =
        shoebill_terminal_session_create_default();

    if (session <= 0) {
        return -1;
    }

    terminal_default_session = session;

    return 0;
}

void shoebill_terminal_shutdown(void)
{
    if (terminal_default_session !=
        SHOEBILL_TERMINAL_INVALID_ID) {

        shoebill_terminal_session_destroy(
            terminal_default_session
        );
    }
}

int32_t shoebill_terminal_write(
    const uint8_t *data,
    int32_t length
)
{
    if (data == NULL || length <= 0) {
        return -1;
    }

    int64_t result =
        shoebill_terminal_session_write(
            terminal_default_session,
            data,
            (uint64_t)length
        );

    if (result == SHOEBILL_TERMINAL_WOULD_BLOCK) {
        return 0;
    }

    return result < 0
        ? -1
        : (int32_t)result;
}

int32_t shoebill_terminal_read(
    uint8_t *buffer,
    int32_t capacity
)
{
    if (buffer == NULL || capacity <= 0) {
        return -1;
    }

    int64_t result =
        shoebill_terminal_session_read(
            terminal_default_session,
            buffer,
            (uint64_t)capacity
        );

    if (result == SHOEBILL_TERMINAL_WOULD_BLOCK) {
        return 0;
    }

    return result < 0
        ? -1
        : (int32_t)result;
}

int32_t shoebill_terminal_resize(
    int32_t rows,
    int32_t columns
)
{
    int32_t status =
        shoebill_terminal_session_resize(
            terminal_default_session,
            rows,
            columns
        );

    return status == SHOEBILL_TERMINAL_OK
        ? 0
        : -1;
}

bool shoebill_terminal_running(void)
{
    return shoebill_terminal_session_running(
        terminal_default_session
    );
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_terminal_backend(void)
{
#if defined(__APPLE__)
    return "Darwin BSD PTY";
#elif defined(__linux__)
    return "Linux POSIX PTY";
#elif defined(__FreeBSD__)
    return "FreeBSD PTY";
#else
    return "POSIX PTY";
#endif
}

bool shoebill_terminal_supports_pty(void)
{
    return true;
}

bool shoebill_terminal_supports_multiple_sessions(void)
{
    return true;
}

bool shoebill_terminal_supports_nonblocking(void)
{
    return true;
}

bool shoebill_terminal_supports_poll(void)
{
    return true;
}

bool shoebill_terminal_supports_resize(void)
{
    return true;
}

bool shoebill_terminal_supports_signals(void)
{
    return true;
}

bool shoebill_terminal_supports_termios(void)
{
    return true;
}

bool shoebill_terminal_supports_conpty(void)
{
    return false;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t shoebill_terminal_abi_version(void)
{
    return SHOEBILL_TERMINAL_ABI_VERSION;
}

uint32_t shoebill_terminal_max_sessions(void)
{
    return SHOEBILL_TERMINAL_MAX_SESSIONS;
}

uint32_t shoebill_terminal_default_rows(void)
{
    return SHOEBILL_TERMINAL_DEFAULT_ROWS;
}

uint32_t shoebill_terminal_default_columns(void)
{
    return SHOEBILL_TERMINAL_DEFAULT_COLUMNS;
}

uint32_t shoebill_terminal_buffer_capacity(void)
{
    return SHOEBILL_TERMINAL_BUFFER_CAPACITY;
}

uint64_t shoebill_terminal_size_structure_size(void)
{
    return sizeof(ShoebillTerminalSize);
}

uint64_t shoebill_terminal_statistics_structure_size(void)
{
    return sizeof(ShoebillTerminalStatistics);
}

uint64_t shoebill_terminal_information_structure_size(void)
{
    return sizeof(ShoebillTerminalInformation);
}

uint64_t shoebill_terminal_poll_entry_structure_size(void)
{
    return sizeof(ShoebillTerminalPollEntry);
}

uint64_t
shoebill_terminal_global_statistics_structure_size(void)
{
    return sizeof(ShoebillTerminalGlobalStatistics);
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool terminal_test_dimensions(void)
{
    return terminal_valid_size(24, 80) &&
           terminal_valid_size(1, 1) &&
           terminal_valid_size(65535, 65535) &&
           !terminal_valid_size(0, 80) &&
           !terminal_valid_size(24, 0) &&
           !terminal_valid_size(-1, 80) &&
           !terminal_valid_size(65536, 80);
}

static bool terminal_test_pixels(void)
{
    return terminal_valid_pixel_dimension(0) &&
           terminal_valid_pixel_dimension(1920) &&
           !terminal_valid_pixel_dimension(-1) &&
           !terminal_valid_pixel_dimension(65536);
}

static bool terminal_test_timeout(void)
{
    return terminal_valid_timeout(-1) &&
           terminal_valid_timeout(0) &&
           terminal_valid_timeout(1000) &&
           !terminal_valid_timeout(-2);
}

static bool terminal_test_buffer(void)
{
    uint8_t buffer[16];

    return terminal_valid_buffer(
               buffer,
               sizeof(buffer)
           ) &&
           terminal_valid_buffer(NULL, 0) &&
           !terminal_valid_buffer(NULL, 1);
}

static bool terminal_test_basename(void)
{
    return strcmp(
               terminal_basename("/bin/zsh"),
               "zsh"
           ) == 0 &&
           strcmp(
               terminal_basename("/bin/bash"),
               "bash"
           ) == 0 &&
           strcmp(
               terminal_basename("sh"),
               "sh"
           ) == 0;
}

static bool terminal_test_signals(void)
{
    return terminal_native_signal(
               SHOEBILL_TERMINAL_SIGNAL_INTERRUPT
           ) == SIGINT &&
           terminal_native_signal(
               SHOEBILL_TERMINAL_SIGNAL_TERMINATE
           ) == SIGTERM &&
           terminal_native_signal(
               SHOEBILL_TERMINAL_SIGNAL_KILL
           ) == SIGKILL &&
           terminal_native_signal(-1) == -1;
}

static bool terminal_test_events(void)
{
    uint32_t events =
        SHOEBILL_TERMINAL_EVENT_READ |
        SHOEBILL_TERMINAL_EVENT_WRITE;

    return terminal_public_events(
        terminal_native_events(events)
    ) == events;
}

static bool terminal_test_error_translation(void)
{
    return terminal_translate_errno(EINTR) ==
               SHOEBILL_TERMINAL_INTERRUPTED &&
           terminal_translate_errno(EAGAIN) ==
               SHOEBILL_TERMINAL_WOULD_BLOCK &&
           terminal_translate_errno(ENOMEM) ==
               SHOEBILL_TERMINAL_NO_MEMORY &&
           terminal_translate_errno(EACCES) ==
               SHOEBILL_TERMINAL_PERMISSION;
}

static bool terminal_test_string_copy(void)
{
    char buffer[8];

    return terminal_copy_string(
               buffer,
               sizeof(buffer),
               "Vitte"
           ) &&
           strcmp(buffer, "Vitte") == 0 &&
           !terminal_copy_string(
               buffer,
               sizeof(buffer),
               "Shoebill IDE"
           );
}

static bool terminal_test_environment_match(void)
{
    return terminal_environment_matches(
               "TERM=xterm-256color",
               "TERM"
           ) &&
           !terminal_environment_matches(
               "TERM_PROGRAM=Shoebill",
               "TERM"
           );
}

static bool terminal_test_environment(void)
{
    char **environment =
        terminal_environment_create(
            "xterm-256color"
        );

    if (environment == NULL) {
        return false;
    }

    bool found_term = false;
    bool found_program = false;

    for (size_t index = 0;
         environment[index] != NULL;
         ++index) {

        if (strcmp(
                environment[index],
                "TERM=xterm-256color"
            ) == 0) {

            found_term = true;
        }

        if (strcmp(
                environment[index],
                "TERM_PROGRAM=Shoebill"
            ) == 0) {

            found_program = true;
        }
    }

    terminal_environment_free(environment);

    return found_term && found_program;
}

static bool terminal_test_raw_mode(void)
{
    struct termios attributes;

    memset(&attributes, 0, sizeof(attributes));

    attributes.c_lflag =
        ECHO | ICANON | ISIG;

    terminal_make_raw(&attributes);

    return (attributes.c_lflag &
            (ECHO | ICANON | ISIG)) == 0 &&
           attributes.c_cc[VMIN] == 1 &&
           attributes.c_cc[VTIME] == 0;
}

static bool terminal_test_status_names(void)
{
    return strcmp(
               shoebill_terminal_status_name(
                   SHOEBILL_TERMINAL_OK
               ),
               "OK"
           ) == 0 &&
           strcmp(
               shoebill_terminal_status_name(
                   SHOEBILL_TERMINAL_TIMEOUT
               ),
               "TIMEOUT"
           ) == 0;
}

static bool terminal_test_state_names(void)
{
    return strcmp(
               shoebill_terminal_state_name(
                   SHOEBILL_TERMINAL_STATE_RUNNING
               ),
               "RUNNING"
           ) == 0;
}

static bool terminal_test_clock(void)
{
    uint64_t first = terminal_now_ns();

    terminal_sleep_ms(1);

    uint64_t second = terminal_now_ns();

    return first != 0 &&
           second >= first;
}

int32_t shoebill_terminal_self_test(void)
{
    int32_t failures = 0;

    failures += !terminal_test_dimensions();
    failures += !terminal_test_pixels();
    failures += !terminal_test_timeout();
    failures += !terminal_test_buffer();
    failures += !terminal_test_basename();
    failures += !terminal_test_signals();
    failures += !terminal_test_events();
    failures += !terminal_test_error_translation();
    failures += !terminal_test_string_copy();
    failures += !terminal_test_environment_match();
    failures += !terminal_test_environment();
    failures += !terminal_test_raw_mode();
    failures += !terminal_test_status_names();
    failures += !terminal_test_state_names();
    failures += !terminal_test_clock();

    return failures;
}

uint32_t shoebill_terminal_self_test_count(void)
{
    return 15;
}

/* ============================================================
 * Integration test: shell launch and output
 * ============================================================ */

int32_t shoebill_terminal_test_shell(void)
{
    int32_t session =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "printf SHOEBILL_PTY_OK"
        );

    if (session <= 0) {
        return session;
    }

    uint8_t buffer[4096];

    size_t length = 0;

    uint64_t start = terminal_now_ns();

    bool found = false;

    while (length < sizeof(buffer) - 1) {
        int64_t result =
            shoebill_terminal_session_read(
                session,
                buffer + length,
                sizeof(buffer) - length - 1
            );

        if (result > 0) {
            length += (size_t)result;

            buffer[length] = '\0';

            if (strstr(
                    (const char *)buffer,
                    "SHOEBILL_PTY_OK"
                ) != NULL) {

                found = true;

                break;
            }
        } else if (result == 0) {
            break;
        } else if (
            result != SHOEBILL_TERMINAL_WOULD_BLOCK
        ) {
            break;
        }

        if (terminal_now_ns() - start >
            UINT64_C(2000000000)) {

            break;
        }

        shoebill_terminal_session_wait_readable(
            session,
            20
        );
    }

    int32_t waited =
        shoebill_terminal_session_wait_exit(
            session,
            1000
        );

    int32_t exit_code =
        shoebill_terminal_session_exit_code(
            session
        );

    int32_t destroyed =
        shoebill_terminal_session_destroy(session);

    return found &&
           waited == SHOEBILL_TERMINAL_OK &&
           exit_code == 0 &&
           destroyed == SHOEBILL_TERMINAL_OK
        ? 0
        : 1;
}

/* ============================================================
 * Integration test: terminal resizing
 * ============================================================ */

int32_t shoebill_terminal_test_resize(void)
{
    int32_t session =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "exec sleep 10"
        );

    if (session <= 0) {
        return session;
    }

    int32_t failures = 0;

    if (shoebill_terminal_session_resize(
            session,
            50,
            160
        ) != SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    ShoebillTerminalSize size;

    if (shoebill_terminal_session_get_size(
            session,
            &size
        ) != SHOEBILL_TERMINAL_OK ||
        size.rows != 50 ||
        size.columns != 160) {

        ++failures;
    }

    if (shoebill_terminal_session_destroy(session) !=
        SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    return failures;
}

/* ============================================================
 * Integration test: multiple sessions
 * ============================================================ */

int32_t shoebill_terminal_test_multiple_sessions(void)
{
    int32_t first =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "exec sleep 10"
        );

    if (first <= 0) {
        return first;
    }

    int32_t second =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "exec sleep 10"
        );

    if (second <= 0) {
        shoebill_terminal_session_destroy(first);

        return second;
    }

    int32_t failures = 0;

    if (first == second) {
        ++failures;
    }

    if (!shoebill_terminal_session_exists(first) ||
        !shoebill_terminal_session_exists(second)) {

        ++failures;
    }

    if (shoebill_terminal_session_pid(first) ==
        shoebill_terminal_session_pid(second)) {

        ++failures;
    }

    if (shoebill_terminal_session_destroy(first) !=
        SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    if (!shoebill_terminal_session_exists(second)) {
        ++failures;
    }

    if (shoebill_terminal_session_destroy(second) !=
        SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    return failures;
}

/* ============================================================
 * Integration test: exit status
 * ============================================================ */

int32_t shoebill_terminal_test_exit_status(void)
{
    int32_t session =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "exit 42"
        );

    if (session <= 0) {
        return session;
    }

    int32_t failures = 0;

    if (shoebill_terminal_session_wait_exit(
            session,
            2000
        ) != SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    if (shoebill_terminal_session_exit_code(
            session
        ) != 42) {

        ++failures;
    }

    if (!shoebill_terminal_session_exited_normally(
            session
        )) {

        ++failures;
    }

    if (shoebill_terminal_session_destroy(session) !=
        SHOEBILL_TERMINAL_OK) {

        ++failures;
    }

    return failures;
}

/* ============================================================
 * Integration test: invalid working directory
 * ============================================================ */

int32_t shoebill_terminal_test_invalid_directory(void)
{
    int32_t session =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            "/dev/null",
            "exit 0"
        );

    if (session > 0) {
        shoebill_terminal_session_destroy(session);

        return 1;
    }

    return 0;
}

/* ============================================================
 * Complete test suite
 * ============================================================ */

int32_t shoebill_terminal_test_all(void)
{
    int32_t failures =
        shoebill_terminal_self_test();

    failures +=
        shoebill_terminal_test_shell() != 0;

    failures +=
        shoebill_terminal_test_resize() != 0;

    failures +=
        shoebill_terminal_test_multiple_sessions() != 0;

    failures +=
        shoebill_terminal_test_exit_status() != 0;

    failures +=
        shoebill_terminal_test_invalid_directory() != 0;

    return failures;
}
