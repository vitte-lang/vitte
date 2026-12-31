// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Terminal / PTY Integration Bridge
 *
 * Standard: C17
 * Platforms: macOS, Linux, FreeBSD
 *
 * Copyright (c) Vitte Foundation
 */

#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <limits.h>
#include <poll.h>
#include <time.h>
#include <termios.h>

#include <sys/types.h>
#include <sys/ioctl.h>
#include <sys/wait.h>

#if defined(__APPLE__) || defined(__FreeBSD__)
#include <util.h>
#elif defined(__linux__)
#include <pty.h>
#else
#error "Unsupported terminal platform"
#endif

#include "vitte.h"

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_TERMINAL_ABI_VERSION 1

#define SHOEBILL_TERMINAL_MAX_SESSIONS 64
#define SHOEBILL_TERMINAL_MAX_ARGUMENTS 256
#define SHOEBILL_TERMINAL_MAX_PATH 4096
#define SHOEBILL_TERMINAL_ERROR_CAPACITY 512

#define SHOEBILL_TERMINAL_DEFAULT_ROWS 24
#define SHOEBILL_TERMINAL_DEFAULT_COLUMNS 80

#define SHOEBILL_TERMINAL_DEFAULT_TIMEOUT 500
#define SHOEBILL_TERMINAL_BUFFER_SIZE 16384

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_TERM_OK = 0,
    SB_TERM_EOF = 1,

    SB_TERM_ERROR = -1,
    SB_TERM_INVALID = -2,
    SB_TERM_NO_MEMORY = -3,
    SB_TERM_NOT_FOUND = -4,
    SB_TERM_BUSY = -5,
    SB_TERM_TIMEOUT = -6,
    SB_TERM_WOULD_BLOCK = -7,
    SB_TERM_CLOSED = -8,
    SB_TERM_LIMIT = -9,
    SB_TERM_PERMISSION = -10,
    SB_TERM_UNSUPPORTED = -11,
    SB_TERM_OVERFLOW = -12,
    SB_TERM_INTERRUPTED = -13
};

/* ============================================================
 * Session states
 * ============================================================ */

enum {
    SB_TERM_STATE_FREE = 0,
    SB_TERM_STATE_CREATED = 1,
    SB_TERM_STATE_RUNNING = 2,
    SB_TERM_STATE_EXITED = 3,
    SB_TERM_STATE_SIGNALED = 4,
    SB_TERM_STATE_FAILED = 5
};

/* ============================================================
 * Terminal events
 * ============================================================ */

enum {
    SB_TERM_EVENT_READABLE = 1,
    SB_TERM_EVENT_WRITABLE = 2,
    SB_TERM_EVENT_HANGUP = 4,
    SB_TERM_EVENT_ERROR = 8,
    SB_TERM_EVENT_EXITED = 16
};

/* ============================================================
 * Terminal signals
 * ============================================================ */

enum {
    SB_TERM_SIGNAL_INTERRUPT = 1,
    SB_TERM_SIGNAL_TERMINATE = 2,
    SB_TERM_SIGNAL_KILL = 3,
    SB_TERM_SIGNAL_HANGUP = 4,
    SB_TERM_SIGNAL_QUIT = 5,
    SB_TERM_SIGNAL_STOP = 6,
    SB_TERM_SIGNAL_CONTINUE = 7,
    SB_TERM_SIGNAL_WINDOW_CHANGE = 8
};

/* ============================================================
 * Session flags
 * ============================================================ */

enum {
    SB_TERM_FLAG_LOGIN_SHELL = 1,
    SB_TERM_FLAG_INTERACTIVE = 2,
    SB_TERM_FLAG_UTF8 = 4
};

/* ============================================================
 * Terminal structures
 * ============================================================ */

typedef struct {
    uint32_t rows;
    uint32_t columns;
    uint32_t pixel_width;
    uint32_t pixel_height;
} ShoebillTerminalSize;

typedef struct {
    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t read_operations;
    uint64_t write_operations;

    uint64_t resize_operations;
    uint64_t signals_sent;

    uint64_t read_errors;
    uint64_t write_errors;

    uint64_t read_would_block;
    uint64_t write_would_block;

    int64_t started_ns;
    int64_t finished_ns;
} ShoebillTerminalStatistics;

typedef struct {
    bool allocated;
    bool eof;

    int32_t id;
    int32_t state;

    int master_fd;

    pid_t pid;

    int32_t exit_code;
    int32_t termination_signal;

    uint32_t flags;

    char shell[SHOEBILL_TERMINAL_MAX_PATH];
    char directory[SHOEBILL_TERMINAL_MAX_PATH];
    char terminal_name[SHOEBILL_TERMINAL_MAX_PATH];

    ShoebillTerminalSize size;
    ShoebillTerminalStatistics statistics;
} ShoebillTerminalSession;

typedef struct {
    int32_t id;
    int32_t state;

    uint64_t pid;

    int32_t exit_code;
    int32_t termination_signal;

    uint32_t rows;
    uint32_t columns;

    uint32_t pixel_width;
    uint32_t pixel_height;

    uint64_t bytes_read;
    uint64_t bytes_written;

    int64_t elapsed_ns;

    bool running;
    bool eof;
} ShoebillTerminalInformation;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillTerminalSession
    sb_terminal_sessions[SHOEBILL_TERMINAL_MAX_SESSIONS];

static bool sb_terminal_initialized = false;

static int32_t sb_terminal_default_session = -1;
static int32_t sb_terminal_active_session = -1;

static uint32_t sb_terminal_next_id = 1;

static _Thread_local int32_t
    sb_terminal_last_status = SB_TERM_OK;

static _Thread_local int32_t
    sb_terminal_last_errno = 0;

static _Thread_local char
    sb_terminal_last_error[SHOEBILL_TERMINAL_ERROR_CAPACITY];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_terminal_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    sb_terminal_last_status = status;
    sb_terminal_last_errno = native_error;

    snprintf(
        sb_terminal_last_error,
        sizeof(sb_terminal_last_error),
        "%s",
        message ? message : ""
    );

    return status;
}

static int32_t
sb_terminal_success(void)
{
    return sb_terminal_error(
        SB_TERM_OK,
        0,
        ""
    );
}

static int32_t
sb_terminal_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_TERM_INVALID;
            break;

        case ENOMEM:
            status = SB_TERM_NO_MEMORY;
            break;

        case ENOENT:
        case ESRCH:
            status = SB_TERM_NOT_FOUND;
            break;

        case EACCES:
        case EPERM:
            status = SB_TERM_PERMISSION;
            break;

        case EAGAIN:
            status = SB_TERM_WOULD_BLOCK;
            break;

#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
            status = SB_TERM_WOULD_BLOCK;
            break;
#endif

        case EINTR:
            status = SB_TERM_INTERRUPTED;
            break;

        case EBADF:
            status = SB_TERM_CLOSED;
            break;

        case EMFILE:
        case ENFILE:
            status = SB_TERM_LIMIT;
            break;

        case ETIMEDOUT:
            status = SB_TERM_TIMEOUT;
            break;

        default:
            status = SB_TERM_ERROR;
            break;
    }

    return sb_terminal_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_terminal_last_status(void)
{
    return sb_terminal_last_status;
}

int32_t
shoebill_terminal_last_errno(void)
{
    return sb_terminal_last_errno;
}

const char *
shoebill_terminal_last_error(void)
{
    return sb_terminal_last_error;
}

void
shoebill_terminal_clear_error(void)
{
    sb_terminal_success();
}

int64_t
shoebill_terminal_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length =
        strlen(sb_terminal_last_error);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_TERM_INVALID;
    }

    memcpy(
        destination,
        sb_terminal_last_error,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t
sb_terminal_now_ns(void)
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
sb_terminal_sleep_ms(uint32_t milliseconds)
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

static uint64_t
sb_terminal_add_counter(
    uint64_t left,
    uint64_t right
)
{
    if (right > UINT64_MAX - left) {
        return UINT64_MAX;
    }

    return left + right;
}

/* ============================================================
 * Descriptor utilities
 * ============================================================ */

static void
sb_terminal_close_fd(int *descriptor)
{
    if (*descriptor >= 0) {
        close(*descriptor);
        *descriptor = -1;
    }
}

static int
sb_terminal_set_cloexec(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return -1;
    }

    return fcntl(
        descriptor,
        F_SETFD,
        flags | FD_CLOEXEC
    );
}

static int
sb_terminal_set_nonblocking(
    int descriptor,
    bool enabled
)
{
    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return -1;
    }

    if (enabled) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }

    return fcntl(
        descriptor,
        F_SETFL,
        flags
    );
}

