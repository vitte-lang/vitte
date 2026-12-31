// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * FreeBSD Desktop Integration Backend
 *
 * Language: C17
 * Platform: FreeBSD
 * Architectures: AMD64 / AArch64 / i386
 * ABI version: 1
 *
 * Dependencies:
 *   FreeBSD libc
 *   POSIX
 *   XDG desktop utilities (optional)
 */

#if !defined(__FreeBSD__)
#error "This backend requires FreeBSD"
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <pwd.h>
#include <spawn.h>
#include <signal.h>
#include <time.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/sysctl.h>
#include <sys/param.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DESKTOP_ABI_VERSION 1
#define SB_DESKTOP_MAX_PATH 4096
#define SB_DESKTOP_MAX_ERROR 1024
#define SB_DESKTOP_MAX_NAME 256
#define SB_DESKTOP_MAX_COMMAND 128
#define SB_DESKTOP_MAX_CHILDREN 128
#define SB_DESKTOP_MAX_URI 16384
#define SB_DESKTOP_MAX_NOTIFICATION 8192

#ifndef SHOEBILL_VERSION
#define SHOEBILL_VERSION "1.0"
#endif

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_DESKTOP_OK = 0,
    SB_DESKTOP_ERROR = -1,
    SB_DESKTOP_INVALID = -2,
    SB_DESKTOP_NOT_FOUND = -3,
    SB_DESKTOP_PERMISSION = -4,
    SB_DESKTOP_NO_MEMORY = -5,
    SB_DESKTOP_UNSUPPORTED = -6,
    SB_DESKTOP_NOT_READY = -7,
    SB_DESKTOP_OVERFLOW = -8,
    SB_DESKTOP_BUSY = -9,
    SB_DESKTOP_BUFFER_SMALL = -10,
    SB_DESKTOP_TIMEOUT = -11
};

/* ============================================================
 * Desktop environments
 * ============================================================ */

enum {
    SB_DESKTOP_UNKNOWN = 0,
    SB_DESKTOP_KDE = 1,
    SB_DESKTOP_GNOME = 2,
    SB_DESKTOP_XFCE = 3,
    SB_DESKTOP_MATE = 4,
    SB_DESKTOP_LXQT = 5,
    SB_DESKTOP_LXDE = 6,
    SB_DESKTOP_CINNAMON = 7,
    SB_DESKTOP_BUDGIE = 8,
    SB_DESKTOP_ENLIGHTENMENT = 9,
    SB_DESKTOP_SWAY = 10,
    SB_DESKTOP_I3 = 11,
    SB_DESKTOP_OPENBOX = 12,
    SB_DESKTOP_FLUXBOX = 13,
    SB_DESKTOP_HYPRLAND = 14,
    SB_DESKTOP_WAYFIRE = 15,
    SB_DESKTOP_LABWC = 16,
    SB_DESKTOP_RIVER = 17
};

/* ============================================================
 * Display servers
 * ============================================================ */

enum {
    SB_DISPLAY_UNKNOWN = 0,
    SB_DISPLAY_X11 = 1,
    SB_DISPLAY_WAYLAND = 2,
    SB_DISPLAY_HEADLESS = 3
};

/* ============================================================
 * Theme preferences
 * ============================================================ */

enum {
    SB_THEME_UNKNOWN = 0,
    SB_THEME_LIGHT = 1,
    SB_THEME_DARK = 2,
    SB_THEME_SYSTEM = 3
};

/* ============================================================
 * Notification urgency
 * ============================================================ */

enum {
    SB_NOTIFICATION_LOW = 0,
    SB_NOTIFICATION_NORMAL = 1,
    SB_NOTIFICATION_CRITICAL = 2
};

/* ============================================================
 * Directory identifiers
 * ============================================================ */

enum {
    SB_DIRECTORY_HOME = 0,
    SB_DIRECTORY_CONFIG = 1,
    SB_DIRECTORY_DATA = 2,
    SB_DIRECTORY_CACHE = 3,
    SB_DIRECTORY_STATE = 4,
    SB_DIRECTORY_RUNTIME = 5,
    SB_DIRECTORY_DESKTOP = 6,
    SB_DIRECTORY_DOCUMENTS = 7,
    SB_DIRECTORY_DOWNLOADS = 8,
    SB_DIRECTORY_MUSIC = 9,
    SB_DIRECTORY_PICTURES = 10,
    SB_DIRECTORY_VIDEOS = 11,
    SB_DIRECTORY_PUBLIC = 12,
    SB_DIRECTORY_TEMPLATES = 13,
    SB_DIRECTORY_TEMPORARY = 14,
    SB_DIRECTORY_APPLICATIONS = 15,
    SB_DIRECTORY_ICONS = 16,
    SB_DIRECTORY_LOGS = 17,
    SB_DIRECTORY_EXTENSIONS = 18,
    SB_DIRECTORY_AUTOSTART = 19,
    SB_DIRECTORY_COUNT = 20
};

/* ============================================================
 * Desktop capabilities
 * ============================================================ */

enum {
    SB_CAP_OPEN_FILE       = 1U << 0,
    SB_CAP_OPEN_URL        = 1U << 1,
    SB_CAP_FILE_MANAGER    = 1U << 2,
    SB_CAP_NOTIFICATIONS   = 1U << 3,
    SB_CAP_CLIPBOARD       = 1U << 4,
    SB_CAP_X11             = 1U << 5,
    SB_CAP_WAYLAND         = 1U << 6,
    SB_CAP_DBUS            = 1U << 7,
    SB_CAP_PORTALS         = 1U << 8,
    SB_CAP_TERMINAL        = 1U << 9,
    SB_CAP_MIME            = 1U << 10,
    SB_CAP_DESKTOP_ENTRY   = 1U << 11,
    SB_CAP_AUTOSTART       = 1U << 12
};

/* ============================================================
 * Desktop information
 * ============================================================ */

typedef struct {
    int32_t environment;
    int32_t display_server;
    int32_t theme;

    uint32_t capabilities;

    uint32_t user_id;
    uint32_t group_id;

    bool graphical;
    bool remote_session;
    bool dbus_available;
    bool portal_available;

    char environment_name[SB_DESKTOP_MAX_NAME];
    char session_name[SB_DESKTOP_MAX_NAME];
    char display_name[SB_DESKTOP_MAX_NAME];
    char hostname[SB_DESKTOP_MAX_NAME];
    char username[SB_DESKTOP_MAX_NAME];
    char locale[SB_DESKTOP_MAX_NAME];
    char shell[SB_DESKTOP_MAX_PATH];
} ShoebillFreeBSDDesktopInformation;

/* ============================================================
 * Child process tracking
 * ============================================================ */

typedef struct {
    pid_t pid;
    bool occupied;

    int64_t started_ns;

    char executable[SB_DESKTOP_MAX_PATH];
} ShoebillDesktopChild;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct {
    uint64_t commands_started;
    uint64_t commands_completed;
    uint64_t commands_failed;

    uint64_t files_opened;
    uint64_t urls_opened;
    uint64_t directories_opened;
    uint64_t terminals_opened;
    uint64_t notifications_sent;

    uint64_t directory_queries;
    uint64_t executable_queries;
    uint64_t refresh_count;
    uint64_t errors;

    int64_t initialized_ns;
} ShoebillFreeBSDDesktopStatistics;

/* ============================================================
 * Desktop context
 * ============================================================ */

typedef struct {
    bool initialized;

    ShoebillFreeBSDDesktopInformation information;
    ShoebillFreeBSDDesktopStatistics statistics;

    char directories[SB_DIRECTORY_COUNT]
                    [SB_DESKTOP_MAX_PATH];

    ShoebillDesktopChild
        children[SB_DESKTOP_MAX_CHILDREN];

    char opener[SB_DESKTOP_MAX_PATH];
    char notifier[SB_DESKTOP_MAX_PATH];
    char terminal[SB_DESKTOP_MAX_PATH];
    char file_manager[SB_DESKTOP_MAX_PATH];
    char mime_tool[SB_DESKTOP_MAX_PATH];

    char clipboard_reader[SB_DESKTOP_MAX_PATH];
    char clipboard_writer[SB_DESKTOP_MAX_PATH];

} ShoebillFreeBSDDesktopContext;

static ShoebillFreeBSDDesktopContext sb_desktop;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char
    sb_last_error[SB_DESKTOP_MAX_ERROR];

/* ============================================================
 * Time
 * ============================================================ */

static int64_t
sb_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) < 0) {
        return 0;
    }

    return (int64_t)value.tv_sec *
           INT64_C(1000000000) +
           value.tv_nsec;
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

    if (status < 0) {
        ++sb_desktop.statistics.errors;
    }

    return status;
}

static int32_t
sb_success(void)
{
    return sb_error(SB_DESKTOP_OK, 0, "");
}

static int32_t
sb_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_DESKTOP_INVALID;
            break;

        case ENOENT:
        case ESRCH:
            status = SB_DESKTOP_NOT_FOUND;
            break;

        case EACCES:
        case EPERM:
            status = SB_DESKTOP_PERMISSION;
            break;

        case ENOMEM:
            status = SB_DESKTOP_NO_MEMORY;
            break;

        case EBUSY:
            status = SB_DESKTOP_BUSY;
            break;

        case ENAMETOOLONG:
        case EOVERFLOW:
            status = SB_DESKTOP_OVERFLOW;
            break;

        case ENOSYS:
        case ENOTSUP:
            status = SB_DESKTOP_UNSUPPORTED;
            break;

        case ETIMEDOUT:
            status = SB_DESKTOP_TIMEOUT;
            break;

        default:
            status = SB_DESKTOP_ERROR;
            break;
    }

    return sb_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_freebsd_desktop_last_status(void)
{
    return sb_last_status;
}

int32_t
shoebill_freebsd_desktop_last_errno(void)
{
    return sb_last_errno;
}

