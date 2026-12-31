// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Darwin Filesystem Watcher
 *
 * Language: C17
 * Backend: FSEvents / kqueue
 * Architecture: ARM64 / x86_64
 * ABI version: 1
 */

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE

#if !defined(__APPLE__)
#error "Darwin watcher requires macOS"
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
#include <pthread.h>
#include <time.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/event.h>
#include <sys/time.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <dispatch/dispatch.h>
#include <mach/mach_time.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_WATCHER_ABI_VERSION 1

#define SB_WATCHER_MAX_WATCHES 256
#define SB_WATCHER_MAX_EVENTS 4096
#define SB_WATCHER_MAX_PATH 4096
#define SB_WATCHER_MAX_ERROR 1024

#define SB_WATCHER_DEFAULT_LATENCY_MS 100
#define SB_WATCHER_MIN_LATENCY_MS 10
#define SB_WATCHER_MAX_LATENCY_MS 10000

#define SB_WATCHER_DEFAULT_QUEUE_SIZE 4096

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_WATCHER_OK = 0,
    SB_WATCHER_ERROR = -1,
    SB_WATCHER_INVALID = -2,
    SB_WATCHER_NOT_FOUND = -3,
    SB_WATCHER_LIMIT = -4,
    SB_WATCHER_NO_MEMORY = -5,
    SB_WATCHER_UNSUPPORTED = -6,
    SB_WATCHER_BUFFER_SMALL = -7,
    SB_WATCHER_OVERFLOW = -8,
    SB_WATCHER_PERMISSION = -9,
    SB_WATCHER_BUSY = -10,
    SB_WATCHER_NOT_INITIALIZED = -11
};

/* ============================================================
 * Event types
 * ============================================================ */

enum {
    SB_WATCHER_EVENT_NONE = 0,
    SB_WATCHER_EVENT_CREATED = 1,
    SB_WATCHER_EVENT_MODIFIED = 2,
    SB_WATCHER_EVENT_DELETED = 3,
    SB_WATCHER_EVENT_RENAMED = 4,
    SB_WATCHER_EVENT_ATTRIBUTES = 5,
    SB_WATCHER_EVENT_REPLACED = 6,
    SB_WATCHER_EVENT_OVERFLOW = 7,
    SB_WATCHER_EVENT_ERROR = 8,
    SB_WATCHER_EVENT_ROOT_LOST = 9,
    SB_WATCHER_EVENT_ROOT_RESTORED = 10,
    SB_WATCHER_EVENT_RESCAN = 11,
    SB_WATCHER_EVENT_MOUNTED = 12,
    SB_WATCHER_EVENT_UNMOUNTED = 13
};

/* ============================================================
 * Event masks
 * ============================================================ */

enum {
    SB_WATCHER_MASK_CREATED = 1U << 0,
    SB_WATCHER_MASK_MODIFIED = 1U << 1,
    SB_WATCHER_MASK_DELETED = 1U << 2,
    SB_WATCHER_MASK_RENAMED = 1U << 3,
    SB_WATCHER_MASK_ATTRIBUTES = 1U << 4,
    SB_WATCHER_MASK_REPLACED = 1U << 5,
    SB_WATCHER_MASK_ROOT = 1U << 6,
    SB_WATCHER_MASK_MOUNT = 1U << 7,

    SB_WATCHER_MASK_ALL = 0xFFU
};

/* ============================================================
 * Watch flags
 * ============================================================ */

enum {
    SB_WATCHER_RECURSIVE = 1U << 0,
    SB_WATCHER_INCLUDE_HIDDEN = 1U << 1,
    SB_WATCHER_INCLUDE_DIRECTORIES = 1U << 2,
    SB_WATCHER_IGNORE_GIT = 1U << 3,
    SB_WATCHER_IGNORE_BUILD = 1U << 4,
    SB_WATCHER_IGNORE_TEMPORARY = 1U << 5,
    SB_WATCHER_IGNORE_OWN_EVENTS = 1U << 6,
    SB_WATCHER_NO_DEFER = 1U << 7,

    SB_WATCHER_DEFAULT_FLAGS =
        SB_WATCHER_RECURSIVE |
        SB_WATCHER_INCLUDE_DIRECTORIES |
        SB_WATCHER_IGNORE_GIT |
        SB_WATCHER_IGNORE_BUILD |
        SB_WATCHER_IGNORE_TEMPORARY
};

/* ============================================================
 * File types
 * ============================================================ */

enum {
    SB_WATCHER_FILE_UNKNOWN = 0,
    SB_WATCHER_FILE_REGULAR = 1,
    SB_WATCHER_FILE_DIRECTORY = 2,
    SB_WATCHER_FILE_SYMLINK = 3,
    SB_WATCHER_FILE_OTHER = 4
};

/* ============================================================
 * Watch states
 * ============================================================ */

enum {
    SB_WATCHER_STATE_FREE = 0,
    SB_WATCHER_STATE_ACTIVE = 1,
    SB_WATCHER_STATE_PAUSED = 2,
    SB_WATCHER_STATE_MISSING = 3,
    SB_WATCHER_STATE_ERROR = 4,
    SB_WATCHER_STATE_STOPPING = 5
};

/* ============================================================
 * Backend identifiers
 * ============================================================ */

enum {
    SB_WATCHER_BACKEND_NONE = 0,
    SB_WATCHER_BACKEND_FSEVENTS = 1,
    SB_WATCHER_BACKEND_KQUEUE = 2
};

/* ============================================================
 * Event structure
 * ============================================================ */

typedef struct {
    int32_t watch_id;
    int32_t event_type;
    int32_t file_type;
    int32_t native_error;

    uint64_t sequence;
    int64_t timestamp_ns;
    uint64_t size;

    char path[SB_WATCHER_MAX_PATH];
    char old_path[SB_WATCHER_MAX_PATH];
} ShoebillDarwinWatchEvent;

/* ============================================================
 * Extended event metadata
 * ============================================================ */

typedef struct {
    uint64_t event_id;
    uint64_t native_flags;
    uint64_t device;
    uint64_t inode;

    bool own_event;
    bool recursive;
    bool rescan_required;
    bool metadata_available;
} ShoebillDarwinWatchMetadata;

/* ============================================================
 * Watch information
 * ============================================================ */

typedef struct {
    int32_t id;
    int32_t state;
    int32_t backend;

    uint32_t flags;
    uint32_t event_mask;
    uint32_t latency_ms;

    uint64_t event_count;
    uint64_t dropped_events;
    uint64_t last_event_id;

    int64_t created_ns;
    int64_t last_event_ns;

    bool recursive;
    bool root_exists;
    bool directory;
    bool rescan_required;

    char path[SB_WATCHER_MAX_PATH];
} ShoebillDarwinWatchInformation;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct {
    uint64_t watches_created;
    uint64_t watches_removed;

    uint64_t callbacks;
    uint64_t native_events;
    uint64_t queued_events;
    uint64_t delivered_events;
    uint64_t dropped_events;
    uint64_t filtered_events;

    uint64_t created_events;
    uint64_t modified_events;
    uint64_t deleted_events;
    uint64_t renamed_events;
    uint64_t attribute_events;

    uint64_t overflow_events;
    uint64_t rescan_events;
    uint64_t root_lost_events;
    uint64_t root_restored_events;

    uint64_t kqueue_events;
    uint64_t fsevents_events;

    uint64_t failures;

    uint32_t active_watches;
    uint32_t paused_watches;
    uint32_t pending_events;
    uint32_t queue_high_watermark;
} ShoebillDarwinWatchStatistics;

/* ============================================================
 * Internal watch
 * ============================================================ */

typedef struct {
    int32_t id;
    int32_t state;
    int32_t backend;

    uint32_t flags;
    uint32_t event_mask;
    uint32_t latency_ms;

    bool occupied;
    bool directory;
    bool root_exists;
    bool rescan_required;

    char path[SB_WATCHER_MAX_PATH];

    FSEventStreamRef stream;

    int descriptor;
    int kqueue_descriptor;

    uint64_t device;
    uint64_t inode;

    uint64_t event_count;
    uint64_t dropped_events;
    uint64_t last_event_id;

    int64_t created_ns;
    int64_t last_event_ns;
} ShoebillDarwinWatch;

/* ============================================================
 * Queue entry
 * ============================================================ */

typedef struct {
    ShoebillDarwinWatchEvent event;
    ShoebillDarwinWatchMetadata metadata;
} ShoebillDarwinWatchQueueEntry;

/* ============================================================
 * Global context
 * ============================================================ */

typedef struct {
    bool initialized;
    bool shutting_down;
    bool overflow_pending;

    uint32_t queue_head;
    uint32_t queue_tail;
    uint32_t queue_count;

    uint64_t sequence;
    uint32_t next_id;

    dispatch_queue_t dispatch_queue;

    ShoebillDarwinWatch
        watches[SB_WATCHER_MAX_WATCHES];

    ShoebillDarwinWatchQueueEntry *events;

    ShoebillDarwinWatchStatistics statistics;
} ShoebillDarwinWatcherContext;

static ShoebillDarwinWatcherContext sb_watcher;

static pthread_mutex_t sb_watcher_mutex =
    PTHREAD_MUTEX_INITIALIZER;

/*
 * Serializes watch creation, removal, and shutdown.
 * Never held by the FSEvents callback.
 */

static pthread_mutex_t sb_watcher_lifecycle_mutex =
    PTHREAD_MUTEX_INITIALIZER;

static _Thread_local int32_t
    sb_watcher_last_status;

static _Thread_local int32_t
    sb_watcher_last_errno;

static _Thread_local char
    sb_watcher_last_error[SB_WATCHER_MAX_ERROR];

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t
sb_watcher_now_ns(void)
{
    mach_timebase_info_data_t timebase;

    if (mach_timebase_info(&timebase) !=
            KERN_SUCCESS ||
        timebase.denom == 0) {

        return 0;
    }

    uint64_t ticks = mach_absolute_time();

    uint64_t quotient =
        ticks / timebase.denom;

    uint64_t remainder =
        ticks % timebase.denom;

    if (timebase.numer != 0 &&
        quotient >
            INT64_MAX / timebase.numer) {

        return INT64_MAX;
    }

    uint64_t high =
        quotient * timebase.numer;

    uint64_t low =
        remainder *
        (uint64_t)timebase.numer /
        timebase.denom;

    if (high > INT64_MAX - low) {
        return INT64_MAX;
    }

    return (int64_t)(high + low);
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_watcher_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    sb_watcher_last_status = status;
    sb_watcher_last_errno = native_error;

    snprintf(
        sb_watcher_last_error,
        sizeof(sb_watcher_last_error),
        "%s",
        message ? message : ""
    );

    return status;
}