static int
sb_terminal_move_descriptor(int *descriptor)
{
    if (*descriptor > STDERR_FILENO) {
        return sb_terminal_set_cloexec(*descriptor);
    }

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

    return 0;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_terminal_copy_string(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (!destination || capacity == 0) {
        return false;
    }

    if (!source) {
        destination[0] = '\0';
        return true;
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
sb_terminal_copy_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_TERM_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_TERM_OVERFLOW;
    }

    memcpy(
        destination,
        source,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Session registry
 * ============================================================ */

static ShoebillTerminalSession *
sb_terminal_find(int32_t id)
{
    if (id <= 0) {
        return NULL;
    }

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &sb_terminal_sessions[index];

        if (session->allocated &&
            session->id == id) {
            return session;
        }
    }

    return NULL;
}

static int32_t
sb_terminal_allocate_id(void)
{
    for (uint32_t attempt = 0;
         attempt <= SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++attempt) {

        if (sb_terminal_next_id == 0 ||
            sb_terminal_next_id > INT32_MAX) {
            sb_terminal_next_id = 1;
        }

        int32_t id =
            (int32_t)sb_terminal_next_id++;

        if (!sb_terminal_find(id)) {
            return id;
        }
    }

    return SB_TERM_LIMIT;
}

static ShoebillTerminalSession *
sb_terminal_allocate(void)
{
    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &sb_terminal_sessions[index];

        if (session->allocated) {
            continue;
        }

        int32_t id = sb_terminal_allocate_id();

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
        session->state = SB_TERM_STATE_CREATED;

        session->master_fd = -1;
        session->pid = -1;
        session->exit_code = -1;

        session->statistics.started_ns = -1;
        session->statistics.finished_ns = -1;

        session->size.rows =
            SHOEBILL_TERMINAL_DEFAULT_ROWS;

        session->size.columns =
            SHOEBILL_TERMINAL_DEFAULT_COLUMNS;

        return session;
    }

    return NULL;
}

static void
sb_terminal_release(
    ShoebillTerminalSession *session
)
{
    if (!session) {
        return;
    }

    int32_t id = session->id;

    sb_terminal_close_fd(
        &session->master_fd
    );

    memset(
        session,
        0,
        sizeof(*session)
    );

    session->master_fd = -1;
    session->pid = -1;

    if (sb_terminal_default_session == id) {
        sb_terminal_default_session = -1;
    }

    if (sb_terminal_active_session == id) {
        sb_terminal_active_session = -1;

        for (size_t index = 0;
             index < SHOEBILL_TERMINAL_MAX_SESSIONS;
             ++index) {

            if (sb_terminal_sessions[index].allocated) {
                sb_terminal_active_session =
                    sb_terminal_sessions[index].id;

                break;
            }
        }
    }
}

/* ============================================================
 * Library initialization
 * ============================================================ */

int32_t
shoebill_terminal_library_init(void)
{
    if (sb_terminal_initialized) {
        return SB_TERM_OK;
    }

    memset(
        sb_terminal_sessions,
        0,
        sizeof(sb_terminal_sessions)
    );

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        sb_terminal_sessions[index].master_fd = -1;
        sb_terminal_sessions[index].pid = -1;
    }

    sb_terminal_default_session = -1;
    sb_terminal_active_session = -1;

    sb_terminal_initialized = true;

    return sb_terminal_success();
}

bool
shoebill_terminal_library_initialized(void)
{
    return sb_terminal_initialized;
}

/* ============================================================
 * Shell discovery
 * ============================================================ */

static const char *
sb_terminal_default_shell(void)
{
    const char *shell = getenv("SHELL");

    if (shell &&
        shell[0] == '/' &&
        access(shell, X_OK) == 0) {

        return shell;
    }

#if defined(__APPLE__)

    if (access("/bin/zsh", X_OK) == 0) {
        return "/bin/zsh";
    }

#endif

    return "/bin/sh";
}

int64_t
shoebill_terminal_default_shell(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_terminal_copy_output(
        sb_terminal_default_shell(),
        destination,
        capacity
    );
}

bool
shoebill_terminal_shell_available(
    const char *shell
)
{
    return shell &&
           shell[0] == '/' &&
           access(shell, X_OK) == 0;
}

/* ============================================================
 * Child environment
 *
 * Prepared in the parent before fork().
 * ============================================================ */

extern char **environ;

static bool
sb_terminal_environment_matches(
    const char *entry,
    const char *name
)
{
    size_t length = strlen(name);

    return strncmp(
               entry,
               name,
               length
           ) == 0 &&
           entry[length] == '=';
}

static char **
sb_terminal_build_environment(void)
{
    size_t count = 0;

    while (environ[count]) {
        ++count;
    }

    if (count >
        SIZE_MAX / sizeof(char *) - 4) {
        return NULL;
    }

    char **environment = calloc(
        count + 4,
        sizeof(char *)
    );

    if (!environment) {
        return NULL;
    }

    size_t position = 0;

    for (size_t index = 0;
         index < count;
         ++index) {

        if (sb_terminal_environment_matches(
                environ[index],
                "TERM"
            ) ||
            sb_terminal_environment_matches(
                environ[index],
                "COLORTERM"
            ) ||
            sb_terminal_environment_matches(
                environ[index],
                "TERM_PROGRAM"
            )) {
            continue;
        }

        environment[position++] =
            environ[index];
    }

    environment[position++] =
        "TERM=xterm-256color";

    environment[position++] =
        "COLORTERM=truecolor";

    environment[position++] =
        "TERM_PROGRAM=Shoebill";

    environment[position] = NULL;

    return environment;
}

/* ============================================================
 * Child initialization
 * ============================================================ */

static void
sb_terminal_child_failure(
    int error_descriptor,
    int error
)
{
    const uint8_t *bytes =
        (const uint8_t *)&error;

    size_t position = 0;

    while (position < sizeof(error)) {
        ssize_t count = write(
            error_descriptor,
            bytes + position,
            sizeof(error) - position
        );

        if (count < 0 && errno == EINTR) {
            continue;
        }

        if (count <= 0) {
            break;
        }

        position += (size_t)count;
    }

    _exit(127);
}

static void
sb_terminal_child_exec(
    int master,
    int slave,
    int error_read,
    int error_write,
    const char *shell,
    char *const arguments[],
    char *const environment[],
    const char *directory
)
{
    close(master);
    close(error_read);

    if (setsid() < 0) {
        sb_terminal_child_failure(
            error_write,
            errno
        );
    }

    if (ioctl(slave, TIOCSCTTY, 0) < 0) {
        sb_terminal_child_failure(
            error_write,
            errno
        );
    }

    if (dup2(slave, STDIN_FILENO) < 0 ||
        dup2(slave, STDOUT_FILENO) < 0 ||
        dup2(slave, STDERR_FILENO) < 0) {

        sb_terminal_child_failure(
            error_write,
            errno
        );
    }

    if (slave > STDERR_FILENO) {
        close(slave);
    }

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
         index < sizeof(signals) /
                 sizeof(signals[0]);
         ++index) {

        if (sigaction(
                signals[index],
                &action,
                NULL
            ) != 0) {

            sb_terminal_child_failure(
                error_write,
                errno
            );
        }
    }

    sigset_t empty;

    sigemptyset(&empty);

    if (sigprocmask(
            SIG_SETMASK,
            &empty,
            NULL
        ) != 0) {

        sb_terminal_child_failure(
            error_write,
            errno
        );
    }

    if (directory &&
        directory[0] != '\0' &&
        chdir(directory) != 0) {

        sb_terminal_child_failure(
            error_write,
            errno
        );
    }

    execve(
        shell,
        arguments,
        environment
    );

    sb_terminal_child_failure(
        error_write,
        errno
    );
}

/* ============================================================
 * Session creation
 * ============================================================ */