const char *
shoebill_freebsd_desktop_last_error(void)
{
    return sb_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_string_valid(const char *value)
{
    return value && value[0] != '\0';
}

static bool
sb_copy(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (!destination || !source || capacity == 0) {
        return false;
    }

    size_t length = strlen(source);

    if (length >= capacity) {
        destination[0] = '\0';
        return false;
    }

    memcpy(destination, source, length + 1);

    return true;
}

static int64_t
sb_copy_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_DESKTOP_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_DESKTOP_BUFFER_SMALL;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

static bool
sb_contains_ignore_case(
    const char *text,
    const char *pattern
)
{
    if (!text || !pattern) {
        return false;
    }

    size_t length = strlen(pattern);

    if (length == 0) {
        return true;
    }

    for (; *text; ++text) {
        if (strncasecmp(text, pattern, length) == 0) {
            return true;
        }
    }

    return false;
}

int64_t
shoebill_freebsd_desktop_copy_last_error(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_output(
        sb_last_error,
        output,
        capacity
    );
}

/* ============================================================
 * Path utilities
 * ============================================================ */

static bool
sb_absolute_path(const char *path)
{
    return path && path[0] == '/';
}

static bool
sb_path_join(
    char *output,
    size_t capacity,
    const char *left,
    const char *right
)
{
    if (!output ||
        !sb_string_valid(left) ||
        !sb_string_valid(right)) {

        return false;
    }

    size_t length = strlen(left);

    while (*right == '/') {
        ++right;
    }

    int result = snprintf(
        output,
        capacity,
        "%s%s%s",
        left,
        left[length - 1] == '/' ? "" : "/",
        right
    );

    return result >= 0 &&
           (size_t)result < capacity;
}

static bool
sb_file_exists(const char *path)
{
    struct stat information;

    return sb_string_valid(path) &&
           stat(path, &information) == 0;
}

static bool
sb_directory_exists(const char *path)
{
    struct stat information;

    return sb_string_valid(path) &&
           stat(path, &information) == 0 &&
           S_ISDIR(information.st_mode);
}

static bool
sb_executable_exists(const char *path)
{
    struct stat information;

    return sb_string_valid(path) &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;
}

static int32_t
sb_mkdir_recursive(const char *path, mode_t mode)
{
    if (!sb_absolute_path(path)) {
        return SB_DESKTOP_INVALID;
    }

    char buffer[SB_DESKTOP_MAX_PATH];

    if (!sb_copy(buffer, sizeof(buffer), path)) {
        return SB_DESKTOP_OVERFLOW;
    }

    for (char *cursor = buffer + 1;
         *cursor;
         ++cursor) {

        if (*cursor != '/') {
            continue;
        }

        *cursor = '\0';

        if (mkdir(buffer, mode) < 0 &&
            errno != EEXIST) {

            return sb_native_error(errno);
        }

        if (!sb_directory_exists(buffer)) {
            return SB_DESKTOP_INVALID;
        }

        *cursor = '/';
    }

    if (mkdir(buffer, mode) < 0 &&
        errno != EEXIST) {

        return sb_native_error(errno);
    }

    return sb_directory_exists(buffer)
        ? SB_DESKTOP_OK
        : SB_DESKTOP_INVALID;
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static bool
sb_find_executable(
    const char *name,
    char *output,
    size_t capacity
)
{
    ++sb_desktop.statistics.executable_queries;

    if (!sb_string_valid(name) || !output) {
        return false;
    }

    output[0] = '\0';

    if (strchr(name, '/')) {
        return sb_absolute_path(name) &&
               sb_executable_exists(name) &&
               sb_copy(output, capacity, name);
    }

    const char *path = getenv("PATH");

    if (!path) {
        path =
            "/usr/local/bin:"
            "/usr/bin:"
            "/bin:"
            "/usr/local/sbin:"
            "/usr/sbin:"
            "/sbin";
    }

    const char *cursor = path;

    while (*cursor) {
        const char *end = strchr(cursor, ':');

        size_t length = end
            ? (size_t)(end - cursor)
            : strlen(cursor);

        /*
         * Ignore empty and relative PATH entries.
         */

        if (length > 0 &&
            length < SB_DESKTOP_MAX_PATH &&
            cursor[0] == '/') {

            char directory[SB_DESKTOP_MAX_PATH];
            char candidate[SB_DESKTOP_MAX_PATH];

            memcpy(directory, cursor, length);
            directory[length] = '\0';

            if (sb_path_join(
                    candidate,
                    sizeof(candidate),
                    directory,
                    name
                ) &&
                sb_executable_exists(candidate)) {

                return sb_copy(
                    output,
                    capacity,
                    candidate
                );
            }
        }

        if (!end) {
            break;
        }

        cursor = end + 1;
    }

    return false;
}

static bool
sb_find_first(
    const char *const candidates[],
    char *output,
    size_t capacity
)
{
    output[0] = '\0';

    for (size_t i = 0; candidates[i]; ++i) {
        if (sb_find_executable(
                candidates[i],
                output,
                capacity
            )) {

            return true;
        }
    }

    return false;
}

bool
shoebill_freebsd_desktop_has_command(
    const char *name
)
{
    char path[SB_DESKTOP_MAX_PATH];

    return sb_find_executable(
        name,
        path,
        sizeof(path)
    );
}

int64_t
shoebill_freebsd_desktop_find_command(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_find_executable(
            name,
            path,
            sizeof(path)
        )) {

        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_output(path, output, capacity);
}

/* ============================================================
 * Environment detection
 * ============================================================ */

static int32_t
sb_detect_environment(const char *name)
{
    if (!name) {
        return SB_DESKTOP_UNKNOWN;
    }

    if (sb_contains_ignore_case(name, "hyprland"))
        return SB_DESKTOP_HYPRLAND;

    if (sb_contains_ignore_case(name, "wayfire"))
        return SB_DESKTOP_WAYFIRE;

    if (sb_contains_ignore_case(name, "labwc"))
        return SB_DESKTOP_LABWC;

    if (sb_contains_ignore_case(name, "river"))
        return SB_DESKTOP_RIVER;

    if (sb_contains_ignore_case(name, "cinnamon"))
        return SB_DESKTOP_CINNAMON;

    if (sb_contains_ignore_case(name, "budgie"))
        return SB_DESKTOP_BUDGIE;

    if (sb_contains_ignore_case(name, "kde") ||
        sb_contains_ignore_case(name, "plasma"))
        return SB_DESKTOP_KDE;

    if (sb_contains_ignore_case(name, "gnome"))
        return SB_DESKTOP_GNOME;

    if (sb_contains_ignore_case(name, "xfce"))
        return SB_DESKTOP_XFCE;

    if (sb_contains_ignore_case(name, "mate"))
        return SB_DESKTOP_MATE;

    if (sb_contains_ignore_case(name, "lxqt"))
        return SB_DESKTOP_LXQT;

    if (sb_contains_ignore_case(name, "lxde"))
        return SB_DESKTOP_LXDE;

    if (sb_contains_ignore_case(name, "enlightenment"))
        return SB_DESKTOP_ENLIGHTENMENT;

    if (sb_contains_ignore_case(name, "sway"))
        return SB_DESKTOP_SWAY;

    if (sb_contains_ignore_case(name, "openbox"))
        return SB_DESKTOP_OPENBOX;

    if (sb_contains_ignore_case(name, "fluxbox"))
        return SB_DESKTOP_FLUXBOX;

    if (strcasecmp(name, "i3") == 0)
        return SB_DESKTOP_I3;

    return SB_DESKTOP_UNKNOWN;
}

const char *
shoebill_freebsd_desktop_environment_name(
    int32_t environment
)
{
    switch (environment) {
        case SB_DESKTOP_KDE:
            return "KDE Plasma";

        case SB_DESKTOP_GNOME:
            return "GNOME";

        case SB_DESKTOP_XFCE:
            return "XFCE";

        case SB_DESKTOP_MATE:
            return "MATE";

        case SB_DESKTOP_LXQT:
            return "LXQt";

        case SB_DESKTOP_LXDE:
            return "LXDE";

        case SB_DESKTOP_CINNAMON:
            return "Cinnamon";

        case SB_DESKTOP_BUDGIE:
            return "Budgie";

        case SB_DESKTOP_ENLIGHTENMENT:
            return "Enlightenment";

        case SB_DESKTOP_SWAY:
            return "Sway";

        case SB_DESKTOP_I3:
            return "i3";

        case SB_DESKTOP_OPENBOX:
            return "Openbox";

        case SB_DESKTOP_FLUXBOX:
            return "Fluxbox";

        case SB_DESKTOP_HYPRLAND:
            return "Hyprland";

        case SB_DESKTOP_WAYFIRE:
            return "Wayfire";

        case SB_DESKTOP_LABWC:
            return "Labwc";

        case SB_DESKTOP_RIVER:
            return "River";

        default:
            return "Unknown";
    }
}

static int32_t
sb_detect_display_server(void)
{
    const char *session = getenv("XDG_SESSION_TYPE");
    const char *wayland = getenv("WAYLAND_DISPLAY");
    const char *x11 = getenv("DISPLAY");

    if (sb_string_valid(wayland)) {
        return SB_DISPLAY_WAYLAND;
    }

    if (session &&
        strcasecmp(session, "wayland") == 0) {

        return SB_DISPLAY_WAYLAND;
    }

    if (sb_string_valid(x11)) {
        return SB_DISPLAY_X11;
    }

    return SB_DISPLAY_HEADLESS;
}

const char *
shoebill_freebsd_desktop_display_name(
    int32_t display
)
{
    switch (display) {
        case SB_DISPLAY_X11:
            return "X11";

        case SB_DISPLAY_WAYLAND:
            return "Wayland";

        case SB_DISPLAY_HEADLESS:
            return "Headless";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Theme detection
 * ============================================================ */

static int32_t
sb_detect_theme(void)
{
    const char *override =
        getenv("SHOEBILL_THEME");

    const char *gtk_theme =
        getenv("GTK_THEME");

    if (override) {
        if (strcasecmp(override, "dark") == 0)
            return SB_THEME_DARK;

        if (strcasecmp(override, "light") == 0)
            return SB_THEME_LIGHT;

        if (strcasecmp(override, "system") == 0)
            return SB_THEME_SYSTEM;
    }

    if (gtk_theme) {
        if (sb_contains_ignore_case(gtk_theme, "dark"))
            return SB_THEME_DARK;

        if (sb_contains_ignore_case(gtk_theme, "light"))
            return SB_THEME_LIGHT;
    }

    return SB_THEME_UNKNOWN;
}

const char *
shoebill_freebsd_desktop_theme_name(int32_t theme)
{
    switch (theme) {
        case SB_THEME_LIGHT:
            return "Light";

        case SB_THEME_DARK:
            return "Dark";

        case SB_THEME_SYSTEM:
            return "System";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * User information
 * ============================================================ */

static int32_t
sb_load_user_information(void)
{
    ShoebillFreeBSDDesktopInformation *information =
        &sb_desktop.information;

    information->user_id = (uint32_t)getuid();
    information->group_id = (uint32_t)getgid();

    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int error = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (error != 0) {
        return sb_native_error(error);
    }

    if (!result) {
        return SB_DESKTOP_NOT_FOUND;
    }

    const char *home = getenv("HOME");

    if (!sb_absolute_path(home)) {
        home = entry.pw_dir;
    }

    if (!sb_absolute_path(home)) {
        return SB_DESKTOP_INVALID;
    }

    if (!sb_copy(
            sb_desktop.directories[SB_DIRECTORY_HOME],
            SB_DESKTOP_MAX_PATH,
            home
        )) {

        return SB_DESKTOP_OVERFLOW;
    }

    sb_copy(
        information->username,
        sizeof(information->username),
        entry.pw_name ? entry.pw_name : ""
    );

    const char *shell = getenv("SHELL");

    if (!sb_absolute_path(shell)) {
        shell = entry.pw_shell;
    }

    if (!sb_absolute_path(shell)) {
        shell = "/bin/sh";
    }

    sb_copy(
        information->shell,
        sizeof(information->shell),
        shell
    );

    if (gethostname(
            information->hostname,
            sizeof(information->hostname)
        ) < 0) {

        information->hostname[0] = '\0';
    }

    information->hostname[
        sizeof(information->hostname) - 1
    ] = '\0';

    const char *locale = getenv("LC_ALL");

    if (!sb_string_valid(locale))
        locale = getenv("LC_MESSAGES");

    if (!sb_string_valid(locale))
        locale = getenv("LANG");

    if (!sb_string_valid(locale))
        locale = "C";

    sb_copy(
        information->locale,
        sizeof(information->locale),
        locale
    );

    return SB_DESKTOP_OK;
}

/* ============================================================
 * XDG directory management
 * ============================================================ */

static bool
sb_set_directory(
    int32_t directory,
    const char *environment,
    const char *base,
    const char *fallback
)
{
    const char *value = environment
        ? getenv(environment)
        : NULL;

    if (sb_absolute_path(value)) {
        return sb_copy(
            sb_desktop.directories[directory],
            SB_DESKTOP_MAX_PATH,
            value
        );
    }

    return sb_path_join(
        sb_desktop.directories[directory],
        SB_DESKTOP_MAX_PATH,
        base,
        fallback
    );
}

/* ============================================================
 * XDG user directory parser
 *
 * Supports literal absolute paths and $HOME.
 * Never executes or sources user-dirs.dirs.
 * ============================================================ */

static bool
sb_parse_user_directory(
    const char *value,
    char *output,
    size_t capacity
)
{
    if (!value || !output || capacity == 0) {
        return false;
    }

    while (isspace((unsigned char)*value)) {
        ++value;
    }

    if (*value != '"') {
        return false;
    }

    ++value;

    size_t length = 0;

    const char *home =
        sb_desktop.directories[SB_DIRECTORY_HOME];

    if (strncmp(value, "$HOME", 5) == 0 &&
        (value[5] == '/' || value[5] == '"')) {

        length = strlen(home);

        if (length >= capacity) {
            return false;
        }

        memcpy(output, home, length);
        value += 5;

    } else if (strncmp(value, "${HOME}", 7) == 0 &&
               (value[7] == '/' || value[7] == '"')) {

        length = strlen(home);

        if (length >= capacity) {
            return false;
        }

        memcpy(output, home, length);
        value += 7;
    }

    while (*value && *value != '"') {
        unsigned char character =
            (unsigned char)*value++;

        if (character == '\\') {
            if (!*value) {
                return false;
            }

            character = (unsigned char)*value++;

        } else if (character == '$' ||
                   character == '`') {

            return false;
        }

        if (character < 32 ||
            length + 1 >= capacity) {

            return false;
        }

        output[length++] = (char)character;
    }

    if (*value != '"') {
        return false;
    }

    ++value;

    while (isspace((unsigned char)*value)) {
        ++value;
    }

    if (*value != '\0' && *value != '#') {
        return false;
    }

    output[length] = '\0';

    return sb_absolute_path(output);
}

static void
sb_load_user_directories(void)
{
    static const struct {
        const char *key;
        int32_t directory;
    } entries[] = {
        {"XDG_DESKTOP_DIR", SB_DIRECTORY_DESKTOP},
        {"XDG_DOCUMENTS_DIR", SB_DIRECTORY_DOCUMENTS},
        {"XDG_DOWNLOAD_DIR", SB_DIRECTORY_DOWNLOADS},
        {"XDG_MUSIC_DIR", SB_DIRECTORY_MUSIC},
        {"XDG_PICTURES_DIR", SB_DIRECTORY_PICTURES},
        {"XDG_VIDEOS_DIR", SB_DIRECTORY_VIDEOS},
        {"XDG_PUBLICSHARE_DIR", SB_DIRECTORY_PUBLIC},
        {"XDG_TEMPLATES_DIR", SB_DIRECTORY_TEMPLATES}
    };

    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_path_join(
            path,
            sizeof(path),
            sb_desktop.directories[SB_DIRECTORY_CONFIG],
            "user-dirs.dirs"
        )) {

        return;
    }

    FILE *file = fopen(path, "r");

    if (!file) {
        return;
    }

    char line[SB_DESKTOP_MAX_PATH * 2];

    while (fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n') && !feof(file)) {
            int character;

            while ((character = fgetc(file)) != '\n' &&
                   character != EOF) {
            }

            continue;
        }

        char *cursor = line;

        while (isspace((unsigned char)*cursor)) {
            ++cursor;
        }

        if (*cursor == '#' || *cursor == '\0') {
            continue;
        }

        char *separator = strchr(cursor, '=');

        if (!separator) {
            continue;
        }

        *separator = '\0';

        char *end = separator;

        while (end > cursor &&
               isspace((unsigned char)end[-1])) {

            *--end = '\0';
        }

        for (size_t i = 0;
             i < sizeof(entries) / sizeof(entries[0]);
             ++i) {

            if (strcmp(cursor, entries[i].key) != 0) {
                continue;
            }

            char parsed[SB_DESKTOP_MAX_PATH];

            if (sb_parse_user_directory(
                    separator + 1,
                    parsed,
                    sizeof(parsed)
                )) {

                sb_copy(
                    sb_desktop.directories[
                        entries[i].directory
                    ],
                    SB_DESKTOP_MAX_PATH,
                    parsed
                );
            }

            break;
        }
    }

    fclose(file);
}

static int32_t
sb_load_directories(void)
{
    const char *home =
        sb_desktop.directories[SB_DIRECTORY_HOME];

    bool success = true;

    success &= sb_set_directory(
        SB_DIRECTORY_CONFIG,
        "XDG_CONFIG_HOME",
        home,
        ".config"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_DATA,
        "XDG_DATA_HOME",
        home,
        ".local/share"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_CACHE,
        "XDG_CACHE_HOME",
        home,
        ".cache"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_STATE,
        "XDG_STATE_HOME",
        home,
        ".local/state"
    );

    const char *runtime = getenv("XDG_RUNTIME_DIR");

    sb_desktop.directories[
        SB_DIRECTORY_RUNTIME
    ][0] = '\0';

    if (sb_absolute_path(runtime)) {
        struct stat information;

        if (lstat(runtime, &information) == 0 &&
            S_ISDIR(information.st_mode) &&
            information.st_uid == getuid() &&
            (information.st_mode & 0777) == 0700) {

            success &= sb_copy(
                sb_desktop.directories[
                    SB_DIRECTORY_RUNTIME
                ],
                SB_DESKTOP_MAX_PATH,
                runtime
            );
        }
    }

    success &= sb_set_directory(
        SB_DIRECTORY_DESKTOP,
        NULL,
        home,
        "Desktop"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_DOCUMENTS,
        NULL,
        home,
        "Documents"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_DOWNLOADS,
        NULL,
        home,
        "Downloads"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_MUSIC,
        NULL,
        home,
        "Music"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_PICTURES,
        NULL,
        home,
        "Pictures"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_VIDEOS,
        NULL,
        home,
        "Videos"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_PUBLIC,
        NULL,
        home,
        "Public"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_TEMPLATES,
        NULL,
        home,
        "Templates"
    );

    const char *temporary = getenv("TMPDIR");

    if (!sb_absolute_path(temporary)) {
        temporary = "/tmp";
    }

    success &= sb_copy(
        sb_desktop.directories[SB_DIRECTORY_TEMPORARY],
        SB_DESKTOP_MAX_PATH,
        temporary
    );

    success &= sb_set_directory(
        SB_DIRECTORY_APPLICATIONS,
        NULL,
        sb_desktop.directories[SB_DIRECTORY_DATA],
        "applications"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_ICONS,
        NULL,
        sb_desktop.directories[SB_DIRECTORY_DATA],
        "icons"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_LOGS,
        NULL,
        sb_desktop.directories[SB_DIRECTORY_STATE],
        "shoebill/logs"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_EXTENSIONS,
        NULL,
        sb_desktop.directories[SB_DIRECTORY_DATA],
        "shoebill/extensions"
    );

    success &= sb_set_directory(
        SB_DIRECTORY_AUTOSTART,
        NULL,
        sb_desktop.directories[SB_DIRECTORY_CONFIG],
        "autostart"
    );

    if (!success) {
        return SB_DESKTOP_OVERFLOW;
    }

    sb_load_user_directories();

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Directory API
 * ============================================================ */

int64_t
shoebill_freebsd_desktop_directory(
    int32_t directory,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (directory < 0 ||
        directory >= SB_DIRECTORY_COUNT) {

        return SB_DESKTOP_INVALID;
    }

    ++sb_desktop.statistics.directory_queries;

    const char *path =
        sb_desktop.directories[directory];

    if (!path[0]) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_output(path, output, capacity);
}

bool
shoebill_freebsd_desktop_directory_exists(
    int32_t directory
)
{
    if (!sb_desktop.initialized ||
        directory < 0 ||
        directory >= SB_DIRECTORY_COUNT) {

        return false;
    }

    return sb_directory_exists(
        sb_desktop.directories[directory]
    );
}

int32_t
shoebill_freebsd_desktop_create_directory(
    int32_t directory
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (directory < 0 ||
        directory >= SB_DIRECTORY_COUNT ||
        directory == SB_DIRECTORY_RUNTIME ||
        directory == SB_DIRECTORY_TEMPORARY ||
        directory == SB_DIRECTORY_HOME) {

        return SB_DESKTOP_INVALID;
    }

    return sb_mkdir_recursive(
        sb_desktop.directories[directory],
        0700
    );
}

const char *
shoebill_freebsd_desktop_directory_name(
    int32_t directory
)
{
    static const char *const names[] = {
        "home",
        "config",
        "data",
        "cache",
        "state",
        "runtime",
        "desktop",
        "documents",
        "downloads",
        "music",
        "pictures",
        "videos",
        "public",
        "templates",
        "temporary",
        "applications",
        "icons",
        "logs",
        "extensions",
        "autostart"
    };

    if (directory < 0 ||
        directory >= SB_DIRECTORY_COUNT) {

        return "unknown";
    }

    return names[directory];
}

/* ============================================================
 * Desktop application discovery
 * ============================================================ */

static void
sb_discover_applications(void)
{
    static const char *const openers[] = {
        "xdg-open",
        "kde-open6",
        "kde-open5",
        "gio",
        NULL
    };

    static const char *const notifiers[] = {
        "notify-send",
        NULL
    };

    static const char *const terminals[] = {
        "konsole",
        "gnome-terminal",
        "xfce4-terminal",
        "mate-terminal",
        "qterminal",
        "lxterminal",
        "kitty",
        "alacritty",
        "foot",
        "wezterm",
        "xterm",
        NULL
    };

    static const char *const file_managers[] = {
        "dolphin",
        "nautilus",
        "thunar",
        "caja",
        "pcmanfm-qt",
        "pcmanfm",
        "nemo",
        "rox",
        NULL
    };

    static const char *const mime_tools[] = {
        "xdg-mime",
        NULL
    };

    sb_find_first(
        openers,
        sb_desktop.opener,
        sizeof(sb_desktop.opener)
    );

    sb_find_first(
        notifiers,
        sb_desktop.notifier,
        sizeof(sb_desktop.notifier)
    );

    sb_find_first(
        terminals,
        sb_desktop.terminal,
        sizeof(sb_desktop.terminal)
    );

    sb_find_first(
        file_managers,
        sb_desktop.file_manager,
        sizeof(sb_desktop.file_manager)
    );

    sb_find_first(
        mime_tools,
        sb_desktop.mime_tool,
        sizeof(sb_desktop.mime_tool)
    );

    sb_desktop.clipboard_reader[0] = '\0';
    sb_desktop.clipboard_writer[0] = '\0';

    if (sb_desktop.information.display_server ==
        SB_DISPLAY_WAYLAND) {

        sb_find_executable(
            "wl-paste",
            sb_desktop.clipboard_reader,
            sizeof(sb_desktop.clipboard_reader)
        );

        sb_find_executable(
            "wl-copy",
            sb_desktop.clipboard_writer,
            sizeof(sb_desktop.clipboard_writer)
        );
    }

    if ((!sb_desktop.clipboard_reader[0] ||
         !sb_desktop.clipboard_writer[0]) &&
        sb_string_valid(getenv("DISPLAY"))) {

        char clipboard[SB_DESKTOP_MAX_PATH];

        if (sb_find_executable(
                "xclip",
                clipboard,
                sizeof(clipboard)
            ) ||
            sb_find_executable(
                "xsel",
                clipboard,
                sizeof(clipboard)
            )) {

            sb_copy(
                sb_desktop.clipboard_reader,
                sizeof(sb_desktop.clipboard_reader),
                clipboard
            );

            sb_copy(
                sb_desktop.clipboard_writer,
                sizeof(sb_desktop.clipboard_writer),
                clipboard
            );
        }
    }
}

/* ============================================================
 * Capability detection
 * ============================================================ */

static uint32_t
sb_detect_capabilities(void)
{
    uint32_t capabilities = 0;

    bool graphical =
        sb_desktop.information.graphical;

    if (graphical && sb_desktop.opener[0]) {
        capabilities |= SB_CAP_OPEN_FILE;
        capabilities |= SB_CAP_OPEN_URL;
    }

    if (graphical &&
        (sb_desktop.file_manager[0] ||
         sb_desktop.opener[0])) {

        capabilities |= SB_CAP_FILE_MANAGER;
    }

    if (graphical &&
        sb_desktop.notifier[0] &&
        sb_desktop.information.dbus_available) {

        capabilities |= SB_CAP_NOTIFICATIONS;
    }

    if (sb_desktop.clipboard_reader[0] &&
        sb_desktop.clipboard_writer[0]) {

        capabilities |= SB_CAP_CLIPBOARD;
    }

    if (sb_string_valid(getenv("DISPLAY"))) {
        capabilities |= SB_CAP_X11;
    }

    if (sb_desktop.information.display_server ==
        SB_DISPLAY_WAYLAND) {

        capabilities |= SB_CAP_WAYLAND;
    }

    if (sb_desktop.information.dbus_available) {
        capabilities |= SB_CAP_DBUS;
    }

    if (sb_desktop.information.portal_available) {
        capabilities |= SB_CAP_PORTALS;
    }

    if (graphical && sb_desktop.terminal[0]) {
        capabilities |= SB_CAP_TERMINAL;
    }

    if (sb_desktop.mime_tool[0]) {
        capabilities |= SB_CAP_MIME;
    }

    if (sb_desktop.directories[
            SB_DIRECTORY_APPLICATIONS
        ][0]) {

        capabilities |= SB_CAP_DESKTOP_ENTRY;
    }

    if (sb_desktop.directories[
            SB_DIRECTORY_AUTOSTART
        ][0]) {

        capabilities |= SB_CAP_AUTOSTART;
    }

    return capabilities;
}

/* ============================================================
 * Child process management
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_poll(void)
{
    int32_t completed = 0;

    for (uint32_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        ShoebillDesktopChild *child =
            &sb_desktop.children[i];

        if (!child->occupied) {
            continue;
        }

        int status = 0;

        pid_t result = waitpid(
            child->pid,
            &status,
            WNOHANG
        );

        if (result == 0) {
            continue;
        }

        if (result < 0 && errno == EINTR) {
            continue;
        }

        if (result < 0 && errno != ECHILD) {
            continue;
        }

        ++sb_desktop.statistics.commands_completed;

        if (result < 0 ||
            !WIFEXITED(status) ||
            WEXITSTATUS(status) != 0) {

            ++sb_desktop.statistics.commands_failed;
        }

        memset(child, 0, sizeof(*child));

        ++completed;
    }

    return completed;
}

static ShoebillDesktopChild *
sb_allocate_child(void)
{
    shoebill_freebsd_desktop_poll();

    for (uint32_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (!sb_desktop.children[i].occupied) {
            return &sb_desktop.children[i];
        }
    }

    return NULL;
}

static int32_t
sb_spawn(
    const char *executable,
    char *const arguments[]
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_absolute_path(executable) ||
        !arguments ||
        !arguments[0]) {

        return SB_DESKTOP_INVALID;
    }

    ShoebillDesktopChild *child =
        sb_allocate_child();

    if (!child) {
        return SB_DESKTOP_BUSY;
    }

    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;

    int error = posix_spawn_file_actions_init(
        &actions
    );

    if (error != 0) {
        return sb_native_error(error);
    }

    error = posix_spawnattr_init(&attributes);

    if (error != 0) {
        posix_spawn_file_actions_destroy(&actions);

        return sb_native_error(error);
    }

    error = posix_spawn_file_actions_addopen(
        &actions,
        STDIN_FILENO,
        "/dev/null",
        O_RDONLY,
        0
    );

    if (error == 0) {
        error = posix_spawn_file_actions_addopen(
            &actions,
            STDOUT_FILENO,
            "/dev/null",
            O_WRONLY,
            0
        );
    }

    if (error == 0) {
        error = posix_spawn_file_actions_addopen(
            &actions,
            STDERR_FILENO,
            "/dev/null",
            O_WRONLY,
            0
        );
    }

    sigset_t mask;
    sigset_t defaults;

    sigemptyset(&mask);
    sigemptyset(&defaults);

    sigaddset(&defaults, SIGPIPE);
    sigaddset(&defaults, SIGINT);
    sigaddset(&defaults, SIGTERM);
    sigaddset(&defaults, SIGHUP);

    if (error == 0) {
        error = posix_spawnattr_setsigmask(
            &attributes,
            &mask
        );
    }

    if (error == 0) {
        error = posix_spawnattr_setsigdefault(
            &attributes,
            &defaults
        );
    }

    if (error == 0) {
        error = posix_spawnattr_setflags(
            &attributes,
            POSIX_SPAWN_SETSIGMASK |
            POSIX_SPAWN_SETSIGDEF
        );
    }

    pid_t pid = -1;

    if (error == 0) {
        error = posix_spawn(
            &pid,
            executable,
            &actions,
            &attributes,
            arguments,
            environ
        );
    }

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);

    if (error != 0) {
        ++sb_desktop.statistics.commands_failed;

        return sb_native_error(error);
    }

    memset(child, 0, sizeof(*child));

    child->pid = pid;
    child->occupied = true;
    child->started_ns = sb_now_ns();

    sb_copy(
        child->executable,
        sizeof(child->executable),
        executable
    );

    ++sb_desktop.statistics.commands_started;

    return sb_success();
}

uint32_t
shoebill_freebsd_desktop_active_children(void)
{
    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (sb_desktop.children[i].occupied) {
            ++count;
        }
    }

    return count;
}

/* ============================================================
 * Open files and directories
 * ============================================================ */

static const char *
sb_basename(const char *path)
{
    const char *separator = strrchr(path, '/');

    return separator ? separator + 1 : path;
}

static int32_t
sb_open_target(const char *target)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_desktop.information.graphical ||
        !sb_desktop.opener[0]) {

        return SB_DESKTOP_UNSUPPORTED;
    }

    const char *opener = sb_desktop.opener;

    if (strcmp(sb_basename(opener), "gio") == 0) {
        char *arguments[] = {
            (char *)opener,
            "open",
            (char *)target,
            NULL
        };

        return sb_spawn(opener, arguments);
    }

    char *arguments[] = {
        (char *)opener,
        (char *)target,
        NULL
    };

    return sb_spawn(opener, arguments);
}

int32_t
shoebill_freebsd_desktop_open_file(
    const char *path
)
{
    if (!sb_string_valid(path)) {
        return SB_DESKTOP_INVALID;
    }

    char resolved[SB_DESKTOP_MAX_PATH];

    if (!realpath(path, resolved)) {
        return sb_native_error(errno);
    }

    struct stat information;

    if (stat(resolved, &information) < 0) {
        return sb_native_error(errno);
    }

    if (!S_ISREG(information.st_mode)) {
        return SB_DESKTOP_INVALID;
    }

    int32_t status = sb_open_target(resolved);

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.files_opened;
    }

    return status;
}

int32_t
shoebill_freebsd_desktop_open_directory(
    const char *path
)
{
    if (!sb_string_valid(path)) {
        return SB_DESKTOP_INVALID;
    }

    char resolved[SB_DESKTOP_MAX_PATH];

    if (!realpath(path, resolved)) {
        return sb_native_error(errno);
    }

    if (!sb_directory_exists(resolved)) {
        return SB_DESKTOP_INVALID;
    }

    int32_t status = sb_open_target(resolved);

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.directories_opened;
    }

    return status;
}

int32_t
shoebill_freebsd_desktop_open_known_directory(
    int32_t directory
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (directory < 0 ||
        directory >= SB_DIRECTORY_COUNT) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_freebsd_desktop_open_directory(
        sb_desktop.directories[directory]
    );
}

int32_t
shoebill_freebsd_desktop_open_home(void)
{
    return shoebill_freebsd_desktop_open_known_directory(
        SB_DIRECTORY_HOME
    );
}

int32_t
shoebill_freebsd_desktop_open_documents(void)
{
    return shoebill_freebsd_desktop_open_known_directory(
        SB_DIRECTORY_DOCUMENTS
    );
}

int32_t
shoebill_freebsd_desktop_open_downloads(void)
{
    return shoebill_freebsd_desktop_open_known_directory(
        SB_DIRECTORY_DOWNLOADS
    );
}

/* ============================================================
 * URL validation
 * ============================================================ */

static bool
sb_url_valid(const char *url)
{
    if (!sb_string_valid(url)) {
        return false;
    }

    size_t length = strlen(url);

    if (length >= SB_DESKTOP_MAX_URI) {
        return false;
    }

    bool allowed =
        strncasecmp(url, "https://", 8) == 0 ||
        strncasecmp(url, "http://", 7) == 0 ||
        strncasecmp(url, "mailto:", 7) == 0;

    if (!allowed) {
        return false;
    }

    const char *payload = strchr(url, ':');

    if (!payload || !payload[1]) {
        return false;
    }

    if (payload[1] == '/' &&
        payload[2] == '/') {

        payload += 3;

        if (!*payload ||
            *payload == '/' ||
            *payload == '?' ||
            *payload == '#') {

            return false;
        }
    }

    for (size_t i = 0; i < length; ++i) {
        unsigned char character =
            (unsigned char)url[i];

        if (character <= 32 ||
            character == 127 ||
            character == '\\') {

            return false;
        }
    }

    return true;
}

bool
shoebill_freebsd_desktop_validate_url(
    const char *url
)
{
    return sb_url_valid(url);
}

int32_t
shoebill_freebsd_desktop_open_url(
    const char *url
)
{
    if (!sb_url_valid(url)) {
        return sb_error(
            SB_DESKTOP_INVALID,
            EINVAL,
            "Unsupported or invalid URL"
        );
    }

    int32_t status = sb_open_target(url);

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.urls_opened;
    }

    return status;
}