static int32_t
sb_watcher_success(void)
{
    return sb_watcher_error(
        SB_WATCHER_OK,
        0,
        ""
    );
}

static int32_t
sb_watcher_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_WATCHER_INVALID;
            break;

        case ENOENT:
        case ENOTDIR:
            status = SB_WATCHER_NOT_FOUND;
            break;

        case ENOMEM:
            status = SB_WATCHER_NO_MEMORY;
            break;

        case EACCES:
        case EPERM:
            status = SB_WATCHER_PERMISSION;
            break;

        case ENAMETOOLONG:
        case EOVERFLOW:
            status = SB_WATCHER_OVERFLOW;
            break;

        case EMFILE:
        case ENFILE:
            status = SB_WATCHER_LIMIT;
            break;

        case EBUSY:
            status = SB_WATCHER_BUSY;
            break;

        default:
            status = SB_WATCHER_ERROR;
            break;
    }

    return sb_watcher_error(
        status,
        error,
        strerror(error)
    );
}

int32_t
shoebill_darwin_watcher_last_status(void)
{
    return sb_watcher_last_status;
}

int32_t
shoebill_darwin_watcher_last_errno(void)
{
    return sb_watcher_last_errno;
}

const char *
shoebill_darwin_watcher_last_error(void)
{
    return sb_watcher_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_watcher_copy_path(
    char *destination,
    const char *source
)
{
    if (!destination || !source) {
        return false;
    }

    size_t length = strlen(source);

    if (length >= SB_WATCHER_MAX_PATH) {
        return false;
    }

    memcpy(destination, source, length + 1);

    return true;
}

static int64_t
sb_watcher_copy_string(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_WATCHER_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_WATCHER_BUFFER_SMALL;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

int64_t
shoebill_darwin_watcher_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_watcher_copy_string(
        sb_watcher_last_error,
        destination,
        capacity
    );
}

/* ============================================================
 * Path utilities
 * ============================================================ */

static bool
sb_watcher_path_within(
    const char *root,
    const char *path
)
{
    if (!root || !path) {
        return false;
    }

    if (strcmp(root, "/") == 0) {
        return path[0] == '/';
    }

    size_t length = strlen(root);

    return strncmp(root, path, length) == 0 &&
           (
               path[length] == '\0' ||
               path[length] == '/'
           );
}

static const char *
sb_watcher_relative_path(
    const char *root,
    const char *path
)
{
    if (!sb_watcher_path_within(root, path)) {
        return NULL;
    }

    const char *relative =
        path + strlen(root);

    while (*relative == '/') {
        ++relative;
    }

    return relative;
}

static bool
sb_watcher_component_equals(
    const char *component,
    size_t length,
    const char *value
)
{
    return strlen(value) == length &&
           memcmp(component, value, length) == 0;
}

static bool
sb_watcher_has_component(
    const char *path,
    const char *value
)
{
    if (!path || !value) {
        return false;
    }

    const char *cursor = path;

    while (*cursor) {
        while (*cursor == '/') {
            ++cursor;
        }

        const char *start = cursor;

        while (*cursor && *cursor != '/') {
            ++cursor;
        }

        size_t length =
            (size_t)(cursor - start);

        if (sb_watcher_component_equals(
                start,
                length,
                value
            )) {

            return true;
        }
    }

    return false;
}

static bool
sb_watcher_hidden_path(const char *path)
{
    if (!path) {
        return false;
    }

    const char *cursor = path;

    while (*cursor) {
        while (*cursor == '/') {
            ++cursor;
        }

        if (*cursor == '.') {
            return true;
        }

        while (*cursor && *cursor != '/') {
            ++cursor;
        }
    }

    return false;
}

static bool
sb_watcher_suffix(
    const char *path,
    const char *suffix
)
{
    if (!path || !suffix) {
        return false;
    }

    size_t path_length = strlen(path);
    size_t suffix_length = strlen(suffix);

    if (suffix_length > path_length) {
        return false;
    }

    return strcmp(
        path + path_length - suffix_length,
        suffix
    ) == 0;
}

static bool
sb_watcher_temporary_path(
    const char *path
)
{
    const char *name = strrchr(path, '/');

    name = name ? name + 1 : path;

    return
        strcmp(name, ".DS_Store") == 0 ||
        strncmp(name, "._", 2) == 0 ||
        sb_watcher_suffix(name, ".tmp") ||
        sb_watcher_suffix(name, ".swp") ||
        sb_watcher_suffix(name, ".swo") ||
        sb_watcher_suffix(name, ".bak") ||
        sb_watcher_suffix(name, "~");
}

/* ============================================================
 * File metadata
 * ============================================================ */

static int32_t
sb_watcher_file_type(mode_t mode)
{
    if (S_ISREG(mode)) {
        return SB_WATCHER_FILE_REGULAR;
    }

    if (S_ISDIR(mode)) {
        return SB_WATCHER_FILE_DIRECTORY;
    }

    if (S_ISLNK(mode)) {
        return SB_WATCHER_FILE_SYMLINK;
    }

    return SB_WATCHER_FILE_OTHER;
}

static int32_t
sb_watcher_native_file_type(
    FSEventStreamEventFlags flags
)
{
    if (flags &
        kFSEventStreamEventFlagItemIsSymlink) {

        return SB_WATCHER_FILE_SYMLINK;
    }

    if (flags &
        kFSEventStreamEventFlagItemIsDir) {

        return SB_WATCHER_FILE_DIRECTORY;
    }

    if (flags &
        kFSEventStreamEventFlagItemIsFile) {

        return SB_WATCHER_FILE_REGULAR;
    }

    return SB_WATCHER_FILE_UNKNOWN;
}

static void
sb_watcher_read_metadata(
    const char *path,
    ShoebillDarwinWatchEvent *event,
    ShoebillDarwinWatchMetadata *metadata
)
{
    struct stat information;

    if (lstat(path, &information) != 0) {
        return;
    }

    event->file_type =
        sb_watcher_file_type(
            information.st_mode
        );

    event->size =
        information.st_size >= 0
            ? (uint64_t)information.st_size
            : 0;

    metadata->device =
        (uint64_t)information.st_dev;

    metadata->inode =
        (uint64_t)information.st_ino;

    metadata->metadata_available = true;
}

/* ============================================================
 * Watch lookup
 *
 * Caller must hold sb_watcher_mutex.
 * ============================================================ */

static ShoebillDarwinWatch *
sb_watcher_find_locked(int32_t id)
{
    if (id <= 0) {
        return NULL;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == id) {

            return watch;
        }
    }

    return NULL;
}

static ShoebillDarwinWatch *
sb_watcher_allocate_locked(void)
{
    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied) {
            memset(watch, 0, sizeof(*watch));

            watch->descriptor = -1;
            watch->kqueue_descriptor = -1;
            watch->occupied = true;

            do {
                ++sb_watcher.next_id;

                if (sb_watcher.next_id >
                    INT32_MAX) {

                    sb_watcher.next_id = 1;
                }
            } while (
                sb_watcher_find_locked(
                    (int32_t)sb_watcher.next_id
                )
            );

            watch->id =
                (int32_t)sb_watcher.next_id;

            watch->created_ns =
                sb_watcher_now_ns();

            return watch;
        }
    }

    return NULL;
}

/* ============================================================
 * Event masks
 * ============================================================ */

static uint32_t
sb_watcher_event_mask(int32_t event)
{
    switch (event) {
        case SB_WATCHER_EVENT_CREATED:
            return SB_WATCHER_MASK_CREATED;

        case SB_WATCHER_EVENT_MODIFIED:
            return SB_WATCHER_MASK_MODIFIED;

        case SB_WATCHER_EVENT_DELETED:
            return SB_WATCHER_MASK_DELETED;

        case SB_WATCHER_EVENT_RENAMED:
            return SB_WATCHER_MASK_RENAMED;

        case SB_WATCHER_EVENT_ATTRIBUTES:
            return SB_WATCHER_MASK_ATTRIBUTES;

        case SB_WATCHER_EVENT_REPLACED:
            return SB_WATCHER_MASK_REPLACED;

        case SB_WATCHER_EVENT_ROOT_LOST:
        case SB_WATCHER_EVENT_ROOT_RESTORED:
            return SB_WATCHER_MASK_ROOT;

        case SB_WATCHER_EVENT_MOUNTED:
        case SB_WATCHER_EVENT_UNMOUNTED:
            return SB_WATCHER_MASK_MOUNT;

        default:
            return 0;
    }
}

/* ============================================================
 * Event filtering
 * ============================================================ */

static bool
sb_watcher_control_event(int32_t event)
{
    return
        event == SB_WATCHER_EVENT_OVERFLOW ||
        event == SB_WATCHER_EVENT_ERROR ||
        event == SB_WATCHER_EVENT_RESCAN ||
        event == SB_WATCHER_EVENT_ROOT_LOST ||
        event == SB_WATCHER_EVENT_ROOT_RESTORED;
}