int32_t
shoebill_terminal_session_create_ex(
    const char *shell,
    const char *directory,
    const char *const *arguments,
    uint32_t argument_count,
    uint32_t rows,
    uint32_t columns,
    uint32_t flags
)
{
    const uint32_t allowed_flags =
        SB_TERM_FLAG_LOGIN_SHELL |
        SB_TERM_FLAG_INTERACTIVE |
        SB_TERM_FLAG_UTF8;

    if (rows == 0 ||
        columns == 0 ||
        rows > USHRT_MAX ||
        columns > USHRT_MAX ||
        argument_count >
            SHOEBILL_TERMINAL_MAX_ARGUMENTS ||
        (!arguments && argument_count != 0) ||
        (flags & ~allowed_flags) != 0) {

        return sb_terminal_error(
            SB_TERM_INVALID,
            EINVAL,
            "Invalid terminal configuration"
        );
    }

    if (!sb_terminal_initialized) {
        shoebill_terminal_library_init();
    }

    if (!shell || !shell[0]) {
        shell = sb_terminal_default_shell();
    }

    if (shell[0] != '/') {
        return sb_terminal_error(
            SB_TERM_INVALID,
            EINVAL,
            "Shell path must be absolute"
        );
    }

    ShoebillTerminalSession *session =
        sb_terminal_allocate();

    if (!session) {
        return sb_terminal_error(
            SB_TERM_LIMIT,
            0,
            "Terminal session limit reached"
        );
    }

    int master = -1;
    int slave = -1;

    int error_pipe[2] = {-1, -1};

    char **environment = NULL;
    char **argv = NULL;

    int failure = 0;

    char login_name[
        SHOEBILL_TERMINAL_MAX_PATH
    ];

    if (!sb_terminal_copy_string(
            session->shell,
            sizeof(session->shell),
            shell
        ) ||
        !sb_terminal_copy_string(
            session->directory,
            sizeof(session->directory),
            directory
        )) {

        failure = ENAMETOOLONG;
        goto cleanup;
    }

    session->flags = flags;

    session->size.rows = rows;
    session->size.columns = columns;

    argv = calloc(
        (size_t)argument_count + 3,
        sizeof(char *)
    );

    if (!argv) {
        failure = ENOMEM;
        goto cleanup;
    }

    size_t position = 0;

    if (flags & SB_TERM_FLAG_LOGIN_SHELL) {
        const char *base = strrchr(shell, '/');

        base = base ? base + 1 : shell;

        int length = snprintf(
            login_name,
            sizeof(login_name),
            "-%s",
            base
        );

        if (length < 0 ||
            (size_t)length >= sizeof(login_name)) {

            failure = ENAMETOOLONG;
            goto cleanup;
        }

        argv[position++] = login_name;
    } else {
        argv[position++] = session->shell;
    }

    if (flags & SB_TERM_FLAG_INTERACTIVE) {
        argv[position++] = "-i";
    }

    for (uint32_t index = 0;
         index < argument_count;
         ++index) {

        if (!arguments[index]) {
            failure = EINVAL;
            goto cleanup;
        }

        argv[position++] =
            (char *)arguments[index];
    }

    argv[position] = NULL;

    environment =
        sb_terminal_build_environment();

    if (!environment) {
        failure = ENOMEM;
        goto cleanup;
    }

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
        ) != 0) {

        failure = errno;
        goto cleanup;
    }

    if (sb_terminal_move_descriptor(&master) != 0 ||
        sb_terminal_move_descriptor(&slave) != 0) {

        failure = errno;
        goto cleanup;
    }

    if (sb_terminal_set_nonblocking(
            master,
            true
        ) != 0) {

        failure = errno;
        goto cleanup;
    }

    const char *name = ttyname(slave);

    if (name) {
        sb_terminal_copy_string(
            session->terminal_name,
            sizeof(session->terminal_name),
            name
        );
    }

#if defined(IUTF8)

    if (flags & SB_TERM_FLAG_UTF8) {
        struct termios attributes;

        if (tcgetattr(
                slave,
                &attributes
            ) == 0) {

            attributes.c_iflag |= IUTF8;

            if (tcsetattr(
                    slave,
                    TCSANOW,
                    &attributes
                ) != 0) {

                failure = errno;
                goto cleanup;
            }
        }
    }

#endif

    if (pipe(error_pipe) != 0) {
        failure = errno;
        goto cleanup;
    }

    if (sb_terminal_move_descriptor(
            &error_pipe[0]
        ) != 0 ||
        sb_terminal_move_descriptor(
            &error_pipe[1]
        ) != 0) {

        failure = errno;
        goto cleanup;
    }

    pid_t pid = fork();

    if (pid < 0) {
        failure = errno;
        goto cleanup;
    }

    if (pid == 0) {
        sb_terminal_child_exec(
            master,
            slave,
            error_pipe[0],
            error_pipe[1],
            session->shell,
            argv,
            environment,
            session->directory
        );
    }

    sb_terminal_close_fd(&slave);
    sb_terminal_close_fd(&error_pipe[1]);

    /*
     * Successful execve closes the error pipe
     * because its write descriptor is CLOEXEC.
     */

    int child_error = 0;

    size_t received = 0;

    while (received < sizeof(child_error)) {
        ssize_t count = read(
            error_pipe[0],
            (uint8_t *)&child_error + received,
            sizeof(child_error) - received
        );

        if (count < 0 && errno == EINTR) {
            continue;
        }

        if (count < 0) {
            failure = errno;
            break;
        }

        if (count == 0) {
            break;
        }

        received += (size_t)count;
    }

    if (received != 0 || failure != 0) {
        if (!failure) {
            failure =
                received == sizeof(child_error)
                    ? child_error
                    : EIO;
        }

        kill(pid, SIGKILL);

        while (waitpid(pid, NULL, 0) < 0 &&
               errno == EINTR) {
        }

        goto cleanup;
    }

    session->master_fd = master;
    session->pid = pid;

    session->state = SB_TERM_STATE_RUNNING;

    session->statistics.started_ns =
        sb_terminal_now_ns();

    master = -1;

    sb_terminal_close_fd(&error_pipe[0]);

    free(argv);
    free(environment);

    if (sb_terminal_active_session < 0) {
        sb_terminal_active_session =
            session->id;
    }

    sb_terminal_success();

    return session->id;

cleanup:

    sb_terminal_close_fd(&master);
    sb_terminal_close_fd(&slave);

    sb_terminal_close_fd(&error_pipe[0]);
    sb_terminal_close_fd(&error_pipe[1]);

    free(argv);
    free(environment);

    sb_terminal_release(session);

    return sb_terminal_native_error(
        failure ? failure : EIO
    );
}

int32_t
shoebill_terminal_session_create(
    const char *shell,
    const char *directory,
    uint32_t rows,
    uint32_t columns
)
{
    return shoebill_terminal_session_create_ex(
        shell,
        directory,
        NULL,
        0,
        rows,
        columns,
        SB_TERM_FLAG_INTERACTIVE |
        SB_TERM_FLAG_UTF8
    );
}

int32_t
shoebill_terminal_session_create_default(void)
{
    return shoebill_terminal_session_create(
        NULL,
        NULL,
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS
    );
}

int32_t
shoebill_terminal_session_create_login(
    const char *shell,
    const char *directory
)
{
    return shoebill_terminal_session_create_ex(
        shell,
        directory,
        NULL,
        0,
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS,
        SB_TERM_FLAG_LOGIN_SHELL |
        SB_TERM_FLAG_INTERACTIVE |
        SB_TERM_FLAG_UTF8
    );
}

int32_t
shoebill_terminal_session_create_command(
    const char *shell,
    const char *directory,
    const char *command
)
{
    if (!command) {
        return SB_TERM_INVALID;
    }

    const char *arguments[] = {
        "-c",
        command
    };

    return shoebill_terminal_session_create_ex(
        shell,
        directory,
        arguments,
        2,
        SHOEBILL_TERMINAL_DEFAULT_ROWS,
        SHOEBILL_TERMINAL_DEFAULT_COLUMNS,
        SB_TERM_FLAG_UTF8
    );
}

/* ============================================================
 * Process supervision
 * ============================================================ */

static int32_t
sb_terminal_poll_process(
    ShoebillTerminalSession *session
)
{
    if (!session) {
        return SB_TERM_INVALID;
    }

    if (session->state != SB_TERM_STATE_RUNNING) {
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
        return SB_TERM_STATE_RUNNING;
    }

    if (result < 0) {
        int error = errno;

        if (error == ECHILD) {
            session->state =
                SB_TERM_STATE_FAILED;

            session->pid = -1;

            session->statistics.finished_ns =
                sb_terminal_now_ns();
        }

        return sb_terminal_native_error(error);
    }

    if (WIFEXITED(status)) {
        session->state =
            SB_TERM_STATE_EXITED;

        session->exit_code =
            WEXITSTATUS(status);

    } else if (WIFSIGNALED(status)) {
        session->state =
            SB_TERM_STATE_SIGNALED;

        session->termination_signal =
            WTERMSIG(status);

        session->exit_code =
            128 + session->termination_signal;

    } else {
        return SB_TERM_STATE_RUNNING;
    }

    session->statistics.finished_ns =
        sb_terminal_now_ns();

    /*
     * Keep the PTY open so that the editor can
     * drain any remaining terminal output.
     */

    return session->state;
}

int32_t
shoebill_terminal_session_poll(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    return sb_terminal_poll_process(session);
}

int32_t
shoebill_terminal_poll_all(void)
{
    int32_t changed = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &sb_terminal_sessions[index];

        if (!session->allocated) {
            continue;
        }

        int32_t previous = session->state;

        sb_terminal_poll_process(session);

        if (session->state != previous) {
            ++changed;
        }
    }

    return changed;
}

bool
shoebill_terminal_session_running(int32_t id)
{
    return shoebill_terminal_session_poll(id) ==
           SB_TERM_STATE_RUNNING;
}

bool
shoebill_terminal_session_exited(int32_t id)
{
    int32_t state =
        shoebill_terminal_session_poll(id);

    return state == SB_TERM_STATE_EXITED ||
           state == SB_TERM_STATE_SIGNALED;
}

int32_t
shoebill_terminal_session_exit_code(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return -1;
    }

    sb_terminal_poll_process(session);

    return session->exit_code;
}

int32_t
shoebill_terminal_session_termination_signal(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return -1;
    }

    sb_terminal_poll_process(session);

    return session->termination_signal;
}

uint64_t
shoebill_terminal_session_pid(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session || session->pid <= 0) {
        return 0;
    }

    return (uint64_t)session->pid;
}

/* ============================================================
 * Terminal reading
 *
 * > 0 : bytes read
 *   0 : end of stream
 *  -7 : no data currently available
 * ============================================================ */