int32_t
shoebill_freebsd_desktop_open_website(void)
{
    return shoebill_freebsd_desktop_open_url(
        "https://github.com/vitte-lang/vitte"
    );
}

/* ============================================================
 * File manager integration
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_reveal_file(
    const char *path
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_string_valid(path)) {
        return SB_DESKTOP_INVALID;
    }

    char resolved[SB_DESKTOP_MAX_PATH];

    if (!realpath(path, resolved)) {
        return sb_native_error(errno);
    }

    if (sb_directory_exists(resolved)) {
        return shoebill_freebsd_desktop_open_directory(
            resolved
        );
    }

    const char *manager = sb_desktop.file_manager;
    const char *name = sb_basename(manager);

    if (strcmp(name, "dolphin") == 0 ||
        strcmp(name, "nautilus") == 0 ||
        strcmp(name, "nemo") == 0) {

        char *arguments[] = {
            (char *)manager,
            "--select",
            resolved,
            NULL
        };

        return sb_spawn(manager, arguments);
    }

    /*
     * Portable fallback: open the parent directory.
     */

    char *separator = strrchr(resolved, '/');

    if (!separator) {
        return SB_DESKTOP_INVALID;
    }

    if (separator == resolved) {
        separator[1] = '\0';
    } else {
        *separator = '\0';
    }

    return shoebill_freebsd_desktop_open_directory(
        resolved
    );
}