static bool
sb_watcher_accept_event_locked(
    const ShoebillDarwinWatch *watch,
    const ShoebillDarwinWatchEvent *event
)
{
    if (watch->state ==
        SB_WATCHER_STATE_STOPPING) {

        return false;
    }

    if (sb_watcher_control_event(
            event->event_type
        )) {

        return true;
    }

    if (watch->state ==
        SB_WATCHER_STATE_PAUSED) {

        return false;
    }

    uint32_t mask =
        sb_watcher_event_mask(
            event->event_type
        );

    if (mask != 0 &&
        !(watch->event_mask & mask)) {

        return false;
    }

    const char *relative =
        sb_watcher_relative_path(
            watch->path,
            event->path
        );

    if (!relative) {
        return false;
    }

    if (!(watch->flags &
          SB_WATCHER_RECURSIVE) &&
        strchr(relative, '/')) {

        return false;
    }

    if (!(watch->flags &
          SB_WATCHER_INCLUDE_DIRECTORIES) &&
        event->file_type ==
            SB_WATCHER_FILE_DIRECTORY) {

        return false;
    }

    if ((watch->flags &
         SB_WATCHER_IGNORE_GIT) &&
        sb_watcher_has_component(
            relative,
            ".git"
        )) {

        return false;
    }

    if (watch->flags &
        SB_WATCHER_IGNORE_BUILD) {

        static const char *ignored[] = {
            "build",
            "dist",
            "target",
            "node_modules",
            ".cache",
            "__pycache__"
        };

        for (size_t i = 0;
             i < sizeof(ignored) /
                 sizeof(ignored[0]);
             ++i) {

            if (sb_watcher_has_component(
                    relative,
                    ignored[i]
                )) {

                return false;
            }
        }
    }

    if (!(watch->flags &
          SB_WATCHER_INCLUDE_HIDDEN) &&
        sb_watcher_hidden_path(relative)) {

        return false;
    }

    if ((watch->flags &
         SB_WATCHER_IGNORE_TEMPORARY) &&
        sb_watcher_temporary_path(relative)) {

        return false;
    }

    return true;
}

/* ============================================================
 * Queue management
 * ============================================================ */

static void
sb_watcher_mark_overflow_locked(void)
{
    sb_watcher.overflow_pending = true;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied) {
            sb_watcher.watches[i]
                .rescan_required = true;
        }
    }
}

static void
sb_watcher_update_event_statistics_locked(
    int32_t event
)
{
    switch (event) {
        case SB_WATCHER_EVENT_CREATED:
            ++sb_watcher.statistics.created_events;
            break;

        case SB_WATCHER_EVENT_MODIFIED:
            ++sb_watcher.statistics.modified_events;
            break;

        case SB_WATCHER_EVENT_DELETED:
            ++sb_watcher.statistics.deleted_events;
            break;

        case SB_WATCHER_EVENT_RENAMED:
            ++sb_watcher.statistics.renamed_events;
            break;

        case SB_WATCHER_EVENT_ATTRIBUTES:
            ++sb_watcher.statistics.attribute_events;
            break;

        case SB_WATCHER_EVENT_OVERFLOW:
            ++sb_watcher.statistics.overflow_events;
            break;

        case SB_WATCHER_EVENT_RESCAN:
            ++sb_watcher.statistics.rescan_events;
            break;

        case SB_WATCHER_EVENT_ROOT_LOST:
            ++sb_watcher.statistics.root_lost_events;
            break;

        case SB_WATCHER_EVENT_ROOT_RESTORED:
            ++sb_watcher.statistics.root_restored_events;
            break;

        default:
            break;
    }
}

static bool
sb_watcher_queue_push_locked(
    ShoebillDarwinWatch *watch,
    ShoebillDarwinWatchQueueEntry *entry
)
{
    if (!sb_watcher.events) {
        return false;
    }

    if (watch &&
        !sb_watcher_accept_event_locked(
            watch,
            &entry->event
        )) {

        ++sb_watcher.statistics.filtered_events;

        return false;
    }

    if (sb_watcher.queue_count >=
        SB_WATCHER_MAX_EVENTS) {

        ++sb_watcher.statistics.dropped_events;

        if (watch) {
            ++watch->dropped_events;
        }

        sb_watcher_mark_overflow_locked();

        return false;
    }

    entry->event.sequence =
        ++sb_watcher.sequence;

    entry->event.timestamp_ns =
        sb_watcher_now_ns();

    sb_watcher.events[
        sb_watcher.queue_tail
    ] = *entry;

    sb_watcher.queue_tail =
        (sb_watcher.queue_tail + 1) %
        SB_WATCHER_MAX_EVENTS;

    ++sb_watcher.queue_count;
    ++sb_watcher.statistics.queued_events;

    if (sb_watcher.queue_count >
        sb_watcher.statistics.queue_high_watermark) {

        sb_watcher.statistics.queue_high_watermark =
            sb_watcher.queue_count;
    }

    if (watch) {
        ++watch->event_count;

        watch->last_event_ns =
            entry->event.timestamp_ns;
    }

    sb_watcher_update_event_statistics_locked(
        entry->event.event_type
    );

    return true;
}

static void
sb_watcher_emit_locked(
    ShoebillDarwinWatch *watch,
    int32_t event_type,
    int32_t file_type,
    const char *path,
    uint64_t native_flags,
    uint64_t event_id,
    int32_t native_error
)
{
    ShoebillDarwinWatchQueueEntry entry;

    memset(&entry, 0, sizeof(entry));

    entry.event.watch_id =
        watch ? watch->id : 0;

    entry.event.event_type = event_type;
    entry.event.file_type = file_type;
    entry.event.native_error = native_error;

    entry.metadata.event_id = event_id;
    entry.metadata.native_flags = native_flags;

    entry.metadata.recursive =
        watch &&
        (watch->flags & SB_WATCHER_RECURSIVE);

    entry.metadata.rescan_required =
        watch && watch->rescan_required;

    if (path &&
        !sb_watcher_copy_path(
            entry.event.path,
            path
        )) {

        ++sb_watcher.statistics.dropped_events;

        sb_watcher_mark_overflow_locked();

        return;
    }

    if (path &&
        event_type != SB_WATCHER_EVENT_DELETED &&
        event_type != SB_WATCHER_EVENT_ROOT_LOST) {

        sb_watcher_read_metadata(
            path,
            &entry.event,
            &entry.metadata
        );
    }

    if (watch &&
        watch->backend ==
            SB_WATCHER_BACKEND_FSEVENTS) {

        entry.metadata.own_event =
            (native_flags &
             kFSEventStreamEventFlagOwnEvent) != 0;
    }

    sb_watcher_queue_push_locked(
        watch,
        &entry
    );
}

static void
sb_watcher_flush_overflow_locked(void)
{
    if (!sb_watcher.overflow_pending ||
        sb_watcher.queue_count >=
            SB_WATCHER_MAX_EVENTS) {

        return;
    }

    sb_watcher.overflow_pending = false;

    ShoebillDarwinWatchQueueEntry entry;

    memset(&entry, 0, sizeof(entry));

    entry.event.event_type =
        SB_WATCHER_EVENT_OVERFLOW;

    entry.metadata.rescan_required = true;

    sb_watcher_queue_push_locked(
        NULL,
        &entry
    );
}

/* ============================================================
 * Root state management
 * ============================================================ */

static void
sb_watcher_check_root_locked(
    ShoebillDarwinWatch *watch
)
{
    struct stat information;

    bool exists =
        lstat(watch->path, &information) == 0;

    if (!exists &&
        errno != ENOENT &&
        errno != ENOTDIR) {

        return;
    }

    if (!exists && watch->root_exists) {
        watch->root_exists = false;
        watch->rescan_required = true;

        if (watch->state !=
            SB_WATCHER_STATE_PAUSED) {

            watch->state =
                SB_WATCHER_STATE_MISSING;
        }

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_ROOT_LOST,
            watch->directory
                ? SB_WATCHER_FILE_DIRECTORY
                : SB_WATCHER_FILE_REGULAR,
            watch->path,
            0,
            0,
            0
        );

        return;
    }

    if (exists && !watch->root_exists) {
        watch->root_exists = true;
        watch->rescan_required = true;

        watch->device =
            (uint64_t)information.st_dev;

        watch->inode =
            (uint64_t)information.st_ino;

        if (watch->state !=
            SB_WATCHER_STATE_PAUSED) {

            watch->state =
                SB_WATCHER_STATE_ACTIVE;
        }

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_ROOT_RESTORED,
            sb_watcher_file_type(
                information.st_mode
            ),
            watch->path,
            0,
            0,
            0
        );
    }
}

/* ============================================================
 * FSEvents event conversion
 * ============================================================ */

static void
sb_watcher_process_fsevent_locked(
    ShoebillDarwinWatch *watch,
    const char *path,
    FSEventStreamEventFlags flags,
    FSEventStreamEventId event_id
)
{
    ++sb_watcher.statistics.native_events;
    ++sb_watcher.statistics.fsevents_events;

    watch->last_event_id = event_id;

    if (flags &
        (
            kFSEventStreamEventFlagMustScanSubDirs |
            kFSEventStreamEventFlagUserDropped |
            kFSEventStreamEventFlagKernelDropped |
            kFSEventStreamEventFlagEventIdsWrapped
        )) {

        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_RESCAN,
            SB_WATCHER_FILE_DIRECTORY,
            watch->path,
            flags,
            event_id,
            0
        );
    }

    if (flags &
        kFSEventStreamEventFlagRootChanged) {

        sb_watcher_check_root_locked(watch);

        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_RESCAN,
            SB_WATCHER_FILE_DIRECTORY,
            watch->path,
            flags,
            event_id,
            0
        );
    }

    if (watch->state ==
        SB_WATCHER_STATE_PAUSED) {

        watch->rescan_required = true;

        return;
    }

    if (!path ||
        !sb_watcher_path_within(
            watch->path,
            path
        )) {

        return;
    }

    if ((watch->flags &
         SB_WATCHER_IGNORE_OWN_EVENTS) &&
        (flags &
         kFSEventStreamEventFlagOwnEvent)) {

        ++sb_watcher.statistics.filtered_events;

        return;
    }

    int32_t type =
        sb_watcher_native_file_type(flags);

    if (flags &
        kFSEventStreamEventFlagMount) {

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_MOUNTED,
            SB_WATCHER_FILE_DIRECTORY,
            path,
            flags,
            event_id,
            0
        );
    }

    if (flags &
        kFSEventStreamEventFlagUnmount) {

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_UNMOUNTED,
            SB_WATCHER_FILE_DIRECTORY,
            path,
            flags,
            event_id,
            0
        );
    }

    bool created =
        (flags &
         kFSEventStreamEventFlagItemCreated) != 0;

    bool removed =
        (flags &
         kFSEventStreamEventFlagItemRemoved) != 0;

    bool renamed =
        (flags &
         kFSEventStreamEventFlagItemRenamed) != 0;

    bool modified =
        (flags &
         kFSEventStreamEventFlagItemModified) != 0;

    bool attributes =
        (
            flags &
            (
                kFSEventStreamEventFlagItemInodeMetaMod |
                kFSEventStreamEventFlagItemFinderInfoMod |
                kFSEventStreamEventFlagItemChangeOwner |
                kFSEventStreamEventFlagItemXattrMod
            )
        ) != 0;

    /*
     * FSEvents may coalesce multiple operations.
     * Do not assume that combined flags preserve order.
     */

    if (created && removed) {
        struct stat information;

        bool exists =
            lstat(path, &information) == 0;

        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            exists
                ? SB_WATCHER_EVENT_REPLACED
                : SB_WATCHER_EVENT_DELETED,
            type,
            path,
            flags,
            event_id,
            0
        );
    } else {
        if (created) {
            sb_watcher_emit_locked(
                watch,
                SB_WATCHER_EVENT_CREATED,
                type,
                path,
                flags,
                event_id,
                0
            );
        }

        if (removed) {
            sb_watcher_emit_locked(
                watch,
                SB_WATCHER_EVENT_DELETED,
                type,
                path,
                flags,
                event_id,
                0
            );
        }
    }

    /*
     * FSEvents does not provide a reliable old/new rename pair.
     * The old_path field remains empty.
     */

    if (renamed) {
        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_RENAMED,
            type,
            path,
            flags,
            event_id,
            0
        );
    }

    if (modified && !removed) {
        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_MODIFIED,
            type,
            path,
            flags,
            event_id,
            0
        );
    }

    if (attributes && !removed) {
        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_ATTRIBUTES,
            type,
            path,
            flags,
            event_id,
            0
        );
    }

    if (strcmp(path, watch->path) == 0) {
        sb_watcher_check_root_locked(watch);
    }
}