int64_t
shoebill_terminal_session_read(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (!destination ||
        capacity == 0 ||
        capacity > SIZE_MAX ||
        capacity > INT64_MAX) {

        return SB_TERM_INVALID;
    }

    if (session->eof) {
        return 0;
    }

    if (session->master_fd < 0) {
        return SB_TERM_CLOSED;
    }

    size_t requested =
        capacity > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)capacity;

    ssize_t count;

    do {
        count = read(
            session->master_fd,
            destination,
            requested
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        int error = errno;

        if (error == EAGAIN ||
            error == EWOULDBLOCK) {

            ++session->statistics.read_would_block;

            return SB_TERM_WOULD_BLOCK;
        }

        /*
         * Linux PTYs commonly return EIO after
         * the final slave descriptor is closed.
         */

        if (error == EIO) {
            session->eof = true;

            sb_terminal_poll_process(session);

            return 0;
        }

        ++session->statistics.read_errors;

        return sb_terminal_native_error(error);
    }

    if (count == 0) {
        session->eof = true;

        sb_terminal_poll_process(session);

        return 0;
    }

    ++session->statistics.read_operations;

    session->statistics.bytes_read =
        sb_terminal_add_counter(
            session->statistics.bytes_read,
            (uint64_t)count
        );

    sb_terminal_success();

    return (int64_t)count;
}

/* ============================================================
 * Terminal writing
 * ============================================================ */

int64_t
shoebill_terminal_session_write(
    int32_t id,
    const uint8_t *source,
    uint64_t length
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if ((!source && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_TERM_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    if (session->master_fd < 0 ||
        session->eof) {

        return SB_TERM_CLOSED;
    }

    size_t requested =
        length > (uint64_t)SSIZE_MAX
            ? (size_t)SSIZE_MAX
            : (size_t)length;

    ssize_t count;

    do {
        count = write(
            session->master_fd,
            source,
            requested
        );

    } while (count < 0 && errno == EINTR);

    if (count < 0) {
        int error = errno;

        if (error == EAGAIN ||
            error == EWOULDBLOCK) {

            ++session->statistics.write_would_block;

            return SB_TERM_WOULD_BLOCK;
        }

        ++session->statistics.write_errors;

        return sb_terminal_native_error(error);
    }

    ++session->statistics.write_operations;

    session->statistics.bytes_written =
        sb_terminal_add_counter(
            session->statistics.bytes_written,
            (uint64_t)count
        );

    sb_terminal_success();

    return (int64_t)count;
}

int64_t
shoebill_terminal_session_write_string(
    int32_t id,
    const char *text
)
{
    if (!text) {
        return SB_TERM_INVALID;
    }

    return shoebill_terminal_session_write(
        id,
        (const uint8_t *)text,
        strlen(text)
    );
}

int64_t
shoebill_terminal_session_write_byte(
    int32_t id,
    uint8_t value
)
{
    return shoebill_terminal_session_write(
        id,
        &value,
        1
    );
}

/* ============================================================
 * Event polling
 * ============================================================ */

int32_t
shoebill_terminal_session_wait_events(
    int32_t id,
    uint32_t events,
    int32_t timeout_ms
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (timeout_ms < -1 ||
        (events & ~(SB_TERM_EVENT_READABLE |
                    SB_TERM_EVENT_WRITABLE)) != 0) {

        return SB_TERM_INVALID;
    }

    if (session->master_fd < 0) {
        return SB_TERM_CLOSED;
    }

    struct pollfd descriptor = {
        .fd = session->master_fd,
        .events = 0,
        .revents = 0
    };

    if (events & SB_TERM_EVENT_READABLE) {
        descriptor.events |= POLLIN;
    }

    if (events & SB_TERM_EVENT_WRITABLE) {
        descriptor.events |= POLLOUT;
    }

    int result = poll(
        &descriptor,
        1,
        timeout_ms
    );

    if (result < 0) {
        return sb_terminal_native_error(errno);
    }

    uint32_t returned = 0;

    if (descriptor.revents & POLLIN) {
        returned |= SB_TERM_EVENT_READABLE;
    }

    if (descriptor.revents & POLLOUT) {
        returned |= SB_TERM_EVENT_WRITABLE;
    }

    if (descriptor.revents & POLLHUP) {
        returned |= SB_TERM_EVENT_HANGUP;
    }

    if (descriptor.revents & (POLLERR | POLLNVAL)) {
        returned |= SB_TERM_EVENT_ERROR;
    }

    int32_t state =
        sb_terminal_poll_process(session);

    if (state == SB_TERM_STATE_EXITED ||
        state == SB_TERM_STATE_SIGNALED) {

        returned |= SB_TERM_EVENT_EXITED;
    }

    return (int32_t)returned;
}

bool
shoebill_terminal_session_readable(int32_t id)
{
    int32_t events =
        shoebill_terminal_session_wait_events(
            id,
            SB_TERM_EVENT_READABLE,
            0
        );

    return events >= 0 &&
           (events & SB_TERM_EVENT_READABLE) != 0;
}

bool
shoebill_terminal_session_writable(int32_t id)
{
    int32_t events =
        shoebill_terminal_session_wait_events(
            id,
            SB_TERM_EVENT_WRITABLE,
            0
        );

    return events >= 0 &&
           (events & SB_TERM_EVENT_WRITABLE) != 0;
}

/* ============================================================
 * Complete writes with timeout
 * ============================================================ */

int32_t
shoebill_terminal_session_write_all(
    int32_t id,
    const uint8_t *source,
    uint64_t length,
    int32_t timeout_ms,
    uint64_t *written
)
{
    if (!written ||
        (!source && length != 0) ||
        length > SIZE_MAX ||
        timeout_ms < -1) {

        return SB_TERM_INVALID;
    }

    *written = 0;

    int64_t started = sb_terminal_now_ns();

    if (started < 0 && timeout_ms >= 0) {
        return SB_TERM_ERROR;
    }

    while (*written < length) {
        int64_t count =
            shoebill_terminal_session_write(
                id,
                source + *written,
                length - *written
            );

        if (count > 0) {
            *written += (uint64_t)count;

            if (*written == length) {
                return SB_TERM_OK;
            }

        } else if (count < 0 &&
                   count != SB_TERM_WOULD_BLOCK) {

            return (int32_t)count;
        }

        int32_t remaining = -1;

        if (timeout_ms >= 0) {
            int64_t now = sb_terminal_now_ns();

            if (now < started) {
                return SB_TERM_ERROR;
            }

            int64_t elapsed =
                (now - started) / 1000000;

            if (elapsed >= timeout_ms) {
                return SB_TERM_TIMEOUT;
            }

            remaining =
                timeout_ms - (int32_t)elapsed;
        }

        int32_t events =
            shoebill_terminal_session_wait_events(
                id,
                SB_TERM_EVENT_WRITABLE,
                remaining
            );

        if (events == SB_TERM_INTERRUPTED) {
            continue;
        }

        if (events < 0) {
            return events;
        }

        if (events == 0) {
            return SB_TERM_TIMEOUT;
        }

        if (events & (SB_TERM_EVENT_HANGUP |
                      SB_TERM_EVENT_ERROR)) {

            return SB_TERM_CLOSED;
        }
    }

    return SB_TERM_OK;
}

/* ============================================================
 * Terminal dimensions
 * ============================================================ */

int32_t
shoebill_terminal_session_resize_ex(
    int32_t id,
    uint32_t rows,
    uint32_t columns,
    uint32_t pixel_width,
    uint32_t pixel_height
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (session->master_fd < 0) {
        return SB_TERM_CLOSED;
    }

    if (rows == 0 ||
        columns == 0 ||
        rows > USHRT_MAX ||
        columns > USHRT_MAX ||
        pixel_width > USHRT_MAX ||
        pixel_height > USHRT_MAX) {

        return SB_TERM_INVALID;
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
        ) != 0) {

        return sb_terminal_native_error(errno);
    }

    session->size.rows = rows;
    session->size.columns = columns;

    session->size.pixel_width = pixel_width;
    session->size.pixel_height = pixel_height;

    ++session->statistics.resize_operations;

    return sb_terminal_success();
}

int32_t
shoebill_terminal_session_resize(
    int32_t id,
    uint32_t rows,
    uint32_t columns
)
{
    return shoebill_terminal_session_resize_ex(
        id,
        rows,
        columns,
        0,
        0
    );
}

int32_t
shoebill_terminal_session_size(
    int32_t id,
    uint32_t *rows,
    uint32_t *columns
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (!rows || !columns) {
        return SB_TERM_INVALID;
    }

    struct winsize size;

    if (ioctl(
            session->master_fd,
            TIOCGWINSZ,
            &size
        ) != 0) {

        return sb_terminal_native_error(errno);
    }

    *rows = size.ws_row;
    *columns = size.ws_col;

    session->size.rows = size.ws_row;
    session->size.columns = size.ws_col;

    session->size.pixel_width =
        size.ws_xpixel;

    session->size.pixel_height =
        size.ws_ypixel;

    return SB_TERM_OK;
}

uint32_t
shoebill_terminal_session_rows(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    return session
        ? session->size.rows
        : 0;
}

uint32_t
shoebill_terminal_session_columns(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    return session
        ? session->size.columns
        : 0;
}

/* ============================================================
 * Terminal attributes
 * ============================================================ */

int32_t
shoebill_terminal_session_set_echo(
    int32_t id,
    bool enabled
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    struct termios attributes;

    if (tcgetattr(
            session->master_fd,
            &attributes
        ) != 0) {

        return sb_terminal_native_error(errno);
    }

    if (enabled) {
        attributes.c_lflag |= ECHO;
    } else {
        attributes.c_lflag &= ~ECHO;
    }

    if (tcsetattr(
            session->master_fd,
            TCSANOW,
            &attributes
        ) != 0) {

        return sb_terminal_native_error(errno);
    }

    return SB_TERM_OK;
}

bool
shoebill_terminal_session_echo_enabled(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return false;
    }

    struct termios attributes;

    if (tcgetattr(
            session->master_fd,
            &attributes
        ) != 0) {

        sb_terminal_native_error(errno);

        return false;
    }

    return (attributes.c_lflag & ECHO) != 0;
}