/* ============================================================
 * Terminal integration
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_open_terminal(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_desktop.information.graphical ||
        !sb_desktop.terminal[0]) {

        return SB_DESKTOP_UNSUPPORTED;
    }

    char *arguments[] = {
        sb_desktop.terminal,
        NULL
    };

    int32_t status = sb_spawn(
        sb_desktop.terminal,
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.terminals_opened;
    }

    return status;
}

int32_t
shoebill_freebsd_desktop_open_terminal_at(
    const char *directory
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_string_valid(directory) ||
        !sb_desktop.terminal[0]) {

        return SB_DESKTOP_INVALID;
    }

    char resolved[SB_DESKTOP_MAX_PATH];

    if (!realpath(directory, resolved)) {
        return sb_native_error(errno);
    }

    if (!sb_directory_exists(resolved)) {
        return SB_DESKTOP_INVALID;
    }

    const char *terminal = sb_desktop.terminal;
    const char *name = sb_basename(terminal);

    const char *option = NULL;

    if (strcmp(name, "konsole") == 0 ||
        strcmp(name, "kitty") == 0) {

        option = "--workdir";

    } else if (
        strcmp(name, "gnome-terminal") == 0 ||
        strcmp(name, "xfce4-terminal") == 0 ||
        strcmp(name, "mate-terminal") == 0 ||
        strcmp(name, "qterminal") == 0 ||
        strcmp(name, "alacritty") == 0
    ) {

        option = "--working-directory";
    }

    if (strcmp(name, "wezterm") == 0) {
        char *arguments[] = {
            (char *)terminal,
            "start",
            "--cwd",
            resolved,
            NULL
        };

        int32_t status = sb_spawn(
            terminal,
            arguments
        );

        if (status == SB_DESKTOP_OK) {
            ++sb_desktop.statistics.terminals_opened;
        }

        return status;
    }

    if (!option) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    char *arguments[] = {
        (char *)terminal,
        (char *)option,
        resolved,
        NULL
    };

    int32_t status = sb_spawn(
        terminal,
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.terminals_opened;
    }

    return status;
}

/* ============================================================
 * Desktop notifications
 * ============================================================ */