/* ============================================================
 * FSEvents callback
 * ============================================================ */

static void
sb_watcher_fsevents_callback(
    ConstFSEventStreamRef stream,
    void *context,
    size_t event_count,
    void *event_paths,
    const FSEventStreamEventFlags flags[],
    const FSEventStreamEventId event_ids[]
)
{
    (void)stream;

    ShoebillDarwinWatch *watch = context;

    char **paths = event_paths;

    pthread_mutex_lock(&sb_watcher_mutex);

    if (!sb_watcher.initialized ||
        sb_watcher.shutting_down ||
        !watch ||
        !watch->occupied ||
        watch->state ==
            SB_WATCHER_STATE_STOPPING) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return;
    }

    ++sb_watcher.statistics.callbacks;

    for (size_t i = 0; i < event_count; ++i) {
        sb_watcher_process_fsevent_locked(
            watch,
            paths[i],
            flags[i],
            event_ids[i]
        );
    }

    pthread_mutex_unlock(&sb_watcher_mutex);
}

/* ============================================================
 * FSEvents stream creation
 * ============================================================ */

static FSEventStreamRef
sb_watcher_create_stream(
    ShoebillDarwinWatch *watch
)
{
    CFStringRef path =
        CFStringCreateWithFileSystemRepresentation(
            kCFAllocatorDefault,
            watch->path
        );

    if (!path) {
        return NULL;
    }

    const void *values[] = {path};

    CFArrayRef paths = CFArrayCreate(
        kCFAllocatorDefault,
        values,
        1,
        &kCFTypeArrayCallBacks
    );

    CFRelease(path);

    if (!paths) {
        return NULL;
    }

    FSEventStreamContext context = {
        .version = 0,
        .info = watch,
        .retain = NULL,
        .release = NULL,
        .copyDescription = NULL
    };

    FSEventStreamCreateFlags flags =
        kFSEventStreamCreateFlagFileEvents |
        kFSEventStreamCreateFlagWatchRoot |
        kFSEventStreamCreateFlagMarkSelf;

    if (watch->flags &
        SB_WATCHER_NO_DEFER) {

        flags |=
            kFSEventStreamCreateFlagNoDefer;
    }

    if (watch->flags &
        SB_WATCHER_IGNORE_OWN_EVENTS) {

        flags |=
            kFSEventStreamCreateFlagIgnoreSelf;
    }

    CFTimeInterval latency =
        (double)watch->latency_ms / 1000.0;

    FSEventStreamRef stream =
        FSEventStreamCreate(
            kCFAllocatorDefault,
            sb_watcher_fsevents_callback,
            &context,
            paths,
            kFSEventStreamEventIdSinceNow,
            latency,
            flags
        );

    CFRelease(paths);

    if (!stream) {
        return NULL;
    }

    FSEventStreamSetDispatchQueue(
        stream,
        sb_watcher.dispatch_queue
    );

    return stream;
}

/* ============================================================
 * kqueue initialization
 * ============================================================ */

static int32_t
sb_watcher_open_kqueue(
    ShoebillDarwinWatch *watch
)
{
    int descriptor = open(
        watch->path,
        O_EVTONLY | O_CLOEXEC
    );

    if (descriptor < 0) {
        return sb_watcher_native_error(errno);
    }

    int queue = kqueue();

    if (queue < 0) {
        int error = errno;

        close(descriptor);

        return sb_watcher_native_error(error);
    }

    if (fcntl(queue, F_SETFD, FD_CLOEXEC) < 0) {
        int error = errno;

        close(queue);
        close(descriptor);

        return sb_watcher_native_error(error);
    }

    struct kevent change;

    EV_SET(
        &change,
        descriptor,
        EVFILT_VNODE,
        EV_ADD | EV_ENABLE | EV_CLEAR,
        NOTE_WRITE |
        NOTE_DELETE |
        NOTE_EXTEND |
        NOTE_ATTRIB |
        NOTE_LINK |
        NOTE_RENAME |
        NOTE_REVOKE,
        0,
        NULL
    );

    if (kevent(
            queue,
            &change,
            1,
            NULL,
            0,
            NULL
        ) < 0) {

        int error = errno;

        close(queue);
        close(descriptor);

        return sb_watcher_native_error(error);
    }

    watch->descriptor = descriptor;
    watch->kqueue_descriptor = queue;

    return SB_WATCHER_OK;
}

static void
sb_watcher_close_kqueue(
    ShoebillDarwinWatch *watch
)
{
    if (watch->kqueue_descriptor >= 0) {
        close(watch->kqueue_descriptor);

        watch->kqueue_descriptor = -1;
    }

    if (watch->descriptor >= 0) {
        close(watch->descriptor);

        watch->descriptor = -1;
    }
}

/* ============================================================
 * kqueue event processing
 * ============================================================ */

static void
sb_watcher_process_kqueue_locked(
    ShoebillDarwinWatch *watch,
    const struct kevent *event
)
{
    ++sb_watcher.statistics.native_events;
    ++sb_watcher.statistics.kqueue_events;

    uint32_t flags = event->fflags;

    if (event->flags & EV_ERROR) {
        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_ERROR,
            SB_WATCHER_FILE_UNKNOWN,
            watch->path,
            flags,
            0,
            (int32_t)event->data
        );

        return;
    }

    if (watch->state ==
        SB_WATCHER_STATE_PAUSED) {

        watch->rescan_required = true;

        return;
    }

    int32_t type =
        watch->directory
            ? SB_WATCHER_FILE_DIRECTORY
            : SB_WATCHER_FILE_REGULAR;

    if (flags & NOTE_DELETE) {
        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_DELETED,
            type,
            watch->path,
            flags,
            0,
            0
        );
    }

    if (flags & NOTE_RENAME) {
        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_RENAMED,
            type,
            watch->path,
            flags,
            0,
            0
        );
    }

    if (flags & (NOTE_WRITE | NOTE_EXTEND)) {
        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_MODIFIED,
            type,
            watch->path,
            flags,
            0,
            0
        );
    }

    if (flags & (NOTE_ATTRIB | NOTE_LINK)) {
        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_ATTRIBUTES,
            type,
            watch->path,
            flags,
            0,
            0
        );
    }

    if (flags & NOTE_REVOKE) {
        watch->rescan_required = true;

        sb_watcher_emit_locked(
            watch,
            SB_WATCHER_EVENT_RESCAN,
            type,
            watch->path,
            flags,
            0,
            0
        );
    }

    sb_watcher_check_root_locked(watch);
}

/* ============================================================
 * kqueue polling
 * ============================================================ */

static int32_t
sb_watcher_poll_kqueue_locked(
    ShoebillDarwinWatch *watch
)
{
    if (watch->kqueue_descriptor < 0) {
        return 0;
    }

    struct timespec timeout = {
        .tv_sec = 0,
        .tv_nsec = 0
    };

    struct kevent events[32];

    int count = kevent(
        watch->kqueue_descriptor,
        NULL,
        0,
        events,
        32,
        &timeout
    );

    if (count < 0) {
        if (errno == EINTR) {
            return 0;
        }

        ++sb_watcher.statistics.failures;

        return sb_watcher_native_error(errno);
    }

    for (int i = 0; i < count; ++i) {
        sb_watcher_process_kqueue_locked(
            watch,
            &events[i]
        );
    }

    /*
     * Atomic editor saves can replace an inode.
     * Reopen the descriptor when the watched path
     * resolves to a different file.
     */

    struct stat information;

    if (lstat(watch->path, &information) == 0) {
        uint64_t device =
            (uint64_t)information.st_dev;

        uint64_t inode =
            (uint64_t)information.st_ino;

        if (device != watch->device ||
            inode != watch->inode) {

            sb_watcher_close_kqueue(watch);

            if (sb_watcher_open_kqueue(watch) ==
                SB_WATCHER_OK) {

                watch->device = device;
                watch->inode = inode;
                watch->rescan_required = true;

                sb_watcher_emit_locked(
                    watch,
                    SB_WATCHER_EVENT_REPLACED,
                    sb_watcher_file_type(
                        information.st_mode
                    ),
                    watch->path,
                    0,
                    0,
                    0
                );
            } else {
                watch->state =
                    SB_WATCHER_STATE_ERROR;

                watch->rescan_required = true;

                sb_watcher_emit_locked(
                    watch,
                    SB_WATCHER_EVENT_ERROR,
                    SB_WATCHER_FILE_UNKNOWN,
                    watch->path,
                    0,
                    0,
                    sb_watcher_last_errno
                );
            }
        }
    }

    sb_watcher_check_root_locked(watch);

    return count;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_darwin_watcher_init(void)
{
    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    pthread_mutex_lock(&sb_watcher_mutex);

    if (sb_watcher.initialized) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return SB_WATCHER_OK;
    }

    memset(
        &sb_watcher,
        0,
        sizeof(sb_watcher)
    );

    sb_watcher.events = calloc(
        SB_WATCHER_MAX_EVENTS,
        sizeof(ShoebillDarwinWatchQueueEntry)
    );

    if (!sb_watcher.events) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return sb_watcher_error(
            SB_WATCHER_NO_MEMORY,
            ENOMEM,
            "Unable to allocate event queue"
        );
    }

    sb_watcher.dispatch_queue =
        dispatch_queue_create(
            "org.vitte.shoebill.watcher",
            DISPATCH_QUEUE_SERIAL
        );

    if (!sb_watcher.dispatch_queue) {
        free(sb_watcher.events);

        sb_watcher.events = NULL;

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return SB_WATCHER_NO_MEMORY;
    }

    sb_watcher.initialized = true;

    pthread_mutex_unlock(
        &sb_watcher_mutex
    );

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );

    return sb_watcher_success();
}

