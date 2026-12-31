// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Darwin Desktop Integration Backend
 *
 * Language: C17
 * Platforms: macOS ARM64 / x86_64
 * Frameworks:
 *   CoreFoundation
 *   CoreGraphics
 *   ApplicationServices
 *   AppKit
 *   IOKit
 */

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE

#if !defined(__APPLE__)
#error "Darwin desktop backend requires macOS"
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <unistd.h>
#include <pthread.h>
#include <spawn.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/sysctl.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ApplicationServices/ApplicationServices.h>

#include <IOKit/IOKitLib.h>
#include <IOKit/ps/IOPowerSources.h>
#include <IOKit/ps/IOPSKeys.h>

#include <objc/objc.h>
#include <objc/runtime.h>
#include <objc/message.h>

extern char **environ;

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_DESKTOP_ABI_VERSION 1

#define SB_DESKTOP_MAX_PATH 4096
#define SB_DESKTOP_MAX_ERROR 1024
#define SB_DESKTOP_MAX_DISPLAYS 32
#define SB_DESKTOP_MAX_URL 8192

#define SB_DESKTOP_MAX_CHILDREN 64

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_DESKTOP_OK = 0,
    SB_DESKTOP_ERROR = -1,
    SB_DESKTOP_INVALID = -2,
    SB_DESKTOP_NOT_FOUND = -3,
    SB_DESKTOP_NO_MEMORY = -4,
    SB_DESKTOP_PERMISSION = -5,
    SB_DESKTOP_UNSUPPORTED = -6,
    SB_DESKTOP_OVERFLOW = -7,
    SB_DESKTOP_NOT_INITIALIZED = -8,
    SB_DESKTOP_WRONG_THREAD = -9,
    SB_DESKTOP_BUSY = -10,
    SB_DESKTOP_CANCELLED = -11,
    SB_DESKTOP_UNAVAILABLE = -12
};

/* ============================================================
 * Appearance
 * ============================================================ */

enum {
    SB_DESKTOP_APPEARANCE_UNKNOWN = 0,
    SB_DESKTOP_APPEARANCE_LIGHT = 1,
    SB_DESKTOP_APPEARANCE_DARK = 2,
    SB_DESKTOP_APPEARANCE_AUTOMATIC = 3
};

/* ============================================================
 * Power states
 * ============================================================ */

enum {
    SB_DESKTOP_POWER_UNKNOWN = 0,
    SB_DESKTOP_POWER_AC = 1,
    SB_DESKTOP_POWER_BATTERY = 2,
    SB_DESKTOP_POWER_UPS = 3
};

/* ============================================================
 * Standard directories
 * ============================================================ */

enum {
    SB_DESKTOP_DIRECTORY_HOME = 1,
    SB_DESKTOP_DIRECTORY_DESKTOP = 2,
    SB_DESKTOP_DIRECTORY_DOCUMENTS = 3,
    SB_DESKTOP_DIRECTORY_DOWNLOADS = 4,
    SB_DESKTOP_DIRECTORY_MUSIC = 5,
    SB_DESKTOP_DIRECTORY_PICTURES = 6,
    SB_DESKTOP_DIRECTORY_MOVIES = 7,
    SB_DESKTOP_DIRECTORY_APPLICATIONS = 8,
    SB_DESKTOP_DIRECTORY_LIBRARY = 9,
    SB_DESKTOP_DIRECTORY_SUPPORT = 10,
    SB_DESKTOP_DIRECTORY_CACHE = 11,
    SB_DESKTOP_DIRECTORY_PREFERENCES = 12,
    SB_DESKTOP_DIRECTORY_LOGS = 13,
    SB_DESKTOP_DIRECTORY_TEMPORARY = 14,
    SB_DESKTOP_DIRECTORY_TRASH = 15,
    SB_DESKTOP_DIRECTORY_FONTS = 16,
    SB_DESKTOP_DIRECTORY_CONFIG = 17,
    SB_DESKTOP_DIRECTORY_DATA = 18,
    SB_DESKTOP_DIRECTORY_STATE = 19
};

/* ============================================================
 * Event flags
 * ============================================================ */

enum {
    SB_DESKTOP_EVENT_NONE = 0,
    SB_DESKTOP_EVENT_APPEARANCE = 1,
    SB_DESKTOP_EVENT_DISPLAY = 2,
    SB_DESKTOP_EVENT_POWER = 4,
    SB_DESKTOP_EVENT_ACCESSIBILITY = 8,
    SB_DESKTOP_EVENT_LOCALE = 16
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint32_t identifier;

    int32_t x;
    int32_t y;

    uint32_t width;
    uint32_t height;

    uint32_t pixel_width;
    uint32_t pixel_height;

    double scale_x;
    double scale_y;

    double refresh_rate;

    double physical_width_mm;
    double physical_height_mm;

    double dpi_x;
    double dpi_y;

    double rotation;

    bool primary;
    bool builtin;
    bool active;
    bool online;
    bool mirrored;
} ShoebillDarwinDisplay;

typedef struct {
    int32_t source;

    int32_t percentage;
    int32_t minutes_remaining;

    bool battery_present;
    bool charging;
    bool charged;
    bool external_power;
} ShoebillDarwinPower;

typedef struct {
    bool reduce_motion;
    bool reduce_transparency;
    bool increase_contrast;
    bool differentiate_without_color;
    bool invert_colors;
    bool voice_over_enabled;
} ShoebillDarwinAccessibility;

typedef struct {
    uint64_t opened_files;
    uint64_t opened_urls;
    uint64_t opened_directories;
    uint64_t revealed_files;
    uint64_t launched_applications;

    uint64_t display_queries;
    uint64_t power_queries;
    uint64_t appearance_queries;
    uint64_t accessibility_queries;

    uint64_t activation_requests;
    uint64_t attention_requests;

    uint64_t events;
    uint64_t failures;
} ShoebillDarwinDesktopStatistics;

typedef struct {
    bool initialized;

    int32_t appearance;
    int32_t power_source;

    uint32_t display_count;

    uint64_t display_signature;
    uint64_t accessibility_signature;

    uint64_t generation;

    uint32_t pending_events;

    pid_t children[SB_DESKTOP_MAX_CHILDREN];

    char locale[128];

    ShoebillDarwinDesktopStatistics statistics;
} ShoebillDarwinDesktopContext;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillDarwinDesktopContext sb_desktop;

static _Thread_local int32_t
    sb_desktop_last_status = SB_DESKTOP_OK;

static _Thread_local int32_t
    sb_desktop_last_errno = 0;

static _Thread_local char
    sb_desktop_last_error[SB_DESKTOP_MAX_ERROR];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_desktop_error(
    int32_t status,
    int native_error,
    const char *message
)
{
    sb_desktop_last_status = status;
    sb_desktop_last_errno = native_error;

    snprintf(
        sb_desktop_last_error,
        sizeof(sb_desktop_last_error),
        "%s",
        message ? message : ""
    );

    return status;
}

static int32_t
sb_desktop_success(void)
{
    return sb_desktop_error(
        SB_DESKTOP_OK,
        0,
        ""
    );
}

static int32_t
sb_desktop_native_error(int error)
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

        case ENOMEM:
            status = SB_DESKTOP_NO_MEMORY;
            break;

        case EACCES:
        case EPERM:
            status = SB_DESKTOP_PERMISSION;
            break;

        case EBUSY:
            status = SB_DESKTOP_BUSY;
            break;

        case ENAMETOOLONG:
        case EOVERFLOW:
            status = SB_DESKTOP_OVERFLOW;
            break;

        default:
            status = SB_DESKTOP_ERROR;
            break;
    }

    return sb_desktop_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_darwin_desktop_last_status(void)
{
    return sb_desktop_last_status;
}

int32_t
shoebill_darwin_desktop_last_errno(void)
{
    return sb_desktop_last_errno;
}