static const char *
sb_notification_urgency(int32_t urgency)
{
    switch (urgency) {
        case SB_NOTIFICATION_LOW:
            return "low";

        case SB_NOTIFICATION_CRITICAL:
            return "critical";

        default:
            return "normal";
    }
}

int32_t
shoebill_freebsd_desktop_notify_ex(
    const char *title,
    const char *message,
    const char *icon,
    int32_t urgency,
    int32_t timeout_ms
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_desktop.notifier[0] ||
        !sb_desktop.information.graphical ||
        !sb_desktop.information.dbus_available) {

        return SB_DESKTOP_UNSUPPORTED;
    }

    if (!sb_string_valid(title) ||
        !message ||
        strlen(title) >= SB_DESKTOP_MAX_NOTIFICATION ||
        strlen(message) >= SB_DESKTOP_MAX_NOTIFICATION ||
        urgency < SB_NOTIFICATION_LOW ||
        urgency > SB_NOTIFICATION_CRITICAL ||
        timeout_ms < -1) {

        return SB_DESKTOP_INVALID;
    }

    if (!sb_string_valid(icon)) {
        icon = "applications-development";
    }

    char timeout[32];

    snprintf(
        timeout,
        sizeof(timeout),
        "%d",
        timeout_ms
    );

    char *arguments[] = {
        sb_desktop.notifier,

        "--app-name",
        "Shoebill IDE",

        "--urgency",
        (char *)sb_notification_urgency(urgency),

        "--expire-time",
        timeout,

        "--icon",
        (char *)icon,

        "--",
        (char *)title,
        (char *)message,

        NULL
    };

    int32_t status = sb_spawn(
        sb_desktop.notifier,
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.notifications_sent;
    }

    return status;
}

int32_t
shoebill_freebsd_desktop_notify(
    const char *title,
    const char *message
)
{
    return shoebill_freebsd_desktop_notify_ex(
        title,
        message,
        NULL,
        SB_NOTIFICATION_NORMAL,
        5000
    );
}

int32_t
shoebill_freebsd_desktop_notify_success(
    const char *message
)
{
    return shoebill_freebsd_desktop_notify_ex(
        "Shoebill IDE",
        message,
        "dialog-information",
        SB_NOTIFICATION_NORMAL,
        4000
    );
}

int32_t
shoebill_freebsd_desktop_notify_warning(
    const char *message
)
{
    return shoebill_freebsd_desktop_notify_ex(
        "Shoebill IDE - Warning",
        message,
        "dialog-warning",
        SB_NOTIFICATION_NORMAL,
        7000
    );
}

int32_t
shoebill_freebsd_desktop_notify_error(
    const char *message
)
{
    return shoebill_freebsd_desktop_notify_ex(
        "Shoebill IDE - Error",
        message,
        "dialog-error",
        SB_NOTIFICATION_CRITICAL,
        10000
    );
}

int32_t
shoebill_freebsd_desktop_notify_build(
    bool successful
)
{
    if (successful) {
        return shoebill_freebsd_desktop_notify_success(
            "Build completed successfully."
        );
    }

    return shoebill_freebsd_desktop_notify_error(
        "Build failed. Check the diagnostics panel."
    );
}

/* ============================================================
 * Desktop entry validation
 * ============================================================ */