bool
shoebill_darwin_watcher_initialized(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    bool initialized =
        sb_watcher.initialized &&
        !sb_watcher.shutting_down;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return initialized;
}

/* ============================================================
 * Watch creation
 * ============================================================ */

int32_t
shoebill_darwin_watcher_add_ex(
    const char *path,
    uint32_t flags,
    uint32_t event_mask,
    uint32_t latency_ms
)
{
    if (!path ||
        !path[0] ||
        (flags & ~UINT32_C(0xFF)) ||
        (event_mask & ~SB_WATCHER_MASK_ALL) ||
        latency_ms < SB_WATCHER_MIN_LATENCY_MS ||
        latency_ms > SB_WATCHER_MAX_LATENCY_MS) {

        return SB_WATCHER_INVALID;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_watcher_native_error(errno);
    }

    if (strlen(resolved) >=
        SB_WATCHER_MAX_PATH) {

        free(resolved);

        return SB_WATCHER_OVERFLOW;
    }

    struct stat information;

    if (stat(resolved, &information) != 0) {
        int error = errno;

        free(resolved);

        return sb_watcher_native_error(error);
    }

    if (!S_ISREG(information.st_mode) &&
        !S_ISDIR(information.st_mode)) {

        free(resolved);

        return SB_WATCHER_UNSUPPORTED;
    }

    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    pthread_mutex_lock(&sb_watcher_mutex);

    if (!sb_watcher.initialized ||
        sb_watcher.shutting_down) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        free(resolved);

        return SB_WATCHER_NOT_INITIALIZED;
    }

    ShoebillDarwinWatch *watch =
        sb_watcher_allocate_locked();

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        free(resolved);

        return SB_WATCHER_LIMIT;
    }

    sb_watcher_copy_path(
        watch->path,
        resolved
    );

    free(resolved);

    watch->flags = flags;
    watch->event_mask = event_mask;
    watch->latency_ms = latency_ms;

    watch->directory =
        S_ISDIR(information.st_mode);

    watch->root_exists = true;

    watch->device =
        (uint64_t)information.st_dev;

    watch->inode =
        (uint64_t)information.st_ino;

    watch->state =
        SB_WATCHER_STATE_ACTIVE;

    watch->backend =
        watch->directory
            ? SB_WATCHER_BACKEND_FSEVENTS
            : SB_WATCHER_BACKEND_KQUEUE;

    int32_t id = watch->id;
    int32_t status = SB_WATCHER_OK;

    if (watch->directory) {
        watch->stream =
            sb_watcher_create_stream(watch);

        if (!watch->stream) {
            status = SB_WATCHER_ERROR;
        } else if (
            !FSEventStreamStart(watch->stream)
        ) {
            status = SB_WATCHER_ERROR;
        }
    } else {
        status =
            sb_watcher_open_kqueue(watch);
    }

    if (status != SB_WATCHER_OK) {
        FSEventStreamRef stream =
            watch->stream;

        watch->stream = NULL;

        watch->state =
            SB_WATCHER_STATE_STOPPING;

        sb_watcher_close_kqueue(watch);

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        if (stream) {
            FSEventStreamInvalidate(stream);
            FSEventStreamRelease(stream);

            dispatch_sync_f(
                sb_watcher.dispatch_queue,
                NULL,
                sb_watcher_dispatch_barrier
            );
        }

        pthread_mutex_lock(
            &sb_watcher_mutex
        );

        memset(watch, 0, sizeof(*watch));

        ++sb_watcher.statistics.failures;

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return status;
    }

    ++sb_watcher.statistics.watches_created;

    pthread_mutex_unlock(&sb_watcher_mutex);

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );

    return id;
}

/* ============================================================
 * Dispatch queue barrier
 * ============================================================ */

static void
sb_watcher_dispatch_barrier(void *context)
{
    (void)context;
}

/* ============================================================
 * Convenience constructors
 * ============================================================ */

int32_t
shoebill_darwin_watcher_add(
    const char *path,
    bool recursive
)
{
    uint32_t flags =
        SB_WATCHER_DEFAULT_FLAGS;

    if (!recursive) {
        flags &= ~SB_WATCHER_RECURSIVE;
    }

    return shoebill_darwin_watcher_add_ex(
        path,
        flags,
        SB_WATCHER_MASK_ALL,
        SB_WATCHER_DEFAULT_LATENCY_MS
    );
}

int32_t
shoebill_darwin_watcher_watch_file(
    const char *path
)
{
    struct stat information;

    if (!path ||
        stat(path, &information) != 0 ||
        !S_ISREG(information.st_mode)) {

        return SB_WATCHER_INVALID;
    }

    return shoebill_darwin_watcher_add_ex(
        path,
        SB_WATCHER_INCLUDE_HIDDEN,
        SB_WATCHER_MASK_ALL,
        SB_WATCHER_DEFAULT_LATENCY_MS
    );
}

int32_t
shoebill_darwin_watcher_watch_directory(
    const char *path,
    bool recursive
)
{
    struct stat information;

    if (!path ||
        stat(path, &information) != 0 ||
        !S_ISDIR(information.st_mode)) {

        return SB_WATCHER_INVALID;
    }

    return shoebill_darwin_watcher_add(
        path,
        recursive
    );
}

int32_t
shoebill_darwin_watcher_watch_project(
    const char *path
)
{
    return shoebill_darwin_watcher_watch_directory(
        path,
        true
    );
}

/* ============================================================
 * Watch removal
 * ============================================================ */

static int32_t
sb_watcher_remove_internal(int32_t id)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    watch->state =
        SB_WATCHER_STATE_STOPPING;

    FSEventStreamRef stream =
        watch->stream;

    watch->stream = NULL;

    sb_watcher_close_kqueue(watch);

    pthread_mutex_unlock(&sb_watcher_mutex);

    /*
     * Do not hold the state mutex while waiting
     * for the callback queue to finish.
     */

    if (stream) {
        FSEventStreamStop(stream);
        FSEventStreamInvalidate(stream);
        FSEventStreamRelease(stream);

        dispatch_sync_f(
            sb_watcher.dispatch_queue,
            NULL,
            sb_watcher_dispatch_barrier
        );
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    memset(watch, 0, sizeof(*watch));

    ++sb_watcher.statistics.watches_removed;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

int32_t
shoebill_darwin_watcher_remove(int32_t id)
{
    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    int32_t status =
        sb_watcher_remove_internal(id);

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );

    return status;
}

static int32_t
sb_watcher_remove_all_internal(void)
{
    int32_t identifiers[
        SB_WATCHER_MAX_WATCHES
    ];

    uint32_t count = 0;

    pthread_mutex_lock(&sb_watcher_mutex);

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied) {
            identifiers[count++] =
                sb_watcher.watches[i].id;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    int32_t removed = 0;

    for (uint32_t i = 0; i < count; ++i) {
        if (sb_watcher_remove_internal(
                identifiers[i]
            ) == SB_WATCHER_OK) {

            ++removed;
        }
    }

    return removed;
}

int32_t
shoebill_darwin_watcher_remove_all(void)
{
    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    int32_t count =
        sb_watcher_remove_all_internal();

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );

    return count;
}

/* ============================================================
 * Shutdown
 * ============================================================ */

void
shoebill_darwin_watcher_shutdown(void)
{
    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    pthread_mutex_lock(&sb_watcher_mutex);

    if (!sb_watcher.initialized) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return;
    }

    sb_watcher.shutting_down = true;

    pthread_mutex_unlock(&sb_watcher_mutex);

    sb_watcher_remove_all_internal();

    dispatch_sync_f(
        sb_watcher.dispatch_queue,
        NULL,
        sb_watcher_dispatch_barrier
    );

    pthread_mutex_lock(&sb_watcher_mutex);

    free(sb_watcher.events);

    sb_watcher.events = NULL;

    if (sb_watcher.dispatch_queue) {
        dispatch_release(
            sb_watcher.dispatch_queue
        );

        sb_watcher.dispatch_queue = NULL;
    }

    memset(
        &sb_watcher,
        0,
        sizeof(sb_watcher)
    );

    pthread_mutex_unlock(&sb_watcher_mutex);

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );
}

/* ============================================================
 * Pause and resume
 * ============================================================ */

int32_t
shoebill_darwin_watcher_pause(int32_t id)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch ||
        watch->state ==
            SB_WATCHER_STATE_STOPPING) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    watch->state =
        SB_WATCHER_STATE_PAUSED;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

int32_t
shoebill_darwin_watcher_resume(int32_t id)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch ||
        watch->state ==
            SB_WATCHER_STATE_STOPPING) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    if (watch->state !=
        SB_WATCHER_STATE_PAUSED) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_OK;
    }

    watch->state =
        watch->root_exists
            ? SB_WATCHER_STATE_ACTIVE
            : SB_WATCHER_STATE_MISSING;

    watch->rescan_required = true;

    sb_watcher_emit_locked(
        watch,
        SB_WATCHER_EVENT_RESCAN,
        watch->directory
            ? SB_WATCHER_FILE_DIRECTORY
            : SB_WATCHER_FILE_REGULAR,
        watch->path,
        0,
        0,
        0
    );

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

