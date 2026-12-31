// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Linux desktop integration
 *
 * File: native/linux/desktop.c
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
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <pwd.h>
#include <time.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DESKTOP_ABI_VERSION  1
#define SB_DESKTOP_MAX_PATH     4096
#define SB_DESKTOP_MAX_URL      8192
#define SB_DESKTOP_MAX_CHILDREN 128
#define SB_DESKTOP_MAX_ARGS     64
#define SB_DESKTOP_MAX_TEXT     65536
#define SB_DESKTOP_APP_NAME     "Shoebill"
#define SB_DESKTOP_APP_ID       "org.vitte.shoebill"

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
    SB_DESKTOP_RIVER = 17,
    SB_DESKTOP_COSMIC = 18,
    SB_DESKTOP_UNITY = 19,
    SB_DESKTOP_PANTHEON = 20,
    SB_DESKTOP_DEEPIN = 21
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
 * Appearance
 * ============================================================ */

enum {
    SB_THEME_UNKNOWN = 0,
    SB_THEME_LIGHT = 1,
    SB_THEME_DARK = 2,
    SB_THEME_SYSTEM = 3
};

/* ============================================================
 * Standard directories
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
    SB_DIRECTORY_RECOVERY = 20,
    SB_DIRECTORY_TRASH = 21,
    SB_DIRECTORY_FONTS = 22,
    SB_DIRECTORY_THEMES = 23,
    SB_DIRECTORY_SNIPPETS = 24,
    SB_DIRECTORY_WORKSPACES = 25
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
 * Desktop capabilities
 * ============================================================ */

#define SB_CAP_X11              (UINT64_C(1) << 0)
#define SB_CAP_WAYLAND          (UINT64_C(1) << 1)
#define SB_CAP_OPEN_FILE        (UINT64_C(1) << 2)
#define SB_CAP_OPEN_URL         (UINT64_C(1) << 3)
#define SB_CAP_NOTIFICATIONS    (UINT64_C(1) << 4)
#define SB_CAP_CLIPBOARD        (UINT64_C(1) << 5)
#define SB_CAP_PRIMARY          (UINT64_C(1) << 6)
#define SB_CAP_TERMINAL         (UINT64_C(1) << 7)
#define SB_CAP_FILE_MANAGER     (UINT64_C(1) << 8)
#define SB_CAP_MIME             (UINT64_C(1) << 9)
#define SB_CAP_DBUS             (UINT64_C(1) << 10)
#define SB_CAP_PORTAL_CLIENT    (UINT64_C(1) << 11)
#define SB_CAP_AUTOSTART        (UINT64_C(1) << 12)
#define SB_CAP_DESKTOP_ENTRY    (UINT64_C(1) << 13)
#define SB_CAP_XDG_DIRECTORIES  (UINT64_C(1) << 14)

/* ============================================================
 * Desktop events
 * ============================================================ */

#define SB_EVENT_NONE           UINT32_C(0)
#define SB_EVENT_APPEARANCE     (UINT32_C(1) << 0)
#define SB_EVENT_DISPLAY        (UINT32_C(1) << 1)
#define SB_EVENT_DESKTOP        (UINT32_C(1) << 2)
#define SB_EVENT_LOCALE         (UINT32_C(1) << 3)
#define SB_EVENT_SCALE          (UINT32_C(1) << 4)
#define SB_EVENT_CHILD_EXIT     (UINT32_C(1) << 5)

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    int32_t desktop;
    int32_t display;
    int32_t appearance;

    double scale;

    bool graphical;
    bool remote;
    bool sandboxed;
    bool dbus_available;

    uint64_t capabilities;

    char desktop_name[128];
    char session_name[128];
    char locale[128];

} SbLinuxDesktopInformation;

typedef struct {
    bool used;

    pid_t pid;

    int64_t started_ns;

} SbLinuxDesktopChild;

typedef struct {
    uint64_t processes_started;
    uint64_t processes_completed;
    uint64_t processes_failed;

    uint64_t files_opened;
    uint64_t urls_opened;
    uint64_t notifications_sent;

    uint64_t terminals_opened;
    uint64_t directories_opened;

    uint64_t desktop_entries_written;
    uint64_t mime_operations;

    uint64_t polls;
    uint64_t errors;

} SbLinuxDesktopStatistics;

/* ============================================================
 * Global state
 * ============================================================ */

static bool sb_initialized;

static SbLinuxDesktopChild
    sb_children[SB_DESKTOP_MAX_CHILDREN];

static SbLinuxDesktopStatistics sb_statistics;