static bool
sb_desktop_id_valid(const char *identifier)
{
    if (!sb_string_valid(identifier)) {
        return false;
    }

    size_t length = strlen(identifier);

    if (length > 200 ||
        identifier[0] == '.' ||
        strstr(identifier, "..")) {

        return false;
    }

    for (size_t i = 0; i < length; ++i) {
        unsigned char character =
            (unsigned char)identifier[i];

        bool valid =
            (character >= 'a' && character <= 'z') ||
            (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') ||
            character == '.' ||
            character == '-' ||
            character == '_';

        if (!valid) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Desktop entry path
 * ============================================================ */

static bool
sb_desktop_entry_path(
    int32_t directory,
    const char *identifier,
    char *output,
    size_t capacity
)
{
    if (!sb_desktop_id_valid(identifier)) {
        return false;
    }

    char filename[256];

    size_t length = strlen(identifier);

    bool has_suffix =
        length >= 8 &&
        strcmp(
            identifier + length - 8,
            ".desktop"
        ) == 0;

    int result = snprintf(
        filename,
        sizeof(filename),
        "%s%s",
        identifier,
        has_suffix ? "" : ".desktop"
    );

    if (result < 0 ||
        (size_t)result >= sizeof(filename)) {

        return false;
    }

    return sb_path_join(
        output,
        capacity,
        sb_desktop.directories[directory],
        filename
    );
}

/* ============================================================
 * Desktop Exec field encoding
 * ============================================================ */

static bool
sb_encode_exec(
    const char *executable,
    char *output,
    size_t capacity
)
{
    if (!sb_absolute_path(executable) ||
        !output ||
        capacity < 3) {

        return false;
    }

    size_t position = 0;

    output[position++] = '"';

    for (const unsigned char *cursor =
             (const unsigned char *)executable;
         *cursor;
         ++cursor) {

        unsigned char character = *cursor;

        if (character < 32 ||
            character == 127) {

            return false;
        }

        /*
         * Percent signs are desktop-entry field codes.
         */

        if (character == '%') {
            if (position + 3 >= capacity) {
                return false;
            }

            output[position++] = '%';
            output[position++] = '%';

            continue;
        }

        /*
         * Account for both desktop-entry string escaping
         * and Exec argument escaping.
         */

        if (character == '\\') {
            if (position + 5 >= capacity) {
                return false;
            }

            output[position++] = '\\';
            output[position++] = '\\';
            output[position++] = '\\';
            output[position++] = '\\';

            continue;
        }

        if (character == '"' ||
            character == '$' ||
            character == '`') {

            if (position + 4 >= capacity) {
                return false;
            }

            output[position++] = '\\';
            output[position++] = '\\';
        }

        if (position + 2 >= capacity) {
            return false;
        }

        output[position++] = (char)character;
    }

    output[position++] = '"';
    output[position] = '\0';

    return true;
}

/* ============================================================
 * Atomic file writing
 * ============================================================ */

static int32_t
sb_write_atomic(
    const char *path,
    const char *content,
    mode_t mode
)
{
    char temporary[SB_DESKTOP_MAX_PATH];

    int result = snprintf(
        temporary,
        sizeof(temporary),
        "%s.tmp.XXXXXX",
        path
    );

    if (result < 0 ||
        (size_t)result >= sizeof(temporary)) {

        return SB_DESKTOP_OVERFLOW;
    }

    int descriptor = mkstemp(temporary);

    if (descriptor < 0) {
        return sb_native_error(errno);
    }

    int error = 0;

    if (fchmod(descriptor, mode) < 0) {
        error = errno;
    }

    size_t length = strlen(content);
    size_t written = 0;

    while (!error && written < length) {
        ssize_t count = write(
            descriptor,
            content + written,
            length - written
        );

        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }

            error = errno;
            break;
        }

        if (count == 0) {
            error = EIO;
            break;
        }

        written += (size_t)count;
    }

    if (!error && fsync(descriptor) < 0) {
        error = errno;
    }

    if (close(descriptor) < 0 && !error) {
        error = errno;
    }

    if (!error && rename(temporary, path) < 0) {
        error = errno;
    }

    if (error) {
        unlink(temporary);

        return sb_native_error(error);
    }

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Desktop launcher installation
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_install_launcher(
    const char *executable
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_absolute_path(executable) ||
        !sb_executable_exists(executable)) {

        return SB_DESKTOP_INVALID;
    }

    int32_t status =
        shoebill_freebsd_desktop_create_directory(
            SB_DIRECTORY_APPLICATIONS
        );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_desktop_entry_path(
            SB_DIRECTORY_APPLICATIONS,
            "org.vitte.Shoebill",
            path,
            sizeof(path)
        )) {

        return SB_DESKTOP_OVERFLOW;
    }

    char encoded[SB_DESKTOP_MAX_PATH * 4 + 8];

    if (!sb_encode_exec(
            executable,
            encoded,
            sizeof(encoded)
        )) {

        return SB_DESKTOP_INVALID;
    }

    char content[SB_DESKTOP_MAX_PATH * 4 + 2048];

    int result = snprintf(
        content,
        sizeof(content),

        "[Desktop Entry]\n"
        "Version=1.0\n"
        "Type=Application\n"
        "Name=Shoebill IDE\n"
        "GenericName=Integrated Development Environment\n"
        "Comment=Native development environment for Vitte\n"
        "Comment[fr]=Environnement de développement pour Vitte\n"
        "Exec=%s %%F\n"
        "Icon=org.vitte.Shoebill\n"
        "Terminal=false\n"
        "StartupNotify=true\n"
        "Categories=Development;IDE;TextEditor;\n"
        "MimeType=text/plain;text/x-vitte;"
            "text/x-vitte-library;\n"
        "Keywords=Vitte;Programming;Compiler;IDE;Editor;\n"
        "NoDisplay=false\n"
        "X-Shoebill-Managed=true\n",

        encoded
    );

    if (result < 0 ||
        (size_t)result >= sizeof(content)) {

        return SB_DESKTOP_OVERFLOW;
    }

    return sb_write_atomic(path, content, 0644);
}

bool
shoebill_freebsd_desktop_launcher_installed(void)
{
    if (!sb_desktop.initialized) {
        return false;
    }

    char path[SB_DESKTOP_MAX_PATH];

    return sb_desktop_entry_path(
        SB_DIRECTORY_APPLICATIONS,
        "org.vitte.Shoebill",
        path,
        sizeof(path)
    ) && sb_file_exists(path);
}

/* ============================================================
 * Managed file removal
 * ============================================================ */

static int32_t
sb_remove_managed_entry(const char *path)
{
    int descriptor = open(
        path,
        O_RDONLY | O_NOFOLLOW | O_CLOEXEC
    );

    if (descriptor < 0) {
        if (errno == ENOENT) {
            return SB_DESKTOP_OK;
        }

        return sb_native_error(errno);
    }

    struct stat information;

    if (fstat(descriptor, &information) < 0) {
        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    if (!S_ISREG(information.st_mode) ||
        information.st_uid != getuid()) {

        close(descriptor);

        return SB_DESKTOP_PERMISSION;
    }

    FILE *file = fdopen(descriptor, "r");

    if (!file) {
        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    bool managed = false;
    char line[1024];

    while (fgets(line, sizeof(line), file)) {
        if (strcmp(
                line,
                "X-Shoebill-Managed=true\n"
            ) == 0 ||
            strcmp(
                line,
                "X-Shoebill-Managed=true"
            ) == 0) {

            managed = true;
            break;
        }
    }

    fclose(file);

    if (!managed) {
        return SB_DESKTOP_PERMISSION;
    }

    struct stat current;

    if (lstat(path, &current) < 0) {
        return sb_native_error(errno);
    }

    if (current.st_dev != information.st_dev ||
        current.st_ino != information.st_ino) {

        return SB_DESKTOP_BUSY;
    }

    if (unlink(path) < 0) {
        return sb_native_error(errno);
    }

    return SB_DESKTOP_OK;
}

int32_t
shoebill_freebsd_desktop_uninstall_launcher(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_desktop_entry_path(
            SB_DIRECTORY_APPLICATIONS,
            "org.vitte.Shoebill",
            path,
            sizeof(path)
        )) {

        return SB_DESKTOP_INVALID;
    }

    return sb_remove_managed_entry(path);
}

/* ============================================================
 * Autostart integration
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_enable_autostart(
    const char *executable
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_absolute_path(executable) ||
        !sb_executable_exists(executable)) {

        return SB_DESKTOP_INVALID;
    }

    int32_t status =
        shoebill_freebsd_desktop_create_directory(
            SB_DIRECTORY_AUTOSTART
        );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_desktop_entry_path(
            SB_DIRECTORY_AUTOSTART,
            "org.vitte.Shoebill",
            path,
            sizeof(path)
        )) {

        return SB_DESKTOP_OVERFLOW;
    }

    char encoded[SB_DESKTOP_MAX_PATH * 4 + 8];

    if (!sb_encode_exec(
            executable,
            encoded,
            sizeof(encoded)
        )) {

        return SB_DESKTOP_INVALID;
    }

    char content[SB_DESKTOP_MAX_PATH * 4 + 1024];

    int result = snprintf(
        content,
        sizeof(content),

        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=Shoebill IDE\n"
        "Exec=%s\n"
        "Terminal=false\n"
        "Hidden=false\n"
        "X-GNOME-Autostart-enabled=true\n"
        "X-Shoebill-Managed=true\n",

        encoded
    );

    if (result < 0 ||
        (size_t)result >= sizeof(content)) {

        return SB_DESKTOP_OVERFLOW;
    }

    return sb_write_atomic(path, content, 0644);
}

int32_t
shoebill_freebsd_desktop_disable_autostart(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    char path[SB_DESKTOP_MAX_PATH];

    if (!sb_desktop_entry_path(
            SB_DIRECTORY_AUTOSTART,
            "org.vitte.Shoebill",
            path,
            sizeof(path)
        )) {

        return SB_DESKTOP_INVALID;
    }

    return sb_remove_managed_entry(path);
}

bool
shoebill_freebsd_desktop_autostart_enabled(void)
{
    if (!sb_desktop.initialized) {
        return false;
    }

    char path[SB_DESKTOP_MAX_PATH];

    return sb_desktop_entry_path(
        SB_DIRECTORY_AUTOSTART,
        "org.vitte.Shoebill",
        path,
        sizeof(path)
    ) && sb_file_exists(path);
}

/* ============================================================
 * MIME association
 * ============================================================ */

static bool
sb_mime_valid(const char *mime)
{
    if (!sb_string_valid(mime) ||
        strlen(mime) > 255) {

        return false;
    }

    unsigned int separators = 0;

    for (const unsigned char *cursor =
             (const unsigned char *)mime;
         *cursor;
         ++cursor) {

        unsigned char character = *cursor;

        if (character == '/') {
            ++separators;
            continue;
        }

        if (!isalnum(character) &&
            character != '-' &&
            character != '+' &&
            character != '.' &&
            character != '_') {

            return false;
        }
    }

    return separators == 1 &&
           mime[0] != '/' &&
           mime[strlen(mime) - 1] != '/';
}

int32_t
shoebill_freebsd_desktop_set_default_application(
    const char *mime
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_mime_valid(mime)) {
        return SB_DESKTOP_INVALID;
    }

    if (!sb_desktop.mime_tool[0]) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    if (!shoebill_freebsd_desktop_launcher_installed()) {
        return SB_DESKTOP_NOT_FOUND;
    }

    char *arguments[] = {
        sb_desktop.mime_tool,
        "default",
        "org.vitte.Shoebill.desktop",
        (char *)mime,
        NULL
    };

    return sb_spawn(
        sb_desktop.mime_tool,
        arguments
    );
}

int32_t
shoebill_freebsd_desktop_register_vitte(void)
{
    return shoebill_freebsd_desktop_set_default_application(
        "text/x-vitte"
    );
}

int32_t
shoebill_freebsd_desktop_register_vitte_library(void)
{
    return shoebill_freebsd_desktop_set_default_application(
        "text/x-vitte-library"
    );
}