int32_t
shoebill_darwin_watcher_pause_all(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    int32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->state ==
                SB_WATCHER_STATE_ACTIVE) {

            watch->state =
                SB_WATCHER_STATE_PAUSED;

            ++count;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

int32_t
shoebill_darwin_watcher_resume_all(void)
{
    int32_t identifiers[
        SB_WATCHER_MAX_WATCHES
    ];

    uint32_t count = 0;

    pthread_mutex_lock(&sb_watcher_mutex);

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->state ==
                SB_WATCHER_STATE_PAUSED) {

            identifiers[count++] =
                watch->id;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    int32_t resumed = 0;

    for (uint32_t i = 0; i < count; ++i) {
        if (shoebill_darwin_watcher_resume(
                identifiers[i]
            ) == SB_WATCHER_OK) {

            ++resumed;
        }
    }

    return resumed;
}

/* ============================================================
 * Configuration
 * ============================================================ */

int32_t
shoebill_darwin_watcher_set_event_mask(
    int32_t id,
    uint32_t mask
)
{
    if (mask & ~SB_WATCHER_MASK_ALL) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    watch->event_mask = mask;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

int32_t
shoebill_darwin_watcher_set_flags(
    int32_t id,
    uint32_t flags
)
{
    if (flags & ~UINT32_C(0xFF)) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    uint32_t stream_flags =
        SB_WATCHER_IGNORE_OWN_EVENTS |
        SB_WATCHER_NO_DEFER;

    if ((watch->flags ^ flags) &
        stream_flags) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_UNSUPPORTED;
    }

    watch->flags = flags;
    watch->rescan_required = true;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

/* ============================================================
 * Polling
 * ============================================================ */

int32_t
shoebill_darwin_watcher_poll(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    if (!sb_watcher.initialized ||
        sb_watcher.shutting_down) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_INITIALIZED;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied ||
            watch->state ==
                SB_WATCHER_STATE_STOPPING) {

            continue;
        }

        if (watch->backend ==
            SB_WATCHER_BACKEND_KQUEUE) {

            sb_watcher_poll_kqueue_locked(
                watch
            );
        }

        sb_watcher_check_root_locked(watch);
    }

    sb_watcher_flush_overflow_locked();

    int32_t count =
        (int32_t)sb_watcher.queue_count;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

int32_t
shoebill_darwin_watcher_poll_watch(
    int32_t id
)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch ||
        watch->state ==
            SB_WATCHER_STATE_STOPPING) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    int32_t count = 0;

    if (watch->backend ==
        SB_WATCHER_BACKEND_KQUEUE) {

        count =
            sb_watcher_poll_kqueue_locked(
                watch
            );
    }

    sb_watcher_check_root_locked(watch);

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

/* ============================================================
 * Flush FSEvents
 * ============================================================ */

int32_t
shoebill_darwin_watcher_flush(int32_t id)
{
    pthread_mutex_lock(
        &sb_watcher_lifecycle_mutex
    );

    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        pthread_mutex_unlock(
            &sb_watcher_lifecycle_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    FSEventStreamRef stream =
        watch->stream;

    pthread_mutex_unlock(&sb_watcher_mutex);

    if (stream) {
        FSEventStreamFlushSync(stream);
    }

    pthread_mutex_unlock(
        &sb_watcher_lifecycle_mutex
    );

    return SB_WATCHER_OK;
}

/* ============================================================
 * Event queue API
 * ============================================================ */

uint32_t
shoebill_darwin_watcher_pending_events(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    uint32_t count =
        sb_watcher.queue_count;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

bool
shoebill_darwin_watcher_has_events(void)
{
    return
        shoebill_darwin_watcher_pending_events()
        > 0;
}

bool
shoebill_darwin_watcher_overflowed(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    bool overflow =
        sb_watcher.overflow_pending;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return overflow;
}

int32_t
shoebill_darwin_watcher_next_event_ex(
    ShoebillDarwinWatchEvent *event,
    ShoebillDarwinWatchMetadata *metadata
)
{
    if (!event) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    sb_watcher_flush_overflow_locked();

    if (sb_watcher.queue_count == 0) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return 0;
    }

    ShoebillDarwinWatchQueueEntry *entry =
        &sb_watcher.events[
            sb_watcher.queue_head
        ];

    *event = entry->event;

    if (metadata) {
        *metadata = entry->metadata;
    }

    sb_watcher.queue_head =
        (sb_watcher.queue_head + 1) %
        SB_WATCHER_MAX_EVENTS;

    --sb_watcher.queue_count;

    ++sb_watcher.statistics.delivered_events;

    sb_watcher_flush_overflow_locked();

    pthread_mutex_unlock(&sb_watcher_mutex);

    return 1;
}

int32_t
shoebill_darwin_watcher_next_event(
    ShoebillDarwinWatchEvent *event
)
{
    return shoebill_darwin_watcher_next_event_ex(
        event,
        NULL
    );
}

int32_t
shoebill_darwin_watcher_peek_event(
    ShoebillDarwinWatchEvent *event
)
{
    if (!event) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    if (sb_watcher.queue_count == 0) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return 0;
    }

    *event =
        sb_watcher.events[
            sb_watcher.queue_head
        ].event;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return 1;
}

int32_t
shoebill_darwin_watcher_read_events(
    ShoebillDarwinWatchEvent *events,
    uint32_t capacity
)
{
    if (!events || capacity == 0) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    uint32_t count =
        sb_watcher.queue_count < capacity
            ? sb_watcher.queue_count
            : capacity;

    for (uint32_t i = 0; i < count; ++i) {
        events[i] =
            sb_watcher.events[
                sb_watcher.queue_head
            ].event;

        sb_watcher.queue_head =
            (sb_watcher.queue_head + 1) %
            SB_WATCHER_MAX_EVENTS;
    }

    sb_watcher.queue_count -= count;

    sb_watcher.statistics.delivered_events +=
        count;

    sb_watcher_flush_overflow_locked();

    pthread_mutex_unlock(&sb_watcher_mutex);

    return (int32_t)count;
}

void
shoebill_darwin_watcher_clear_events(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    if (sb_watcher.queue_count > 0) {
        sb_watcher.statistics.dropped_events +=
            sb_watcher.queue_count;

        sb_watcher_mark_overflow_locked();
    }

    sb_watcher.queue_head = 0;
    sb_watcher.queue_tail = 0;
    sb_watcher.queue_count = 0;

    pthread_mutex_unlock(&sb_watcher_mutex);
}

/* ============================================================
 * Scalar ABI for Vitte
 *
 * Avoids passing C structures directly across the FFI.
 * ============================================================ */

int32_t
shoebill_darwin_watcher_next_event_fields(
    int32_t *watch_id,
    int32_t *event_type,
    int32_t *file_type,
    uint64_t *sequence,
    int64_t *timestamp_ns,
    uint64_t *size,
    uint8_t *path,
    uint32_t path_capacity,
    uint8_t *old_path,
    uint32_t old_path_capacity
)
{
    if (!watch_id ||
        !event_type ||
        !file_type ||
        !sequence ||
        !timestamp_ns ||
        !size ||
        !path ||
        !old_path ||
        path_capacity == 0 ||
        old_path_capacity == 0) {

        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    if (sb_watcher.queue_count == 0) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return 0;
    }

    ShoebillDarwinWatchEvent *event =
        &sb_watcher.events[
            sb_watcher.queue_head
        ].event;

    size_t length =
        strlen(event->path);

    size_t old_length =
        strlen(event->old_path);

    if (length >= path_capacity ||
        old_length >= old_path_capacity) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_BUFFER_SMALL;
    }

    *watch_id = event->watch_id;
    *event_type = event->event_type;
    *file_type = event->file_type;
    *sequence = event->sequence;
    *timestamp_ns = event->timestamp_ns;
    *size = event->size;

    memcpy(
        path,
        event->path,
        length + 1
    );

    memcpy(
        old_path,
        event->old_path,
        old_length + 1
    );

    sb_watcher.queue_head =
        (sb_watcher.queue_head + 1) %
        SB_WATCHER_MAX_EVENTS;

    --sb_watcher.queue_count;

    ++sb_watcher.statistics.delivered_events;

    sb_watcher_flush_overflow_locked();

    pthread_mutex_unlock(&sb_watcher_mutex);

    return 1;
}

/* ============================================================
 * Watch information
 * ============================================================ */

int32_t
shoebill_darwin_watcher_information(
    int32_t id,
    ShoebillDarwinWatchInformation *output
)
{
    if (!output) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    memset(output, 0, sizeof(*output));

    output->id = watch->id;
    output->state = watch->state;
    output->backend = watch->backend;

    output->flags = watch->flags;
    output->event_mask = watch->event_mask;
    output->latency_ms = watch->latency_ms;

    output->event_count = watch->event_count;
    output->dropped_events = watch->dropped_events;
    output->last_event_id = watch->last_event_id;

    output->created_ns = watch->created_ns;
    output->last_event_ns = watch->last_event_ns;

    output->recursive =
        (watch->flags &
         SB_WATCHER_RECURSIVE) != 0;

    output->directory = watch->directory;
    output->root_exists = watch->root_exists;

    output->rescan_required =
        watch->rescan_required;

    sb_watcher_copy_path(
        output->path,
        watch->path
    );

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

bool
shoebill_darwin_watcher_exists(int32_t id)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    bool exists =
        sb_watcher_find_locked(id) != NULL;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return exists;
}

int32_t
shoebill_darwin_watcher_state(int32_t id)
{
    ShoebillDarwinWatchInformation information;

    if (shoebill_darwin_watcher_information(
            id,
            &information
        ) != SB_WATCHER_OK) {

        return SB_WATCHER_STATE_FREE;
    }

    return information.state;
}

bool
shoebill_darwin_watcher_active(int32_t id)
{
    return
        shoebill_darwin_watcher_state(id) ==
        SB_WATCHER_STATE_ACTIVE;
}

bool
shoebill_darwin_watcher_paused(int32_t id)
{
    return
        shoebill_darwin_watcher_state(id) ==
        SB_WATCHER_STATE_PAUSED;
}

bool
shoebill_darwin_watcher_root_exists(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    return
        shoebill_darwin_watcher_information(
            id,
            &information
        ) == SB_WATCHER_OK &&
        information.root_exists;
}