const char *
shoebill_darwin_desktop_last_error(void)
{
    return sb_desktop_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static int64_t
sb_desktop_copy_string(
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
        return SB_DESKTOP_OVERFLOW;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

static int64_t
sb_desktop_copy_cfstring(
    CFStringRef source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFIndex length = CFStringGetLength(source);

    CFIndex required = 0;

    CFIndex converted = CFStringGetBytes(
        source,
        CFRangeMake(0, length),
        kCFStringEncodingUTF8,
        0,
        false,
        NULL,
        0,
        &required
    );

    if (converted != length || required < 0) {
        return SB_DESKTOP_ERROR;
    }

    if (!destination && capacity == 0) {
        return (int64_t)required;
    }

    if (!destination ||
        capacity <= (uint64_t)required ||
        capacity > LONG_MAX) {

        return SB_DESKTOP_OVERFLOW;
    }

    if (!CFStringGetCString(
            source,
            (char *)destination,
            (CFIndex)capacity,
            kCFStringEncodingUTF8
        )) {

        return SB_DESKTOP_ERROR;
    }

    return (int64_t)required;
}

int64_t
shoebill_darwin_desktop_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_copy_string(
        sb_desktop_last_error,
        destination,
        capacity
    );
}

/* ============================================================
 * Objective-C runtime helpers
 * ============================================================ */

static id
sb_objc_class(const char *name)
{
    return (id)objc_getClass(name);
}

static SEL
sb_objc_selector(const char *name)
{
    return sel_registerName(name);
}

static id
sb_objc_send_id(id object, const char *selector)
{
    if (!object) {
        return nil;
    }

    return ((id (*)(id, SEL))objc_msgSend)(
        object,
        sb_objc_selector(selector)
    );
}

static void
sb_objc_send_void(id object, const char *selector)
{
    if (!object) {
        return;
    }

    ((void (*)(id, SEL))objc_msgSend)(
        object,
        sb_objc_selector(selector)
    );
}

static id
sb_objc_send_object(
    id object,
    const char *selector,
    id argument
)
{
    if (!object) {
        return nil;
    }

    return ((id (*)(id, SEL, id))objc_msgSend)(
        object,
        sb_objc_selector(selector),
        argument
    );
}

static bool
sb_objc_responds(id object, const char *selector)
{
    if (!object) {
        return false;
    }

    return ((BOOL (*)(id, SEL, SEL))objc_msgSend)(
        object,
        sb_objc_selector("respondsToSelector:"),
        sb_objc_selector(selector)
    ) != NO;
}

static bool
sb_objc_send_bool(
    id object,
    const char *selector
)
{
    if (!sb_objc_responds(object, selector)) {
        return false;
    }

    return ((BOOL (*)(id, SEL))objc_msgSend)(
        object,
        sb_objc_selector(selector)
    ) != NO;
}

static id
sb_objc_pool_create(void)
{
    id pool = sb_objc_send_id(
        sb_objc_class("NSAutoreleasePool"),
        "alloc"
    );

    return sb_objc_send_id(pool, "init");
}

static void
sb_objc_pool_destroy(id pool)
{
    sb_objc_send_void(pool, "drain");
}

static id
sb_objc_application(void)
{
    return sb_objc_send_id(
        sb_objc_class("NSApplication"),
        "sharedApplication"
    );
}

static id
sb_objc_workspace(void)
{
    return sb_objc_send_id(
        sb_objc_class("NSWorkspace"),
        "sharedWorkspace"
    );
}

static id
sb_objc_string(const char *value)
{
    if (!value) {
        return nil;
    }

    id string_class = sb_objc_class("NSString");

    return ((id (*)(id, SEL, const char *))
            objc_msgSend)(
        string_class,
        sb_objc_selector("stringWithUTF8String:"),
        value
    );
}

/* ============================================================
 * Thread management
 * ============================================================ */

bool
shoebill_darwin_desktop_is_main_thread(void)
{
    return pthread_main_np() != 0;
}

static int32_t
sb_desktop_require_main_thread(void)
{
    if (!shoebill_darwin_desktop_is_main_thread()) {
        return sb_desktop_error(
            SB_DESKTOP_WRONG_THREAD,
            0,
            "AppKit requires the main thread"
        );
    }

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Child process supervision
 * ============================================================ */

static void
sb_desktop_reap_children(void)
{
    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        pid_t pid = sb_desktop.children[i];

        if (pid <= 0) {
            continue;
        }

        int status = 0;

        pid_t result;

        do {
            result = waitpid(
                pid,
                &status,
                WNOHANG
            );
        } while (result < 0 && errno == EINTR);

        if (result == pid ||
            (result < 0 && errno == ECHILD)) {

            sb_desktop.children[i] = 0;
        }
    }
}

static int32_t
sb_desktop_spawn(
    const char *executable,
    char *const arguments[]
)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_INITIALIZED;
    }

    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {
        return SB_DESKTOP_WRONG_THREAD;
    }

    sb_desktop_reap_children();

    size_t slot = SB_DESKTOP_MAX_CHILDREN;

    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (sb_desktop.children[i] == 0) {
            slot = i;
            break;
        }
    }

    if (slot == SB_DESKTOP_MAX_CHILDREN) {
        return SB_DESKTOP_BUSY;
    }

    posix_spawn_file_actions_t actions;

    int error =
        posix_spawn_file_actions_init(&actions);

    if (error != 0) {
        return sb_desktop_native_error(error);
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

    pid_t pid = -1;

    if (error == 0) {
        error = posix_spawn(
            &pid,
            executable,
            &actions,
            NULL,
            arguments,
            environ
        );
    }

    posix_spawn_file_actions_destroy(&actions);

    if (error != 0) {
        ++sb_desktop.statistics.failures;

        return sb_desktop_native_error(error);
    }

    sb_desktop.children[slot] = pid;

    return sb_desktop_success();
}

/* ============================================================
 * File and directory validation
 * ============================================================ */

static bool
sb_desktop_path_exists(const char *path)
{
    struct stat information;

    return path &&
           path[0] &&
           stat(path, &information) == 0;
}

static bool
sb_desktop_is_directory(const char *path)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISDIR(information.st_mode);
}

static bool
sb_desktop_is_file(const char *path)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode);
}