bool
shoebill_terminal_session_canonical_mode(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return false;
    }

    struct termios attributes;

    if (tcgetattr(
            session->master_fd,
            &attributes
        ) != 0) {

        return false;
    }

    return (attributes.c_lflag & ICANON) != 0;
}

bool
shoebill_terminal_session_signals_enabled(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return false;
    }

    struct termios attributes;

    if (tcgetattr(
            session->master_fd,
            &attributes
        ) != 0) {

        return false;
    }

    return (attributes.c_lflag & ISIG) != 0;
}

/* ============================================================
 * Foreground process group
 * ============================================================ */

int64_t
shoebill_terminal_session_foreground_group(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    pid_t group = tcgetpgrp(
        session->master_fd
    );

    if (group < 0) {
        return sb_terminal_native_error(errno);
    }

    return (int64_t)group;
}

/* ============================================================
 * Signal management
 * ============================================================ */

static int
sb_terminal_translate_signal(
    int32_t identifier
)
{
    switch (identifier) {
        case SB_TERM_SIGNAL_INTERRUPT:
            return SIGINT;

        case SB_TERM_SIGNAL_TERMINATE:
            return SIGTERM;

        case SB_TERM_SIGNAL_KILL:
            return SIGKILL;

        case SB_TERM_SIGNAL_HANGUP:
            return SIGHUP;

        case SB_TERM_SIGNAL_QUIT:
            return SIGQUIT;

        case SB_TERM_SIGNAL_STOP:
            return SIGSTOP;

        case SB_TERM_SIGNAL_CONTINUE:
            return SIGCONT;

        case SB_TERM_SIGNAL_WINDOW_CHANGE:
            return SIGWINCH;

        default:
            return -1;
    }
}

int32_t
shoebill_terminal_session_signal(
    int32_t id,
    int32_t identifier,
    bool foreground
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    int32_t state =
        sb_terminal_poll_process(session);

    if (state < 0) {
        return state;
    }

    if (state != SB_TERM_STATE_RUNNING ||
        session->pid <= 1) {

        return SB_TERM_CLOSED;
    }

    int signal_number =
        sb_terminal_translate_signal(
            identifier
        );

    if (signal_number < 0) {
        return SB_TERM_INVALID;
    }

    pid_t target = session->pid;

    if (foreground) {
        pid_t group = tcgetpgrp(
            session->master_fd
        );

        if (group <= 1) {
            return SB_TERM_NOT_FOUND;
        }

        /*
         * Do not signal Shoebill's own group.
         */

        if (group == getpgrp()) {
            return SB_TERM_PERMISSION;
        }

        target = -group;
    }

    if (kill(target, signal_number) != 0) {
        return sb_terminal_native_error(errno);
    }

    ++session->statistics.signals_sent;

    return SB_TERM_OK;
}

int32_t
shoebill_terminal_session_interrupt(int32_t id)
{
    return shoebill_terminal_session_signal(
        id,
        SB_TERM_SIGNAL_INTERRUPT,
        true
    );
}

int32_t
shoebill_terminal_session_terminate(int32_t id)
{
    return shoebill_terminal_session_signal(
        id,
        SB_TERM_SIGNAL_TERMINATE,
        false
    );
}

int32_t
shoebill_terminal_session_kill(int32_t id)
{
    return shoebill_terminal_session_signal(
        id,
        SB_TERM_SIGNAL_KILL,
        false
    );
}

int32_t
shoebill_terminal_session_suspend(int32_t id)
{
    return shoebill_terminal_session_signal(
        id,
        SB_TERM_SIGNAL_STOP,
        true
    );
}

int32_t
shoebill_terminal_session_resume(int32_t id)
{
    return shoebill_terminal_session_signal(
        id,
        SB_TERM_SIGNAL_CONTINUE,
        true
    );
}

/* ============================================================
 * Terminal keyboard control sequences
 * ============================================================ */

int64_t
shoebill_terminal_session_send_enter(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        '\r'
    );
}

int64_t
shoebill_terminal_session_send_tab(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        '\t'
    );
}

int64_t
shoebill_terminal_session_send_escape(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        27
    );
}

int64_t
shoebill_terminal_session_send_backspace(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        127
    );
}

int64_t
shoebill_terminal_session_send_ctrl_c(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        3
    );
}

int64_t
shoebill_terminal_session_send_ctrl_d(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        4
    );
}

int64_t
shoebill_terminal_session_send_ctrl_z(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        26
    );
}

int64_t
shoebill_terminal_session_send_ctrl_l(int32_t id)
{
    return shoebill_terminal_session_write_byte(
        id,
        12
    );
}

int64_t
shoebill_terminal_session_send_up(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[A"
    );
}

int64_t
shoebill_terminal_session_send_down(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[B"
    );
}

int64_t
shoebill_terminal_session_send_right(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[C"
    );
}

int64_t
shoebill_terminal_session_send_left(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[D"
    );
}

int64_t
shoebill_terminal_session_send_home(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[H"
    );
}

int64_t
shoebill_terminal_session_send_end(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[F"
    );
}

int64_t
shoebill_terminal_session_send_delete(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[3~"
    );
}

int64_t
shoebill_terminal_session_send_page_up(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[5~"
    );
}

int64_t
shoebill_terminal_session_send_page_down(int32_t id)
{
    return shoebill_terminal_session_write_string(
        id,
        "\x1b[6~"
    );
}

/* ============================================================
 * Function keys
 * ============================================================ */

int64_t
shoebill_terminal_session_send_function_key(
    int32_t id,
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

    if (key < 1 || key > 12) {
        return SB_TERM_INVALID;
    }

    return shoebill_terminal_session_write_string(
        id,
        sequences[key - 1]
    );
}

/* ============================================================
 * Control character generation
 * ============================================================ */

int64_t
shoebill_terminal_session_send_control(
    int32_t id,
    uint8_t character
)
{
    if (character >= 'a' &&
        character <= 'z') {

        character -= 'a' - 'A';
    }

    if (character >= '@' &&
        character <= '_') {

        return shoebill_terminal_session_write_byte(
            id,
            character & 0x1f
        );
    }

    if (character == '?') {
        return shoebill_terminal_session_write_byte(
            id,
            127
        );
    }

    return SB_TERM_INVALID;
}

/* ============================================================
 * UTF-8 input
 * ============================================================ */

int64_t
shoebill_terminal_session_send_unicode(
    int32_t id,
    uint32_t codepoint
)
{
    uint8_t bytes[4];
    uint64_t length;

    if (codepoint <= 0x7f) {
        bytes[0] = (uint8_t)codepoint;
        length = 1;

    } else if (codepoint <= 0x7ff) {
        bytes[0] =
            0xc0 | (uint8_t)(codepoint >> 6);

        bytes[1] =
            0x80 | (uint8_t)(codepoint & 0x3f);

        length = 2;

    } else if (codepoint >= 0xd800 &&
               codepoint <= 0xdfff) {

        return SB_TERM_INVALID;

    } else if (codepoint <= 0xffff) {
        bytes[0] =
            0xe0 | (uint8_t)(codepoint >> 12);

        bytes[1] =
            0x80 |
            (uint8_t)((codepoint >> 6) & 0x3f);

        bytes[2] =
            0x80 |
            (uint8_t)(codepoint & 0x3f);

        length = 3;

    } else if (codepoint <= 0x10ffff) {
        bytes[0] =
            0xf0 | (uint8_t)(codepoint >> 18);

        bytes[1] =
            0x80 |
            (uint8_t)((codepoint >> 12) & 0x3f);

        bytes[2] =
            0x80 |
            (uint8_t)((codepoint >> 6) & 0x3f);

        bytes[3] =
            0x80 |
            (uint8_t)(codepoint & 0x3f);

        length = 4;

    } else {
        return SB_TERM_INVALID;
    }

    return shoebill_terminal_session_write(
        id,
        bytes,
        length
    );
}