/* ============================================================
 * Desktop refresh
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_refresh(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    ShoebillFreeBSDDesktopInformation *information =
        &sb_desktop.information;

    memset(information, 0, sizeof(*information));

    int32_t status = sb_load_user_information();

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_load_directories();

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    const char *environment =
        getenv("XDG_CURRENT_DESKTOP");

    if (!sb_string_valid(environment)) {
        environment = getenv("DESKTOP_SESSION");
    }

    information->environment =
        sb_detect_environment(environment);

    information->display_server =
        sb_detect_display_server();

    information->theme = sb_detect_theme();

    information->graphical =
        information->display_server == SB_DISPLAY_X11 ||
        information->display_server == SB_DISPLAY_WAYLAND;

    information->remote_session =
        sb_string_valid(getenv("SSH_CONNECTION")) ||
        sb_string_valid(getenv("SSH_CLIENT")) ||
        sb_string_valid(getenv("SSH_TTY"));

    information->dbus_available =
        sb_string_valid(
            getenv("DBUS_SESSION_BUS_ADDRESS")
        );

    /*
     * Portal availability is not asserted merely because
     * D-Bus or a portal executable is installed.
     *
     * A separate D-Bus backend must verify the service.
     */

    information->portal_available = false;

    sb_copy(
        information->environment_name,
        sizeof(information->environment_name),
        shoebill_freebsd_desktop_environment_name(
            information->environment
        )
    );

    const char *session = getenv("DESKTOP_SESSION");

    sb_copy(
        information->session_name,
        sizeof(information->session_name),
        session ? session : ""
    );

    const char *display =
        information->display_server == SB_DISPLAY_WAYLAND
            ? getenv("WAYLAND_DISPLAY")
            : getenv("DISPLAY");

    sb_copy(
        information->display_name,
        sizeof(information->display_name),
        display ? display : ""
    );

    sb_discover_applications();

    information->capabilities =
        sb_detect_capabilities();

    ++sb_desktop.statistics.refresh_count;

    return sb_success();
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_init(void)
{
    if (sb_desktop.initialized) {
        return SB_DESKTOP_OK;
    }

    memset(&sb_desktop, 0, sizeof(sb_desktop));

    sb_desktop.initialized = true;

    sb_desktop.statistics.initialized_ns =
        sb_now_ns();

    int32_t status =
        shoebill_freebsd_desktop_refresh();

    if (status != SB_DESKTOP_OK) {
        sb_desktop.initialized = false;

        return status;
    }

    return sb_success();
}

int32_t
shoebill_freebsd_desktop_shutdown(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_OK;
    }

    shoebill_freebsd_desktop_poll();

    /*
     * External applications must not be terminated when
     * Shoebill closes.
     *
     * Preserve child ownership until they are reaped or
     * until the application process itself exits.
     */

    if (shoebill_freebsd_desktop_active_children() != 0) {
        return SB_DESKTOP_BUSY;
    }

    memset(&sb_desktop, 0, sizeof(sb_desktop));

    return sb_success();
}

bool
shoebill_freebsd_desktop_initialized(void)
{
    return sb_desktop.initialized;
}

/* ============================================================
 * Desktop information API
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_information(
    ShoebillFreeBSDDesktopInformation *output
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    *output = sb_desktop.information;

    return SB_DESKTOP_OK;
}

int32_t
shoebill_freebsd_desktop_environment(void)
{
    return sb_desktop.information.environment;
}

int32_t
shoebill_freebsd_desktop_display_server(void)
{
    return sb_desktop.information.display_server;
}

int32_t
shoebill_freebsd_desktop_theme(void)
{
    return sb_desktop.information.theme;
}

bool
shoebill_freebsd_desktop_is_graphical(void)
{
    return sb_desktop.initialized &&
           sb_desktop.information.graphical;
}

bool
shoebill_freebsd_desktop_is_headless(void)
{
    return sb_desktop.initialized &&
           !sb_desktop.information.graphical;
}

bool
shoebill_freebsd_desktop_is_wayland(void)
{
    return sb_desktop.initialized &&
           sb_desktop.information.display_server ==
               SB_DISPLAY_WAYLAND;
}

bool
shoebill_freebsd_desktop_is_x11(void)
{
    return sb_desktop.initialized &&
           sb_desktop.information.display_server ==
               SB_DISPLAY_X11;
}

bool
shoebill_freebsd_desktop_is_remote(void)
{
    return sb_desktop.information.remote_session;
}

bool
shoebill_freebsd_desktop_is_dark(void)
{
    return sb_desktop.information.theme ==
           SB_THEME_DARK;
}

bool
shoebill_freebsd_desktop_is_light(void)
{
    return sb_desktop.information.theme ==
           SB_THEME_LIGHT;
}

bool
shoebill_freebsd_desktop_is_kde(void)
{
    return sb_desktop.information.environment ==
           SB_DESKTOP_KDE;
}

bool
shoebill_freebsd_desktop_is_gnome(void)
{
    return sb_desktop.information.environment ==
           SB_DESKTOP_GNOME;
}

bool
shoebill_freebsd_desktop_is_xfce(void)
{
    return sb_desktop.information.environment ==
           SB_DESKTOP_XFCE;
}

bool
shoebill_freebsd_desktop_is_mate(void)
{
    return sb_desktop.information.environment ==
           SB_DESKTOP_MATE;
}

uint32_t
shoebill_freebsd_desktop_capabilities(void)
{
    return sb_desktop.information.capabilities;
}

bool
shoebill_freebsd_desktop_has_capability(
    uint32_t capability
)
{
    return sb_desktop.initialized &&
           capability != 0 &&
           (
               sb_desktop.information.capabilities &
               capability
           ) == capability;
}

/* ============================================================
 * Capability helpers
 * ============================================================ */

bool
shoebill_freebsd_desktop_supports_open_file(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_OPEN_FILE
    );
}

bool
shoebill_freebsd_desktop_supports_open_url(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_OPEN_URL
    );
}

bool
shoebill_freebsd_desktop_supports_notifications(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_NOTIFICATIONS
    );
}

bool
shoebill_freebsd_desktop_supports_clipboard(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_CLIPBOARD
    );
}

bool
shoebill_freebsd_desktop_supports_terminal(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_TERMINAL
    );
}

bool
shoebill_freebsd_desktop_supports_file_manager(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_FILE_MANAGER
    );
}

bool
shoebill_freebsd_desktop_supports_mime(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_MIME
    );
}

bool
shoebill_freebsd_desktop_supports_autostart(void)
{
    return shoebill_freebsd_desktop_has_capability(
        SB_CAP_AUTOSTART
    );
}

bool
shoebill_freebsd_desktop_has_dbus(void)
{
    return sb_desktop.information.dbus_available;
}

bool
shoebill_freebsd_desktop_has_portals(void)
{
    return sb_desktop.information.portal_available;
}

/* ============================================================
 * Scalar FFI information
 * ============================================================ */