bool
shoebill_darwin_watcher_recursive(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    return
        shoebill_darwin_watcher_information(
            id,
            &information
        ) == SB_WATCHER_OK &&
        information.recursive;
}

int32_t
shoebill_darwin_watcher_watch_backend(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    if (shoebill_darwin_watcher_information(
            id,
            &information
        ) != SB_WATCHER_OK) {

        return SB_WATCHER_BACKEND_NONE;
    }

    return information.backend;
}

int64_t
shoebill_darwin_watcher_copy_path(
    int32_t id,
    uint8_t *destination,
    uint64_t capacity
)
{
    ShoebillDarwinWatchInformation information;

    int32_t status =
        shoebill_darwin_watcher_information(
            id,
            &information
        );

    if (status != SB_WATCHER_OK) {
        return status;
    }

    return sb_watcher_copy_string(
        information.path,
        destination,
        capacity
    );
}

int32_t
shoebill_darwin_watcher_find_path(
    const char *path
)
{
    if (!path) {
        return SB_WATCHER_INVALID;
    }

    char *resolved = realpath(path, NULL);

    const char *target =
        resolved ? resolved : path;

    int32_t result =
        SB_WATCHER_NOT_FOUND;

    pthread_mutex_lock(&sb_watcher_mutex);

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            strcmp(watch->path, target) == 0) {

            result = watch->id;

            break;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    free(resolved);

    return result;
}

/* ============================================================
 * Resynchronization
 * ============================================================ */

bool
shoebill_darwin_watcher_rescan_required(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    return
        shoebill_darwin_watcher_information(
            id,
            &information
        ) == SB_WATCHER_OK &&
        information.rescan_required;
}

int32_t
shoebill_darwin_watcher_request_rescan(
    int32_t id
)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    watch->rescan_required = true;

    sb_watcher_emit_locked(
        watch,
        SB_WATCHER_EVENT_RESCAN,
        watch->directory
            ? SB_WATCHER_FILE_DIRECTORY
            : SB_WATCHER_FILE_REGULAR,
        watch->path,
        0,
        0,
        0
    );

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

/*
 * Acknowledge only after the Vitte workspace layer
 * has rebuilt its filesystem index.
 */

int32_t
shoebill_darwin_watcher_acknowledge_rescan(
    int32_t id,
    uint64_t expected_event_count
)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    ShoebillDarwinWatch *watch =
        sb_watcher_find_locked(id);

    if (!watch) {
        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_NOT_FOUND;
    }

    if (watch->event_count !=
            expected_event_count ||
        sb_watcher.overflow_pending) {

        pthread_mutex_unlock(
            &sb_watcher_mutex
        );

        return SB_WATCHER_BUSY;
    }

    watch->rescan_required = false;

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

/* ============================================================
 * Watch counters
 * ============================================================ */