/* ============================================================
 * Bracketed paste
 * ============================================================ */

int32_t
shoebill_terminal_session_paste(
    int32_t id,
    const uint8_t *source,
    uint64_t length,
    bool bracketed,
    int32_t timeout_ms,
    uint64_t *written
)
{
    if (!written ||
        (!source && length != 0) ||
        length > SIZE_MAX ||
        timeout_ms < -1) {

        return SB_TERM_INVALID;
    }

    *written = 0;

    if (!bracketed) {
        return shoebill_terminal_session_write_all(
            id,
            source,
            length,
            timeout_ms,
            written
        );
    }

    static const uint8_t begin[] = "\x1b[200~";
    static const uint8_t end[] = "\x1b[201~";

    /*
     * Reject embedded bracketed-paste terminators
     * and escape characters in this convenience API.
     */

    if (length != 0 &&
        memchr(source, 27, (size_t)length)) {

        return SB_TERM_INVALID;
    }

    uint64_t marker_written = 0;

    int32_t status =
        shoebill_terminal_session_write_all(
            id,
            begin,
            sizeof(begin) - 1,
            timeout_ms,
            &marker_written
        );

    if (status != SB_TERM_OK) {
        return status;
    }

    status =
        shoebill_terminal_session_write_all(
            id,
            source,
            length,
            timeout_ms,
            written
        );

    int32_t end_status =
        shoebill_terminal_session_write_all(
            id,
            end,
            sizeof(end) - 1,
            timeout_ms,
            &marker_written
        );

    return status != SB_TERM_OK
        ? status
        : end_status;
}

/* ============================================================
 * Session waiting
 * ============================================================ */

int32_t
shoebill_terminal_session_wait(
    int32_t id,
    int32_t timeout_ms
)
{
    if (timeout_ms < -1) {
        return SB_TERM_INVALID;
    }

    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    int64_t started =
        sb_terminal_now_ns();

    if (started < 0 && timeout_ms >= 0) {
        return SB_TERM_ERROR;
    }

    for (;;) {
        int32_t state =
            sb_terminal_poll_process(session);

        if (state < 0) {
            return state;
        }

        if (state != SB_TERM_STATE_RUNNING) {
            return SB_TERM_OK;
        }

        if (timeout_ms >= 0) {
            int64_t now =
                sb_terminal_now_ns();

            if (now < started) {
                return SB_TERM_ERROR;
            }

            if ((now - started) / 1000000 >=
                timeout_ms) {

                return SB_TERM_TIMEOUT;
            }
        }

        sb_terminal_sleep_ms(2);
    }
}

/* ============================================================
 * Session shutdown
 * ============================================================ */

int32_t
shoebill_terminal_session_close_pty(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    sb_terminal_close_fd(
        &session->master_fd
    );

    session->eof = true;

    return SB_TERM_OK;
}

int32_t
shoebill_terminal_session_stop(
    int32_t id,
    int32_t grace_period_ms
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (grace_period_ms < 0) {
        return SB_TERM_INVALID;
    }

    int32_t state =
        sb_terminal_poll_process(session);

    if (state < 0) {
        return state;
    }

    if (state != SB_TERM_STATE_RUNNING) {
        return SB_TERM_OK;
    }

    /*
     * Hang up the current foreground job before
     * closing the controlling pseudo-terminal.
     */

    if (session->master_fd >= 0) {
        shoebill_terminal_session_signal(
            id,
            SB_TERM_SIGNAL_HANGUP,
            true
        );
    }

    shoebill_terminal_session_close_pty(id);

    int32_t status =
        shoebill_terminal_session_signal(
            id,
            SB_TERM_SIGNAL_TERMINATE,
            false
        );

    if (status != SB_TERM_OK &&
        status != SB_TERM_CLOSED &&
        status != SB_TERM_NOT_FOUND) {

        return status;
    }

    status = shoebill_terminal_session_wait(
        id,
        grace_period_ms
    );

    if (status == SB_TERM_OK) {
        return SB_TERM_OK;
    }

    if (status != SB_TERM_TIMEOUT) {
        return status;
    }

    status =
        shoebill_terminal_session_kill(id);

    if (status != SB_TERM_OK &&
        status != SB_TERM_CLOSED &&
        status != SB_TERM_NOT_FOUND) {

        return status;
    }

    return shoebill_terminal_session_wait(
        id,
        5000
    );
}

int32_t
shoebill_terminal_session_destroy(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    int32_t state =
        sb_terminal_poll_process(session);

    if (state < 0 &&
        session->state != SB_TERM_STATE_FAILED) {

        return state;
    }

    if (session->state == SB_TERM_STATE_RUNNING) {
        return SB_TERM_BUSY;
    }

    sb_terminal_release(session);

    return SB_TERM_OK;
}

int32_t
shoebill_terminal_session_close(int32_t id)
{
    int32_t status =
        shoebill_terminal_session_stop(
            id,
            SHOEBILL_TERMINAL_DEFAULT_TIMEOUT
        );

    if (status != SB_TERM_OK) {
        return status;
    }

    return shoebill_terminal_session_destroy(id);
}

int32_t
shoebill_terminal_library_shutdown(void)
{
    int32_t result = SB_TERM_OK;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (!sb_terminal_sessions[index].allocated) {
            continue;
        }

        int32_t status =
            shoebill_terminal_session_close(
                sb_terminal_sessions[index].id
            );

        if (status != SB_TERM_OK) {
            result = status;
        }
    }

    if (result == SB_TERM_OK) {
        sb_terminal_initialized = false;

        sb_terminal_default_session = -1;
        sb_terminal_active_session = -1;
    }

    return result;
}

/* ============================================================
 * Session management
 * ============================================================ */

bool
shoebill_terminal_session_exists(int32_t id)
{
    return sb_terminal_find(id) != NULL;
}

uint32_t
shoebill_terminal_session_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (sb_terminal_sessions[index].allocated) {
            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_terminal_running_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        ShoebillTerminalSession *session =
            &sb_terminal_sessions[index];

        if (session->allocated &&
            sb_terminal_poll_process(session) ==
                SB_TERM_STATE_RUNNING) {

            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_terminal_session_capacity(void)
{
    return SHOEBILL_TERMINAL_MAX_SESSIONS;
}

uint32_t
shoebill_terminal_session_available(void)
{
    return SHOEBILL_TERMINAL_MAX_SESSIONS -
           shoebill_terminal_session_count();
}

int32_t
shoebill_terminal_session_at(uint32_t position)
{
    uint32_t current = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (!sb_terminal_sessions[index].allocated) {
            continue;
        }

        if (current == position) {
            return sb_terminal_sessions[index].id;
        }

        ++current;
    }

    return SB_TERM_NOT_FOUND;
}

int32_t
shoebill_terminal_set_active_session(int32_t id)
{
    if (!sb_terminal_find(id)) {
        return SB_TERM_NOT_FOUND;
    }

    sb_terminal_active_session = id;

    return SB_TERM_OK;
}

int32_t
shoebill_terminal_active_session(void)
{
    return sb_terminal_active_session;
}

int32_t
shoebill_terminal_default_session(void)
{
    return sb_terminal_default_session;
}

int32_t
shoebill_terminal_next_session(void)
{
    uint32_t count =
        shoebill_terminal_session_count();

    if (count == 0) {
        return SB_TERM_NOT_FOUND;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        int32_t id =
            shoebill_terminal_session_at(index);

        if (id == sb_terminal_active_session) {
            sb_terminal_active_session =
                shoebill_terminal_session_at(
                    (index + 1) % count
                );

            return sb_terminal_active_session;
        }
    }

    sb_terminal_active_session =
        shoebill_terminal_session_at(0);

    return sb_terminal_active_session;
}

int32_t
shoebill_terminal_previous_session(void)
{
    uint32_t count =
        shoebill_terminal_session_count();

    if (count == 0) {
        return SB_TERM_NOT_FOUND;
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        int32_t id =
            shoebill_terminal_session_at(index);

        if (id == sb_terminal_active_session) {
            sb_terminal_active_session =
                shoebill_terminal_session_at(
                    (index + count - 1) % count
                );

            return sb_terminal_active_session;
        }
    }

    sb_terminal_active_session =
        shoebill_terminal_session_at(0);

    return sb_terminal_active_session;
}

/* ============================================================
 * Session metadata
 * ============================================================ */

int64_t
shoebill_terminal_session_shell(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    return sb_terminal_copy_output(
        session->shell,
        destination,
        capacity
    );
}

int64_t
shoebill_terminal_session_directory(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    return sb_terminal_copy_output(
        session->directory,
        destination,
        capacity
    );
}

int64_t
shoebill_terminal_session_name(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    return sb_terminal_copy_output(
        session->terminal_name,
        destination,
        capacity
    );
}

bool
shoebill_terminal_session_eof(int32_t id)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    return !session || session->eof;
}

int64_t
shoebill_terminal_session_elapsed_ns(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session ||
        session->statistics.started_ns < 0) {

        return -1;
    }

    int64_t end =
        session->statistics.finished_ns >= 0
            ? session->statistics.finished_ns
            : sb_terminal_now_ns();

    if (end < session->statistics.started_ns) {
        return -1;
    }

    return end -
           session->statistics.started_ns;
}