int64_t
shoebill_freebsd_desktop_username(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_output(
        sb_desktop.information.username,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_hostname(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_output(
        sb_desktop.information.hostname,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_locale(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_output(
        sb_desktop.information.locale,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_shell(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_output(
        sb_desktop.information.shell,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_terminal_path(
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_desktop.terminal[0]) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_output(
        sb_desktop.terminal,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_file_manager_path(
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_desktop.file_manager[0]) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_output(
        sb_desktop.file_manager,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_desktop_opener_path(
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_desktop.opener[0]) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_output(
        sb_desktop.opener,
        output,
        capacity
    );
}

/* ============================================================
 * Length-based FFI
 * ============================================================ */

static bool
sb_bytes_to_string(
    const uint8_t *source,
    uint64_t length,
    char *destination,
    size_t capacity
)
{
    if (!source ||
        !destination ||
        length == 0 ||
        length >= capacity) {

        return false;
    }

    if (memchr(source, '\0', (size_t)length)) {
        return false;
    }

    memcpy(destination, source, (size_t)length);

    destination[length] = '\0';

    return true;
}

int32_t
shoebill_freebsd_desktop_open_file_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char buffer[SB_DESKTOP_MAX_PATH];

    if (!sb_bytes_to_string(
            path,
            length,
            buffer,
            sizeof(buffer)
        )) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_freebsd_desktop_open_file(buffer);
}

int32_t
shoebill_freebsd_desktop_open_directory_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char buffer[SB_DESKTOP_MAX_PATH];

    if (!sb_bytes_to_string(
            path,
            length,
            buffer,
            sizeof(buffer)
        )) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_freebsd_desktop_open_directory(
        buffer
    );
}

int32_t
shoebill_freebsd_desktop_open_url_bytes(
    const uint8_t *url,
    uint64_t length
)
{
    char buffer[SB_DESKTOP_MAX_URI];

    if (!sb_bytes_to_string(
            url,
            length,
            buffer,
            sizeof(buffer)
        )) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_freebsd_desktop_open_url(buffer);
}

int32_t
shoebill_freebsd_desktop_notify_bytes(
    const uint8_t *title,
    uint64_t title_length,
    const uint8_t *message,
    uint64_t message_length
)
{
    char title_buffer[SB_DESKTOP_MAX_NOTIFICATION];
    char message_buffer[SB_DESKTOP_MAX_NOTIFICATION];

    if (!sb_bytes_to_string(
            title,
            title_length,
            title_buffer,
            sizeof(title_buffer)
        )) {

        return SB_DESKTOP_INVALID;
    }

    if (message_length == 0) {
        message_buffer[0] = '\0';

    } else if (!sb_bytes_to_string(
                   message,
                   message_length,
                   message_buffer,
                   sizeof(message_buffer)
               )) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_freebsd_desktop_notify(
        title_buffer,
        message_buffer
    );
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_freebsd_desktop_statistics(
    ShoebillFreeBSDDesktopStatistics *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    *output = sb_desktop.statistics;

    return SB_DESKTOP_OK;
}

void
shoebill_freebsd_desktop_reset_statistics(void)
{
    int64_t initialized =
        sb_desktop.statistics.initialized_ns;

    memset(
        &sb_desktop.statistics,
        0,
        sizeof(sb_desktop.statistics)
    );

    sb_desktop.statistics.initialized_ns =
        initialized;
}

uint64_t
shoebill_freebsd_desktop_commands_started(void)
{
    return sb_desktop.statistics.commands_started;
}

uint64_t
shoebill_freebsd_desktop_commands_completed(void)
{
    return sb_desktop.statistics.commands_completed;
}

uint64_t
shoebill_freebsd_desktop_commands_failed(void)
{
    return sb_desktop.statistics.commands_failed;
}

uint64_t
shoebill_freebsd_desktop_notifications_sent(void)
{
    return sb_desktop.statistics.notifications_sent;
}

uint64_t
shoebill_freebsd_desktop_files_opened(void)
{
    return sb_desktop.statistics.files_opened;
}

uint64_t
shoebill_freebsd_desktop_urls_opened(void)
{
    return sb_desktop.statistics.urls_opened;
}

int64_t
shoebill_freebsd_desktop_uptime_ns(void)
{
    if (!sb_desktop.initialized) {
        return 0;
    }

    return sb_now_ns() -
           sb_desktop.statistics.initialized_ns;
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_freebsd_desktop_status_name(int32_t status)
{
    switch (status) {
        case SB_DESKTOP_OK:
            return "OK";

        case SB_DESKTOP_ERROR:
            return "ERROR";

        case SB_DESKTOP_INVALID:
            return "INVALID";

        case SB_DESKTOP_NOT_FOUND:
            return "NOT_FOUND";

        case SB_DESKTOP_PERMISSION:
            return "PERMISSION";

        case SB_DESKTOP_NO_MEMORY:
            return "NO_MEMORY";

        case SB_DESKTOP_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_DESKTOP_NOT_READY:
            return "NOT_READY";

        case SB_DESKTOP_OVERFLOW:
            return "OVERFLOW";

        case SB_DESKTOP_BUSY:
            return "BUSY";

        case SB_DESKTOP_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SB_DESKTOP_TIMEOUT:
            return "TIMEOUT";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * ABI and backend information
 * ============================================================ */

const char *
shoebill_freebsd_desktop_backend(void)
{
    return "FreeBSD POSIX/XDG";
}

const char *
shoebill_freebsd_desktop_platform(void)
{
    return "freebsd";
}

const char *
shoebill_freebsd_desktop_version(void)
{
    return SHOEBILL_VERSION;
}

const char *
shoebill_freebsd_desktop_architecture(void)
{
#if defined(__amd64__) || defined(__x86_64__)
    return "x86_64";
#elif defined(__aarch64__)
    return "aarch64";
#elif defined(__i386__)
    return "i386";
#elif defined(__arm__)
    return "arm";
#elif defined(__riscv)
    return "riscv";
#else
    return "unknown";
#endif
}

uint32_t
shoebill_freebsd_desktop_abi_version(void)
{
    return SB_DESKTOP_ABI_VERSION;
}

uint32_t
shoebill_freebsd_desktop_pointer_bits(void)
{
    return sizeof(void *) * CHAR_BIT;
}

uint32_t
shoebill_freebsd_desktop_max_path(void)
{
    return SB_DESKTOP_MAX_PATH;
}

uint32_t
shoebill_freebsd_desktop_max_children(void)
{
    return SB_DESKTOP_MAX_CHILDREN;
}

uint32_t
shoebill_freebsd_desktop_directory_count(void)
{
    return SB_DIRECTORY_COUNT;
}

uint64_t
shoebill_freebsd_desktop_information_size(void)
{
    return sizeof(ShoebillFreeBSDDesktopInformation);
}

uint64_t
shoebill_freebsd_desktop_statistics_size(void)
{
    return sizeof(ShoebillFreeBSDDesktopStatistics);
}

uint64_t
shoebill_freebsd_desktop_memory_usage(void)
{
    return sizeof(sb_desktop);
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_test_path_join(void)
{
    char output[128];

    return sb_path_join(
        output,
        sizeof(output),
        "/usr/local",
        "bin"
    ) && strcmp(output, "/usr/local/bin") == 0;
}

static bool
sb_test_path_join_separator(void)
{
    char output[128];

    return sb_path_join(
        output,
        sizeof(output),
        "/usr/local/",
        "/bin"
    ) && strcmp(output, "/usr/local/bin") == 0;
}

static bool
sb_test_absolute_path(void)
{
    return sb_absolute_path("/usr/local/bin") &&
           !sb_absolute_path("usr/local/bin");
}

static bool
sb_test_copy(void)
{
    char output[32];

    return sb_copy(
        output,
        sizeof(output),
        "Shoebill"
    ) && strcmp(output, "Shoebill") == 0;
}

static bool
sb_test_copy_overflow(void)
{
    char output[2];

    return !sb_copy(
        output,
        sizeof(output),
        "Shoebill"
    );
}

static bool
sb_test_copy_output(void)
{
    uint8_t output[32];

    return sb_copy_output(
        "FreeBSD",
        output,
        sizeof(output)
    ) == 7;
}

static bool
sb_test_size_query(void)
{
    return sb_copy_output(
        "Shoebill",
        NULL,
        0
    ) == 8;
}

static bool
sb_test_environment_kde(void)
{
    return sb_detect_environment("KDE") ==
           SB_DESKTOP_KDE;
}

static bool
sb_test_environment_gnome(void)
{
    return sb_detect_environment("GNOME") ==
           SB_DESKTOP_GNOME;
}

static bool
sb_test_environment_xfce(void)
{
    return sb_detect_environment("XFCE") ==
           SB_DESKTOP_XFCE;
}

static bool
sb_test_environment_wayland(void)
{
    return sb_detect_environment("Hyprland") ==
           SB_DESKTOP_HYPRLAND;
}

static bool
sb_test_environment_unknown(void)
{
    return sb_detect_environment("unknown") ==
           SB_DESKTOP_UNKNOWN;
}

static bool
sb_test_https(void)
{
    return sb_url_valid(
        "https://github.com/vitte-lang/vitte"
    );
}

static bool
sb_test_http(void)
{
    return sb_url_valid("http://localhost:8080");
}

static bool
sb_test_invalid_url(void)
{
    return !sb_url_valid("javascript:alert(1)");
}

static bool
sb_test_invalid_url_whitespace(void)
{
    return !sb_url_valid("https://example.com/a b");
}

static bool
sb_test_empty_host(void)
{
    return !sb_url_valid("https:///path");
}

static bool
sb_test_desktop_id(void)
{
    return sb_desktop_id_valid(
        "org.vitte.Shoebill"
    );
}

static bool
sb_test_desktop_id_invalid(void)
{
    return !sb_desktop_id_valid(
        "../../invalid"
    );
}

static bool
sb_test_mime(void)
{
    return sb_mime_valid("text/x-vitte") &&
           sb_mime_valid("text/x-vitte-library");
}

static bool
sb_test_invalid_mime(void)
{
    return !sb_mime_valid("text/plain\ninvalid");
}

static bool
sb_test_exec_encoding(void)
{
    char output[256];

    return sb_encode_exec(
        "/usr/local/bin/shoebill",
        output,
        sizeof(output)
    ) &&
    strcmp(
        output,
        "\"/usr/local/bin/shoebill\""
    ) == 0;
}

static bool
sb_test_exec_percent(void)
{
    char output[256];

    return sb_encode_exec(
        "/tmp/shoebill%F",
        output,
        sizeof(output)
    ) &&
    strcmp(
        output,
        "\"/tmp/shoebill%%F\""
    ) == 0;
}

static bool
sb_test_exec_invalid(void)
{
    char output[256];

    return !sb_encode_exec(
        "relative/path",
        output,
        sizeof(output)
    );
}

static bool
sb_test_find_executable(void)
{
    char output[SB_DESKTOP_MAX_PATH];

    return sb_find_executable(
        "/bin/sh",
        output,
        sizeof(output)
    );
}

static bool
sb_test_bytes(void)
{
    const uint8_t input[] = {
        'V', 'i', 't', 't', 'e'
    };

    char output[16];

    return sb_bytes_to_string(
        input,
        sizeof(input),
        output,
        sizeof(output)
    ) && strcmp(output, "Vitte") == 0;
}

static bool
sb_test_embedded_null(void)
{
    const uint8_t input[] = {
        'a', 0, 'b'
    };

    char output[16];

    return !sb_bytes_to_string(
        input,
        sizeof(input),
        output,
        sizeof(output)
    );
}

static bool
sb_test_directory_name(void)
{
    return strcmp(
        shoebill_freebsd_desktop_directory_name(
            SB_DIRECTORY_CONFIG
        ),
        "config"
    ) == 0;
}

static bool
sb_test_abi(void)
{
    return shoebill_freebsd_desktop_abi_version() ==
           SB_DESKTOP_ABI_VERSION;
}

static bool
sb_test_clock(void)
{
    return sb_now_ns() > 0;
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillDesktopTest;

static const ShoebillDesktopTest sb_tests[] = {
    {"path_join", sb_test_path_join},
    {"path_join_separator", sb_test_path_join_separator},
    {"absolute_path", sb_test_absolute_path},
    {"copy", sb_test_copy},
    {"copy_overflow", sb_test_copy_overflow},
    {"copy_output", sb_test_copy_output},
    {"size_query", sb_test_size_query},
    {"environment_kde", sb_test_environment_kde},
    {"environment_gnome", sb_test_environment_gnome},
    {"environment_xfce", sb_test_environment_xfce},
    {"environment_wayland", sb_test_environment_wayland},
    {"environment_unknown", sb_test_environment_unknown},
    {"https", sb_test_https},
    {"http", sb_test_http},
    {"invalid_url", sb_test_invalid_url},
    {"invalid_url_whitespace", sb_test_invalid_url_whitespace},
    {"empty_host", sb_test_empty_host},
    {"desktop_id", sb_test_desktop_id},
    {"desktop_id_invalid", sb_test_desktop_id_invalid},
    {"mime", sb_test_mime},
    {"invalid_mime", sb_test_invalid_mime},
    {"exec_encoding", sb_test_exec_encoding},
    {"exec_percent", sb_test_exec_percent},
    {"exec_invalid", sb_test_exec_invalid},
    {"find_executable", sb_test_find_executable},
    {"bytes", sb_test_bytes},
    {"embedded_null", sb_test_embedded_null},
    {"directory_name", sb_test_directory_name},
    {"abi", sb_test_abi},
    {"clock", sb_test_clock}
};

uint32_t
shoebill_freebsd_desktop_self_test_count(void)
{
    return sizeof(sb_tests) / sizeof(sb_tests[0]);
}

int32_t
shoebill_freebsd_desktop_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_desktop_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_freebsd_desktop_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_desktop_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        bool passed = sb_tests[i].function();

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

#ifdef SHOEBILL_FREEBSD_DESKTOP_TEST_MAIN

int main(void)
{
    printf("Shoebill FreeBSD Desktop Backend\n");
    printf("================================\n\n");

    if (shoebill_freebsd_desktop_init() !=
        SB_DESKTOP_OK) {

        fprintf(
            stderr,
            "Initialization failed: %s\n",
            shoebill_freebsd_desktop_last_error()
        );

        return EXIT_FAILURE;
    }

    printf(
        "Backend: %s\n",
        shoebill_freebsd_desktop_backend()
    );

    printf(
        "Architecture: %s\n",
        shoebill_freebsd_desktop_architecture()
    );

    printf(
        "Desktop: %s\n",
        shoebill_freebsd_desktop_environment_name(
            shoebill_freebsd_desktop_environment()
        )
    );

    printf(
        "Display: %s\n",
        shoebill_freebsd_desktop_display_name(
            shoebill_freebsd_desktop_display_server()
        )
    );

    printf(
        "Theme: %s\n",
        shoebill_freebsd_desktop_theme_name(
            shoebill_freebsd_desktop_theme()
        )
    );

    printf(
        "Capabilities: 0x%08x\n\n",
        shoebill_freebsd_desktop_capabilities()
    );

    for (int32_t i = 0;
         i < SB_DIRECTORY_COUNT;
         ++i) {

        uint8_t path[SB_DESKTOP_MAX_PATH];

        int64_t length =
            shoebill_freebsd_desktop_directory(
                i,
                path,
                sizeof(path)
            );

        printf(
            "%-16s %s\n",
            shoebill_freebsd_desktop_directory_name(i),
            length >= 0
                ? (const char *)path
                : "(unavailable)"
        );
    }

    printf("\n");

    int32_t failures =
        shoebill_freebsd_desktop_self_test_verbose();

    int32_t status =
        shoebill_freebsd_desktop_shutdown();

    return failures == 0 &&
           status == SB_DESKTOP_OK
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