uint32_t
shoebill_darwin_watcher_count(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied) {
            ++count;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

uint32_t
shoebill_darwin_watcher_active_count(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied &&
            sb_watcher.watches[i].state ==
                SB_WATCHER_STATE_ACTIVE) {

            ++count;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    return count;
}

uint64_t
shoebill_darwin_watcher_event_count(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    if (shoebill_darwin_watcher_information(
            id,
            &information
        ) != SB_WATCHER_OK) {

        return 0;
    }

    return information.event_count;
}

uint64_t
shoebill_darwin_watcher_last_event_id(
    int32_t id
)
{
    ShoebillDarwinWatchInformation information;

    if (shoebill_darwin_watcher_information(
            id,
            &information
        ) != SB_WATCHER_OK) {

        return 0;
    }

    return information.last_event_id;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_darwin_watcher_statistics(
    ShoebillDarwinWatchStatistics *output
)
{
    if (!output) {
        return SB_WATCHER_INVALID;
    }

    pthread_mutex_lock(&sb_watcher_mutex);

    *output = sb_watcher.statistics;

    output->pending_events =
        sb_watcher.queue_count;

    output->active_watches = 0;
    output->paused_watches = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillDarwinWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied) {
            continue;
        }

        if (watch->state ==
            SB_WATCHER_STATE_ACTIVE) {

            ++output->active_watches;
        }

        if (watch->state ==
            SB_WATCHER_STATE_PAUSED) {

            ++output->paused_watches;
        }
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    return SB_WATCHER_OK;
}

void
shoebill_darwin_watcher_reset_statistics(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    memset(
        &sb_watcher.statistics,
        0,
        sizeof(sb_watcher.statistics)
    );

    sb_watcher.statistics.queue_high_watermark =
        sb_watcher.queue_count;

    pthread_mutex_unlock(&sb_watcher_mutex);
}

uint64_t
shoebill_darwin_watcher_total_events(void)
{
    ShoebillDarwinWatchStatistics statistics;

    shoebill_darwin_watcher_statistics(
        &statistics
    );

    return statistics.native_events;
}

uint64_t
shoebill_darwin_watcher_dropped_events(void)
{
    ShoebillDarwinWatchStatistics statistics;

    shoebill_darwin_watcher_statistics(
        &statistics
    );

    return statistics.dropped_events;
}

uint64_t
shoebill_darwin_watcher_filtered_events(void)
{
    ShoebillDarwinWatchStatistics statistics;

    shoebill_darwin_watcher_statistics(
        &statistics
    );

    return statistics.filtered_events;
}

/* ============================================================
 * Event classification
 * ============================================================ */

bool
shoebill_darwin_watcher_event_is_content(
    int32_t event
)
{
    return
        event == SB_WATCHER_EVENT_CREATED ||
        event == SB_WATCHER_EVENT_MODIFIED ||
        event == SB_WATCHER_EVENT_REPLACED;
}

bool
shoebill_darwin_watcher_event_is_structural(
    int32_t event
)
{
    return
        event == SB_WATCHER_EVENT_CREATED ||
        event == SB_WATCHER_EVENT_DELETED ||
        event == SB_WATCHER_EVENT_RENAMED ||
        event == SB_WATCHER_EVENT_REPLACED ||
        event == SB_WATCHER_EVENT_ROOT_LOST ||
        event == SB_WATCHER_EVENT_ROOT_RESTORED;
}

bool
shoebill_darwin_watcher_event_needs_rescan(
    int32_t event
)
{
    return
        event == SB_WATCHER_EVENT_OVERFLOW ||
        event == SB_WATCHER_EVENT_RESCAN ||
        event == SB_WATCHER_EVENT_RENAMED ||
        event == SB_WATCHER_EVENT_REPLACED ||
        event == SB_WATCHER_EVENT_ROOT_LOST ||
        event == SB_WATCHER_EVENT_ROOT_RESTORED ||
        event == SB_WATCHER_EVENT_ERROR;
}

/* ============================================================
 * Event descriptions
 * ============================================================ */

const char *
shoebill_darwin_watcher_event_name(
    int32_t event
)
{
    switch (event) {
        case SB_WATCHER_EVENT_NONE:
            return "NONE";

        case SB_WATCHER_EVENT_CREATED:
            return "CREATED";

        case SB_WATCHER_EVENT_MODIFIED:
            return "MODIFIED";

        case SB_WATCHER_EVENT_DELETED:
            return "DELETED";

        case SB_WATCHER_EVENT_RENAMED:
            return "RENAMED";

        case SB_WATCHER_EVENT_ATTRIBUTES:
            return "ATTRIBUTES";

        case SB_WATCHER_EVENT_REPLACED:
            return "REPLACED";

        case SB_WATCHER_EVENT_OVERFLOW:
            return "OVERFLOW";

        case SB_WATCHER_EVENT_ERROR:
            return "ERROR";

        case SB_WATCHER_EVENT_ROOT_LOST:
            return "ROOT_LOST";

        case SB_WATCHER_EVENT_ROOT_RESTORED:
            return "ROOT_RESTORED";

        case SB_WATCHER_EVENT_RESCAN:
            return "RESCAN";

        case SB_WATCHER_EVENT_MOUNTED:
            return "MOUNTED";

        case SB_WATCHER_EVENT_UNMOUNTED:
            return "UNMOUNTED";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_darwin_watcher_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_WATCHER_STATE_FREE:
            return "FREE";

        case SB_WATCHER_STATE_ACTIVE:
            return "ACTIVE";

        case SB_WATCHER_STATE_PAUSED:
            return "PAUSED";

        case SB_WATCHER_STATE_MISSING:
            return "MISSING";

        case SB_WATCHER_STATE_ERROR:
            return "ERROR";

        case SB_WATCHER_STATE_STOPPING:
            return "STOPPING";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_darwin_watcher_file_type_name(
    int32_t type
)
{
    switch (type) {
        case SB_WATCHER_FILE_REGULAR:
            return "FILE";

        case SB_WATCHER_FILE_DIRECTORY:
            return "DIRECTORY";

        case SB_WATCHER_FILE_SYMLINK:
            return "SYMLINK";

        case SB_WATCHER_FILE_OTHER:
            return "OTHER";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_darwin_watcher_backend_name(
    int32_t backend
)
{
    switch (backend) {
        case SB_WATCHER_BACKEND_FSEVENTS:
            return "FSEvents";

        case SB_WATCHER_BACKEND_KQUEUE:
            return "kqueue";

        default:
            return "none";
    }
}

/* ============================================================
 * Platform capabilities
 * ============================================================ */

const char *
shoebill_darwin_watcher_backend(void)
{
    return "Darwin FSEvents/kqueue";
}

bool
shoebill_darwin_watcher_native_notifications(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_recursive(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_file_events(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_directory_events(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_rename_detection(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_rename_pairs(void)
{
    return false;
}

bool
shoebill_darwin_watcher_supports_attributes(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_mount_events(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_overflow_detection(void)
{
    return true;
}

bool
shoebill_darwin_watcher_supports_background_events(void)
{
    return true;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t
shoebill_darwin_watcher_abi_version(void)
{
    return SB_WATCHER_ABI_VERSION;
}

uint32_t
shoebill_darwin_watcher_max_watches(void)
{
    return SB_WATCHER_MAX_WATCHES;
}

uint32_t
shoebill_darwin_watcher_max_events(void)
{
    return SB_WATCHER_MAX_EVENTS;
}

uint32_t
shoebill_darwin_watcher_max_path(void)
{
    return SB_WATCHER_MAX_PATH;
}

uint64_t
shoebill_darwin_watcher_event_size(void)
{
    return sizeof(ShoebillDarwinWatchEvent);
}

uint64_t
shoebill_darwin_watcher_metadata_size(void)
{
    return sizeof(ShoebillDarwinWatchMetadata);
}

uint64_t
shoebill_darwin_watcher_information_size(void)
{
    return sizeof(ShoebillDarwinWatchInformation);
}

uint64_t
shoebill_darwin_watcher_statistics_size(void)
{
    return sizeof(ShoebillDarwinWatchStatistics);
}

uint64_t
shoebill_darwin_watcher_memory_usage(void)
{
    pthread_mutex_lock(&sb_watcher_mutex);

    uint64_t size =
        sizeof(sb_watcher);

    if (sb_watcher.events) {
        size +=
            SB_WATCHER_MAX_EVENTS *
            sizeof(ShoebillDarwinWatchQueueEntry);
    }

    pthread_mutex_unlock(&sb_watcher_mutex);

    return size;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_watcher_test_path_within(void)
{
    return
        sb_watcher_path_within(
            "/project",
            "/project/main.vit"
        ) &&
        sb_watcher_path_within(
            "/project",
            "/project"
        ) &&
        !sb_watcher_path_within(
            "/project",
            "/project-other/main.vit"
        );
}

static bool
sb_watcher_test_root_path(void)
{
    return
        sb_watcher_path_within(
            "/",
            "/Users"
        ) &&
        !sb_watcher_path_within(
            "/",
            "relative"
        );
}

static bool
sb_watcher_test_relative_path(void)
{
    const char *relative =
        sb_watcher_relative_path(
            "/project",
            "/project/src/main.vit"
        );

    return relative &&
           strcmp(
               relative,
               "src/main.vit"
           ) == 0;
}

static bool
sb_watcher_test_git_filter(void)
{
    return
        sb_watcher_has_component(
            "project/.git/config",
            ".git"
        ) &&
        !sb_watcher_has_component(
            "project/.github/workflows",
            ".git"
        );
}

static bool
sb_watcher_test_build_filter(void)
{
    return
        sb_watcher_has_component(
            "src/build/main.o",
            "build"
        ) &&
        !sb_watcher_has_component(
            "src/builder/main.vit",
            "build"
        );
}

static bool
sb_watcher_test_hidden_filter(void)
{
    return
        sb_watcher_hidden_path(
            "src/.hidden/file"
        ) &&
        !sb_watcher_hidden_path(
            "src/main.vit"
        );
}

static bool
sb_watcher_test_temporary_filter(void)
{
    return
        sb_watcher_temporary_path(
            "main.vit.swp"
        ) &&
        sb_watcher_temporary_path(
            "main.vit~"
        ) &&
        sb_watcher_temporary_path(
            ".DS_Store"
        ) &&
        !sb_watcher_temporary_path(
            "main.vit"
        );
}

static bool
sb_watcher_test_suffix(void)
{
    return
        sb_watcher_suffix(
            "main.vit",
            ".vit"
        ) &&
        !sb_watcher_suffix(
            "main.vitl",
            ".vit"
        );
}

static bool
sb_watcher_test_event_mask(void)
{
    return
        sb_watcher_event_mask(
            SB_WATCHER_EVENT_CREATED
        ) == SB_WATCHER_MASK_CREATED &&
        sb_watcher_event_mask(
            SB_WATCHER_EVENT_DELETED
        ) == SB_WATCHER_MASK_DELETED;
}

static bool
sb_watcher_test_event_name(void)
{
    return strcmp(
        shoebill_darwin_watcher_event_name(
            SB_WATCHER_EVENT_MODIFIED
        ),
        "MODIFIED"
    ) == 0;
}

static bool
sb_watcher_test_state_name(void)
{
    return strcmp(
        shoebill_darwin_watcher_state_name(
            SB_WATCHER_STATE_ACTIVE
        ),
        "ACTIVE"
    ) == 0;
}

static bool
sb_watcher_test_content_event(void)
{
    return
        shoebill_darwin_watcher_event_is_content(
            SB_WATCHER_EVENT_MODIFIED
        ) &&
        !shoebill_darwin_watcher_event_is_content(
            SB_WATCHER_EVENT_DELETED
        );
}

static bool
sb_watcher_test_structural_event(void)
{
    return
        shoebill_darwin_watcher_event_is_structural(
            SB_WATCHER_EVENT_RENAMED
        ) &&
        !shoebill_darwin_watcher_event_is_structural(
            SB_WATCHER_EVENT_MODIFIED
        );
}

static bool
sb_watcher_test_rescan_event(void)
{
    return
        shoebill_darwin_watcher_event_needs_rescan(
            SB_WATCHER_EVENT_OVERFLOW
        ) &&
        !shoebill_darwin_watcher_event_needs_rescan(
            SB_WATCHER_EVENT_MODIFIED
        );
}

static bool
sb_watcher_test_copy_string(void)
{
    uint8_t buffer[32];

    return
        sb_watcher_copy_string(
            "Shoebill",
            buffer,
            sizeof(buffer)
        ) == 8 &&
        strcmp(
            (const char *)buffer,
            "Shoebill"
        ) == 0;
}

static bool
sb_watcher_test_buffer_small(void)
{
    uint8_t buffer[2];

    return
        sb_watcher_copy_string(
            "Shoebill",
            buffer,
            sizeof(buffer)
        ) == SB_WATCHER_BUFFER_SMALL;
}

static bool
sb_watcher_test_size_query(void)
{
    return
        sb_watcher_copy_string(
            "Shoebill",
            NULL,
            0
        ) == 8;
}

static bool
sb_watcher_test_native_type(void)
{
    return
        sb_watcher_native_file_type(
            kFSEventStreamEventFlagItemIsFile
        ) == SB_WATCHER_FILE_REGULAR &&
        sb_watcher_native_file_type(
            kFSEventStreamEventFlagItemIsDir
        ) == SB_WATCHER_FILE_DIRECTORY;
}

static bool
sb_watcher_test_clock(void)
{
    return sb_watcher_now_ns() > 0;
}

static bool
sb_watcher_test_abi(void)
{
    return
        shoebill_darwin_watcher_abi_version() ==
        SB_WATCHER_ABI_VERSION;
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillDarwinWatcherTest;

static const ShoebillDarwinWatcherTest
sb_watcher_tests[] = {
    {"path_within", sb_watcher_test_path_within},
    {"root_path", sb_watcher_test_root_path},
    {"relative_path", sb_watcher_test_relative_path},
    {"git_filter", sb_watcher_test_git_filter},
    {"build_filter", sb_watcher_test_build_filter},
    {"hidden_filter", sb_watcher_test_hidden_filter},
    {"temporary_filter", sb_watcher_test_temporary_filter},
    {"suffix", sb_watcher_test_suffix},
    {"event_mask", sb_watcher_test_event_mask},
    {"event_name", sb_watcher_test_event_name},
    {"state_name", sb_watcher_test_state_name},
    {"content_event", sb_watcher_test_content_event},
    {"structural_event", sb_watcher_test_structural_event},
    {"rescan_event", sb_watcher_test_rescan_event},
    {"copy_string", sb_watcher_test_copy_string},
    {"buffer_small", sb_watcher_test_buffer_small},
    {"size_query", sb_watcher_test_size_query},
    {"native_type", sb_watcher_test_native_type},
    {"clock", sb_watcher_test_clock},
    {"abi", sb_watcher_test_abi}
};

uint32_t
shoebill_darwin_watcher_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_watcher_tests) /
        sizeof(sb_watcher_tests[0])
    );
}

int32_t
shoebill_darwin_watcher_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_darwin_watcher_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_watcher_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_darwin_watcher_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_darwin_watcher_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        bool passed =
            sb_watcher_tests[i].function();

        printf(
            "[%s] %s\n",
            passed ? "PASS" : "FAIL",
            sb_watcher_tests[i].name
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
 * Standalone integration test
 * ============================================================ */

#if defined(SHOEBILL_DARWIN_WATCHER_TEST_MAIN)

static volatile sig_atomic_t
    sb_watcher_test_running = 1;

static void
sb_watcher_test_signal(int signal_number)
{
    (void)signal_number;

    sb_watcher_test_running = 0;
}

int main(int argc, char **argv)
{
    printf("Shoebill Darwin Watcher\n");
    printf("=======================\n\n");

    int32_t failures =
        shoebill_darwin_watcher_self_test_verbose();

    if (failures != 0) {
        return EXIT_FAILURE;
    }

    if (argc < 2) {
        printf(
            "\nUsage: %s <directory-or-file>\n",
            argv[0]
        );

        return EXIT_SUCCESS;
    }

    if (shoebill_darwin_watcher_init() !=
        SB_WATCHER_OK) {

        fprintf(
            stderr,
            "Watcher initialization failed\n"
        );

        return EXIT_FAILURE;
    }

    int32_t id =
        shoebill_darwin_watcher_add(
            argv[1],
            true
        );

    if (id < 0) {
        fprintf(
            stderr,
            "Unable to watch: %s\n",
            argv[1]
        );

        shoebill_darwin_watcher_shutdown();

        return EXIT_FAILURE;
    }

    signal(SIGINT, sb_watcher_test_signal);
    signal(SIGTERM, sb_watcher_test_signal);

    printf(
        "\nWatching: %s\n",
        argv[1]
    );

    printf(
        "Backend: %s\n",
        shoebill_darwin_watcher_backend_name(
            shoebill_darwin_watcher_watch_backend(id)
        )
    );

    printf("Press Ctrl+C to stop.\n\n");

    while (sb_watcher_test_running) {
        shoebill_darwin_watcher_poll();

        ShoebillDarwinWatchEvent event;

        while (
            shoebill_darwin_watcher_next_event(
                &event
            ) > 0
        ) {
            printf(
                "[%llu] [%s] %s\n",
                (unsigned long long)
                    event.sequence,
                shoebill_darwin_watcher_event_name(
                    event.event_type
                ),
                event.path
            );

            fflush(stdout);
        }

        struct timespec delay = {
            .tv_sec = 0,
            .tv_nsec = 50000000
        };

        nanosleep(&delay, NULL);
    }

    shoebill_darwin_watcher_shutdown();

    return EXIT_SUCCESS;
}

#endif