static SbLinuxDesktopInformation sb_previous;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char sb_last_error[512];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t sb_errno_status(int value)
{
    switch (value) {
        case 0:
            return SB_DESKTOP_OK;

        case EINVAL:
            return SB_DESKTOP_INVALID;

        case ENOENT:
        case ESRCH:
            return SB_DESKTOP_NOT_FOUND;

        case EACCES:
        case EPERM:
            return SB_DESKTOP_PERMISSION;

        case ENOMEM:
            return SB_DESKTOP_NO_MEMORY;

        case EBUSY:
            return SB_DESKTOP_BUSY;

        case ENOSYS:
        case ENOTSUP:
            return SB_DESKTOP_UNSUPPORTED;

        case EOVERFLOW:
        case ENAMETOOLONG:
            return SB_DESKTOP_OVERFLOW;

        case ETIMEDOUT:
            return SB_DESKTOP_TIMEOUT;

        default:
            return SB_DESKTOP_ERROR;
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

    ++sb_statistics.errors;

    return status;
}

static int32_t sb_system_error(const char *operation)
{
    int saved = errno;

    char message[512];

    snprintf(
        message,
        sizeof(message),
        "%s: %s",
        operation,
        strerror(saved)
    );

    return sb_error(
        sb_errno_status(saved),
        saved,
        message
    );
}

static void sb_clear_error(void)
{
    sb_last_status = SB_DESKTOP_OK;
    sb_last_errno = 0;
    sb_last_error[0] = '\0';
}

/* ============================================================
 * Time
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

/* ============================================================
 * String utilities
 * ============================================================ */

static bool sb_nonempty(const char *value)
{
    return value && value[0] != '\0';
}

static bool sb_env_exists(const char *name)
{
    return sb_nonempty(getenv(name));
}

static bool sb_contains(
    const char *value,
    const char *pattern
)
{
    return value &&
        pattern &&
        strcasestr(value, pattern) != NULL;
}

static int64_t sb_copy_string(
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

static bool sb_has_control_characters(const char *value)
{
    if (!value) {
        return true;
    }

    while (*value) {
        unsigned char byte = (unsigned char)*value++;

        if (byte < 32 || byte == 127) {
            return true;
        }
    }

    return false;
}

/* ============================================================
 * Path utilities
 * ============================================================ */

static bool sb_absolute_path(const char *path)
{
    return path &&
        path[0] == '/' &&
        strlen(path) < SB_DESKTOP_MAX_PATH;
}

static int32_t sb_join_path(
    char *output,
    size_t capacity,
    const char *base,
    const char *suffix
)
{
    if (!output ||
        capacity == 0 ||
        !sb_nonempty(base) ||
        !suffix) {

        return SB_DESKTOP_INVALID;
    }

    size_t length = strlen(base);

    int result = snprintf(
        output,
        capacity,
        "%s%s%s",
        base,
        base[length - 1] == '/' ? "" : "/",
        suffix
    );

    if (result < 0 ||
        (size_t)result >= capacity) {

        output[0] = '\0';

        return SB_DESKTOP_OVERFLOW;
    }

    return SB_DESKTOP_OK;
}

static bool sb_is_directory(const char *path)
{
    struct stat information;

    return path &&
        stat(path, &information) == 0 &&
        S_ISDIR(information.st_mode);
}

static bool sb_is_file(const char *path)
{
    struct stat information;

    return path &&
        stat(path, &information) == 0 &&
        S_ISREG(information.st_mode);
}

static bool sb_is_executable(const char *path)
{
    return sb_is_file(path) &&
        access(path, X_OK) == 0;
}

static int32_t sb_home_directory(
    char *output,
    size_t capacity
)
{
    const char *home = getenv("HOME");

    if (sb_absolute_path(home)) {
        int64_t result = sb_copy_string(
            home,
            (uint8_t *)output,
            capacity
        );

        return result < 0
            ? (int32_t)result
            : SB_DESKTOP_OK;
    }

    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int status = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (status != 0 ||
        !result ||
        !sb_absolute_path(entry.pw_dir)) {

        return SB_DESKTOP_NOT_FOUND;
    }

    int64_t copied = sb_copy_string(
        entry.pw_dir,
        (uint8_t *)output,
        capacity
    );

    return copied < 0
        ? (int32_t)copied
        : SB_DESKTOP_OK;
}

/* ============================================================
 * XDG directory resolution
 * ============================================================ */

static int32_t sb_xdg_directory(
    const char *variable,
    const char *fallback,
    char *output,
    size_t capacity
)
{
    const char *value = getenv(variable);

    if (sb_absolute_path(value)) {
        int64_t result = sb_copy_string(
            value,
            (uint8_t *)output,
            capacity
        );

        return result < 0
            ? (int32_t)result
            : SB_DESKTOP_OK;
    }

    char home[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_home_directory(
        home,
        sizeof(home)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return sb_join_path(
        output,
        capacity,
        home,
        fallback
    );
}

static int32_t sb_runtime_directory(
    char *output,
    size_t capacity
)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");

    if (!sb_absolute_path(runtime)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    struct stat information;

    if (stat(runtime, &information) != 0) {
        return sb_system_error("stat");
    }

    if (!S_ISDIR(information.st_mode) ||
        information.st_uid != getuid() ||
        (information.st_mode & 0777) != 0700) {

        return SB_DESKTOP_PERMISSION;
    }

    int64_t result = sb_copy_string(
        runtime,
        (uint8_t *)output,
        capacity
    );

    return result < 0
        ? (int32_t)result
        : SB_DESKTOP_OK;
}

/* ============================================================
 * XDG user-dirs.dirs parser
 *
 * No shell execution or command substitution.
 * ============================================================ */

static int32_t sb_user_directory(
    const char *key,
    const char *fallback,
    char *output,
    size_t capacity
)
{
    char config[SB_DESKTOP_MAX_PATH];
    char home[SB_DESKTOP_MAX_PATH];
    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_home_directory(
        home,
        sizeof(home)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_xdg_directory(
        "XDG_CONFIG_HOME",
        ".config",
        config,
        sizeof(config)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_join_path(
        path,
        sizeof(path),
        config,
        "user-dirs.dirs"
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    FILE *file = fopen(path, "r");

    if (file) {
        char line[SB_DESKTOP_MAX_PATH + 256];

        size_t key_length = strlen(key);

        while (fgets(line, sizeof(line), file)) {
            char *cursor = line;

            while (*cursor == ' ' || *cursor == '\t') {
                ++cursor;
            }

            if (strncmp(cursor, key, key_length) != 0 ||
                cursor[key_length] != '=') {

                continue;
            }

            cursor += key_length + 1;

            if (*cursor++ != '"') {
                continue;
            }

            char decoded[SB_DESKTOP_MAX_PATH];

            size_t length = 0;

            bool valid = true;
            bool closed = false;

            if (strncmp(cursor, "$HOME", 5) == 0 &&
                (cursor[5] == '/' || cursor[5] == '"')) {

                length = strlen(home);

                memcpy(decoded, home, length);

                cursor += 5;
            }

            while (*cursor) {
                if (*cursor == '"') {
                    closed = true;
                    break;
                }

                char value = *cursor++;

                if (value == '\\') {
                    value = *cursor++;

                    if (value != '\\' &&
                        value != '"' &&
                        value != '$' &&
                        value != '`') {

                        valid = false;
                        break;
                    }

                } else if (value == '$' || value == '`') {
                    valid = false;
                    break;
                }

                if ((unsigned char)value < 32 ||
                    length + 1 >= sizeof(decoded)) {

                    valid = false;
                    break;
                }

                decoded[length++] = value;
            }

            decoded[length] = '\0';

            if (valid &&
                closed &&
                sb_absolute_path(decoded)) {

                fclose(file);

                int64_t copied = sb_copy_string(
                    decoded,
                    (uint8_t *)output,
                    capacity
                );

                return copied < 0
                    ? (int32_t)copied
                    : SB_DESKTOP_OK;
            }
        }

        fclose(file);
    }

    return sb_join_path(
        output,
        capacity,
        home,
        fallback
    );
}

/* ============================================================
 * Application directories
 * ============================================================ */

static int32_t sb_application_directory(
    const char *variable,
    const char *fallback,
    const char *suffix,
    char *output,
    size_t capacity
)
{
    char base[SB_DESKTOP_MAX_PATH];
    char application[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_xdg_directory(
        variable,
        fallback,
        base,
        sizeof(base)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_join_path(
        application,
        sizeof(application),
        base,
        "shoebill"
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    if (!suffix || !suffix[0]) {
        int64_t copied = sb_copy_string(
            application,
            (uint8_t *)output,
            capacity
        );

        return copied < 0
            ? (int32_t)copied
            : SB_DESKTOP_OK;
    }

    return sb_join_path(
        output,
        capacity,
        application,
        suffix
    );
}

/* ============================================================
 * Directory dispatcher
 * ============================================================ */

static int32_t sb_directory(
    int32_t type,
    char *output,
    size_t capacity
)
{
    switch (type) {
        case SB_DIRECTORY_HOME:
            return sb_home_directory(output, capacity);

        case SB_DIRECTORY_CONFIG:
            return sb_application_directory(
                "XDG_CONFIG_HOME", ".config",
                NULL, output, capacity
            );

        case SB_DIRECTORY_DATA:
            return sb_application_directory(
                "XDG_DATA_HOME", ".local/share",
                NULL, output, capacity
            );

        case SB_DIRECTORY_CACHE:
            return sb_application_directory(
                "XDG_CACHE_HOME", ".cache",
                NULL, output, capacity
            );

        case SB_DIRECTORY_STATE:
            return sb_application_directory(
                "XDG_STATE_HOME", ".local/state",
                NULL, output, capacity
            );

        case SB_DIRECTORY_RUNTIME:
            return sb_runtime_directory(output, capacity);

        case SB_DIRECTORY_DESKTOP:
            return sb_user_directory(
                "XDG_DESKTOP_DIR",
                "Desktop", output, capacity
            );

        case SB_DIRECTORY_DOCUMENTS:
            return sb_user_directory(
                "XDG_DOCUMENTS_DIR",
                "Documents", output, capacity
            );

        case SB_DIRECTORY_DOWNLOADS:
            return sb_user_directory(
                "XDG_DOWNLOAD_DIR",
                "Downloads", output, capacity
            );

        case SB_DIRECTORY_MUSIC:
            return sb_user_directory(
                "XDG_MUSIC_DIR",
                "Music", output, capacity
            );

        case SB_DIRECTORY_PICTURES:
            return sb_user_directory(
                "XDG_PICTURES_DIR",
                "Pictures", output, capacity
            );

        case SB_DIRECTORY_VIDEOS:
            return sb_user_directory(
                "XDG_VIDEOS_DIR",
                "Videos", output, capacity
            );

        case SB_DIRECTORY_PUBLIC:
            return sb_user_directory(
                "XDG_PUBLICSHARE_DIR",
                "Public", output, capacity
            );

        case SB_DIRECTORY_TEMPLATES:
            return sb_user_directory(
                "XDG_TEMPLATES_DIR",
                "Templates", output, capacity
            );

        case SB_DIRECTORY_LOGS:
            return sb_application_directory(
                "XDG_STATE_HOME", ".local/state",
                "logs", output, capacity
            );

        case SB_DIRECTORY_EXTENSIONS:
            return sb_application_directory(
                "XDG_DATA_HOME", ".local/share",
                "extensions", output, capacity
            );

        case SB_DIRECTORY_RECOVERY:
            return sb_application_directory(
                "XDG_STATE_HOME", ".local/state",
                "recovery", output, capacity
            );

        case SB_DIRECTORY_THEMES:
            return sb_application_directory(
                "XDG_DATA_HOME", ".local/share",
                "themes", output, capacity
            );

        case SB_DIRECTORY_SNIPPETS:
            return sb_application_directory(
                "XDG_DATA_HOME", ".local/share",
                "snippets", output, capacity
            );

        case SB_DIRECTORY_WORKSPACES:
            return sb_application_directory(
                "XDG_STATE_HOME", ".local/state",
                "workspaces", output, capacity
            );

        case SB_DIRECTORY_TEMPORARY: {
            const char *temporary = getenv("TMPDIR");

            if (!sb_absolute_path(temporary) ||
                !sb_is_directory(temporary)) {

                temporary = "/tmp";
            }

            int64_t copied = sb_copy_string(
                temporary,
                (uint8_t *)output,
                capacity
            );

            return copied < 0
                ? (int32_t)copied
                : SB_DESKTOP_OK;
        }

        case SB_DIRECTORY_APPLICATIONS:
        case SB_DIRECTORY_ICONS:
        case SB_DIRECTORY_AUTOSTART:
        case SB_DIRECTORY_TRASH:
        case SB_DIRECTORY_FONTS: {
            char base[SB_DESKTOP_MAX_PATH];

            bool autostart =
                type == SB_DIRECTORY_AUTOSTART;

            int32_t status = sb_xdg_directory(
                autostart
                    ? "XDG_CONFIG_HOME"
                    : "XDG_DATA_HOME",
                autostart
                    ? ".config"
                    : ".local/share",
                base,
                sizeof(base)
            );

            if (status != SB_DESKTOP_OK) {
                return status;
            }

            const char *suffix;

            switch (type) {
                case SB_DIRECTORY_APPLICATIONS:
                    suffix = "applications";
                    break;

                case SB_DIRECTORY_ICONS:
                    suffix = "icons";
                    break;

                case SB_DIRECTORY_AUTOSTART:
                    suffix = "autostart";
                    break;

                case SB_DIRECTORY_TRASH:
                    suffix = "Trash";
                    break;

                default:
                    suffix = "fonts";
                    break;
            }

            return sb_join_path(
                output,
                capacity,
                base,
                suffix
            );
        }

        default:
            return SB_DESKTOP_INVALID;
    }
}

/* ============================================================
 * Directory creation
 * ============================================================ */

static int32_t sb_mkdir_recursive(const char *path)
{
    if (!sb_absolute_path(path)) {
        return SB_DESKTOP_INVALID;
    }

    char buffer[SB_DESKTOP_MAX_PATH];

    memcpy(buffer, path, strlen(path) + 1);

    for (char *cursor = buffer + 1;
         *cursor;
         ++cursor) {

        if (*cursor != '/') {
            continue;
        }

        *cursor = '\0';

        if (mkdir(buffer, 0700) != 0 &&
            errno != EEXIST) {

            return sb_system_error("mkdir");
        }

        if (!sb_is_directory(buffer)) {
            return SB_DESKTOP_INVALID;
        }

        *cursor = '/';
    }

    if (mkdir(buffer, 0700) != 0 &&
        errno != EEXIST) {

        return sb_system_error("mkdir");
    }

    return sb_is_directory(buffer)
        ? SB_DESKTOP_OK
        : SB_DESKTOP_INVALID;
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static int32_t sb_find_executable(
    const char *name,
    char *output,
    size_t capacity
)
{
    if (!sb_nonempty(name) ||
        !output ||
        capacity == 0) {

        return SB_DESKTOP_INVALID;
    }

    if (name[0] == '/') {
        if (!sb_is_executable(name)) {
            return SB_DESKTOP_NOT_FOUND;
        }

        int64_t copied = sb_copy_string(
            name,
            (uint8_t *)output,
            capacity
        );

        return copied < 0
            ? (int32_t)copied
            : SB_DESKTOP_OK;
    }

    if (strchr(name, '/')) {
        return SB_DESKTOP_INVALID;
    }

    const char *path = getenv("PATH");

    if (!sb_nonempty(path)) {
        path = "/usr/local/bin:/usr/bin:/bin";
    }

    const char *cursor = path;

    while (*cursor) {
        const char *end = strchr(cursor, ':');

        size_t length = end
            ? (size_t)(end - cursor)
            : strlen(cursor);

        if (length > 0 &&
            length < SB_DESKTOP_MAX_PATH &&
            cursor[0] == '/') {

            char directory[SB_DESKTOP_MAX_PATH];
            char candidate[SB_DESKTOP_MAX_PATH];

            memcpy(directory, cursor, length);
            directory[length] = '\0';

            if (sb_join_path(
                    candidate,
                    sizeof(candidate),
                    directory,
                    name
                ) == SB_DESKTOP_OK &&
                sb_is_executable(candidate)) {

                int64_t copied = sb_copy_string(
                    candidate,
                    (uint8_t *)output,
                    capacity
                );

                return copied < 0
                    ? (int32_t)copied
                    : SB_DESKTOP_OK;
            }
        }

        if (!end) {
            break;
        }

        cursor = end + 1;
    }

    return SB_DESKTOP_NOT_FOUND;
}

static bool sb_command_available(const char *name)
{
    char path[SB_DESKTOP_MAX_PATH];

    return sb_find_executable(
        name,
        path,
        sizeof(path)
    ) == SB_DESKTOP_OK;
}

/* ============================================================
 * Desktop detection
 * ============================================================ */

static int32_t sb_detect_desktop(void)
{
    const char *desktop = getenv("XDG_CURRENT_DESKTOP");

    if (!sb_nonempty(desktop)) {
        desktop = getenv("XDG_SESSION_DESKTOP");
    }

    if (!sb_nonempty(desktop)) {
        desktop = getenv("DESKTOP_SESSION");
    }

    if (sb_env_exists("HYPRLAND_INSTANCE_SIGNATURE")) {
        return SB_DESKTOP_HYPRLAND;
    }

    if (sb_env_exists("SWAYSOCK")) {
        return SB_DESKTOP_SWAY;
    }

    if (sb_contains(desktop, "cosmic"))
        return SB_DESKTOP_COSMIC;

    if (sb_contains(desktop, "cinnamon"))
        return SB_DESKTOP_CINNAMON;

    if (sb_contains(desktop, "budgie"))
        return SB_DESKTOP_BUDGIE;

    if (sb_contains(desktop, "unity"))
        return SB_DESKTOP_UNITY;

    if (sb_contains(desktop, "pantheon"))
        return SB_DESKTOP_PANTHEON;

    if (sb_contains(desktop, "deepin"))
        return SB_DESKTOP_DEEPIN;

    if (sb_contains(desktop, "kde") ||
        sb_contains(desktop, "plasma") ||
        sb_env_exists("KDE_FULL_SESSION"))
        return SB_DESKTOP_KDE;

    if (sb_contains(desktop, "gnome"))
        return SB_DESKTOP_GNOME;

    if (sb_contains(desktop, "xfce"))
        return SB_DESKTOP_XFCE;

    if (sb_contains(desktop, "mate"))
        return SB_DESKTOP_MATE;

    if (sb_contains(desktop, "lxqt"))
        return SB_DESKTOP_LXQT;

    if (sb_contains(desktop, "lxde"))
        return SB_DESKTOP_LXDE;

    if (sb_contains(desktop, "enlightenment"))
        return SB_DESKTOP_ENLIGHTENMENT;

    if (sb_contains(desktop, "hyprland"))
        return SB_DESKTOP_HYPRLAND;

    if (sb_contains(desktop, "sway"))
        return SB_DESKTOP_SWAY;

    if (sb_contains(desktop, "wayfire"))
        return SB_DESKTOP_WAYFIRE;

    if (sb_contains(desktop, "labwc"))
        return SB_DESKTOP_LABWC;

    if (sb_contains(desktop, "river"))
        return SB_DESKTOP_RIVER;

    if (sb_contains(desktop, "openbox"))
        return SB_DESKTOP_OPENBOX;

    if (sb_contains(desktop, "fluxbox"))
        return SB_DESKTOP_FLUXBOX;

    if (sb_contains(desktop, "i3"))
        return SB_DESKTOP_I3;

    return SB_DESKTOP_UNKNOWN;
}

static int32_t sb_detect_display(void)
{
    const char *session = getenv("XDG_SESSION_TYPE");

    if (sb_env_exists("WAYLAND_DISPLAY")) {
        return SB_DISPLAY_WAYLAND;
    }

    if (session &&
        strcasecmp(session, "wayland") == 0) {

        return SB_DISPLAY_WAYLAND;
    }

    if (sb_env_exists("DISPLAY")) {
        return SB_DISPLAY_X11;
    }

    if (session &&
        strcasecmp(session, "x11") == 0) {

        return SB_DISPLAY_X11;
    }

    return SB_DISPLAY_HEADLESS;
}

static bool sb_graphical(void)
{
    int32_t display = sb_detect_display();

    return display == SB_DISPLAY_X11 ||
        display == SB_DISPLAY_WAYLAND;
}

static bool sb_remote(void)
{
    return sb_env_exists("SSH_CONNECTION") ||
        sb_env_exists("SSH_CLIENT") ||
        sb_env_exists("SSH_TTY");
}

static bool sb_sandboxed(void)
{
    return access("/.flatpak-info", F_OK) == 0 ||
        sb_env_exists("SNAP") ||
        sb_env_exists("FLATPAK_ID");
}

/* ============================================================
 * Appearance detection
 *
 * Environment and configuration heuristics.
 * ============================================================ */

static int32_t sb_detect_appearance(void)
{
    const char *override = getenv("SHOEBILL_THEME");

    if (override) {
        if (strcasecmp(override, "dark") == 0)
            return SB_THEME_DARK;

        if (strcasecmp(override, "light") == 0)
            return SB_THEME_LIGHT;
    }

    const char *gtk = getenv("GTK_THEME");

    if (sb_nonempty(gtk)) {
        if (sb_contains(gtk, "dark"))
            return SB_THEME_DARK;

        if (sb_contains(gtk, "light"))
            return SB_THEME_LIGHT;
    }

    char config[SB_DESKTOP_MAX_PATH];
    char path[SB_DESKTOP_MAX_PATH];

    if (sb_xdg_directory(
            "XDG_CONFIG_HOME",
            ".config",
            config,
            sizeof(config)
        ) != SB_DESKTOP_OK) {

        return SB_THEME_UNKNOWN;
    }

    const char *files[] = {
        "gtk-4.0/settings.ini",
        "gtk-3.0/settings.ini",
        "kdeglobals"
    };

    for (size_t i = 0;
         i < sizeof(files) / sizeof(files[0]);
         ++i) {

        if (sb_join_path(
                path,
                sizeof(path),
                config,
                files[i]
            ) != SB_DESKTOP_OK) {

            continue;
        }

        FILE *file = fopen(path, "r");

        if (!file) {
            continue;
        }

        char line[1024];

        while (fgets(line, sizeof(line), file)) {
            if (sb_contains(
                    line,
                    "gtk-application-prefer-dark-theme"
                )) {

                char *value = strchr(line, '=');

                if (value) {
                    ++value;

                    while (isspace((unsigned char)*value))
                        ++value;

                    if (*value == '1' ||
                        strncasecmp(value, "true", 4) == 0) {

                        fclose(file);
                        return SB_THEME_DARK;
                    }
                }
            }

            if (strncmp(line, "ColorScheme=", 12) == 0 ||
                strncmp(line, "gtk-theme-name=", 15) == 0) {

                if (sb_contains(line, "dark")) {
                    fclose(file);
                    return SB_THEME_DARK;
                }

                if (sb_contains(line, "light")) {
                    fclose(file);
                    return SB_THEME_LIGHT;
                }
            }
        }

        fclose(file);
    }

    return SB_THEME_UNKNOWN;
}

/* ============================================================
 * Display scaling
 * ============================================================ */

static double sb_detect_scale(void)
{
    const char *variables[] = {
        "SHOEBILL_SCALE",
        "QT_SCALE_FACTOR",
        "GDK_SCALE"
    };

    for (size_t i = 0;
         i < sizeof(variables) / sizeof(variables[0]);
         ++i) {

        const char *value = getenv(variables[i]);

        if (!sb_nonempty(value)) {
            continue;
        }

        char *end = NULL;

        errno = 0;

        double scale = strtod(value, &end);

        if (errno == 0 &&
            end &&
            *end == '\0' &&
            scale >= 0.5 &&
            scale <= 8.0) {

            return scale;
        }
    }

    return 1.0;
}

/* ============================================================
 * Child process management
 * ============================================================ */

static SbLinuxDesktopChild *sb_child_slot(void)
{
    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (!sb_children[i].used) {
            return &sb_children[i];
        }
    }

    return NULL;
}

static uint32_t sb_reap_children(void)
{
    uint32_t completed = 0;

    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        SbLinuxDesktopChild *child = &sb_children[i];

        if (!child->used) {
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

        if (result < 0) {
            if (errno == ECHILD) {
                memset(child, 0, sizeof(*child));
            }

            continue;
        }

        if (!WIFEXITED(status) ||
            WEXITSTATUS(status) != 0) {

            ++sb_statistics.processes_failed;
        }

        ++sb_statistics.processes_completed;
        ++completed;

        memset(child, 0, sizeof(*child));
    }

    return completed;
}

static int32_t sb_spawn(
    const char *executable,
    char *const arguments[]
)
{
    if (!sb_initialized) {
        return SB_DESKTOP_NOT_READY;
    }

    if (!sb_nonempty(executable) ||
        !arguments ||
        !arguments[0]) {

        return SB_DESKTOP_INVALID;
    }

    sb_reap_children();

    SbLinuxDesktopChild *child = sb_child_slot();

    if (!child) {
        return SB_DESKTOP_BUSY;
    }

    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_find_executable(
        executable,
        path,
        sizeof(path)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    posix_spawn_file_actions_t actions;

    int result = posix_spawn_file_actions_init(&actions);

    if (result != 0) {
        errno = result;
        return sb_system_error("spawn actions");
    }

    result = posix_spawn_file_actions_addopen(
        &actions,
        STDIN_FILENO,
        "/dev/null",
        O_RDONLY,
        0
    );

    if (result == 0) {
        result = posix_spawn_file_actions_addopen(
            &actions,
            STDOUT_FILENO,
            "/dev/null",
            O_WRONLY,
            0
        );
    }

    if (result == 0) {
        result = posix_spawn_file_actions_addopen(
            &actions,
            STDERR_FILENO,
            "/dev/null",
            O_WRONLY,
            0
        );
    }

    if (result != 0) {
        posix_spawn_file_actions_destroy(&actions);

        errno = result;

        return sb_system_error("spawn redirection");
    }

    posix_spawnattr_t attributes;

    result = posix_spawnattr_init(&attributes);

    if (result != 0) {
        posix_spawn_file_actions_destroy(&actions);

        errno = result;

        return sb_system_error("spawn attributes");
    }

    sigset_t mask;

    sigemptyset(&mask);

    result = posix_spawnattr_setsigmask(
        &attributes,
        &mask
    );

    if (result == 0) {
        result = posix_spawnattr_setflags(
            &attributes,
            POSIX_SPAWN_SETSIGMASK
        );
    }

    pid_t pid = -1;

    if (result == 0) {
        result = posix_spawn(
            &pid,
            path,
            &actions,
            &attributes,
            arguments,
            environ
        );
    }

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);

    if (result != 0) {
        ++sb_statistics.processes_failed;

        errno = result;

        return sb_system_error("posix_spawn");
    }

    child->used = true;
    child->pid = pid;
    child->started_ns = sb_monotonic_ns();

    ++sb_statistics.processes_started;

    return SB_DESKTOP_OK;
}

/* ============================================================
 * URL validation
 * ============================================================ */

static bool sb_valid_url(const char *url)
{
    if (!sb_nonempty(url) ||
        strlen(url) >= SB_DESKTOP_MAX_URL ||
        sb_has_control_characters(url)) {

        return false;
    }

    if (strncasecmp(url, "https://", 8) == 0) {
        return url[8] != '\0';
    }

    if (strncasecmp(url, "http://", 7) == 0) {
        return url[7] != '\0';
    }

    if (strncasecmp(url, "mailto:", 7) == 0) {
        return url[7] != '\0';
    }

    return false;
}

/* ============================================================
 * Open files and URLs
 * ============================================================ */

static int32_t sb_open_target(const char *target)
{
    if (!sb_graphical()) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    if (sb_command_available("xdg-open")) {
        char *arguments[] = {
            "xdg-open",
            (char *)target,
            NULL
        };

        return sb_spawn("xdg-open", arguments);
    }

    if (sb_command_available("gio")) {
        char *arguments[] = {
            "gio",
            "open",
            (char *)target,
            NULL
        };

        return sb_spawn("gio", arguments);
    }

    if (sb_command_available("kde-open6")) {
        char *arguments[] = {
            "kde-open6",
            (char *)target,
            NULL
        };

        return sb_spawn("kde-open6", arguments);
    }

    if (sb_command_available("kde-open5")) {
        char *arguments[] = {
            "kde-open5",
            (char *)target,
            NULL
        };

        return sb_spawn("kde-open5", arguments);
    }

    return SB_DESKTOP_NOT_FOUND;
}

int32_t shoebill_linux_desktop_open_url(
    const char *url
)
{
    if (!sb_valid_url(url)) {
        return SB_DESKTOP_INVALID;
    }

    int32_t result = sb_open_target(url);

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.urls_opened;
    }

    return result;
}

int32_t shoebill_linux_desktop_open_file(
    const char *path
)
{
    if (!sb_absolute_path(path)) {
        return SB_DESKTOP_INVALID;
    }

    if (!sb_is_file(path)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    int32_t result = sb_open_target(path);

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.files_opened;
    }

    return result;
}

int32_t shoebill_linux_desktop_open_directory(
    const char *path
)
{
    if (!sb_absolute_path(path)) {
        return SB_DESKTOP_INVALID;
    }

    if (!sb_is_directory(path)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    int32_t result = sb_open_target(path);

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.directories_opened;
    }

    return result;
}

int32_t shoebill_linux_desktop_open_home(void)
{
    char home[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_home_directory(
        home,
        sizeof(home)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return shoebill_linux_desktop_open_directory(home);
}

/* ============================================================
 * File manager
 * ============================================================ */

static const char *sb_file_manager(void)
{
    int32_t desktop = sb_detect_desktop();

    switch (desktop) {
        case SB_DESKTOP_KDE:
            if (sb_command_available("dolphin"))
                return "dolphin";
            break;

        case SB_DESKTOP_GNOME:
            if (sb_command_available("nautilus"))
                return "nautilus";
            break;

        case SB_DESKTOP_XFCE:
            if (sb_command_available("thunar"))
                return "thunar";
            break;

        case SB_DESKTOP_CINNAMON:
            if (sb_command_available("nemo"))
                return "nemo";
            break;

        case SB_DESKTOP_MATE:
            if (sb_command_available("caja"))
                return "caja";
            break;

        case SB_DESKTOP_LXQT:
            if (sb_command_available("pcmanfm-qt"))
                return "pcmanfm-qt";
            break;

        case SB_DESKTOP_LXDE:
            if (sb_command_available("pcmanfm"))
                return "pcmanfm";
            break;

        default:
            break;
    }

    const char *candidates[] = {
        "dolphin",
        "nautilus",
        "thunar",
        "nemo",
        "caja",
        "pcmanfm-qt",
        "pcmanfm",
        "spacefm"
    };

    for (size_t i = 0;
         i < sizeof(candidates) / sizeof(candidates[0]);
         ++i) {

        if (sb_command_available(candidates[i])) {
            return candidates[i];
        }
    }

    return NULL;
}

int32_t shoebill_linux_desktop_reveal_file(
    const char *path
)
{
    if (!sb_absolute_path(path) ||
        !sb_is_file(path)) {

        return SB_DESKTOP_INVALID;
    }

    if (!sb_graphical()) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    const char *manager = sb_file_manager();

    if (manager &&
        (
            strcmp(manager, "dolphin") == 0 ||
            strcmp(manager, "nautilus") == 0 ||
            strcmp(manager, "nemo") == 0
        )) {

        char *arguments[] = {
            (char *)manager,
            "--select",
            (char *)path,
            NULL
        };

        int32_t result = sb_spawn(manager, arguments);

        if (result == SB_DESKTOP_OK) {
            return result;
        }
    }

    char parent[SB_DESKTOP_MAX_PATH];

    memcpy(parent, path, strlen(path) + 1);

    char *separator = strrchr(parent, '/');

    if (!separator) {
        return SB_DESKTOP_INVALID;
    }

    if (separator == parent) {
        separator[1] = '\0';
    } else {
        *separator = '\0';
    }

    return shoebill_linux_desktop_open_directory(parent);
}

/* ============================================================
 * External terminal discovery
 * ============================================================ */

static const char *sb_terminal(void)
{
    const char *candidates[] = {
        "kgx",
        "gnome-terminal",
        "konsole",
        "xfce4-terminal",
        "mate-terminal",
        "qterminal",
        "lxterminal",
        "tilix",
        "kitty",
        "alacritty",
        "foot",
        "wezterm",
        "xterm"
    };

    int32_t desktop = sb_detect_desktop();

    if (desktop == SB_DESKTOP_KDE &&
        sb_command_available("konsole")) {

        return "konsole";
    }

    if (desktop == SB_DESKTOP_XFCE &&
        sb_command_available("xfce4-terminal")) {

        return "xfce4-terminal";
    }

    if (desktop == SB_DESKTOP_MATE &&
        sb_command_available("mate-terminal")) {

        return "mate-terminal";
    }

    for (size_t i = 0;
         i < sizeof(candidates) / sizeof(candidates[0]);
         ++i) {

        if (sb_command_available(candidates[i])) {
            return candidates[i];
        }
    }

    return NULL;
}

int32_t shoebill_linux_desktop_open_terminal(
    const char *directory
)
{
    if (!sb_graphical()) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    if (!sb_absolute_path(directory) ||
        !sb_is_directory(directory)) {

        return SB_DESKTOP_INVALID;
    }

    const char *terminal = sb_terminal();

    if (!terminal) {
        return SB_DESKTOP_NOT_FOUND;
    }

    char option[SB_DESKTOP_MAX_PATH + 64];

    char *arguments[8] = {
        (char *)terminal,
        NULL
    };

    if (strcmp(terminal, "konsole") == 0) {
        arguments[1] = "--workdir";
        arguments[2] = (char *)directory;

    } else if (strcmp(terminal, "gnome-terminal") == 0 ||
               strcmp(terminal, "xfce4-terminal") == 0 ||
               strcmp(terminal, "mate-terminal") == 0 ||
               strcmp(terminal, "kgx") == 0 ||
               strcmp(terminal, "tilix") == 0 ||
               strcmp(terminal, "alacritty") == 0 ||
               strcmp(terminal, "foot") == 0) {

        int count = snprintf(
            option,
            sizeof(option),
            "--working-directory=%s",
            directory
        );

        if (count < 0 ||
            (size_t)count >= sizeof(option)) {

            return SB_DESKTOP_OVERFLOW;
        }

        arguments[1] = option;

    } else if (strcmp(terminal, "kitty") == 0) {
        arguments[1] = "--directory";
        arguments[2] = (char *)directory;

    } else if (strcmp(terminal, "wezterm") == 0) {
        arguments[1] = "start";
        arguments[2] = "--cwd";
        arguments[3] = (char *)directory;

    } else if (strcmp(terminal, "qterminal") == 0 ||
               strcmp(terminal, "lxterminal") == 0) {

        arguments[1] = "--workdir";
        arguments[2] = (char *)directory;

    } else {
        return SB_DESKTOP_UNSUPPORTED;
    }

    int32_t result = sb_spawn(terminal, arguments);

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.terminals_opened;
    }

    return result;
}

/* ============================================================
 * Desktop notifications
 * ============================================================ */

int32_t shoebill_linux_desktop_notify_ex(
    const char *title,
    const char *message,
    const char *icon,
    int32_t urgency,
    int32_t timeout_ms
)
{
    if (!sb_nonempty(title) ||
        !message ||
        strlen(title) > 1024 ||
        strlen(message) > SB_DESKTOP_MAX_TEXT ||
        timeout_ms < -1 ||
        urgency < SB_NOTIFICATION_LOW ||
        urgency > SB_NOTIFICATION_CRITICAL) {

        return SB_DESKTOP_INVALID;
    }

    if (!sb_graphical() ||
        !sb_command_available("notify-send")) {

        return SB_DESKTOP_UNSUPPORTED;
    }

    const char *level = "normal";

    if (urgency == SB_NOTIFICATION_LOW) {
        level = "low";
    }

    if (urgency == SB_NOTIFICATION_CRITICAL) {
        level = "critical";
    }

    char timeout[32];

    snprintf(
        timeout,
        sizeof(timeout),
        "%d",
        timeout_ms
    );

    char *arguments[] = {
        "notify-send",
        "--app-name=Shoebill",
        "--urgency",
        (char *)level,
        "--expire-time",
        timeout,
        "--icon",
        (char *)(sb_nonempty(icon)
            ? icon
            : SB_DESKTOP_APP_ID),
        "--",
        (char *)title,
        (char *)message,
        NULL
    };

    int32_t result = sb_spawn(
        "notify-send",
        arguments
    );

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.notifications_sent;
    }

    return result;
}

int32_t shoebill_linux_desktop_notify(
    const char *title,
    const char *message
)
{
    return shoebill_linux_desktop_notify_ex(
        title,
        message,
        NULL,
        SB_NOTIFICATION_NORMAL,
        -1
    );
}

int32_t shoebill_linux_desktop_notify_warning(
    const char *message
)
{
    return shoebill_linux_desktop_notify_ex(
        "Shoebill — Warning",
        message,
        "dialog-warning",
        SB_NOTIFICATION_NORMAL,
        5000
    );
}

int32_t shoebill_linux_desktop_notify_error(
    const char *message
)
{
    return shoebill_linux_desktop_notify_ex(
        "Shoebill — Error",
        message,
        "dialog-error",
        SB_NOTIFICATION_CRITICAL,
        10000
    );
}

int32_t shoebill_linux_desktop_notify_build(
    bool success
)
{
    return shoebill_linux_desktop_notify_ex(
        success
            ? "Build completed"
            : "Build failed",
        success
            ? "Vitte compilation completed successfully."
            : "Vitte compilation reported errors.",
        success
            ? "emblem-ok"
            : "dialog-error",
        success
            ? SB_NOTIFICATION_NORMAL
            : SB_NOTIFICATION_CRITICAL,
        5000
    );
}

/* ============================================================
 * Clipboard capabilities
 *
 * Clipboard content is managed by clipboard_bridge.c.
 * ============================================================ */

bool shoebill_linux_desktop_clipboard_available(void)
{
    int32_t display = sb_detect_display();

    if (display == SB_DISPLAY_WAYLAND) {
        return sb_command_available("wl-copy") &&
            sb_command_available("wl-paste");
    }

    if (display == SB_DISPLAY_X11) {
        return sb_command_available("xclip") ||
            sb_command_available("xsel");
    }

    return false;
}

bool shoebill_linux_desktop_primary_available(void)
{
    return sb_detect_display() == SB_DISPLAY_X11 &&
        (
            sb_command_available("xclip") ||
            sb_command_available("xsel")
        );
}

/* ============================================================
 * MIME validation
 * ============================================================ */

static bool sb_valid_mime(const char *mime)
{
    if (!sb_nonempty(mime) ||
        strlen(mime) > 255) {

        return false;
    }

    uint32_t separators = 0;

    for (const unsigned char *cursor =
             (const unsigned char *)mime;
         *cursor;
         ++cursor) {

        if (*cursor == '/') {
            ++separators;
            continue;
        }

        if (!isalnum(*cursor) &&
            *cursor != '-' &&
            *cursor != '+' &&
            *cursor != '.' &&
            *cursor != '_') {

            return false;
        }
    }

    size_t length = strlen(mime);

    return separators == 1 &&
        mime[0] != '/' &&
        mime[length - 1] != '/';
}

/* ============================================================
 * MIME association
 *
 * Changes the default application only when explicitly called.
 * ============================================================ */

int32_t shoebill_linux_desktop_associate_mime(
    const char *mime
)
{
    if (!sb_valid_mime(mime)) {
        return SB_DESKTOP_INVALID;
    }

    if (!sb_command_available("xdg-mime")) {
        return SB_DESKTOP_UNSUPPORTED;
    }

    char *arguments[] = {
        "xdg-mime",
        "default",
        SB_DESKTOP_APP_ID ".desktop",
        (char *)mime,
        NULL
    };

    int32_t result = sb_spawn(
        "xdg-mime",
        arguments
    );

    if (result == SB_DESKTOP_OK) {
        ++sb_statistics.mime_operations;
    }

    return result;
}

/* ============================================================
 * Desktop entry escaping
 * ============================================================ */

static bool sb_valid_desktop_executable(
    const char *path
)
{
    if (!sb_absolute_path(path) ||
        sb_has_control_characters(path)) {

        return false;
    }

    /*
     * Restrict characters requiring special escaping
     * in desktop-entry Exec fields.
     */

    return strpbrk(path, "\"\\`$%") == NULL;
}

/* ============================================================
 * Atomic desktop entry installation
 * ============================================================ */

static int32_t sb_write_desktop_entry(
    const char *directory,
    const char *executable,
    bool autostart
)
{
    if (!sb_valid_desktop_executable(executable) ||
        !sb_is_executable(executable)) {

        return SB_DESKTOP_INVALID;
    }

    int32_t status = sb_mkdir_recursive(directory);

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char destination[SB_DESKTOP_MAX_PATH];
    char temporary[SB_DESKTOP_MAX_PATH];

    status = sb_join_path(
        destination,
        sizeof(destination),
        directory,
        SB_DESKTOP_APP_ID ".desktop"
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_join_path(
        temporary,
        sizeof(temporary),
        directory,
        ".shoebill-desktop-XXXXXX"
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    int fd = mkstemp(temporary);

    if (fd < 0) {
        return sb_system_error("mkstemp");
    }

    FILE *file = fdopen(fd, "w");

    if (!file) {
        int saved = errno;

        close(fd);
        unlink(temporary);

        errno = saved;

        return sb_system_error("fdopen");
    }

    int written = fprintf(
        file,
        "[Desktop Entry]\n"
        "Version=1.0\n"
        "Type=Application\n"
        "Name=Shoebill IDE\n"
        "GenericName=Integrated Development Environment\n"
        "Comment=Native development environment for Vitte\n"
        "Exec=\"%s\"%s\n"
        "Icon=" SB_DESKTOP_APP_ID "\n"
        "Terminal=false\n"
        "Categories=Development;IDE;TextEditor;\n"
        "StartupNotify=true\n"
        "MimeType=text/x-vitte;text/plain;\n"
        "Keywords=Vitte;Editor;Compiler;Debugger;IDE;\n",
        executable,
        autostart ? "" : " %F"
    );

    if (autostart && written >= 0) {
        written = fprintf(
            file,
            "X-GNOME-Autostart-enabled=true\n"
        );
    }

    bool failed = written < 0;

    if (fflush(file) != 0) {
        failed = true;
    }

    if (fchmod(fd, 0644) != 0) {
        failed = true;
    }

    if (fsync(fd) != 0) {
        failed = true;
    }

    if (fclose(file) != 0) {
        failed = true;
    }

    if (failed) {
        unlink(temporary);

        return sb_error(
            SB_DESKTOP_ERROR,
            0,
            "Unable to write desktop entry"
        );
    }

    if (rename(temporary, destination) != 0) {
        int saved = errno;

        unlink(temporary);

        errno = saved;

        return sb_system_error("rename");
    }

    ++sb_statistics.desktop_entries_written;

    return SB_DESKTOP_OK;
}

int32_t shoebill_linux_desktop_install_entry(
    const char *executable
)
{
    char directory[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        SB_DIRECTORY_APPLICATIONS,
        directory,
        sizeof(directory)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_write_desktop_entry(
        directory,
        executable,
        false
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    if (sb_initialized &&
        sb_command_available("update-desktop-database")) {

        char *arguments[] = {
            "update-desktop-database",
            directory,
            NULL
        };

        sb_spawn(
            "update-desktop-database",
            arguments
        );
    }

    return SB_DESKTOP_OK;
}

static int32_t sb_remove_entry(int32_t directory_type)
{
    char directory[SB_DESKTOP_MAX_PATH];
    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        directory_type,
        directory,
        sizeof(directory)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    status = sb_join_path(
        path,
        sizeof(path),
        directory,
        SB_DESKTOP_APP_ID ".desktop"
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    if (unlink(path) != 0 && errno != ENOENT) {
        return sb_system_error("unlink");
    }

    return SB_DESKTOP_OK;
}

int32_t shoebill_linux_desktop_remove_entry(void)
{
    return sb_remove_entry(
        SB_DIRECTORY_APPLICATIONS
    );
}

/* ============================================================
 * Autostart
 *
 * Never enabled automatically during initialization.
 * ============================================================ */

int32_t shoebill_linux_desktop_enable_autostart(
    const char *executable
)
{
    char directory[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        SB_DIRECTORY_AUTOSTART,
        directory,
        sizeof(directory)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return sb_write_desktop_entry(
        directory,
        executable,
        true
    );
}

int32_t shoebill_linux_desktop_disable_autostart(void)
{
    return sb_remove_entry(
        SB_DIRECTORY_AUTOSTART
    );
}

bool shoebill_linux_desktop_autostart_entry_exists(void)
{
    char directory[SB_DESKTOP_MAX_PATH];
    char path[SB_DESKTOP_MAX_PATH];

    if (sb_directory(
            SB_DIRECTORY_AUTOSTART,
            directory,
            sizeof(directory)
        ) != SB_DESKTOP_OK) {

        return false;
    }

    if (sb_join_path(
            path,
            sizeof(path),
            directory,
            SB_DESKTOP_APP_ID ".desktop"
        ) != SB_DESKTOP_OK) {

        return false;
    }

    return sb_is_file(path);
}

/* ============================================================
 * Locale
 * ============================================================ */

static const char *sb_locale(void)
{
    const char *locale = getenv("LC_ALL");

    if (!sb_nonempty(locale)) {
        locale = getenv("LC_MESSAGES");
    }

    if (!sb_nonempty(locale)) {
        locale = getenv("LANG");
    }

    return sb_nonempty(locale)
        ? locale
        : "C";
}

int64_t shoebill_linux_desktop_locale(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_copy_string(
        sb_locale(),
        output,
        capacity
    );
}

/* ============================================================
 * Desktop names
 * ============================================================ */

const char *shoebill_linux_desktop_name(int32_t desktop)
{
    switch (desktop) {
        case SB_DESKTOP_KDE:
            return "KDE Plasma";

        case SB_DESKTOP_GNOME:
            return "GNOME";

        case SB_DESKTOP_XFCE:
            return "Xfce";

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

        case SB_DESKTOP_COSMIC:
            return "COSMIC";

        case SB_DESKTOP_UNITY:
            return "Unity";

        case SB_DESKTOP_PANTHEON:
            return "Pantheon";

        case SB_DESKTOP_DEEPIN:
            return "Deepin";

        default:
            return "Unknown";
    }
}

const char *shoebill_linux_desktop_display_name(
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

const char *shoebill_linux_desktop_theme_name(
    int32_t theme
)
{
    switch (theme) {
        case SB_THEME_LIGHT:
            return "light";

        case SB_THEME_DARK:
            return "dark";

        case SB_THEME_SYSTEM:
            return "system";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Capability detection
 * ============================================================ */

uint64_t shoebill_linux_desktop_capabilities(void)
{
    uint64_t capabilities =
        SB_CAP_XDG_DIRECTORIES |
        SB_CAP_AUTOSTART |
        SB_CAP_DESKTOP_ENTRY;

    int32_t display = sb_detect_display();

    if (display == SB_DISPLAY_X11) {
        capabilities |= SB_CAP_X11;
    }

    if (display == SB_DISPLAY_WAYLAND) {
        capabilities |= SB_CAP_WAYLAND;
    }

    if (sb_env_exists("DBUS_SESSION_BUS_ADDRESS")) {
        capabilities |= SB_CAP_DBUS;

        if (sb_command_available("gdbus") ||
            sb_command_available("busctl")) {

            capabilities |= SB_CAP_PORTAL_CLIENT;
        }
    }

    if (sb_graphical()) {
        if (sb_command_available("xdg-open") ||
            sb_command_available("gio") ||
            sb_command_available("kde-open6") ||
            sb_command_available("kde-open5")) {

            capabilities |=
                SB_CAP_OPEN_FILE |
                SB_CAP_OPEN_URL;
        }

        if (sb_command_available("notify-send")) {
            capabilities |= SB_CAP_NOTIFICATIONS;
        }

        if (sb_terminal()) {
            capabilities |= SB_CAP_TERMINAL;
        }

        if (sb_file_manager()) {
            capabilities |= SB_CAP_FILE_MANAGER;
        }

        if (shoebill_linux_desktop_clipboard_available()) {
            capabilities |= SB_CAP_CLIPBOARD;
        }

        if (shoebill_linux_desktop_primary_available()) {
            capabilities |= SB_CAP_PRIMARY;
        }
    }

    if (sb_command_available("xdg-mime")) {
        capabilities |= SB_CAP_MIME;
    }

    return capabilities;
}

bool shoebill_linux_desktop_has_capability(
    uint64_t capability
)
{
    return (
        shoebill_linux_desktop_capabilities() &
        capability
    ) == capability;
}

/* ============================================================
 * Desktop information
 * ============================================================ */

int32_t shoebill_linux_desktop_information(
    SbLinuxDesktopInformation *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->desktop = sb_detect_desktop();
    output->display = sb_detect_display();
    output->appearance = sb_detect_appearance();

    output->scale = sb_detect_scale();

    output->graphical = sb_graphical();
    output->remote = sb_remote();
    output->sandboxed = sb_sandboxed();

    output->dbus_available =
        sb_env_exists("DBUS_SESSION_BUS_ADDRESS");

    output->capabilities =
        shoebill_linux_desktop_capabilities();

    snprintf(
        output->desktop_name,
        sizeof(output->desktop_name),
        "%s",
        shoebill_linux_desktop_name(output->desktop)
    );

    const char *session = getenv("XDG_SESSION_DESKTOP");

    snprintf(
        output->session_name,
        sizeof(output->session_name),
        "%s",
        session ? session : ""
    );

    snprintf(
        output->locale,
        sizeof(output->locale),
        "%s",
        sb_locale()
    );

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Public directory API
 * ============================================================ */

int64_t shoebill_linux_desktop_directory(
    int32_t type,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        type,
        path,
        sizeof(path)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return sb_copy_string(
        path,
        output,
        capacity
    );
}

int32_t shoebill_linux_desktop_create_directory(
    int32_t type
)
{
    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        type,
        path,
        sizeof(path)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return sb_mkdir_recursive(path);
}

bool shoebill_linux_desktop_directory_exists(
    int32_t type
)
{
    char path[SB_DESKTOP_MAX_PATH];

    return sb_directory(
        type,
        path,
        sizeof(path)
    ) == SB_DESKTOP_OK &&
        sb_is_directory(path);
}

int32_t shoebill_linux_desktop_create_application_directories(
    void
)
{
    const int32_t directories[] = {
        SB_DIRECTORY_CONFIG,
        SB_DIRECTORY_DATA,
        SB_DIRECTORY_CACHE,
        SB_DIRECTORY_STATE,
        SB_DIRECTORY_LOGS,
        SB_DIRECTORY_EXTENSIONS,
        SB_DIRECTORY_RECOVERY,
        SB_DIRECTORY_THEMES,
        SB_DIRECTORY_SNIPPETS,
        SB_DIRECTORY_WORKSPACES
    };

    for (size_t i = 0;
         i < sizeof(directories) / sizeof(directories[0]);
         ++i) {

        int32_t result =
            shoebill_linux_desktop_create_directory(
                directories[i]
            );

        if (result != SB_DESKTOP_OK) {
            return result;
        }
    }

    return SB_DESKTOP_OK;
}

int32_t shoebill_linux_desktop_open_standard_directory(
    int32_t type
)
{
    char path[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_directory(
        type,
        path,
        sizeof(path)
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    return shoebill_linux_desktop_open_directory(path);
}

/* ============================================================
 * Public executable discovery
 * ============================================================ */

int64_t shoebill_linux_desktop_find_executable(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_DESKTOP_MAX_PATH];

    int32_t result = sb_find_executable(
        name,
        path,
        sizeof(path)
    );

    if (result != SB_DESKTOP_OK) {
        return result;
    }

    return sb_copy_string(
        path,
        output,
        capacity
    );
}

int64_t shoebill_linux_desktop_terminal_name(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *terminal = sb_terminal();

    if (!terminal) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_string(
        terminal,
        output,
        capacity
    );
}

int64_t shoebill_linux_desktop_file_manager_name(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *manager = sb_file_manager();

    if (!manager) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_copy_string(
        manager,
        output,
        capacity
    );
}

/* ============================================================
 * Desktop state queries
 * ============================================================ */

int32_t shoebill_linux_desktop_environment(void)
{
    return sb_detect_desktop();
}

int32_t shoebill_linux_desktop_display(void)
{
    return sb_detect_display();
}

int32_t shoebill_linux_desktop_appearance(void)
{
    return sb_detect_appearance();
}

double shoebill_linux_desktop_scale(void)
{
    return sb_detect_scale();
}

bool shoebill_linux_desktop_is_dark(void)
{
    return sb_detect_appearance() == SB_THEME_DARK;
}

bool shoebill_linux_desktop_is_light(void)
{
    return sb_detect_appearance() == SB_THEME_LIGHT;
}

bool shoebill_linux_desktop_is_wayland(void)
{
    return sb_detect_display() == SB_DISPLAY_WAYLAND;
}

bool shoebill_linux_desktop_is_x11(void)
{
    return sb_detect_display() == SB_DISPLAY_X11;
}

bool shoebill_linux_desktop_is_headless(void)
{
    return sb_detect_display() == SB_DISPLAY_HEADLESS;
}

bool shoebill_linux_desktop_is_remote(void)
{
    return sb_remote();
}

bool shoebill_linux_desktop_is_sandboxed(void)
{
    return sb_sandboxed();
}

bool shoebill_linux_desktop_is_graphical(void)
{
    return sb_graphical();
}

bool shoebill_linux_desktop_dbus_available(void)
{
    return sb_env_exists("DBUS_SESSION_BUS_ADDRESS");
}

bool shoebill_linux_desktop_notifications_available(void)
{
    return sb_graphical() &&
        sb_command_available("notify-send");
}

/* ============================================================
 * Polling
 * ============================================================ */

uint32_t shoebill_linux_desktop_poll(void)
{
    if (!sb_initialized) {
        return SB_EVENT_NONE;
    }

    ++sb_statistics.polls;

    uint32_t events = SB_EVENT_NONE;

    if (sb_reap_children() > 0) {
        events |= SB_EVENT_CHILD_EXIT;
    }

    SbLinuxDesktopInformation current;

    if (shoebill_linux_desktop_information(
            &current
        ) != SB_DESKTOP_OK) {

        return events;
    }

    if (current.appearance != sb_previous.appearance) {
        events |= SB_EVENT_APPEARANCE;
    }

    if (current.display != sb_previous.display) {
        events |= SB_EVENT_DISPLAY;
    }

    if (current.desktop != sb_previous.desktop) {
        events |= SB_EVENT_DESKTOP;
    }

    if (strcmp(
            current.locale,
            sb_previous.locale
        ) != 0) {

        events |= SB_EVENT_LOCALE;
    }

    double difference =
        current.scale - sb_previous.scale;

    if (difference > 0.001 ||
        difference < -0.001) {

        events |= SB_EVENT_SCALE;
    }

    sb_previous = current;

    return events;
}

/* ============================================================
 * Child process statistics
 * ============================================================ */

uint32_t shoebill_linux_desktop_pending_processes(void)
{
    sb_reap_children();

    uint32_t count = 0;

    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (sb_children[i].used) {
            ++count;
        }
    }

    return count;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_linux_desktop_statistics(
    SbLinuxDesktopStatistics *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    *output = sb_statistics;

    return SB_DESKTOP_OK;
}

void shoebill_linux_desktop_reset_statistics(void)
{
    memset(
        &sb_statistics,
        0,
        sizeof(sb_statistics)
    );
}

uint64_t shoebill_linux_desktop_total_processes(void)
{
    return sb_statistics.processes_started;
}

uint64_t shoebill_linux_desktop_failed_processes(void)
{
    return sb_statistics.processes_failed;
}

uint64_t shoebill_linux_desktop_total_notifications(void)
{
    return sb_statistics.notifications_sent;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_linux_desktop_init(void)
{
    if (sb_initialized) {
        return SB_DESKTOP_OK;
    }

    memset(sb_children, 0, sizeof(sb_children));

    memset(
        &sb_statistics,
        0,
        sizeof(sb_statistics)
    );

    memset(
        &sb_previous,
        0,
        sizeof(sb_previous)
    );

    sb_initialized = true;

    int32_t result =
        shoebill_linux_desktop_information(
            &sb_previous
        );

    if (result != SB_DESKTOP_OK) {
        sb_initialized = false;

        return result;
    }

    sb_clear_error();

    return SB_DESKTOP_OK;
}

bool shoebill_linux_desktop_initialized(void)
{
    return sb_initialized;
}

/* ============================================================
 * Shutdown
 *
 * External applications are not terminated.
 * ============================================================ */

int32_t shoebill_linux_desktop_shutdown(void)
{
    if (!sb_initialized) {
        return SB_DESKTOP_OK;
    }

    sb_reap_children();

    if (shoebill_linux_desktop_pending_processes() > 0) {
        return SB_DESKTOP_BUSY;
    }

    sb_initialized = false;

    memset(
        &sb_previous,
        0,
        sizeof(sb_previous)
    );

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Error inspection
 * ============================================================ */

int32_t shoebill_linux_desktop_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_linux_desktop_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_linux_desktop_last_error(void)
{
    return sb_last_error;
}

void shoebill_linux_desktop_clear_error(void)
{
    sb_clear_error();
}

const char *shoebill_linux_desktop_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_DESKTOP_OK:
            return "ok";

        case SB_DESKTOP_ERROR:
            return "error";

        case SB_DESKTOP_INVALID:
            return "invalid";

        case SB_DESKTOP_NOT_FOUND:
            return "not_found";

        case SB_DESKTOP_PERMISSION:
            return "permission_denied";

        case SB_DESKTOP_NO_MEMORY:
            return "no_memory";

        case SB_DESKTOP_UNSUPPORTED:
            return "unsupported";

        case SB_DESKTOP_NOT_READY:
            return "not_ready";

        case SB_DESKTOP_OVERFLOW:
            return "overflow";

        case SB_DESKTOP_BUSY:
            return "busy";

        case SB_DESKTOP_BUFFER_SMALL:
            return "buffer_too_small";

        case SB_DESKTOP_TIMEOUT:
            return "timeout";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Backend metadata
 * ============================================================ */

const char *shoebill_linux_desktop_backend(void)
{
    return "linux-xdg";
}

const char *shoebill_linux_desktop_platform(void)
{
    return "linux";
}

const char *shoebill_linux_desktop_application_id(void)
{
    return SB_DESKTOP_APP_ID;
}

const char *shoebill_linux_desktop_application_name(void)
{
    return SB_DESKTOP_APP_NAME;
}

uint32_t shoebill_linux_desktop_abi_version(void)
{
    return SB_DESKTOP_ABI_VERSION;
}

uint32_t shoebill_linux_desktop_information_size(void)
{
    return sizeof(SbLinuxDesktopInformation);
}

uint32_t shoebill_linux_desktop_statistics_size(void)
{
    return sizeof(SbLinuxDesktopStatistics);
}

uint32_t shoebill_linux_desktop_max_path(void)
{
    return SB_DESKTOP_MAX_PATH;
}

uint32_t shoebill_linux_desktop_max_children(void)
{
    return SB_DESKTOP_MAX_CHILDREN;
}

uint32_t shoebill_linux_desktop_environment_count(void)
{
    return 21;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

uint32_t shoebill_linux_desktop_self_test_count(void)
{
    return 30;
}

int32_t shoebill_linux_desktop_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    char path[SB_DESKTOP_MAX_PATH];

    SB_TEST(sb_absolute_path("/usr/bin"));
    SB_TEST(!sb_absolute_path("usr/bin"));
    SB_TEST(!sb_absolute_path(NULL));

    SB_TEST(sb_valid_url("https://example.org"));
    SB_TEST(sb_valid_url("http://localhost"));
    SB_TEST(sb_valid_url("mailto:test@example.org"));

    SB_TEST(!sb_valid_url("javascript:alert(1)"));
    SB_TEST(!sb_valid_url("file:///etc/passwd"));
    SB_TEST(!sb_valid_url("https://"));

    SB_TEST(sb_valid_mime("text/plain"));
    SB_TEST(sb_valid_mime("text/x-vitte"));
    SB_TEST(sb_valid_mime("application/json"));

    SB_TEST(!sb_valid_mime("text"));
    SB_TEST(!sb_valid_mime("text/plain/extra"));
    SB_TEST(!sb_valid_mime("text/"));

    SB_TEST(
        sb_join_path(
            path,
            sizeof(path),
            "/tmp",
            "shoebill"
        ) == SB_DESKTOP_OK
    );

    SB_TEST(strcmp(path, "/tmp/shoebill") == 0);

    SB_TEST(
        sb_join_path(
            path,
            sizeof(path),
            "/tmp/",
            "shoebill"
        ) == SB_DESKTOP_OK
    );

    SB_TEST(strcmp(path, "/tmp/shoebill") == 0);

    SB_TEST(
        sb_home_directory(
            path,
            sizeof(path)
        ) == SB_DESKTOP_OK
    );

    SB_TEST(sb_absolute_path(path));

    SB_TEST(
        sb_directory(
            SB_DIRECTORY_CONFIG,
            path,
            sizeof(path)
        ) == SB_DESKTOP_OK
    );

    SB_TEST(sb_absolute_path(path));

    SB_TEST(
        sb_directory(
            -1,
            path,
            sizeof(path)
        ) == SB_DESKTOP_INVALID
    );

    SB_TEST(
        sb_errno_status(EACCES) ==
            SB_DESKTOP_PERMISSION
    );

    SB_TEST(
        sb_errno_status(ENOENT) ==
            SB_DESKTOP_NOT_FOUND
    );

    SB_TEST(
        sb_copy_string("Vitte", NULL, 0) == 5
    );

    SB_TEST(
        sb_copy_string(
            "Vitte",
            (uint8_t *)path,
            2
        ) == SB_DESKTOP_BUFFER_SMALL
    );

    SB_TEST(
        strcmp(
            shoebill_linux_desktop_backend(),
            "linux-xdg"
        ) == 0
    );

    SB_TEST(
        shoebill_linux_desktop_abi_version() == 1
    );

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_LINUX_DESKTOP_TEST_MAIN

int main(void)
{
    int32_t result =
        shoebill_linux_desktop_init();

    if (result != SB_DESKTOP_OK) {
        fprintf(
            stderr,
            "Desktop initialization failed: %d\n",
            result
        );

        return EXIT_FAILURE;
    }

    SbLinuxDesktopInformation information;

    result = shoebill_linux_desktop_information(
        &information
    );

    if (result != SB_DESKTOP_OK) {
        return EXIT_FAILURE;
    }

    printf(
        "Desktop: %s\n",
        information.desktop_name
    );

    printf(
        "Display: %s\n",
        shoebill_linux_desktop_display_name(
            information.display
        )
    );

    printf(
        "Appearance: %s\n",
        shoebill_linux_desktop_theme_name(
            information.appearance
        )
    );

    printf("Scale: %.2f\n", information.scale);

    printf(
        "Locale: %s\n",
        information.locale
    );

    int32_t failures =
        shoebill_linux_desktop_self_test();

    printf(
        "Shoebill Linux desktop: %u tests, "
        "%d failures\n",
        shoebill_linux_desktop_self_test_count(),
        failures
    );

    result = shoebill_linux_desktop_shutdown();

    return failures == 0 && result == SB_DESKTOP_OK
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif

#endif /* __linux__ */