int64_t
shoebill_terminal_session_elapsed_ms(
    int32_t id
)
{
    int64_t elapsed =
        shoebill_terminal_session_elapsed_ns(id);

    return elapsed >= 0
        ? elapsed / 1000000
        : -1;
}

int32_t
shoebill_terminal_session_information(
    int32_t id,
    ShoebillTerminalInformation *output
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (!output) {
        return SB_TERM_INVALID;
    }

    int32_t state =
        sb_terminal_poll_process(session);

    if (state < 0) {
        return state;
    }

    memset(output, 0, sizeof(*output));

    output->id = session->id;
    output->state = session->state;

    output->pid =
        session->pid > 0
            ? (uint64_t)session->pid
            : 0;

    output->exit_code = session->exit_code;

    output->termination_signal =
        session->termination_signal;

    output->rows = session->size.rows;
    output->columns = session->size.columns;

    output->pixel_width =
        session->size.pixel_width;

    output->pixel_height =
        session->size.pixel_height;

    output->bytes_read =
        session->statistics.bytes_read;

    output->bytes_written =
        session->statistics.bytes_written;

    output->elapsed_ns =
        shoebill_terminal_session_elapsed_ns(id);

    output->running =
        state == SB_TERM_STATE_RUNNING;

    output->eof = session->eof;

    return SB_TERM_OK;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_terminal_session_statistics(
    int32_t id,
    ShoebillTerminalStatistics *output
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    if (!output) {
        return SB_TERM_INVALID;
    }

    *output = session->statistics;

    return SB_TERM_OK;
}

int32_t
shoebill_terminal_session_reset_statistics(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    if (!session) {
        return SB_TERM_NOT_FOUND;
    }

    int64_t started =
        session->statistics.started_ns;

    int64_t finished =
        session->statistics.finished_ns;

    memset(
        &session->statistics,
        0,
        sizeof(session->statistics)
    );

    session->statistics.started_ns = started;
    session->statistics.finished_ns = finished;

    return SB_TERM_OK;
}

uint64_t
shoebill_terminal_session_bytes_read(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    return session
        ? session->statistics.bytes_read
        : 0;
}

uint64_t
shoebill_terminal_session_bytes_written(
    int32_t id
)
{
    ShoebillTerminalSession *session =
        sb_terminal_find(id);

    return session
        ? session->statistics.bytes_written
        : 0;
}

uint64_t
shoebill_terminal_total_bytes_read(void)
{
    uint64_t total = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (sb_terminal_sessions[index].allocated) {
            total = sb_terminal_add_counter(
                total,
                sb_terminal_sessions[index]
                    .statistics.bytes_read
            );
        }
    }

    return total;
}

uint64_t
shoebill_terminal_total_bytes_written(void)
{
    uint64_t total = 0;

    for (size_t index = 0;
         index < SHOEBILL_TERMINAL_MAX_SESSIONS;
         ++index) {

        if (sb_terminal_sessions[index].allocated) {
            total = sb_terminal_add_counter(
                total,
                sb_terminal_sessions[index]
                    .statistics.bytes_written
            );
        }
    }

    return total;
}

/* ============================================================
 * Legacy ABI
 *
 * Preserve the original six exported functions.
 * ============================================================ */

int32_t
shoebill_terminal_init(void)
{
    if (sb_terminal_find(
            sb_terminal_default_session
        )) {

        return -1;
    }

    int32_t id =
        shoebill_terminal_session_create_default();

    if (id < 0) {
        return -1;
    }

    sb_terminal_default_session = id;
    sb_terminal_active_session = id;

    return 0;
}

void
shoebill_terminal_shutdown(void)
{
    if (sb_terminal_default_session > 0) {
        shoebill_terminal_session_close(
            sb_terminal_default_session
        );
    }
}

int32_t
shoebill_terminal_write(
    const uint8_t *data,
    int32_t length
)
{
    if (!data || length <= 0) {
        return -1;
    }

    int64_t result =
        shoebill_terminal_session_write(
            sb_terminal_default_session,
            data,
            (uint64_t)length
        );

    if (result == SB_TERM_WOULD_BLOCK) {
        return 0;
    }

    return result < 0
        ? -1
        : (int32_t)result;
}

int32_t
shoebill_terminal_read(
    uint8_t *buffer,
    int32_t capacity
)
{
    if (!buffer || capacity <= 0) {
        return -1;
    }

    int64_t result =
        shoebill_terminal_session_read(
            sb_terminal_default_session,
            buffer,
            (uint64_t)capacity
        );

    if (result == SB_TERM_WOULD_BLOCK) {
        return 0;
    }

    return result < 0
        ? -1
        : (int32_t)result;
}

int32_t
shoebill_terminal_resize(
    int32_t rows,
    int32_t columns
)
{
    if (rows <= 0 || columns <= 0) {
        return -1;
    }

    int32_t result =
        shoebill_terminal_session_resize(
            sb_terminal_default_session,
            (uint32_t)rows,
            (uint32_t)columns
        );

    return result == SB_TERM_OK
        ? 0
        : -1;
}

bool
shoebill_terminal_running(void)
{
    return shoebill_terminal_session_running(
        sb_terminal_default_session
    );
}

/* ============================================================
 * Active session convenience API
 * ============================================================ */

int64_t
shoebill_terminal_active_read(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_terminal_session_read(
        sb_terminal_active_session,
        destination,
        capacity
    );
}

int64_t
shoebill_terminal_active_write(
    const uint8_t *source,
    uint64_t length
)
{
    return shoebill_terminal_session_write(
        sb_terminal_active_session,
        source,
        length
    );
}

int32_t
shoebill_terminal_active_resize(
    uint32_t rows,
    uint32_t columns
)
{
    return shoebill_terminal_session_resize(
        sb_terminal_active_session,
        rows,
        columns
    );
}

bool
shoebill_terminal_active_running(void)
{
    return shoebill_terminal_session_running(
        sb_terminal_active_session
    );
}