static int32_t
sb_desktop_absolute_path(
    const char *path,
    char destination[SB_DESKTOP_MAX_PATH]
)
{
    if (!path || !path[0]) {
        return SB_DESKTOP_INVALID;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_desktop_native_error(errno);
    }

    size_t length = strlen(resolved);

    if (length >= SB_DESKTOP_MAX_PATH) {
        free(resolved);

        return SB_DESKTOP_OVERFLOW;
    }

    memcpy(destination, resolved, length + 1);

    free(resolved);

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Finder integration
 * ============================================================ */

int32_t
shoebill_darwin_desktop_open_path(
    const char *path
)
{
    char absolute[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_desktop_absolute_path(
        path,
        absolute
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char *arguments[] = {
        "/usr/bin/open",
        absolute,
        NULL
    };

    status = sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.opened_files;
    }

    return status;
}

int32_t
shoebill_darwin_desktop_open_file(
    const char *path
)
{
    if (!sb_desktop_is_file(path)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return shoebill_darwin_desktop_open_path(path);
}

int32_t
shoebill_darwin_desktop_open_directory(
    const char *path
)
{
    if (!sb_desktop_is_directory(path)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    int32_t status =
        shoebill_darwin_desktop_open_path(path);

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.opened_directories;
    }

    return status;
}

int32_t
shoebill_darwin_desktop_reveal_file(
    const char *path
)
{
    char absolute[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_desktop_absolute_path(
        path,
        absolute
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char *arguments[] = {
        "/usr/bin/open",
        "-R",
        absolute,
        NULL
    };

    status = sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.revealed_files;
    }

    return status;
}

int32_t
shoebill_darwin_desktop_open_home(void)
{
    const char *home = getenv("HOME");

    if (!home) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return shoebill_darwin_desktop_open_directory(
        home
    );
}

int32_t
shoebill_darwin_desktop_open_with_application(
    const char *path,
    const char *application
)
{
    if (!application || !application[0]) {
        return SB_DESKTOP_INVALID;
    }

    char absolute[SB_DESKTOP_MAX_PATH];

    int32_t status = sb_desktop_absolute_path(
        path,
        absolute
    );

    if (status != SB_DESKTOP_OK) {
        return status;
    }

    char *arguments[] = {
        "/usr/bin/open",
        "-a",
        (char *)application,
        absolute,
        NULL
    };

    return sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );
}

/* ============================================================
 * URL integration
 * ============================================================ */

static bool
sb_desktop_url_valid(const char *url)
{
    if (!url || !url[0]) {
        return false;
    }

    size_t length = strlen(url);

    if (length >= SB_DESKTOP_MAX_URL) {
        return false;
    }

    for (size_t i = 0; i < length; ++i) {
        unsigned char value =
            (unsigned char)url[i];

        if (value <= 32 || value == 127) {
            return false;
        }
    }

    return strncmp(url, "https://", 8) == 0 ||
           strncmp(url, "http://", 7) == 0 ||
           strncmp(url, "mailto:", 7) == 0;
}

int32_t
shoebill_darwin_desktop_open_url(
    const char *url
)
{
    if (!sb_desktop_url_valid(url)) {
        return SB_DESKTOP_INVALID;
    }

    char *arguments[] = {
        "/usr/bin/open",
        (char *)url,
        NULL
    };

    int32_t status = sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.opened_urls;
    }

    return status;
}

int32_t
shoebill_darwin_desktop_open_browser(
    const char *url
)
{
    if (!url ||
        (strncmp(url, "https://", 8) != 0 &&
         strncmp(url, "http://", 7) != 0)) {

        return SB_DESKTOP_INVALID;
    }

    return shoebill_darwin_desktop_open_url(url);
}

/* ============================================================
 * Application launching
 * ============================================================ */

int32_t
shoebill_darwin_desktop_launch_application(
    const char *application
)
{
    if (!application ||
        !application[0] ||
        strlen(application) >= SB_DESKTOP_MAX_PATH) {

        return SB_DESKTOP_INVALID;
    }

    char *arguments[] = {
        "/usr/bin/open",
        "-a",
        (char *)application,
        NULL
    };

    int32_t status = sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );

    if (status == SB_DESKTOP_OK) {
        ++sb_desktop.statistics.launched_applications;
    }

    return status;
}

int32_t
shoebill_darwin_desktop_launch_bundle(
    const char *identifier
)
{
    if (!identifier || !identifier[0]) {
        return SB_DESKTOP_INVALID;
    }

    for (const char *p = identifier; *p; ++p) {
        char c = *p;

        if (!((c >= 'a' && c <= 'z') ||
              (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') ||
              c == '.' ||
              c == '-')) {

            return SB_DESKTOP_INVALID;
        }
    }

    char *arguments[] = {
        "/usr/bin/open",
        "-b",
        (char *)identifier,
        NULL
    };

    return sb_desktop_spawn(
        "/usr/bin/open",
        arguments
    );
}

int32_t
shoebill_darwin_desktop_open_terminal(
    const char *directory
)
{
    if (!sb_desktop_is_directory(directory)) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return
        shoebill_darwin_desktop_open_with_application(
            directory,
            "Terminal"
        );
}

int32_t
shoebill_darwin_desktop_open_finder(void)
{
    return
        shoebill_darwin_desktop_launch_bundle(
            "com.apple.finder"
        );
}

int32_t
shoebill_darwin_desktop_open_system_settings(void)
{
    return
        shoebill_darwin_desktop_launch_bundle(
            "com.apple.systempreferences"
        );
}

/* ============================================================
 * Application directories
 * ============================================================ */

static int64_t
sb_desktop_home_relative(
    const char *relative,
    uint8_t *destination,
    uint64_t capacity
)
{
    const char *home = getenv("HOME");

    if (!home || !home[0]) {
        return SB_DESKTOP_NOT_FOUND;
    }

    char path[SB_DESKTOP_MAX_PATH];

    int length;

    if (relative && relative[0]) {
        length = snprintf(
            path,
            sizeof(path),
            "%s/%s",
            home,
            relative
        );
    } else {
        length = snprintf(
            path,
            sizeof(path),
            "%s",
            home
        );
    }

    if (length < 0 ||
        (size_t)length >= sizeof(path)) {

        return SB_DESKTOP_OVERFLOW;
    }

    return sb_desktop_copy_string(
        path,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_directory(
    int32_t directory,
    uint8_t *destination,
    uint64_t capacity
)
{
    const char *relative = NULL;

    switch (directory) {
        case SB_DESKTOP_DIRECTORY_HOME:
            relative = "";
            break;

        case SB_DESKTOP_DIRECTORY_DESKTOP:
            relative = "Desktop";
            break;

        case SB_DESKTOP_DIRECTORY_DOCUMENTS:
            relative = "Documents";
            break;

        case SB_DESKTOP_DIRECTORY_DOWNLOADS:
            relative = "Downloads";
            break;

        case SB_DESKTOP_DIRECTORY_MUSIC:
            relative = "Music";
            break;

        case SB_DESKTOP_DIRECTORY_PICTURES:
            relative = "Pictures";
            break;

        case SB_DESKTOP_DIRECTORY_MOVIES:
            relative = "Movies";
            break;

        case SB_DESKTOP_DIRECTORY_APPLICATIONS:
            return sb_desktop_copy_string(
                "/Applications",
                destination,
                capacity
            );

        case SB_DESKTOP_DIRECTORY_LIBRARY:
            relative = "Library";
            break;

        case SB_DESKTOP_DIRECTORY_SUPPORT:
            relative = "Library/Application Support";
            break;

        case SB_DESKTOP_DIRECTORY_CACHE:
            relative = "Library/Caches";
            break;

        case SB_DESKTOP_DIRECTORY_PREFERENCES:
            relative = "Library/Preferences";
            break;

        case SB_DESKTOP_DIRECTORY_LOGS:
            relative = "Library/Logs";
            break;

        case SB_DESKTOP_DIRECTORY_TRASH:
            relative = ".Trash";
            break;

        case SB_DESKTOP_DIRECTORY_FONTS:
            relative = "Library/Fonts";
            break;

        case SB_DESKTOP_DIRECTORY_CONFIG:
            relative =
                "Library/Application Support/Shoebill/config";
            break;

        case SB_DESKTOP_DIRECTORY_DATA:
            relative =
                "Library/Application Support/Shoebill/data";
            break;

        case SB_DESKTOP_DIRECTORY_STATE:
            relative =
                "Library/Application Support/Shoebill/state";
            break;

        case SB_DESKTOP_DIRECTORY_TEMPORARY: {
            const char *temporary = getenv("TMPDIR");

            return sb_desktop_copy_string(
                temporary ? temporary : "/tmp",
                destination,
                capacity
            );
        }

        default:
            return SB_DESKTOP_INVALID;
    }

    return sb_desktop_home_relative(
        relative,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_config_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_darwin_desktop_directory(
        SB_DESKTOP_DIRECTORY_CONFIG,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_data_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_darwin_desktop_directory(
        SB_DESKTOP_DIRECTORY_DATA,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_cache_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_home_relative(
        "Library/Caches/Shoebill",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_log_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_home_relative(
        "Library/Logs/Shoebill",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_extensions_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_home_relative(
        "Library/Application Support/Shoebill/extensions",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_recovery_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_home_relative(
        "Library/Application Support/Shoebill/recovery",
        destination,
        capacity
    );
}

/* ============================================================
 * Bundle information
 * ============================================================ */

static int64_t
sb_desktop_bundle_value(
    CFStringRef key,
    uint8_t *destination,
    uint64_t capacity
)
{
    CFBundleRef bundle = CFBundleGetMainBundle();

    if (!bundle) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFTypeRef value =
        CFBundleGetValueForInfoDictionaryKey(
            bundle,
            key
        );

    if (!value ||
        CFGetTypeID(value) != CFStringGetTypeID()) {

        return SB_DESKTOP_NOT_FOUND;
    }

    return sb_desktop_copy_cfstring(
        (CFStringRef)value,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_bundle_identifier(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_bundle_value(
        CFSTR("CFBundleIdentifier"),
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_bundle_name(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_bundle_value(
        CFSTR("CFBundleName"),
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_bundle_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_bundle_value(
        CFSTR("CFBundleShortVersionString"),
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_bundle_build(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_bundle_value(
        CFSTR("CFBundleVersion"),
        destination,
        capacity
    );
}

static int64_t
sb_desktop_copy_url_path(
    CFURLRef url,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!url) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFStringRef path = CFURLCopyFileSystemPath(
        url,
        kCFURLPOSIXPathStyle
    );

    if (!path) {
        return SB_DESKTOP_ERROR;
    }

    int64_t result = sb_desktop_copy_cfstring(
        path,
        destination,
        capacity
    );

    CFRelease(path);

    return result;
}

int64_t
shoebill_darwin_desktop_bundle_path(
    uint8_t *destination,
    uint64_t capacity
)
{
    CFBundleRef bundle = CFBundleGetMainBundle();

    if (!bundle) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFURLRef url = CFBundleCopyBundleURL(bundle);

    int64_t result = sb_desktop_copy_url_path(
        url,
        destination,
        capacity
    );

    if (url) {
        CFRelease(url);
    }

    return result;
}

int64_t
shoebill_darwin_desktop_resources_path(
    uint8_t *destination,
    uint64_t capacity
)
{
    CFBundleRef bundle = CFBundleGetMainBundle();

    if (!bundle) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFURLRef url =
        CFBundleCopyResourcesDirectoryURL(bundle);

    int64_t result = sb_desktop_copy_url_path(
        url,
        destination,
        capacity
    );

    if (url) {
        CFRelease(url);
    }

    return result;
}

int64_t
shoebill_darwin_desktop_executable_path(
    uint8_t *destination,
    uint64_t capacity
)
{
    CFBundleRef bundle = CFBundleGetMainBundle();

    if (!bundle) {
        return SB_DESKTOP_NOT_FOUND;
    }

    CFURLRef url =
        CFBundleCopyExecutableURL(bundle);

    int64_t result = sb_desktop_copy_url_path(
        url,
        destination,
        capacity
    );

    if (url) {
        CFRelease(url);
    }

    return result;
}

/* ============================================================
 * Display management
 * ============================================================ */

static uint32_t
sb_desktop_display_list(
    CGDirectDisplayID displays[
        SB_DESKTOP_MAX_DISPLAYS
    ]
)
{
    uint32_t count = 0;

    CGError error = CGGetActiveDisplayList(
        SB_DESKTOP_MAX_DISPLAYS,
        displays,
        &count
    );

    if (error != kCGErrorSuccess) {
        return 0;
    }

    return count;
}

uint32_t
shoebill_darwin_desktop_display_count(void)
{
    CGDirectDisplayID displays[
        SB_DESKTOP_MAX_DISPLAYS
    ];

    return sb_desktop_display_list(displays);
}

uint32_t
shoebill_darwin_desktop_primary_display(void)
{
    return CGMainDisplayID();
}

int32_t
shoebill_darwin_desktop_display_information(
    uint32_t identifier,
    ShoebillDarwinDisplay *output
)
{
    if (!output ||
        !CGDisplayIsOnline(identifier)) {

        return SB_DESKTOP_INVALID;
    }

    memset(output, 0, sizeof(*output));

    CGRect bounds = CGDisplayBounds(identifier);

    CGSize physical =
        CGDisplayScreenSize(identifier);

    output->identifier = identifier;

    output->x = (int32_t)bounds.origin.x;
    output->y = (int32_t)bounds.origin.y;

    output->width =
        (uint32_t)bounds.size.width;

    output->height =
        (uint32_t)bounds.size.height;

    output->physical_width_mm =
        physical.width;

    output->physical_height_mm =
        physical.height;

    output->primary =
        CGDisplayIsMain(identifier) != 0;

    output->builtin =
        CGDisplayIsBuiltin(identifier) != 0;

    output->active =
        CGDisplayIsActive(identifier) != 0;

    output->online =
        CGDisplayIsOnline(identifier) != 0;

    output->mirrored =
        CGDisplayIsInMirrorSet(identifier) != 0;

    output->rotation =
        CGDisplayRotation(identifier);

    CGDisplayModeRef mode =
        CGDisplayCopyDisplayMode(identifier);

    if (mode) {
        output->pixel_width =
            (uint32_t)
            CGDisplayModeGetPixelWidth(mode);

        output->pixel_height =
            (uint32_t)
            CGDisplayModeGetPixelHeight(mode);

        output->refresh_rate =
            CGDisplayModeGetRefreshRate(mode);

        CGDisplayModeRelease(mode);
    } else {
        output->pixel_width =
            (uint32_t)
            CGDisplayPixelsWide(identifier);

        output->pixel_height =
            (uint32_t)
            CGDisplayPixelsHigh(identifier);
    }

    output->scale_x =
        output->width > 0
            ? (double)output->pixel_width /
              output->width
            : 1.0;

    output->scale_y =
        output->height > 0
            ? (double)output->pixel_height /
              output->height
            : 1.0;

    if (physical.width > 0) {
        output->dpi_x =
            output->pixel_width * 25.4 /
            physical.width;
    }

    if (physical.height > 0) {
        output->dpi_y =
            output->pixel_height * 25.4 /
            physical.height;
    }

    ++sb_desktop.statistics.display_queries;

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_display_at(
    uint32_t index,
    ShoebillDarwinDisplay *output
)
{
    CGDirectDisplayID displays[
        SB_DESKTOP_MAX_DISPLAYS
    ];

    uint32_t count =
        sb_desktop_display_list(displays);

    if (index >= count) {
        return SB_DESKTOP_NOT_FOUND;
    }

    return
        shoebill_darwin_desktop_display_information(
            displays[index],
            output
        );
}

int32_t
shoebill_darwin_desktop_primary_information(
    ShoebillDarwinDisplay *output
)
{
    return
        shoebill_darwin_desktop_display_information(
            CGMainDisplayID(),
            output
        );
}

uint32_t
shoebill_darwin_desktop_screen_width(void)
{
    CGRect bounds =
        CGDisplayBounds(CGMainDisplayID());

    return (uint32_t)bounds.size.width;
}

uint32_t
shoebill_darwin_desktop_screen_height(void)
{
    CGRect bounds =
        CGDisplayBounds(CGMainDisplayID());

    return (uint32_t)bounds.size.height;
}

uint32_t
shoebill_darwin_desktop_pixel_width(void)
{
    ShoebillDarwinDisplay display;

    if (shoebill_darwin_desktop_primary_information(
            &display
        ) != SB_DESKTOP_OK) {

        return 0;
    }

    return display.pixel_width;
}

uint32_t
shoebill_darwin_desktop_pixel_height(void)
{
    ShoebillDarwinDisplay display;

    if (shoebill_darwin_desktop_primary_information(
            &display
        ) != SB_DESKTOP_OK) {

        return 0;
    }

    return display.pixel_height;
}

double
shoebill_darwin_desktop_display_scale(void)
{
    ShoebillDarwinDisplay display;

    if (shoebill_darwin_desktop_primary_information(
            &display
        ) != SB_DESKTOP_OK) {

        return 1.0;
    }

    return display.scale_x;
}

double
shoebill_darwin_desktop_refresh_rate(void)
{
    ShoebillDarwinDisplay display;

    if (shoebill_darwin_desktop_primary_information(
            &display
        ) != SB_DESKTOP_OK) {

        return 0.0;
    }

    return display.refresh_rate;
}

bool
shoebill_darwin_desktop_is_retina(void)
{
    return shoebill_darwin_desktop_display_scale()
           > 1.0;
}

bool
shoebill_darwin_desktop_has_multiple_displays(void)
{
    return shoebill_darwin_desktop_display_count()
           > 1;
}

uint32_t
shoebill_darwin_desktop_display_at_point(
    double x,
    double y
)
{
    if (!isfinite(x) || !isfinite(y)) {
        return 0;
    }

    CGDirectDisplayID display = 0;

    uint32_t count = 0;

    CGError error = CGGetDisplaysWithPoint(
        CGPointMake(x, y),
        1,
        &display,
        &count
    );

    if (error != kCGErrorSuccess || count == 0) {
        return 0;
    }

    return display;
}

/* ============================================================
 * Pointer information
 * ============================================================ */

int32_t
shoebill_darwin_desktop_pointer_position(
    double *x,
    double *y
)
{
    if (!x || !y) {
        return SB_DESKTOP_INVALID;
    }

    CGEventRef event = CGEventCreate(NULL);

    if (!event) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    CGPoint position = CGEventGetLocation(event);

    CFRelease(event);

    *x = position.x;
    *y = position.y;

    return SB_DESKTOP_OK;
}

uint32_t
shoebill_darwin_desktop_pointer_display(void)
{
    double x;
    double y;

    if (shoebill_darwin_desktop_pointer_position(
            &x,
            &y
        ) != SB_DESKTOP_OK) {

        return 0;
    }

    return shoebill_darwin_desktop_display_at_point(
        x,
        y
    );
}

/* ============================================================
 * Appearance management
 * ============================================================ */

int32_t
shoebill_darwin_desktop_appearance(void)
{
    ++sb_desktop.statistics.appearance_queries;

    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_APPEARANCE_UNKNOWN;
    }

    id pool = sb_objc_pool_create();

    id application = sb_objc_application();

    id appearance = sb_objc_send_id(
        application,
        "effectiveAppearance"
    );

    id dark = sb_objc_string("NSAppearanceNameDarkAqua");
    id light = sb_objc_string("NSAppearanceNameAqua");

    int32_t result =
        SB_DESKTOP_APPEARANCE_UNKNOWN;

    if (appearance && dark && light) {
        id array_class = sb_objc_class("NSArray");

        id names = ((id (*)(id, SEL, id, ...))
                    objc_msgSend)(
            array_class,
            sb_objc_selector("arrayWithObjects:"),
            light,
            dark,
            nil
        );

        id match = sb_objc_send_object(
            appearance,
            "bestMatchFromAppearancesWithNames:",
            names
        );

        if (match) {
            BOOL matches_dark =
                ((BOOL (*)(id, SEL, id))
                 objc_msgSend)(
                    match,
                    sb_objc_selector("isEqualToString:"),
                    dark
                );

            result = matches_dark
                ? SB_DESKTOP_APPEARANCE_DARK
                : SB_DESKTOP_APPEARANCE_LIGHT;
        }
    }

    sb_objc_pool_destroy(pool);

    return result;
}

bool
shoebill_darwin_desktop_is_dark_mode(void)
{
    return shoebill_darwin_desktop_appearance()
           == SB_DESKTOP_APPEARANCE_DARK;
}

bool
shoebill_darwin_desktop_is_light_mode(void)
{
    return shoebill_darwin_desktop_appearance()
           == SB_DESKTOP_APPEARANCE_LIGHT;
}

int32_t
shoebill_darwin_desktop_set_appearance(
    int32_t appearance
)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    if (appearance != SB_DESKTOP_APPEARANCE_LIGHT &&
        appearance != SB_DESKTOP_APPEARANCE_DARK &&
        appearance != SB_DESKTOP_APPEARANCE_AUTOMATIC) {

        return SB_DESKTOP_INVALID;
    }

    id pool = sb_objc_pool_create();

    id application = sb_objc_application();

    id native_appearance = nil;

    if (appearance !=
        SB_DESKTOP_APPEARANCE_AUTOMATIC) {

        const char *name =
            appearance == SB_DESKTOP_APPEARANCE_DARK
                ? "NSAppearanceNameDarkAqua"
                : "NSAppearanceNameAqua";

        native_appearance = sb_objc_send_object(
            sb_objc_class("NSAppearance"),
            "appearanceNamed:",
            sb_objc_string(name)
        );

        if (!native_appearance) {
            sb_objc_pool_destroy(pool);

            return SB_DESKTOP_UNAVAILABLE;
        }
    }

    if (!sb_objc_responds(
            application,
            "setAppearance:"
        )) {

        sb_objc_pool_destroy(pool);

        return SB_DESKTOP_UNSUPPORTED;
    }

    ((void (*)(id, SEL, id))objc_msgSend)(
        application,
        sb_objc_selector("setAppearance:"),
        native_appearance
    );

    sb_objc_pool_destroy(pool);

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_follow_system_appearance(void)
{
    return shoebill_darwin_desktop_set_appearance(
        SB_DESKTOP_APPEARANCE_AUTOMATIC
    );
}

/* ============================================================
 * System accent color
 * RGBA8888: 0xRRGGBBAA
 * ============================================================ */

static uint32_t
sb_desktop_color_component(double value)
{
    if (!isfinite(value) || value <= 0.0) {
        return 0;
    }

    if (value >= 1.0) {
        return 255;
    }

    return (uint32_t)(value * 255.0 + 0.5);
}

uint32_t
shoebill_darwin_desktop_accent_color(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return UINT32_C(0x007AFFFF);
    }

    id pool = sb_objc_pool_create();

    id color = sb_objc_send_id(
        sb_objc_class("NSColor"),
        "controlAccentColor"
    );

    id space = sb_objc_send_id(
        sb_objc_class("NSColorSpace"),
        "sRGBColorSpace"
    );

    id converted = sb_objc_send_object(
        color,
        "colorUsingColorSpace:",
        space
    );

    uint32_t result = UINT32_C(0x007AFFFF);

    if (converted) {
        double red =
            ((double (*)(id, SEL))objc_msgSend)(
                converted,
                sb_objc_selector("redComponent")
            );

        double green =
            ((double (*)(id, SEL))objc_msgSend)(
                converted,
                sb_objc_selector("greenComponent")
            );

        double blue =
            ((double (*)(id, SEL))objc_msgSend)(
                converted,
                sb_objc_selector("blueComponent")
            );

        double alpha =
            ((double (*)(id, SEL))objc_msgSend)(
                converted,
                sb_objc_selector("alphaComponent")
            );

        result =
            (sb_desktop_color_component(red) << 24) |
            (sb_desktop_color_component(green) << 16) |
            (sb_desktop_color_component(blue) << 8) |
             sb_desktop_color_component(alpha);
    }

    sb_objc_pool_destroy(pool);

    return result;
}

/* ============================================================
 * Application activation
 * ============================================================ */

bool
shoebill_darwin_desktop_application_active(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return false;
    }

    return sb_objc_send_bool(
        sb_objc_application(),
        "isActive"
    );
}

bool
shoebill_darwin_desktop_application_hidden(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return false;
    }

    return sb_objc_send_bool(
        sb_objc_application(),
        "isHidden"
    );
}

int32_t
shoebill_darwin_desktop_activate(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    id application = sb_objc_application();

    if (!application) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    if (sb_objc_responds(application, "activate")) {
        sb_objc_send_void(application, "activate");
    } else {
        ((void (*)(id, SEL, BOOL))objc_msgSend)(
            application,
            sb_objc_selector(
                "activateIgnoringOtherApps:"
            ),
            YES
        );
    }

    ++sb_desktop.statistics.activation_requests;

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_hide(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    ((void (*)(id, SEL, id))objc_msgSend)(
        sb_objc_application(),
        sb_objc_selector("hide:"),
        nil
    );

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_unhide(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    ((void (*)(id, SEL, id))objc_msgSend)(
        sb_objc_application(),
        sb_objc_selector("unhide:"),
        nil
    );

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Dock integration
 * ============================================================ */

int64_t
shoebill_darwin_desktop_request_attention(
    bool critical
)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    id application = sb_objc_application();

    if (!application) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    long request =
        ((long (*)(id, SEL, unsigned long))
         objc_msgSend)(
            application,
            sb_objc_selector(
                "requestUserAttention:"
            ),
            critical ? 0UL : 10UL
        );

    ++sb_desktop.statistics.attention_requests;

    return (int64_t)request;
}

int32_t
shoebill_darwin_desktop_cancel_attention(
    int64_t request
)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    if (request < 0 || request > LONG_MAX) {
        return SB_DESKTOP_INVALID;
    }

    ((void (*)(id, SEL, long))objc_msgSend)(
        sb_objc_application(),
        sb_objc_selector(
            "cancelUserAttentionRequest:"
        ),
        (long)request
    );

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_set_dock_badge(
    const char *text
)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    id pool = sb_objc_pool_create();

    id dock = sb_objc_send_id(
        sb_objc_application(),
        "dockTile"
    );

    if (!dock) {
        sb_objc_pool_destroy(pool);

        return SB_DESKTOP_UNAVAILABLE;
    }

    id label = text && text[0]
        ? sb_objc_string(text)
        : nil;

    if (text && text[0] && !label) {
        sb_objc_pool_destroy(pool);

        return SB_DESKTOP_INVALID;
    }

    ((void (*)(id, SEL, id))objc_msgSend)(
        dock,
        sb_objc_selector("setBadgeLabel:"),
        label
    );

    sb_objc_pool_destroy(pool);

    return SB_DESKTOP_OK;
}

int32_t
shoebill_darwin_desktop_set_dock_count(
    uint32_t count
)
{
    if (count == 0) {
        return
            shoebill_darwin_desktop_set_dock_badge(
                NULL
            );
    }

    char value[32];

    snprintf(
        value,
        sizeof(value),
        "%u",
        count
    );

    return shoebill_darwin_desktop_set_dock_badge(
        value
    );
}

int32_t
shoebill_darwin_desktop_clear_dock_badge(void)
{
    return shoebill_darwin_desktop_set_dock_badge(
        NULL
    );
}

/* ============================================================
 * Accessibility preferences
 * ============================================================ */

int32_t
shoebill_darwin_desktop_accessibility(
    ShoebillDarwinAccessibility *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    memset(output, 0, sizeof(*output));

    id workspace = sb_objc_workspace();

    if (!workspace) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    output->reduce_motion =
        sb_objc_send_bool(
            workspace,
            "accessibilityDisplayShouldReduceMotion"
        );

    output->reduce_transparency =
        sb_objc_send_bool(
            workspace,
            "accessibilityDisplayShouldReduceTransparency"
        );

    output->increase_contrast =
        sb_objc_send_bool(
            workspace,
            "accessibilityDisplayShouldIncreaseContrast"
        );

    output->differentiate_without_color =
        sb_objc_send_bool(
            workspace,
            "accessibilityDisplayShouldDifferentiateWithoutColor"
        );

    output->invert_colors =
        sb_objc_send_bool(
            workspace,
            "accessibilityDisplayShouldInvertColors"
        );

    output->voice_over_enabled =
        sb_objc_send_bool(
            workspace,
            "isVoiceOverEnabled"
        );

    ++sb_desktop.statistics.accessibility_queries;

    return SB_DESKTOP_OK;
}

bool
shoebill_darwin_desktop_reduce_motion(void)
{
    ShoebillDarwinAccessibility information;

    return
        shoebill_darwin_desktop_accessibility(
            &information
        ) == SB_DESKTOP_OK &&
        information.reduce_motion;
}

bool
shoebill_darwin_desktop_reduce_transparency(void)
{
    ShoebillDarwinAccessibility information;

    return
        shoebill_darwin_desktop_accessibility(
            &information
        ) == SB_DESKTOP_OK &&
        information.reduce_transparency;
}

bool
shoebill_darwin_desktop_high_contrast(void)
{
    ShoebillDarwinAccessibility information;

    return
        shoebill_darwin_desktop_accessibility(
            &information
        ) == SB_DESKTOP_OK &&
        information.increase_contrast;
}

bool
shoebill_darwin_desktop_accessibility_trusted(void)
{
    return AXIsProcessTrusted();
}

/* ============================================================
 * Power management
 * ============================================================ */

static int32_t
sb_desktop_cf_number(
    CFDictionaryRef dictionary,
    CFStringRef key,
    int32_t fallback
)
{
    CFTypeRef value =
        CFDictionaryGetValue(dictionary, key);

    if (!value ||
        CFGetTypeID(value) != CFNumberGetTypeID()) {

        return fallback;
    }

    int32_t result = fallback;

    CFNumberGetValue(
        (CFNumberRef)value,
        kCFNumberSInt32Type,
        &result
    );

    return result;
}

static bool
sb_desktop_cf_boolean(
    CFDictionaryRef dictionary,
    CFStringRef key
)
{
    CFTypeRef value =
        CFDictionaryGetValue(dictionary, key);

    if (!value ||
        CFGetTypeID(value) != CFBooleanGetTypeID()) {

        return false;
    }

    return CFBooleanGetValue(
        (CFBooleanRef)value
    );
}

int32_t
shoebill_darwin_desktop_power_information(
    ShoebillDarwinPower *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->source = SB_DESKTOP_POWER_UNKNOWN;
    output->percentage = -1;
    output->minutes_remaining = -1;

    CFTypeRef information =
        IOPSCopyPowerSourcesInfo();

    if (!information) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    CFStringRef source =
        IOPSGetProvidingPowerSourceType(
            information
        );

    if (source) {
        if (CFEqual(source, CFSTR(kIOPSACPowerValue))) {
            output->source = SB_DESKTOP_POWER_AC;
            output->external_power = true;

        } else if (CFEqual(
                       source,
                       CFSTR(kIOPSBatteryPowerValue)
                   )) {

            output->source =
                SB_DESKTOP_POWER_BATTERY;

        } else if (CFEqual(
                       source,
                       CFSTR(kIOPSUPSPowerValue)
                   )) {

            output->source =
                SB_DESKTOP_POWER_UPS;
        }
    }

    CFArrayRef sources =
        IOPSCopyPowerSourcesList(information);

    if (sources) {
        CFIndex count = CFArrayGetCount(sources);

        for (CFIndex i = 0; i < count; ++i) {
            CFTypeRef entry =
                CFArrayGetValueAtIndex(sources, i);

            CFDictionaryRef description =
                IOPSGetPowerSourceDescription(
                    information,
                    entry
                );

            if (!description) {
                continue;
            }

            CFTypeRef type = CFDictionaryGetValue(
                description,
                CFSTR(kIOPSTypeKey)
            );

            if (!type ||
                !CFEqual(
                    type,
                    CFSTR(kIOPSInternalBatteryType)
                )) {

                continue;
            }

            output->battery_present = true;

            int32_t current =
                sb_desktop_cf_number(
                    description,
                    CFSTR(kIOPSCurrentCapacityKey),
                    -1
                );

            int32_t maximum =
                sb_desktop_cf_number(
                    description,
                    CFSTR(kIOPSMaxCapacityKey),
                    -1
                );

            if (current >= 0 && maximum > 0) {
                int64_t percentage =
                    (int64_t)current * 100 /
                    maximum;

                if (percentage > 100) {
                    percentage = 100;
                }

                output->percentage =
                    (int32_t)percentage;
            }

            output->charging =
                sb_desktop_cf_boolean(
                    description,
                    CFSTR(kIOPSIsChargingKey)
                );

            output->charged =
                output->percentage == 100;

            output->minutes_remaining =
                sb_desktop_cf_number(
                    description,
                    output->charging
                        ? CFSTR(kIOPSTimeToFullChargeKey)
                        : CFSTR(kIOPSTimeToEmptyKey),
                    -1
                );

            break;
        }

        CFRelease(sources);
    }

    CFRelease(information);

    ++sb_desktop.statistics.power_queries;

    return SB_DESKTOP_OK;
}

bool
shoebill_darwin_desktop_has_battery(void)
{
    ShoebillDarwinPower power;

    return
        shoebill_darwin_desktop_power_information(
            &power
        ) == SB_DESKTOP_OK &&
        power.battery_present;
}

bool
shoebill_darwin_desktop_on_battery(void)
{
    ShoebillDarwinPower power;

    return
        shoebill_darwin_desktop_power_information(
            &power
        ) == SB_DESKTOP_OK &&
        power.source == SB_DESKTOP_POWER_BATTERY;
}

bool
shoebill_darwin_desktop_is_charging(void)
{
    ShoebillDarwinPower power;

    return
        shoebill_darwin_desktop_power_information(
            &power
        ) == SB_DESKTOP_OK &&
        power.charging;
}

int32_t
shoebill_darwin_desktop_battery_percentage(void)
{
    ShoebillDarwinPower power;

    if (shoebill_darwin_desktop_power_information(
            &power
        ) != SB_DESKTOP_OK) {

        return -1;
    }

    return power.percentage;
}

int32_t
shoebill_darwin_desktop_battery_remaining(void)
{
    ShoebillDarwinPower power;

    if (shoebill_darwin_desktop_power_information(
            &power
        ) != SB_DESKTOP_OK) {

        return -1;
    }

    return power.minutes_remaining;
}

/* ============================================================
 * Localization
 * ============================================================ */

int64_t
shoebill_darwin_desktop_locale(
    uint8_t *destination,
    uint64_t capacity
)
{
    CFLocaleRef locale = CFLocaleCopyCurrent();

    if (!locale) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    CFStringRef identifier =
        CFLocaleGetIdentifier(locale);

    int64_t result = sb_desktop_copy_cfstring(
        identifier,
        destination,
        capacity
    );

    CFRelease(locale);

    return result;
}

static int64_t
sb_desktop_locale_value(
    CFLocaleKey key,
    uint8_t *destination,
    uint64_t capacity
)
{
    CFLocaleRef locale = CFLocaleCopyCurrent();

    if (!locale) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    CFTypeRef value = CFLocaleGetValue(
        locale,
        key
    );

    int64_t result = SB_DESKTOP_NOT_FOUND;

    if (value &&
        CFGetTypeID(value) == CFStringGetTypeID()) {

        result = sb_desktop_copy_cfstring(
            (CFStringRef)value,
            destination,
            capacity
        );
    }

    CFRelease(locale);

    return result;
}

int64_t
shoebill_darwin_desktop_language(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_locale_value(
        kCFLocaleLanguageCode,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_region(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_locale_value(
        kCFLocaleCountryCode,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_timezone(
    uint8_t *destination,
    uint64_t capacity
)
{
    CFTimeZoneRef timezone =
        CFTimeZoneCopySystem();

    if (!timezone) {
        return SB_DESKTOP_UNAVAILABLE;
    }

    int64_t result = sb_desktop_copy_cfstring(
        CFTimeZoneGetName(timezone),
        destination,
        capacity
    );

    CFRelease(timezone);

    return result;
}

int32_t
shoebill_darwin_desktop_timezone_offset(void)
{
    CFTimeZoneRef timezone =
        CFTimeZoneCopySystem();

    if (!timezone) {
        return 0;
    }

    CFTimeInterval offset =
        CFTimeZoneGetSecondsFromGMT(
            timezone,
            CFAbsoluteTimeGetCurrent()
        );

    CFRelease(timezone);

    return (int32_t)offset;
}

bool
shoebill_darwin_desktop_uses_metric_system(void)
{
    CFLocaleRef locale = CFLocaleCopyCurrent();

    if (!locale) {
        return false;
    }

    CFTypeRef value = CFLocaleGetValue(
        locale,
        kCFLocaleUsesMetricSystem
    );

    bool result =
        value &&
        CFGetTypeID(value) == CFBooleanGetTypeID() &&
        CFBooleanGetValue((CFBooleanRef)value);

    CFRelease(locale);

    return result;
}

/* ============================================================
 * Operating system information
 * ============================================================ */

static int64_t
sb_desktop_sysctl_string(
    const char *name,
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t size = 0;

    if (sysctlbyname(
            name,
            NULL,
            &size,
            NULL,
            0
        ) != 0) {

        return sb_desktop_native_error(errno);
    }

    if (size == 0 ||
        size > SB_DESKTOP_MAX_PATH) {

        return SB_DESKTOP_OVERFLOW;
    }

    char buffer[SB_DESKTOP_MAX_PATH];

    if (sysctlbyname(
            name,
            buffer,
            &size,
            NULL,
            0
        ) != 0) {

        return sb_desktop_native_error(errno);
    }

    buffer[sizeof(buffer) - 1] = '\0';

    return sb_desktop_copy_string(
        buffer,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_os_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_sysctl_string(
        "kern.osproductversion",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_os_build(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_sysctl_string(
        "kern.osversion",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_kernel_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_sysctl_string(
        "kern.osrelease",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_desktop_hardware_model(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_desktop_sysctl_string(
        "hw.model",
        destination,
        capacity
    );
}

uint64_t
shoebill_darwin_desktop_physical_memory(void)
{
    uint64_t memory = 0;

    size_t size = sizeof(memory);

    if (sysctlbyname(
            "hw.memsize",
            &memory,
            &size,
            NULL,
            0
        ) != 0) {

        return 0;
    }

    return memory;
}

uint32_t
shoebill_darwin_desktop_cpu_count(void)
{
    uint32_t count = 0;

    size_t size = sizeof(count);

    if (sysctlbyname(
            "hw.logicalcpu",
            &count,
            &size,
            NULL,
            0
        ) != 0) {

        return 0;
    }

    return count;
}

uint32_t
shoebill_darwin_desktop_physical_cpu_count(void)
{
    uint32_t count = 0;

    size_t size = sizeof(count);

    if (sysctlbyname(
            "hw.physicalcpu",
            &count,
            &size,
            NULL,
            0
        ) != 0) {

        return 0;
    }

    return count;
}

bool
shoebill_darwin_desktop_is_apple_silicon(void)
{
    int supported = 0;

    size_t size = sizeof(supported);

    return sysctlbyname(
               "hw.optional.arm64",
               &supported,
               &size,
               NULL,
               0
           ) == 0 &&
           supported != 0;
}

bool
shoebill_darwin_desktop_is_rosetta(void)
{
    int translated = 0;

    size_t size = sizeof(translated);

    return sysctlbyname(
               "sysctl.proc_translated",
               &translated,
               &size,
               NULL,
               0
           ) == 0 &&
           translated != 0;
}

const char *
shoebill_darwin_desktop_architecture(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return "arm64";
#elif defined(__x86_64__)
    return "x86_64";
#else
    return "unknown";
#endif
}

/* ============================================================
 * Change detection
 * ============================================================ */

static uint64_t
sb_desktop_hash(
    uint64_t hash,
    uint64_t value
)
{
    hash ^= value;

    hash *= UINT64_C(1099511628211);

    return hash;
}

static uint64_t
sb_desktop_display_signature(void)
{
    CGDirectDisplayID displays[
        SB_DESKTOP_MAX_DISPLAYS
    ];

    uint32_t count =
        sb_desktop_display_list(displays);

    uint64_t hash =
        UINT64_C(14695981039346656037);

    hash = sb_desktop_hash(hash, count);

    for (uint32_t i = 0; i < count; ++i) {
        ShoebillDarwinDisplay display;

        if (shoebill_darwin_desktop_display_information(
                displays[i],
                &display
            ) != SB_DESKTOP_OK) {

            continue;
        }

        hash = sb_desktop_hash(
            hash,
            display.identifier
        );

        hash = sb_desktop_hash(
            hash,
            (uint32_t)display.x
        );

        hash = sb_desktop_hash(
            hash,
            (uint32_t)display.y
        );

        hash = sb_desktop_hash(
            hash,
            display.width
        );

        hash = sb_desktop_hash(
            hash,
            display.height
        );

        hash = sb_desktop_hash(
            hash,
            display.pixel_width
        );

        hash = sb_desktop_hash(
            hash,
            display.pixel_height
        );

        hash = sb_desktop_hash(
            hash,
            display.primary
        );

        hash = sb_desktop_hash(
            hash,
            display.mirrored
        );

        hash = sb_desktop_hash(
            hash,
            (uint64_t)(display.rotation * 100.0)
        );
    }

    return hash;
}

static uint64_t
sb_desktop_accessibility_signature(void)
{
    ShoebillDarwinAccessibility information;

    if (shoebill_darwin_desktop_accessibility(
            &information
        ) != SB_DESKTOP_OK) {

        return 0;
    }

    uint64_t signature = 0;

    signature |=
        (uint64_t)information.reduce_motion;

    signature |=
        (uint64_t)information.reduce_transparency
        << 1;

    signature |=
        (uint64_t)information.increase_contrast
        << 2;

    signature |=
        (uint64_t)
        information.differentiate_without_color
        << 3;

    signature |=
        (uint64_t)information.invert_colors
        << 4;

    signature |=
        (uint64_t)information.voice_over_enabled
        << 5;

    return signature;
}

int32_t
shoebill_darwin_desktop_poll(void)
{
    if (!sb_desktop.initialized) {
        return SB_DESKTOP_NOT_INITIALIZED;
    }

    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    sb_desktop_reap_children();

    uint32_t events = SB_DESKTOP_EVENT_NONE;

    int32_t appearance =
        shoebill_darwin_desktop_appearance();

    if (appearance != SB_DESKTOP_APPEARANCE_UNKNOWN &&
        appearance != sb_desktop.appearance) {

        sb_desktop.appearance = appearance;

        events |= SB_DESKTOP_EVENT_APPEARANCE;
    }

    uint64_t display_signature =
        sb_desktop_display_signature();

    if (display_signature !=
        sb_desktop.display_signature) {

        sb_desktop.display_signature =
            display_signature;

        sb_desktop.display_count =
            shoebill_darwin_desktop_display_count();

        events |= SB_DESKTOP_EVENT_DISPLAY;
    }

    ShoebillDarwinPower power;

    if (shoebill_darwin_desktop_power_information(
            &power
        ) == SB_DESKTOP_OK &&
        power.source != sb_desktop.power_source) {

        sb_desktop.power_source = power.source;

        events |= SB_DESKTOP_EVENT_POWER;
    }

    uint64_t accessibility_signature =
        sb_desktop_accessibility_signature();

    if (accessibility_signature !=
        sb_desktop.accessibility_signature) {

        sb_desktop.accessibility_signature =
            accessibility_signature;

        events |= SB_DESKTOP_EVENT_ACCESSIBILITY;
    }

    char locale[128];

    if (shoebill_darwin_desktop_locale(
            (uint8_t *)locale,
            sizeof(locale)
        ) >= 0 &&
        strcmp(locale, sb_desktop.locale) != 0) {

        memcpy(
            sb_desktop.locale,
            locale,
            strlen(locale) + 1
        );

        events |= SB_DESKTOP_EVENT_LOCALE;
    }

    if (events != SB_DESKTOP_EVENT_NONE) {
        sb_desktop.pending_events |= events;

        ++sb_desktop.generation;
        ++sb_desktop.statistics.events;
    }

    return (int32_t)events;
}

uint32_t
shoebill_darwin_desktop_pending_events(void)
{
    return sb_desktop.pending_events;
}

uint32_t
shoebill_darwin_desktop_take_events(void)
{
    uint32_t events = sb_desktop.pending_events;

    sb_desktop.pending_events = 0;

    return events;
}

uint64_t
shoebill_darwin_desktop_generation(void)
{
    return sb_desktop.generation;
}

bool
shoebill_darwin_desktop_changed_since(
    uint64_t generation
)
{
    return sb_desktop.generation != generation;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_darwin_desktop_init(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    if (sb_desktop.initialized) {
        return SB_DESKTOP_OK;
    }

    memset(&sb_desktop, 0, sizeof(sb_desktop));

    if (!sb_objc_class("NSApplication") ||
        !sb_objc_class("NSWorkspace")) {

        return sb_desktop_error(
            SB_DESKTOP_UNAVAILABLE,
            0,
            "AppKit runtime is unavailable"
        );
    }

    id pool = sb_objc_pool_create();

    if (!sb_objc_application()) {
        sb_objc_pool_destroy(pool);

        return SB_DESKTOP_UNAVAILABLE;
    }

    sb_desktop.appearance =
        shoebill_darwin_desktop_appearance();

    sb_desktop.display_count =
        shoebill_darwin_desktop_display_count();

    sb_desktop.display_signature =
        sb_desktop_display_signature();

    sb_desktop.accessibility_signature =
        sb_desktop_accessibility_signature();

    ShoebillDarwinPower power;

    if (shoebill_darwin_desktop_power_information(
            &power
        ) == SB_DESKTOP_OK) {

        sb_desktop.power_source = power.source;
    }

    shoebill_darwin_desktop_locale(
        (uint8_t *)sb_desktop.locale,
        sizeof(sb_desktop.locale)
    );

    sb_desktop.initialized = true;

    sb_objc_pool_destroy(pool);

    return sb_desktop_success();
}

bool
shoebill_darwin_desktop_initialized(void)
{
    return sb_desktop.initialized;
}

int32_t
shoebill_darwin_desktop_shutdown(void)
{
    if (sb_desktop_require_main_thread() !=
        SB_DESKTOP_OK) {

        return SB_DESKTOP_WRONG_THREAD;
    }

    sb_desktop_reap_children();

    for (size_t i = 0;
         i < SB_DESKTOP_MAX_CHILDREN;
         ++i) {

        if (sb_desktop.children[i] > 0) {
            return SB_DESKTOP_BUSY;
        }
    }

    memset(&sb_desktop, 0, sizeof(sb_desktop));

    return SB_DESKTOP_OK;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_darwin_desktop_statistics(
    ShoebillDarwinDesktopStatistics *output
)
{
    if (!output) {
        return SB_DESKTOP_INVALID;
    }

    *output = sb_desktop.statistics;

    return SB_DESKTOP_OK;
}

void
shoebill_darwin_desktop_reset_statistics(void)
{
    memset(
        &sb_desktop.statistics,
        0,
        sizeof(sb_desktop.statistics)
    );
}

uint64_t
shoebill_darwin_desktop_opened_files(void)
{
    return sb_desktop.statistics.opened_files;
}

uint64_t
shoebill_darwin_desktop_opened_urls(void)
{
    return sb_desktop.statistics.opened_urls;
}

uint64_t
shoebill_darwin_desktop_event_count(void)
{
    return sb_desktop.statistics.events;
}

uint64_t
shoebill_darwin_desktop_failure_count(void)
{
    return sb_desktop.statistics.failures;
}

/* ============================================================
 * Backend capabilities
 * ============================================================ */

const char *
shoebill_darwin_desktop_backend(void)
{
    return "Darwin AppKit/CoreGraphics";
}

const char *
shoebill_darwin_desktop_platform(void)
{
    return "macOS";
}

const char *
shoebill_darwin_desktop_window_system(void)
{
    return "Quartz";
}

const char *
shoebill_darwin_desktop_desktop_environment(void)
{
    return "Aqua";
}

const char *
shoebill_darwin_desktop_file_manager(void)
{
    return "Finder";
}

bool
shoebill_darwin_desktop_supports_dark_mode(void)
{
    return sb_objc_class("NSAppearance") != nil;
}

bool
shoebill_darwin_desktop_supports_dock(void)
{
    return sb_objc_class("NSDockTile") != nil;
}

bool
shoebill_darwin_desktop_supports_hidpi(void)
{
    return true;
}

bool
shoebill_darwin_desktop_supports_multiple_displays(void)
{
    return true;
}

bool
shoebill_darwin_desktop_supports_accessibility(void)
{
    return true;
}

uint32_t
shoebill_darwin_desktop_abi_version(void)
{
    return SB_DESKTOP_ABI_VERSION;
}

uint64_t
shoebill_darwin_desktop_display_size(void)
{
    return sizeof(ShoebillDarwinDisplay);
}

uint64_t
shoebill_darwin_desktop_power_size(void)
{
    return sizeof(ShoebillDarwinPower);
}

uint64_t
shoebill_darwin_desktop_accessibility_size(void)
{
    return sizeof(ShoebillDarwinAccessibility);
}

uint64_t
shoebill_darwin_desktop_statistics_size(void)
{
    return sizeof(ShoebillDarwinDesktopStatistics);
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_darwin_desktop_status_name(
    int32_t status
)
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

        case SB_DESKTOP_NO_MEMORY:
            return "NO_MEMORY";

        case SB_DESKTOP_PERMISSION:
            return "PERMISSION";

        case SB_DESKTOP_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_DESKTOP_OVERFLOW:
            return "OVERFLOW";

        case SB_DESKTOP_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SB_DESKTOP_WRONG_THREAD:
            return "WRONG_THREAD";

        case SB_DESKTOP_BUSY:
            return "BUSY";

        case SB_DESKTOP_CANCELLED:
            return "CANCELLED";

        case SB_DESKTOP_UNAVAILABLE:
            return "UNAVAILABLE";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_desktop_test_string(void)
{
    uint8_t output[32];

    return sb_desktop_copy_string(
               "Shoebill",
               output,
               sizeof(output)
           ) == 8 &&
           strcmp(
               (const char *)output,
               "Shoebill"
           ) == 0;
}

static bool
sb_desktop_test_string_length(void)
{
    return sb_desktop_copy_string(
        "Vitte",
        NULL,
        0
    ) == 5;
}

static bool
sb_desktop_test_string_overflow(void)
{
    uint8_t output[2];

    return sb_desktop_copy_string(
        "Vitte",
        output,
        sizeof(output)
    ) == SB_DESKTOP_OVERFLOW;
}

static bool
sb_desktop_test_cfstring(void)
{
    uint8_t output[32];

    return sb_desktop_copy_cfstring(
               CFSTR("Shoebill"),
               output,
               sizeof(output)
           ) == 8;
}

static bool
sb_desktop_test_url(void)
{
    return
        sb_desktop_url_valid(
            "https://example.com"
        ) &&
        sb_desktop_url_valid(
            "http://localhost"
        ) &&
        sb_desktop_url_valid(
            "mailto:test@example.com"
        );
}

static bool
sb_desktop_test_invalid_url(void)
{
    return
        !sb_desktop_url_valid(NULL) &&
        !sb_desktop_url_valid("") &&
        !sb_desktop_url_valid("javascript:test") &&
        !sb_desktop_url_valid("file:///tmp/test") &&
        !sb_desktop_url_valid("https://a b");
}

static bool
sb_desktop_test_home(void)
{
    uint8_t output[SB_DESKTOP_MAX_PATH];

    return shoebill_darwin_desktop_directory(
               SB_DESKTOP_DIRECTORY_HOME,
               output,
               sizeof(output)
           ) > 0 &&
           output[0] == '/';
}

static bool
sb_desktop_test_config(void)
{
    uint8_t output[SB_DESKTOP_MAX_PATH];

    return
        shoebill_darwin_desktop_config_directory(
            output,
            sizeof(output)
        ) > 0 &&
        strstr(
            (const char *)output,
            "Shoebill/config"
        ) != NULL;
}

static bool
sb_desktop_test_directory_invalid(void)
{
    return shoebill_darwin_desktop_directory(
        -1,
        NULL,
        0
    ) == SB_DESKTOP_INVALID;
}

static bool
sb_desktop_test_color(void)
{
    return
        sb_desktop_color_component(0.0) == 0 &&
        sb_desktop_color_component(1.0) == 255 &&
        sb_desktop_color_component(0.5) == 128 &&
        sb_desktop_color_component(-1.0) == 0 &&
        sb_desktop_color_component(2.0) == 255;
}

static bool
sb_desktop_test_cpu(void)
{
    return shoebill_darwin_desktop_cpu_count() > 0;
}

static bool
sb_desktop_test_memory(void)
{
    return
        shoebill_darwin_desktop_physical_memory()
        > 0;
}

static bool
sb_desktop_test_architecture(void)
{
    const char *architecture =
        shoebill_darwin_desktop_architecture();

    return strcmp(architecture, "arm64") == 0 ||
           strcmp(architecture, "x86_64") == 0;
}

static bool
sb_desktop_test_locale(void)
{
    uint8_t output[128];

    return shoebill_darwin_desktop_locale(
        output,
        sizeof(output)
    ) > 0;
}

static bool
sb_desktop_test_timezone(void)
{
    uint8_t output[128];

    return shoebill_darwin_desktop_timezone(
        output,
        sizeof(output)
    ) > 0;
}

static bool
sb_desktop_test_hash(void)
{
    uint64_t hash = UINT64_C(14695981039346656037);

    return
        sb_desktop_hash(hash, 1) !=
        sb_desktop_hash(hash, 2);
}

static bool
sb_desktop_test_absolute_path(void)
{
    char output[SB_DESKTOP_MAX_PATH];

    return sb_desktop_absolute_path(
               "/",
               output
           ) == SB_DESKTOP_OK &&
           strcmp(output, "/") == 0;
}

static bool
sb_desktop_test_status(void)
{
    return strcmp(
        shoebill_darwin_desktop_status_name(
            SB_DESKTOP_PERMISSION
        ),
        "PERMISSION"
    ) == 0;
}

static bool
sb_desktop_test_abi(void)
{
    return shoebill_darwin_desktop_abi_version()
           == SB_DESKTOP_ABI_VERSION;
}

/* ============================================================
 * Test registry
 * ============================================================ */

static bool (*const sb_desktop_tests[])(void) = {
    sb_desktop_test_string,
    sb_desktop_test_string_length,
    sb_desktop_test_string_overflow,
    sb_desktop_test_cfstring,
    sb_desktop_test_url,
    sb_desktop_test_invalid_url,
    sb_desktop_test_home,
    sb_desktop_test_config,
    sb_desktop_test_directory_invalid,
    sb_desktop_test_color,
    sb_desktop_test_cpu,
    sb_desktop_test_memory,
    sb_desktop_test_architecture,
    sb_desktop_test_locale,
    sb_desktop_test_timezone,
    sb_desktop_test_hash,
    sb_desktop_test_absolute_path,
    sb_desktop_test_status,
    sb_desktop_test_abi
};

uint32_t
shoebill_darwin_desktop_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_desktop_tests) /
        sizeof(sb_desktop_tests[0])
    );
}

int32_t
shoebill_darwin_desktop_self_test(void)
{
    int32_t failures = 0;

    for (size_t i = 0;
         i < sizeof(sb_desktop_tests) /
             sizeof(sb_desktop_tests[0]);
         ++i) {

        if (!sb_desktop_tests[i]()) {
            ++failures;
        }
    }

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_DARWIN_DESKTOP_TEST_MAIN)

int main(void)
{
    printf("Shoebill Darwin Desktop\n");

    printf(
        "Backend: %s\n",
        shoebill_darwin_desktop_backend()
    );

    printf(
        "Architecture: %s\n",
        shoebill_darwin_desktop_architecture()
    );

    printf(
        "ABI: %u\n",
        shoebill_darwin_desktop_abi_version()
    );

    printf(
        "CPU: %u logical / %u physical\n",
        shoebill_darwin_desktop_cpu_count(),
        shoebill_darwin_desktop_physical_cpu_count()
    );

    printf(
        "Memory: %.2f GiB\n",
        (double)
        shoebill_darwin_desktop_physical_memory() /
        (1024.0 * 1024.0 * 1024.0)
    );

    printf(
        "Displays: %u\n",
        shoebill_darwin_desktop_display_count()
    );

    printf(
        "Tests: %u\n",
        shoebill_darwin_desktop_self_test_count()
    );

    int32_t failures =
        shoebill_darwin_desktop_self_test();

    printf("Failures: %d\n", failures);

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