int32_t
shoebill_terminal_active_close(void)
{
    return shoebill_terminal_session_close(
        sb_terminal_active_session
    );
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_terminal_status_name(int32_t status)
{
    switch (status) {
        case SB_TERM_OK:
            return "OK";

        case SB_TERM_EOF:
            return "EOF";

        case SB_TERM_ERROR:
            return "ERROR";

        case SB_TERM_INVALID:
            return "INVALID";

        case SB_TERM_NO_MEMORY:
            return "NO_MEMORY";

        case SB_TERM_NOT_FOUND:
            return "NOT_FOUND";

        case SB_TERM_BUSY:
            return "BUSY";

        case SB_TERM_TIMEOUT:
            return "TIMEOUT";

        case SB_TERM_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SB_TERM_CLOSED:
            return "CLOSED";

        case SB_TERM_LIMIT:
            return "LIMIT";

        case SB_TERM_PERMISSION:
            return "PERMISSION";

        case SB_TERM_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_TERM_OVERFLOW:
            return "OVERFLOW";

        case SB_TERM_INTERRUPTED:
            return "INTERRUPTED";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_terminal_state_name(int32_t state)
{
    switch (state) {
        case SB_TERM_STATE_FREE:
            return "free";

        case SB_TERM_STATE_CREATED:
            return "created";

        case SB_TERM_STATE_RUNNING:
            return "running";

        case SB_TERM_STATE_EXITED:
            return "exited";

        case SB_TERM_STATE_SIGNALED:
            return "signaled";

        case SB_TERM_STATE_FAILED:
            return "failed";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Platform capabilities
 * ============================================================ */

const char *
shoebill_terminal_backend(void)
{
#if defined(__APPLE__)
    return "macOS POSIX PTY";
#elif defined(__linux__)
    return "Linux POSIX PTY";
#elif defined(__FreeBSD__)
    return "FreeBSD POSIX PTY";
#else
    return "POSIX PTY";
#endif
}

bool
shoebill_terminal_supports_pty(void)
{
    return true;
}

bool
shoebill_terminal_supports_multiple_sessions(void)
{
    return true;
}

bool
shoebill_terminal_supports_nonblocking(void)
{
    return true;
}

bool
shoebill_terminal_supports_resize(void)
{
    return true;
}

bool
shoebill_terminal_supports_signals(void)
{
    return true;
}

bool
shoebill_terminal_supports_utf8_input(void)
{
    return true;
}

bool
shoebill_terminal_supports_utf8_line_discipline(void)
{
#if defined(IUTF8)
    return true;
#else
    return false;
#endif
}

/* ============================================================
 * ABI discovery
 * ============================================================ */

uint32_t
shoebill_terminal_abi_version(void)
{
    return SHOEBILL_TERMINAL_ABI_VERSION;
}

uint64_t
shoebill_terminal_information_size(void)
{
    return sizeof(ShoebillTerminalInformation);
}

uint64_t
shoebill_terminal_statistics_size(void)
{
    return sizeof(ShoebillTerminalStatistics);
}

uint64_t
shoebill_terminal_dimensions_size(void)
{
    return sizeof(ShoebillTerminalSize);
}

uint32_t
shoebill_terminal_max_sessions(void)
{
    return SHOEBILL_TERMINAL_MAX_SESSIONS;
}

uint32_t
shoebill_terminal_default_rows(void)
{
    return SHOEBILL_TERMINAL_DEFAULT_ROWS;
}

uint32_t
shoebill_terminal_default_columns(void)
{
    return SHOEBILL_TERMINAL_DEFAULT_COLUMNS;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_terminal_test_shell(void)
{
    const char *shell =
        sb_terminal_default_shell();

    return shell &&
           shell[0] == '/' &&
           access(shell, X_OK) == 0;
}

static bool
sb_terminal_test_clock(void)
{
    int64_t first =
        sb_terminal_now_ns();

    sb_terminal_sleep_ms(2);

    int64_t second =
        sb_terminal_now_ns();

    return first >= 0 &&
           second >= first;
}

static bool
sb_terminal_test_status(void)
{
    return strcmp(
        shoebill_terminal_status_name(
            SB_TERM_OK
        ),
        "OK"
    ) == 0;
}

static bool
sb_terminal_test_state(void)
{
    return strcmp(
        shoebill_terminal_state_name(
            SB_TERM_STATE_RUNNING
        ),
        "running"
    ) == 0;
}

static bool
sb_terminal_test_invalid_session(void)
{
    return !shoebill_terminal_session_exists(-1);
}

static bool
sb_terminal_test_capacity(void)
{
    return shoebill_terminal_session_capacity() ==
           SHOEBILL_TERMINAL_MAX_SESSIONS;
}

static bool
sb_terminal_test_counter(void)
{
    return sb_terminal_add_counter(
               10,
               20
           ) == 30 &&
           sb_terminal_add_counter(
               UINT64_MAX,
               1
           ) == UINT64_MAX;
}

static bool
sb_terminal_test_invalid_dimensions(void)
{
    return shoebill_terminal_session_create(
        "/bin/sh",
        NULL,
        0,
        80
    ) == SB_TERM_INVALID;
}

static bool
sb_terminal_test_invalid_shell(void)
{
    return shoebill_terminal_session_create(
        "relative-shell",
        NULL,
        24,
        80
    ) == SB_TERM_INVALID;
}

static bool
sb_terminal_test_copy_string(void)
{
    char buffer[16];

    return sb_terminal_copy_string(
               buffer,
               sizeof(buffer),
               "Shoebill"
           ) &&
           strcmp(buffer, "Shoebill") == 0 &&
           !sb_terminal_copy_string(
               buffer,
               2,
               "Shoebill"
           );
}

/* ============================================================
 * Integration tests
 * ============================================================ */

static bool
sb_terminal_test_exec_failure(void)
{
    int32_t id =
        shoebill_terminal_session_create(
            "/nonexistent/shoebill-shell",
            NULL,
            24,
            80
        );

    if (id > 0) {
        shoebill_terminal_session_close(id);
        return false;
    }

    return id == SB_TERM_NOT_FOUND;
}

static bool
sb_terminal_test_directory_failure(void)
{
    int32_t id =
        shoebill_terminal_session_create(
            "/bin/sh",
            "/nonexistent/shoebill-directory",
            24,
            80
        );

    if (id > 0) {
        shoebill_terminal_session_close(id);
        return false;
    }

    return id == SB_TERM_NOT_FOUND;
}

static bool
sb_terminal_test_command(void)
{
    int32_t id =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "printf Shoebill"
        );

    if (id < 0) {
        return false;
    }

    uint8_t output[256];

    size_t length = 0;

    int64_t started =
        sb_terminal_now_ns();

    bool found = false;

    while (length < sizeof(output) - 1) {
        int64_t count =
            shoebill_terminal_session_read(
                id,
                output + length,
                sizeof(output) - length - 1
            );

        if (count > 0) {
            length += (size_t)count;

            output[length] = '\0';

            if (strstr(
                    (const char *)output,
                    "Shoebill"
                )) {

                found = true;
                break;
            }

        } else if (count == 0) {
            break;

        } else if (count != SB_TERM_WOULD_BLOCK) {
            break;
        }

        int64_t now =
            sb_terminal_now_ns();

        if (started < 0 ||
            now < started ||
            now - started >= INT64_C(5000000000)) {

            break;
        }

        sb_terminal_sleep_ms(2);
    }

    bool closed =
        shoebill_terminal_session_close(id) ==
        SB_TERM_OK;

    return found && closed;
}

static bool
sb_terminal_test_exit_code(void)
{
    int32_t id =
        shoebill_terminal_session_create_command(
            "/bin/sh",
            NULL,
            "exit 7"
        );

    if (id < 0) {
        return false;
    }

    bool result =
        shoebill_terminal_session_wait(
            id,
            5000
        ) == SB_TERM_OK &&
        shoebill_terminal_session_exit_code(id) == 7;

    return shoebill_terminal_session_close(id) ==
               SB_TERM_OK &&
           result;
}

static bool
sb_terminal_test_resize(void)
{
    int32_t id =
        shoebill_terminal_session_create(
            "/bin/sh",
            NULL,
            24,
            80
        );

    if (id < 0) {
        return false;
    }

    uint32_t rows = 0;
    uint32_t columns = 0;

    bool result =
        shoebill_terminal_session_resize(
            id,
            40,
            120
        ) == SB_TERM_OK &&
        shoebill_terminal_session_size(
            id,
            &rows,
            &columns
        ) == SB_TERM_OK &&
        rows == 40 &&
        columns == 120;

    return shoebill_terminal_session_close(id) ==
               SB_TERM_OK &&
           result;
}

static bool
sb_terminal_test_multiple_sessions(void)
{
    int32_t first =
        shoebill_terminal_session_create_default();

    if (first < 0) {
        return false;
    }

    int32_t second =
        shoebill_terminal_session_create_default();

    if (second < 0) {
        shoebill_terminal_session_close(first);
        return false;
    }

    bool result =
        first != second &&
        shoebill_terminal_session_exists(first) &&
        shoebill_terminal_session_exists(second);

    int32_t first_status =
        shoebill_terminal_session_close(first);

    int32_t second_status =
        shoebill_terminal_session_close(second);

    return result &&
           first_status == SB_TERM_OK &&
           second_status == SB_TERM_OK;
}

static bool
sb_terminal_test_information(void)
{
    int32_t id =
        shoebill_terminal_session_create_default();

    if (id < 0) {
        return false;
    }

    ShoebillTerminalInformation information;

    bool result =
        shoebill_terminal_session_information(
            id,
            &information
        ) == SB_TERM_OK &&
        information.id == id &&
        information.pid > 0 &&
        information.rows == 24 &&
        information.columns == 80;

    return shoebill_terminal_session_close(id) ==
               SB_TERM_OK &&
           result;
}

/* ============================================================
 * Test runner
 * ============================================================ */

static bool (*const sb_terminal_tests[])(void) = {
    sb_terminal_test_shell,
    sb_terminal_test_clock,
    sb_terminal_test_status,
    sb_terminal_test_state,
    sb_terminal_test_invalid_session,
    sb_terminal_test_capacity,
    sb_terminal_test_counter,
    sb_terminal_test_invalid_dimensions,
    sb_terminal_test_invalid_shell,
    sb_terminal_test_copy_string,
    sb_terminal_test_exec_failure,
    sb_terminal_test_directory_failure,
    sb_terminal_test_command,
    sb_terminal_test_exit_code,
    sb_terminal_test_resize,
    sb_terminal_test_multiple_sessions,
    sb_terminal_test_information
};

uint32_t
shoebill_terminal_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_terminal_tests) /
        sizeof(sb_terminal_tests[0])
    );
}

int32_t
shoebill_terminal_self_test(void)
{
    int32_t failures = 0;

    if (shoebill_terminal_session_count() != 0) {
        return SB_TERM_BUSY;
    }

    shoebill_terminal_library_init();

    for (size_t index = 0;
         index < sizeof(sb_terminal_tests) /
                 sizeof(sb_terminal_tests[0]);
         ++index) {

        if (!sb_terminal_tests[index]()) {
            ++failures;
        }
    }

    if (shoebill_terminal_library_shutdown() !=
        SB_TERM_OK) {

        ++failures;
    }

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_TERMINAL_TEST_MAIN)

int main(void)
{
    printf(
        "Shoebill Terminal Bridge\n"
        "Backend: %s\n"
        "ABI: %u\n"
        "Maximum sessions: %u\n"
        "Default dimensions: %ux%u\n"
        "Tests: %u\n",
        shoebill_terminal_backend(),
        shoebill_terminal_abi_version(),
        shoebill_terminal_max_sessions(),
        shoebill_terminal_default_columns(),
        shoebill_terminal_default_rows(),
        shoebill_terminal_self_test_count()
    );

    int32_t failures =
        shoebill_terminal_self_test();

    printf(
        "Failures: %d\n",
        failures
    );

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
