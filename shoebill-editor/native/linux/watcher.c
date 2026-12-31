// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Linux filesystem watcher
 *
 * File: native/linux/watcher.c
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
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <time.h>
#include <pthread.h>
#include <stdalign.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/inotify.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_WATCHER_ABI_VERSION 1

#define SB_MAX_WATCHES 256
#define SB_MAX_DIRECTORIES 32768
#define SB_MAX_EVENTS 8192
#define SB_MAX_RENAMES 1024

#define SB_MAX_PATH 4096
#define SB_MAX_DEPTH 64

#define SB_NATIVE_BUFFER_SIZE 65536
#define SB_EPOLL_BATCH_SIZE 32

#define SB_RENAME_TIMEOUT_NS INT64_C(250000000)
#define SB_RESTORE_INTERVAL_NS INT64_C(1000000000)

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_OK = 0,
    SB_ERROR = -1,
    SB_INVALID = -2,
    SB_NOT_FOUND = -3,
    SB_LIMIT = -4,
    SB_MEMORY = -5,
    SB_UNSUPPORTED = -6,
    SB_BUFFER_SMALL = -7,
    SB_OVERFLOW = -8,
    SB_PERMISSION = -9,
    SB_BUSY = -10,
    SB_INTERRUPTED = -11,
    SB_NOT_READY = -12
};

/* ============================================================
 * Event types
 * ============================================================ */

enum {
    SB_EVENT_NONE = 0,
    SB_EVENT_CREATED = 1,
    SB_EVENT_MODIFIED = 2,
    SB_EVENT_DELETED = 3,
    SB_EVENT_RENAMED = 4,
    SB_EVENT_ATTRIBUTES = 5,
    SB_EVENT_REPLACED = 6,
    SB_EVENT_OVERFLOW = 7,
    SB_EVENT_ERROR = 8,
    SB_EVENT_ROOT_LOST = 9,
    SB_EVENT_ROOT_RESTORED = 10,
    SB_EVENT_DIRECTORY_CHANGED = 11,
    SB_EVENT_REVOKED = 12,
    SB_EVENT_CLOSED_WRITE = 13,
    SB_EVENT_OPENED = 14,
    SB_EVENT_ACCESSED = 15,
    SB_EVENT_RESCAN = 16
};

/* ============================================================
 * Event masks
 * ============================================================ */

#define SB_MASK_CREATED       (UINT32_C(1) << 0)
#define SB_MASK_MODIFIED      (UINT32_C(1) << 1)
#define SB_MASK_DELETED       (UINT32_C(1) << 2)
#define SB_MASK_RENAMED       (UINT32_C(1) << 3)
#define SB_MASK_ATTRIBUTES    (UINT32_C(1) << 4)
#define SB_MASK_REPLACED      (UINT32_C(1) << 5)
#define SB_MASK_ROOT          (UINT32_C(1) << 6)
#define SB_MASK_DIRECTORY     (UINT32_C(1) << 7)
#define SB_MASK_REVOKED       (UINT32_C(1) << 8)
#define SB_MASK_CLOSED_WRITE  (UINT32_C(1) << 9)
#define SB_MASK_OPENED        (UINT32_C(1) << 10)
#define SB_MASK_ACCESSED      (UINT32_C(1) << 11)

#define SB_MASK_ALL UINT32_C(4095)

#define SB_MASK_DEFAULT \
    (SB_MASK_CREATED | \
     SB_MASK_MODIFIED | \
     SB_MASK_DELETED | \
     SB_MASK_RENAMED | \
     SB_MASK_ATTRIBUTES | \
     SB_MASK_REPLACED | \
     SB_MASK_ROOT | \
     SB_MASK_REVOKED)

/* ============================================================
 * Watch flags
 * ============================================================ */

#define SB_FLAG_RECURSIVE       (UINT32_C(1) << 0)
#define SB_FLAG_INCLUDE_HIDDEN  (UINT32_C(1) << 1)
#define SB_FLAG_INCLUDE_DIRS    (UINT32_C(1) << 2)
#define SB_FLAG_IGNORE_GIT      (UINT32_C(1) << 3)
#define SB_FLAG_IGNORE_BUILD    (UINT32_C(1) << 4)
#define SB_FLAG_IGNORE_TEMP     (UINT32_C(1) << 5)

#define SB_FLAG_DEFAULT \
    (SB_FLAG_RECURSIVE | \
     SB_FLAG_INCLUDE_DIRS | \
     SB_FLAG_IGNORE_GIT | \
     SB_FLAG_IGNORE_BUILD | \
     SB_FLAG_IGNORE_TEMP)

#define SB_FLAG_ALL UINT32_C(63)

/* ============================================================
 * File types
 * ============================================================ */

enum {
    SB_FILE_UNKNOWN = 0,
    SB_FILE_REGULAR = 1,
    SB_FILE_DIRECTORY = 2,
    SB_FILE_SYMLINK = 3,
    SB_FILE_OTHER = 4
};

/* ============================================================
 * Watch states
 * ============================================================ */

enum {
    SB_STATE_FREE = 0,
    SB_STATE_ACTIVE = 1,
    SB_STATE_PAUSED = 2,
    SB_STATE_MISSING = 3,
    SB_STATE_ERROR = 4
};

/* ============================================================
 * Backend types
 * ============================================================ */

enum {
    SB_BACKEND_NONE = 0,
    SB_BACKEND_INOTIFY = 1
};

/* ============================================================
 * Public event structure
 * ============================================================ */

typedef struct {
    int32_t watch_id;
    int32_t event_type;
    int32_t file_type;
    int32_t native_error;

    uint64_t sequence;
    int64_t timestamp_ns;
    uint64_t size;

    char path[SB_MAX_PATH];
    char old_path[SB_MAX_PATH];

} ShoebillLinuxWatchEvent;

/* ============================================================
 * Native event metadata
 * ============================================================ */

typedef struct {
    uint32_t native_mask;
    uint32_t rename_cookie;

    uint64_t device;
    uint64_t inode;

    bool metadata_available;
    bool recursive;
    bool rescan_required;

} ShoebillLinuxWatchMetadata;

/* ============================================================
 * Watch information
 * ============================================================ */

typedef struct {
    int32_t id;
    int32_t state;
    int32_t file_type;

    uint32_t flags;
    uint32_t event_mask;

    uint32_t directory_count;

    uint64_t event_count;
    uint64_t error_count;

    int64_t created_ns;
    int64_t last_event_ns;
    int64_t last_scan_ns;

    bool root_exists;
    bool rescan_required;

    char path[SB_MAX_PATH];

} ShoebillLinuxWatchInformation;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct {
    uint64_t watches_created;
    uint64_t watches_removed;

    uint64_t native_events;
    uint64_t emitted_events;
    uint64_t dropped_events;

    uint64_t created_events;
    uint64_t modified_events;
    uint64_t deleted_events;
    uint64_t renamed_events;
    uint64_t attribute_events;

    uint64_t overflow_events;
    uint64_t error_events;

    uint64_t scans;
    uint64_t failed_scans;

    uint64_t restored_roots;
    uint64_t lost_roots;

    uint64_t poll_calls;
    uint64_t wakeup_calls;

    uint32_t active_watches;
    uint32_t native_directories;
    uint32_t pending_events;
    uint32_t pending_renames;

    uint32_t peak_directories;
    uint32_t peak_events;

} ShoebillLinuxWatchStatistics;

/* ============================================================
 * Internal watch
 * ============================================================ */

typedef struct {
    bool used;
    bool root_exists;
    bool rescan_required;

    int32_t id;
    int32_t state;
    int32_t file_type;

    uint32_t flags;
    uint32_t event_mask;

    uint64_t device;
    uint64_t inode;

    uint64_t event_count;
    uint64_t error_count;

    int64_t created_ns;
    int64_t last_event_ns;
    int64_t last_scan_ns;
    int64_t next_restore_ns;

    char path[SB_MAX_PATH];

} SbWatch;

/* ============================================================
 * Native directory registration
 *
 * Multiple logical watches may share one inotify descriptor.
 * ============================================================ */

typedef struct {
    bool used;

    int32_t watch_id;
    int32_t descriptor;

    uint64_t device;
    uint64_t inode;

    char *path;

} SbDirectory;

/* ============================================================
 * Pending rename
 * ============================================================ */

typedef struct {
    bool used;

    int32_t watch_id;
    int32_t file_type;

    uint32_t cookie;
    uint32_t native_mask;

    int64_t timestamp_ns;

    char path[SB_MAX_PATH];

} SbRename;

/* ============================================================
 * Queue entry
 * ============================================================ */

typedef struct {
    ShoebillLinuxWatchEvent event;
    ShoebillLinuxWatchMetadata metadata;

} SbQueueEntry;

/* ============================================================
 * Global state
 * ============================================================ */

static pthread_mutex_t sb_mutex =
    PTHREAD_MUTEX_INITIALIZER;

static pthread_mutex_t sb_poll_mutex =
    PTHREAD_MUTEX_INITIALIZER;

static bool sb_initialized;
static bool sb_shutting_down;
static bool sb_overflow;

static int sb_inotify_fd = -1;
static int sb_epoll_fd = -1;
static int sb_wakeup_fd = -1;

static SbWatch sb_watches[SB_MAX_WATCHES];

static SbDirectory *sb_directories;
static SbRename *sb_renames;
static SbQueueEntry *sb_queue;

static uint32_t sb_queue_head;
static uint32_t sb_queue_count;

static uint32_t sb_directory_count;
static uint32_t sb_rename_count;

static int32_t sb_next_watch_id = 1;
static uint64_t sb_sequence;

static ShoebillLinuxWatchStatistics sb_statistics;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char sb_last_error[512];

/* ============================================================
 * Time
 * ============================================================ */

static int64_t sb_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &value
        ) != 0) {

        return 0;
    }

    return (int64_t)value.tv_sec *
        INT64_C(1000000000) +
        value.tv_nsec;
}

/* ============================================================
 * Errors
 * ============================================================ */

static int32_t sb_errno_status(int value)
{
    switch (value) {
        case 0:
            return SB_OK;

        case EINVAL:
            return SB_INVALID;

        case ENOENT:
        case ENOTDIR:
            return SB_NOT_FOUND;

        case ENOMEM:
            return SB_MEMORY;

        case EACCES:
        case EPERM:
            return SB_PERMISSION;

        case ENOSPC:
        case EMFILE:
        case ENFILE:
            return SB_LIMIT;

        case ENOSYS:
        case ENOTSUP:
            return SB_UNSUPPORTED;

        case ENAMETOOLONG:
        case EOVERFLOW:
            return SB_OVERFLOW;

        case EINTR:
            return SB_INTERRUPTED;

        case EBUSY:
            return SB_BUSY;

        default:
            return SB_ERROR;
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
    sb_last_status = SB_OK;
    sb_last_errno = 0;
    sb_last_error[0] = '\0';
}

/* ============================================================
 * Path utilities
 * ============================================================ */

static bool sb_copy_path(
    char *destination,
    const char *source
)
{
    if (!destination || !source) {
        return false;
    }

    size_t length = strlen(source);

    if (length >= SB_MAX_PATH) {
        return false;
    }

    memcpy(destination, source, length + 1);

    return true;
}

static bool sb_join_path(
    char *output,
    const char *parent,
    const char *name
)
{
    if (!output ||
        !parent ||
        !parent[0] ||
        !name) {

        return false;
    }

    size_t length = strlen(parent);

    int written = snprintf(
        output,
        SB_MAX_PATH,
        "%s%s%s",
        parent,
        parent[length - 1] == '/' ? "" : "/",
        name
    );

    return written >= 0 &&
        written < SB_MAX_PATH;
}

static bool sb_path_equal(
    const char *left,
    const char *right
)
{
    return left &&
        right &&
        strcmp(left, right) == 0;
}

static bool sb_path_inside(
    const char *path,
    const char *parent
)
{
    if (!path || !parent) {
        return false;
    }

    size_t length = strlen(parent);

    if (length == 0) {
        return false;
    }

    if (strcmp(path, parent) == 0) {
        return true;
    }

    if (strcmp(parent, "/") == 0) {
        return path[0] == '/';
    }

    return strncmp(
        path,
        parent,
        length
    ) == 0 &&
        path[length] == '/';
}

static bool sb_parent_path(
    const char *path,
    char *output
)
{
    if (!sb_copy_path(output, path)) {
        return false;
    }

    char *separator = strrchr(output, '/');

    if (!separator) {
        return false;
    }

    if (separator == output) {
        output[1] = '\0';
    } else {
        *separator = '\0';
    }

    return true;
}

static const char *sb_basename(const char *path)
{
    const char *separator = strrchr(path, '/');

    return separator
        ? separator + 1
        : path;
}

static bool sb_suffix(
    const char *value,
    const char *suffix
)
{
    size_t a = strlen(value);
    size_t b = strlen(suffix);

    return a >= b &&
        strcmp(value + a - b, suffix) == 0;
}

static int32_t sb_absolute_path(
    const char *input,
    char *output
)
{
    if (!input ||
        !input[0] ||
        strlen(input) >= SB_MAX_PATH) {

        return SB_INVALID;
    }

    /*
     * Preserve the final component so that a watched file
     * can disappear and subsequently be recreated.
     */

    char absolute[SB_MAX_PATH];

    if (input[0] == '/') {
        if (!sb_copy_path(absolute, input)) {
            return SB_OVERFLOW;
        }
    } else {
        char working_directory[SB_MAX_PATH];

        if (!getcwd(
                working_directory,
                sizeof(working_directory)
            )) {

            return sb_system_error("getcwd");
        }

        if (!sb_join_path(
                absolute,
                working_directory,
                input
            )) {

            return SB_OVERFLOW;
        }
    }

    size_t length = strlen(absolute);

    while (length > 1 &&
           absolute[length - 1] == '/') {

        absolute[--length] = '\0';
    }

    if (strcmp(absolute, "/") == 0) {
        return sb_copy_path(output, absolute)
            ? SB_OK
            : SB_OVERFLOW;
    }

    char parent[SB_MAX_PATH];

    if (!sb_parent_path(absolute, parent)) {
        return SB_INVALID;
    }

    const char *name = sb_basename(absolute);

    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {

        char *resolved = realpath(absolute, NULL);

        if (!resolved) {
            return sb_system_error("realpath");
        }

        bool copied = sb_copy_path(output, resolved);

        free(resolved);

        return copied ? SB_OK : SB_OVERFLOW;
    }

    char *resolved_parent = realpath(parent, NULL);

    if (!resolved_parent) {
        return sb_system_error("realpath");
    }

    bool joined = sb_join_path(
        output,
        resolved_parent,
        name
    );

    free(resolved_parent);

    return joined ? SB_OK : SB_OVERFLOW;
}

/* ============================================================
 * File metadata
 * ============================================================ */

static int32_t sb_file_type(mode_t mode)
{
    if (S_ISREG(mode)) {
        return SB_FILE_REGULAR;
    }

    if (S_ISDIR(mode)) {
        return SB_FILE_DIRECTORY;
    }

    if (S_ISLNK(mode)) {
        return SB_FILE_SYMLINK;
    }

    return SB_FILE_OTHER;
}

static bool sb_metadata(
    const char *path,
    int32_t *type,
    uint64_t *size,
    uint64_t *device,
    uint64_t *inode
)
{
    struct stat information;

    if (lstat(path, &information) != 0) {
        return false;
    }

    if (type) {
        *type = sb_file_type(information.st_mode);
    }

    if (size) {
        *size = information.st_size >= 0
            ? (uint64_t)information.st_size
            : 0;
    }

    if (device) {
        *device = (uint64_t)information.st_dev;
    }

    if (inode) {
        *inode = (uint64_t)information.st_ino;
    }

    return true;
}

/* ============================================================
 * Project filters
 * ============================================================ */

static bool sb_git_name(const char *name)
{
    return strcmp(name, ".git") == 0 ||
        strcmp(name, ".svn") == 0 ||
        strcmp(name, ".hg") == 0;
}

static bool sb_build_name(const char *name)
{
    return strcmp(name, "build") == 0 ||
        strcmp(name, "dist") == 0 ||
        strcmp(name, "target") == 0 ||
        strcmp(name, "node_modules") == 0 ||
        strcmp(name, "__pycache__") == 0 ||
        strcmp(name, ".cache") == 0 ||
        strcmp(name, ".build") == 0 ||
        strcmp(name, "CMakeFiles") == 0 ||
        strncmp(name, "cmake-build-", 12) == 0;
}

static bool sb_temporary_name(const char *name)
{
    return sb_suffix(name, "~") ||
        sb_suffix(name, ".tmp") ||
        sb_suffix(name, ".temp") ||
        sb_suffix(name, ".swp") ||
        sb_suffix(name, ".swo") ||
        sb_suffix(name, ".bak") ||
        sb_suffix(name, ".part") ||
        strcmp(name, ".DS_Store") == 0 ||
        strncmp(name, ".#", 2) == 0 ||
        strncmp(name, "._", 2) == 0;
}

static bool sb_ignore_name(
    const SbWatch *watch,
    const char *name
)
{
    if (!watch || !name || !name[0]) {
        return true;
    }

    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {

        return true;
    }

    if ((watch->flags & SB_FLAG_IGNORE_GIT) &&
        sb_git_name(name)) {

        return true;
    }

    if ((watch->flags & SB_FLAG_IGNORE_BUILD) &&
        sb_build_name(name)) {

        return true;
    }

    if ((watch->flags & SB_FLAG_IGNORE_TEMP) &&
        sb_temporary_name(name)) {

        return true;
    }

    if (!(watch->flags & SB_FLAG_INCLUDE_HIDDEN) &&
        name[0] == '.') {

        return true;
    }

    return false;
}

/* ============================================================
 * Watch lookup
 * ============================================================ */

static SbWatch *sb_find_watch(int32_t id)
{
    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used &&
            sb_watches[i].id == id) {

            return &sb_watches[i];
        }
    }

    return NULL;
}

static SbWatch *sb_allocate_watch(void)
{
    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (!sb_watches[i].used) {
            return &sb_watches[i];
        }
    }

    return NULL;
}

static int32_t sb_allocate_watch_id(void)
{
    for (size_t i = 0; i <= SB_MAX_WATCHES; ++i) {
        int32_t id = sb_next_watch_id;

        sb_next_watch_id =
            sb_next_watch_id == INT32_MAX
                ? 1
                : sb_next_watch_id + 1;

        if (!sb_find_watch(id)) {
            return id;
        }
    }

    return SB_LIMIT;
}

/* ============================================================
 * Event classification
 * ============================================================ */

static uint32_t sb_event_mask(int32_t type)
{
    switch (type) {
        case SB_EVENT_CREATED:
            return SB_MASK_CREATED;

        case SB_EVENT_MODIFIED:
            return SB_MASK_MODIFIED;

        case SB_EVENT_DELETED:
            return SB_MASK_DELETED;

        case SB_EVENT_RENAMED:
            return SB_MASK_RENAMED;

        case SB_EVENT_ATTRIBUTES:
            return SB_MASK_ATTRIBUTES;

        case SB_EVENT_REPLACED:
            return SB_MASK_REPLACED;

        case SB_EVENT_ROOT_LOST:
        case SB_EVENT_ROOT_RESTORED:
            return SB_MASK_ROOT;

        case SB_EVENT_DIRECTORY_CHANGED:
            return SB_MASK_DIRECTORY;

        case SB_EVENT_REVOKED:
            return SB_MASK_REVOKED;

        case SB_EVENT_CLOSED_WRITE:
            return SB_MASK_CLOSED_WRITE;

        case SB_EVENT_OPENED:
            return SB_MASK_OPENED;

        case SB_EVENT_ACCESSED:
            return SB_MASK_ACCESSED;

        default:
            return 0;
    }
}

static bool sb_critical_event(int32_t type)
{
    return type == SB_EVENT_OVERFLOW ||
        type == SB_EVENT_ERROR ||
        type == SB_EVENT_RESCAN;
}

/* ============================================================
 * Statistics
 * ============================================================ */

static void sb_count_event(int32_t type)
{
    ++sb_statistics.emitted_events;

    switch (type) {
        case SB_EVENT_CREATED:
            ++sb_statistics.created_events;
            break;

        case SB_EVENT_MODIFIED:
            ++sb_statistics.modified_events;
            break;

        case SB_EVENT_DELETED:
            ++sb_statistics.deleted_events;
            break;

        case SB_EVENT_RENAMED:
            ++sb_statistics.renamed_events;
            break;

        case SB_EVENT_ATTRIBUTES:
            ++sb_statistics.attribute_events;
            break;

        case SB_EVENT_OVERFLOW:
            ++sb_statistics.overflow_events;
            break;

        case SB_EVENT_ERROR:
            ++sb_statistics.error_events;
            break;

        case SB_EVENT_ROOT_LOST:
            ++sb_statistics.lost_roots;
            break;

        case SB_EVENT_ROOT_RESTORED:
            ++sb_statistics.restored_roots;
            break;

        default:
            break;
    }
}

/* ============================================================
 * Queue management
 * ============================================================ */

static void sb_mark_all_rescan(void)
{
    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used) {
            sb_watches[i].rescan_required = true;
        }
    }
}

static void sb_queue_overflow(void)
{
    sb_overflow = true;

    ++sb_statistics.dropped_events;

    sb_mark_all_rescan();
}

static bool sb_enqueue(
    const ShoebillLinuxWatchEvent *event,
    const ShoebillLinuxWatchMetadata *metadata
)
{
    if (sb_queue_count >= SB_MAX_EVENTS) {
        sb_queue_overflow();
        return false;
    }

    uint32_t index =
        (sb_queue_head + sb_queue_count) %
        SB_MAX_EVENTS;

    sb_queue[index].event = *event;
    sb_queue[index].metadata = *metadata;

    ++sb_queue_count;

    if (sb_queue_count >
        sb_statistics.peak_events) {

        sb_statistics.peak_events =
            sb_queue_count;
    }

    sb_count_event(event->event_type);

    return true;
}

static bool sb_dequeue(SbQueueEntry *output)
{
    if (!output || sb_queue_count == 0) {
        return false;
    }

    *output = sb_queue[sb_queue_head];

    sb_queue_head =
        (sb_queue_head + 1) % SB_MAX_EVENTS;

    --sb_queue_count;

    return true;
}

/* ============================================================
 * Event emission
 * ============================================================ */

static void sb_emit(
    SbWatch *watch,
    int32_t type,
    int32_t file_type,
    const char *path,
    const char *old_path,
    uint32_t native_mask,
    uint32_t cookie,
    int32_t native_error
)
{
    if (!watch || !watch->used) {
        return;
    }

    if (watch->state == SB_STATE_PAUSED) {
        watch->rescan_required = true;
        return;
    }

    uint32_t mask = sb_event_mask(type);

    if (!sb_critical_event(type) &&
        mask != 0 &&
        !(watch->event_mask & mask)) {

        return;
    }

    bool root_event =
        type == SB_EVENT_ROOT_LOST ||
        type == SB_EVENT_ROOT_RESTORED ||
        type == SB_EVENT_REVOKED;

    if (file_type == SB_FILE_DIRECTORY &&
        !(watch->flags & SB_FLAG_INCLUDE_DIRS) &&
        !root_event &&
        !sb_critical_event(type)) {

        return;
    }

    ShoebillLinuxWatchEvent event;
    ShoebillLinuxWatchMetadata metadata;

    memset(&event, 0, sizeof(event));
    memset(&metadata, 0, sizeof(metadata));

    event.watch_id = watch->id;
    event.event_type = type;
    event.file_type = file_type;
    event.native_error = native_error;

    event.sequence = ++sb_sequence;
    event.timestamp_ns = sb_now_ns();

    if (path && !sb_copy_path(event.path, path)) {
        sb_queue_overflow();
        return;
    }

    if (old_path &&
        !sb_copy_path(event.old_path, old_path)) {

        sb_queue_overflow();
        return;
    }

    metadata.native_mask = native_mask;
    metadata.rename_cookie = cookie;

    metadata.recursive =
        (watch->flags & SB_FLAG_RECURSIVE) != 0;

    metadata.rescan_required =
        watch->rescan_required;

    if (path &&
        type != SB_EVENT_DELETED &&
        type != SB_EVENT_ROOT_LOST) {

        metadata.metadata_available =
            sb_metadata(
                path,
                &event.file_type,
                &event.size,
                &metadata.device,
                &metadata.inode
            );
    }

    if (sb_enqueue(&event, &metadata)) {
        ++watch->event_count;

        watch->last_event_ns =
            event.timestamp_ns;
    }
}

static void sb_emit_error(
    SbWatch *watch,
    const char *path,
    int native_error
)
{
    ++watch->error_count;

    watch->rescan_required = true;

    sb_emit(
        watch,
        SB_EVENT_ERROR,
        SB_FILE_UNKNOWN,
        path,
        NULL,
        0,
        0,
        native_error
    );
}

/* ============================================================
 * Native inotify masks
 * ============================================================ */

static uint32_t sb_native_mask(void)
{
    return IN_CREATE |
        IN_DELETE |
        IN_MODIFY |
        IN_ATTRIB |
        IN_CLOSE_WRITE |
        IN_MOVED_FROM |
        IN_MOVED_TO |
        IN_DELETE_SELF |
        IN_MOVE_SELF |
        IN_UNMOUNT |
        IN_OPEN |
        IN_ACCESS |
        IN_ONLYDIR |
        IN_DONT_FOLLOW |
        IN_EXCL_UNLINK;
}

/* ============================================================
 * Native registration lookup
 * ============================================================ */

static SbDirectory *sb_find_directory(
    int32_t watch_id,
    const char *path
)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (directory->used &&
            directory->watch_id == watch_id &&
            sb_path_equal(directory->path, path)) {

            return directory;
        }
    }

    return NULL;
}

static SbDirectory *sb_allocate_directory(void)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        if (!sb_directories[i].used) {
            return &sb_directories[i];
        }
    }

    return NULL;
}

static bool sb_descriptor_referenced(
    int32_t descriptor
)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        if (sb_directories[i].used &&
            sb_directories[i].descriptor == descriptor) {

            return true;
        }
    }

    return false;
}

/* ============================================================
 * Native directory registration
 * ============================================================ */

static int32_t sb_register_directory(
    SbWatch *watch,
    const char *path
)
{
    if (sb_find_directory(watch->id, path)) {
        return SB_OK;
    }

    struct stat information;

    if (lstat(path, &information) != 0) {
        return sb_errno_status(errno);
    }

    if (!S_ISDIR(information.st_mode)) {
        return SB_INVALID;
    }

    SbDirectory *directory =
        sb_allocate_directory();

    if (!directory) {
        return SB_LIMIT;
    }

    char *copy = strdup(path);

    if (!copy) {
        return SB_MEMORY;
    }

    int descriptor = inotify_add_watch(
        sb_inotify_fd,
        path,
        sb_native_mask()
    );

    if (descriptor < 0) {
        int saved = errno;

        free(copy);

        return sb_errno_status(saved);
    }

    memset(directory, 0, sizeof(*directory));

    directory->used = true;
    directory->watch_id = watch->id;
    directory->descriptor = descriptor;

    directory->device =
        (uint64_t)information.st_dev;

    directory->inode =
        (uint64_t)information.st_ino;

    directory->path = copy;

    ++sb_directory_count;

    if (sb_directory_count >
        sb_statistics.peak_directories) {

        sb_statistics.peak_directories =
            sb_directory_count;
    }

    return SB_OK;
}

static void sb_unregister_directory(
    SbDirectory *directory,
    bool remove_native
)
{
    if (!directory || !directory->used) {
        return;
    }

    int32_t descriptor = directory->descriptor;

    free(directory->path);

    memset(directory, 0, sizeof(*directory));

    if (sb_directory_count > 0) {
        --sb_directory_count;
    }

    if (remove_native &&
        !sb_descriptor_referenced(descriptor)) {

        inotify_rm_watch(
            sb_inotify_fd,
            descriptor
        );
    }
}

static void sb_unregister_watch(int32_t watch_id)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        if (sb_directories[i].used &&
            sb_directories[i].watch_id == watch_id) {

            sb_unregister_directory(
                &sb_directories[i],
                true
            );
        }
    }
}

static void sb_unregister_subtree(
    int32_t watch_id,
    const char *path
)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (directory->used &&
            directory->watch_id == watch_id &&
            sb_path_inside(directory->path, path)) {

            sb_unregister_directory(
                directory,
                true
            );
        }
    }
}

/* ============================================================
 * Recursive registration
 * ============================================================ */

static int32_t sb_scan_directory(
    SbWatch *watch,
    const char *path,
    uint32_t depth
)
{
    if (depth > SB_MAX_DEPTH) {
        watch->rescan_required = true;
        return SB_LIMIT;
    }

    int32_t status = sb_register_directory(
        watch,
        path
    );

    if (status != SB_OK) {
        return status;
    }

    if (!(watch->flags & SB_FLAG_RECURSIVE)) {
        return SB_OK;
    }

    DIR *directory = opendir(path);

    if (!directory) {
        return sb_errno_status(errno);
    }

    int32_t result = SB_OK;

    for (;;) {
        errno = 0;

        struct dirent *entry = readdir(directory);

        if (!entry) {
            if (errno != 0 && result == SB_OK) {
                result = sb_errno_status(errno);
            }

            break;
        }

        if (sb_ignore_name(watch, entry->d_name)) {
            continue;
        }

        char child[SB_MAX_PATH];

        if (!sb_join_path(
                child,
                path,
                entry->d_name
            )) {

            result = SB_OVERFLOW;
            continue;
        }

        struct stat information;

        if (lstat(child, &information) != 0) {
            if (errno != ENOENT) {
                result = sb_errno_status(errno);
            }

            continue;
        }

        /*
         * Never recursively follow symbolic links.
         */

        if (!S_ISDIR(information.st_mode)) {
            continue;
        }

        status = sb_scan_directory(
            watch,
            child,
            depth + 1
        );

        if (status != SB_OK) {
            result = status;

            if (status == SB_LIMIT ||
                status == SB_MEMORY) {

                break;
            }
        }
    }

    closedir(directory);

    return result;
}

/* ============================================================
 * Root registration
 * ============================================================ */

static int32_t sb_register_root(SbWatch *watch)
{
    struct stat information;

    if (lstat(watch->path, &information) != 0) {
        watch->root_exists = false;

        return sb_errno_status(errno);
    }

    watch->root_exists = true;

    watch->file_type =
        sb_file_type(information.st_mode);

    watch->device =
        (uint64_t)information.st_dev;

    watch->inode =
        (uint64_t)information.st_ino;

    /*
     * Monitor the parent to detect atomic replacements
     * and restoration after root deletion.
     */

    if (strcmp(watch->path, "/") != 0) {
        char parent[SB_MAX_PATH];

        if (!sb_parent_path(watch->path, parent)) {
            return SB_INVALID;
        }

        int32_t status = sb_register_directory(
            watch,
            parent
        );

        if (status != SB_OK) {
            return status;
        }
    }

    if (watch->file_type == SB_FILE_DIRECTORY) {
        return sb_scan_directory(
            watch,
            watch->path,
            0
        );
    }

    return SB_OK;
}

/* ============================================================
 * Pending rename management
 * ============================================================ */

static SbRename *sb_find_rename(
    int32_t watch_id,
    uint32_t cookie
)
{
    if (cookie == 0) {
        return NULL;
    }

    for (size_t i = 0; i < SB_MAX_RENAMES; ++i) {
        SbRename *rename = &sb_renames[i];

        if (rename->used &&
            rename->watch_id == watch_id &&
            rename->cookie == cookie) {

            return rename;
        }
    }

    return NULL;
}

static void sb_remove_rename(SbRename *rename)
{
    if (!rename || !rename->used) {
        return;
    }

    memset(rename, 0, sizeof(*rename));

    if (sb_rename_count > 0) {
        --sb_rename_count;
    }
}

static void sb_clear_watch_renames(int32_t watch_id)
{
    for (size_t i = 0; i < SB_MAX_RENAMES; ++i) {
        if (sb_renames[i].used &&
            sb_renames[i].watch_id == watch_id) {

            sb_remove_rename(&sb_renames[i]);
        }
    }
}

static bool sb_store_rename(
    SbWatch *watch,
    uint32_t cookie,
    int32_t file_type,
    uint32_t native_mask,
    const char *path
)
{
    if (cookie == 0) {
        return false;
    }

    SbRename *rename = sb_find_rename(
        watch->id,
        cookie
    );

    if (!rename) {
        for (size_t i = 0; i < SB_MAX_RENAMES; ++i) {
            if (!sb_renames[i].used) {
                rename = &sb_renames[i];
                break;
            }
        }
    }

    if (!rename) {
        watch->rescan_required = true;
        return false;
    }

    bool existing = rename->used;

    memset(rename, 0, sizeof(*rename));

    if (!sb_copy_path(rename->path, path)) {
        if (existing && sb_rename_count > 0) {
            --sb_rename_count;
        }

        return false;
    }

    rename->used = true;
    rename->watch_id = watch->id;
    rename->cookie = cookie;
    rename->file_type = file_type;
    rename->native_mask = native_mask;
    rename->timestamp_ns = sb_now_ns();

    if (!existing) {
        ++sb_rename_count;
    }

    return true;
}

/* ============================================================
 * Update directory paths after rename
 * ============================================================ */

static void sb_rename_subtree(
    SbWatch *watch,
    const char *old_path,
    const char *new_path
)
{
    size_t old_length = strlen(old_path);

    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (!directory->used ||
            directory->watch_id != watch->id ||
            !sb_path_inside(
                directory->path,
                old_path
            )) {

            continue;
        }

        const char *suffix =
            directory->path + old_length;

        char replacement[SB_MAX_PATH];

        int length = snprintf(
            replacement,
            sizeof(replacement),
            "%s%s",
            new_path,
            suffix
        );

        if (length < 0 ||
            length >= SB_MAX_PATH) {

            watch->rescan_required = true;
            continue;
        }

        char *copy = strdup(replacement);

        if (!copy) {
            watch->rescan_required = true;
            continue;
        }

        free(directory->path);

        directory->path = copy;
    }
}

/* ============================================================
 * Expired rename events
 * ============================================================ */

static void sb_expire_renames(void)
{
    int64_t now = sb_now_ns();

    for (size_t i = 0; i < SB_MAX_RENAMES; ++i) {
        SbRename *rename = &sb_renames[i];

        if (!rename->used ||
            now - rename->timestamp_ns <
                SB_RENAME_TIMEOUT_NS) {

            continue;
        }

        SbWatch *watch = sb_find_watch(
            rename->watch_id
        );

        if (watch) {
            sb_emit(
                watch,
                SB_EVENT_DELETED,
                rename->file_type,
                rename->path,
                NULL,
                rename->native_mask,
                rename->cookie,
                0
            );

            if (rename->file_type ==
                SB_FILE_DIRECTORY) {

                sb_unregister_subtree(
                    watch->id,
                    rename->path
                );
            }
        }

        sb_remove_rename(rename);
    }
}

/* ============================================================
 * Root disappearance
 * ============================================================ */

static void sb_root_lost(
    SbWatch *watch,
    uint32_t native_mask
)
{
    if (!watch->root_exists) {
        return;
    }

    watch->root_exists = false;

    if (watch->state != SB_STATE_PAUSED) {
        watch->state = SB_STATE_MISSING;
    }

    watch->rescan_required = true;

    watch->next_restore_ns =
        sb_now_ns() + SB_RESTORE_INTERVAL_NS;

    sb_emit(
        watch,
        SB_EVENT_ROOT_LOST,
        watch->file_type,
        watch->path,
        NULL,
        native_mask,
        0,
        0
    );

    sb_unregister_subtree(
        watch->id,
        watch->path
    );
}

/* ============================================================
 * Root identity verification
 * ============================================================ */

static void sb_check_root(
    SbWatch *watch,
    uint32_t native_mask
)
{
    if (!watch ||
        watch->state == SB_STATE_PAUSED) {

        return;
    }

    struct stat information;

    if (lstat(watch->path, &information) != 0) {
        if (errno == ENOENT ||
            errno == ENOTDIR) {

            sb_root_lost(watch, native_mask);
        }

        return;
    }

    bool was_missing = !watch->root_exists;

    bool replaced =
        watch->root_exists &&
        (
            watch->device !=
                (uint64_t)information.st_dev ||
            watch->inode !=
                (uint64_t)information.st_ino
        );

    if (!was_missing && !replaced) {
        return;
    }

    sb_unregister_watch(watch->id);

    int32_t status = sb_register_root(watch);

    if (status != SB_OK) {
        watch->state = SB_STATE_ERROR;
        watch->rescan_required = true;

        sb_emit_error(
            watch,
            watch->path,
            0
        );

        return;
    }

    watch->state = SB_STATE_ACTIVE;
    watch->rescan_required = true;

    sb_emit(
        watch,
        was_missing
            ? SB_EVENT_ROOT_RESTORED
            : SB_EVENT_REPLACED,
        watch->file_type,
        watch->path,
        NULL,
        native_mask,
        0,
        0
    );
}

/* ============================================================
 * Restore missing roots
 * ============================================================ */

static void sb_restore_roots(void)
{
    int64_t now = sb_now_ns();

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        SbWatch *watch = &sb_watches[i];

        if (!watch->used ||
            watch->state == SB_STATE_PAUSED ||
            now < watch->next_restore_ns) {

            continue;
        }

        watch->next_restore_ns =
            now + SB_RESTORE_INTERVAL_NS;

        sb_check_root(watch, 0);

        if (watch->state == SB_STATE_ERROR &&
            watch->root_exists) {

            sb_unregister_watch(watch->id);

            if (sb_register_root(watch) == SB_OK) {
                watch->state = SB_STATE_ACTIVE;
                watch->rescan_required = true;

                sb_emit(
                    watch,
                    SB_EVENT_RESCAN,
                    watch->file_type,
                    watch->path,
                    NULL,
                    0,
                    0,
                    0
                );
            }
        }
    }
}

/* ============================================================
 * Scope filtering
 * ============================================================ */

static bool sb_in_scope(
    const SbWatch *watch,
    const char *path
)
{
    if (watch->file_type != SB_FILE_DIRECTORY) {
        return sb_path_equal(
            path,
            watch->path
        );
    }

    if (!sb_path_inside(path, watch->path)) {
        return false;
    }

    if (watch->flags & SB_FLAG_RECURSIVE) {
        return true;
    }

    if (sb_path_equal(path, watch->path)) {
        return true;
    }

    char parent[SB_MAX_PATH];

    return sb_parent_path(path, parent) &&
        sb_path_equal(parent, watch->path);
}

/* ============================================================
 * Native event processing
 * ============================================================ */

static void sb_process_path_event(
    SbWatch *watch,
    const char *directory_path,
    const struct inotify_event *native
)
{
    if (!watch || !watch->used) {
        return;
    }

    char path[SB_MAX_PATH];

    if (native->len > 0 && native->name[0]) {
        if (!sb_join_path(
                path,
                directory_path,
                native->name
            )) {

            watch->rescan_required = true;
            return;
        }
    } else {
        if (!sb_copy_path(path, directory_path)) {
            return;
        }
    }

    bool root = sb_path_equal(
        path,
        watch->path
    );

    if (!sb_in_scope(watch, path)) {
        return;
    }

    if (watch->state == SB_STATE_PAUSED) {
        watch->rescan_required = true;
        return;
    }

    bool ignored =
        !root &&
        native->len > 0 &&
        sb_ignore_name(watch, native->name);

    uint32_t mask = native->mask;

    int32_t type =
        (mask & IN_ISDIR)
            ? SB_FILE_DIRECTORY
            : SB_FILE_UNKNOWN;

    if (!(mask & (IN_DELETE | IN_MOVED_FROM))) {
        sb_metadata(
            path,
            &type,
            NULL,
            NULL,
            NULL
        );
    }

    if (root) {
        if (mask & (
                IN_DELETE |
                IN_DELETE_SELF |
                IN_MOVED_FROM |
                IN_MOVE_SELF
            )) {

            sb_check_root(watch, mask);

            if (!watch->root_exists) {
                return;
            }
        }

        if (mask & (IN_CREATE | IN_MOVED_TO)) {
            bool existed = watch->root_exists;

            uint64_t previous_inode =
                watch->inode;

            sb_check_root(watch, mask);

            if (!existed ||
                previous_inode != watch->inode) {

                return;
            }
        }
    }

    if (mask & IN_UNMOUNT) {
        watch->rescan_required = true;

        sb_emit(
            watch,
            SB_EVENT_REVOKED,
            type,
            path,
            NULL,
            mask,
            native->cookie,
            0
        );

        sb_check_root(watch, mask);

        return;
    }

    if (mask & IN_MOVED_FROM) {
        if (ignored) {
            return;
        }

        if (!sb_store_rename(
                watch,
                native->cookie,
                type,
                mask,
                path
            )) {

            sb_emit(
                watch,
                SB_EVENT_DELETED,
                type,
                path,
                NULL,
                mask,
                native->cookie,
                0
            );

            if (type == SB_FILE_DIRECTORY) {
                sb_unregister_subtree(
                    watch->id,
                    path
                );
            }
        }

        return;
    }

    if (mask & IN_MOVED_TO) {
        SbRename *rename = sb_find_rename(
            watch->id,
            native->cookie
        );

        if (rename) {
            if (ignored) {
                sb_emit(
                    watch,
                    SB_EVENT_DELETED,
                    rename->file_type,
                    rename->path,
                    NULL,
                    mask,
                    native->cookie,
                    0
                );

                if (rename->file_type ==
                    SB_FILE_DIRECTORY) {

                    sb_unregister_subtree(
                        watch->id,
                        rename->path
                    );
                }
            } else {
                if (type == SB_FILE_DIRECTORY) {
                    sb_rename_subtree(
                        watch,
                        rename->path,
                        path
                    );
                }

                sb_emit(
                    watch,
                    SB_EVENT_RENAMED,
                    type,
                    path,
                    rename->path,
                    mask,
                    native->cookie,
                    0
                );
            }

            sb_remove_rename(rename);

        } else if (!ignored) {
            sb_emit(
                watch,
                SB_EVENT_CREATED,
                type,
                path,
                NULL,
                mask,
                native->cookie,
                0
            );

            if (type == SB_FILE_DIRECTORY &&
                (watch->flags & SB_FLAG_RECURSIVE)) {

                int32_t status = sb_scan_directory(
                    watch,
                    path,
                    0
                );

                /*
                 * Files may already have appeared inside
                 * the directory before registration.
                 */

                watch->rescan_required = true;

                if (status != SB_OK) {
                    sb_emit_error(watch, path, 0);
                }

                sb_emit(
                    watch,
                    SB_EVENT_RESCAN,
                    type,
                    path,
                    NULL,
                    mask,
                    native->cookie,
                    0
                );
            }
        }

        return;
    }

    if (ignored) {
        return;
    }

    if (mask & IN_CREATE) {
        sb_emit(
            watch,
            SB_EVENT_CREATED,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );

        if (type == SB_FILE_DIRECTORY &&
            (watch->flags & SB_FLAG_RECURSIVE)) {

            int32_t status = sb_scan_directory(
                watch,
                path,
                0
            );

            watch->rescan_required = true;

            if (status != SB_OK) {
                sb_emit_error(watch, path, 0);
            }

            sb_emit(
                watch,
                SB_EVENT_RESCAN,
                type,
                path,
                NULL,
                mask,
                0,
                0
            );
        }
    }

    if (mask & IN_DELETE) {
        sb_emit(
            watch,
            SB_EVENT_DELETED,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );

        if (type == SB_FILE_DIRECTORY) {
            sb_unregister_subtree(
                watch->id,
                path
            );
        }
    }

    if (mask & IN_MODIFY) {
        sb_emit(
            watch,
            SB_EVENT_MODIFIED,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );
    }

    if (mask & IN_ATTRIB) {
        sb_emit(
            watch,
            SB_EVENT_ATTRIBUTES,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );
    }

    if (mask & IN_CLOSE_WRITE) {
        sb_emit(
            watch,
            SB_EVENT_CLOSED_WRITE,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );
    }

    if (mask & IN_OPEN) {
        sb_emit(
            watch,
            SB_EVENT_OPENED,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );
    }

    if (mask & IN_ACCESS) {
        sb_emit(
            watch,
            SB_EVENT_ACCESSED,
            type,
            path,
            NULL,
            mask,
            0,
            0
        );
    }

    if (mask & IN_DELETE_SELF) {
        if (root) {
            sb_check_root(watch, mask);
        } else {
            sb_unregister_subtree(
                watch->id,
                path
            );
        }
    }

    if (mask & IN_MOVE_SELF) {
        if (root) {
            sb_check_root(watch, mask);
        } else {
            watch->rescan_required = true;
        }
    }
}

/* ============================================================
 * Kernel queue overflow
 * ============================================================ */

static void sb_handle_native_overflow(void)
{
    sb_overflow = true;

    sb_mark_all_rescan();

    for (size_t i = 0; i < SB_MAX_RENAMES; ++i) {
        if (sb_renames[i].used) {
            sb_remove_rename(&sb_renames[i]);
        }
    }

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        SbWatch *watch = &sb_watches[i];

        if (!watch->used) {
            continue;
        }

        sb_emit(
            watch,
            SB_EVENT_OVERFLOW,
            SB_FILE_UNKNOWN,
            watch->path,
            NULL,
            IN_Q_OVERFLOW,
            0,
            0
        );
    }
}

/* ============================================================
 * Native descriptor invalidation
 * ============================================================ */

static void sb_handle_ignored(int32_t descriptor)
{
    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (!directory->used ||
            directory->descriptor != descriptor) {

            continue;
        }

        SbWatch *watch = sb_find_watch(
            directory->watch_id
        );

        if (watch) {
            watch->rescan_required = true;
        }

        sb_unregister_directory(
            directory,
            false
        );
    }
}

/* ============================================================
 * Native dispatch
 * ============================================================ */

static void sb_dispatch_native(
    const struct inotify_event *event
)
{
    ++sb_statistics.native_events;

    if (event->mask & IN_Q_OVERFLOW) {
        sb_handle_native_overflow();
        return;
    }

    if (event->mask & IN_IGNORED) {
        sb_handle_ignored(event->wd);
        return;
    }

    /*
     * Copy matching registrations before dispatch.
     * Event handlers may modify the registration table.
     */

    typedef struct {
        int32_t watch_id;
        char path[SB_MAX_PATH];
    } SbDispatchEntry;

    SbDispatchEntry *entries = NULL;

    size_t count = 0;
    size_t capacity = 0;

    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (!directory->used ||
            directory->descriptor != event->wd) {

            continue;
        }

        if (count == capacity) {
            size_t next = capacity
                ? capacity * 2
                : 4;

            SbDispatchEntry *replacement = realloc(
                entries,
                next * sizeof(*entries)
            );

            if (!replacement) {
                free(entries);
                sb_handle_native_overflow();
                return;
            }

            entries = replacement;
            capacity = next;
        }

        entries[count].watch_id =
            directory->watch_id;

        sb_copy_path(
            entries[count].path,
            directory->path
        );

        ++count;
    }

    for (size_t i = 0; i < count; ++i) {
        SbWatch *watch = sb_find_watch(
            entries[i].watch_id
        );

        if (watch) {
            sb_process_path_event(
                watch,
                entries[i].path,
                event
            );
        }
    }

    free(entries);
}

/* ============================================================
 * Read native events
 * ============================================================ */

static int32_t sb_read_native(void)
{
    alignas(struct inotify_event)
    uint8_t buffer[SB_NATIVE_BUFFER_SIZE];

    int32_t processed = 0;

    /*
     * Bound each dispatch cycle to avoid monopolizing
     * the editor thread during very large builds.
     */

    for (uint32_t batch = 0; batch < 16; ++batch) {
        ssize_t length = read(
            sb_inotify_fd,
            buffer,
            sizeof(buffer)
        );

        if (length < 0) {
            if (errno == EINTR) {
                continue;
            }

            if (errno == EAGAIN ||
                errno == EWOULDBLOCK) {

                break;
            }

            return sb_system_error("inotify read");
        }

        if (length == 0) {
            break;
        }

        size_t offset = 0;

        while (offset < (size_t)length) {
            size_t remaining =
                (size_t)length - offset;

            if (remaining <
                sizeof(struct inotify_event)) {

                sb_handle_native_overflow();
                break;
            }

            const struct inotify_event *event =
                (const struct inotify_event *)
                    (buffer + offset);

            if (event->len >
                remaining -
                sizeof(struct inotify_event)) {

                sb_handle_native_overflow();
                break;
            }

            size_t event_size =
                sizeof(struct inotify_event) +
                event->len;

            if (event->len > 0 &&
                !memchr(
                    event->name,
                    '\0',
                    event->len
                )) {

                sb_handle_native_overflow();
                break;
            }

            sb_dispatch_native(event);

            offset += event_size;

            if (processed < INT32_MAX) {
                ++processed;
            }
        }
    }

    return processed;
}

/* ============================================================
 * Wakeup management
 * ============================================================ */

static void sb_wakeup_locked(void)
{
    if (sb_wakeup_fd < 0) {
        return;
    }

    uint64_t value = 1;

    ssize_t result;

    do {
        result = write(
            sb_wakeup_fd,
            &value,
            sizeof(value)
        );

    } while (result < 0 && errno == EINTR);

    ++sb_statistics.wakeup_calls;
}

static void sb_drain_wakeup(void)
{
    uint64_t value;

    for (;;) {
        ssize_t result = read(
            sb_wakeup_fd,
            &value,
            sizeof(value)
        );

        if (result < 0 && errno == EINTR) {
            continue;
        }

        if (result != sizeof(value)) {
            break;
        }
    }
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_linux_watcher_init(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (sb_initialized) {
        int32_t result = sb_shutting_down
            ? SB_BUSY
            : SB_OK;

        pthread_mutex_unlock(&sb_mutex);

        return result;
    }

    sb_directories = calloc(
        SB_MAX_DIRECTORIES,
        sizeof(*sb_directories)
    );

    sb_renames = calloc(
        SB_MAX_RENAMES,
        sizeof(*sb_renames)
    );

    sb_queue = calloc(
        SB_MAX_EVENTS,
        sizeof(*sb_queue)
    );

    int32_t status = SB_OK;

    if (!sb_directories ||
        !sb_renames ||
        !sb_queue) {

        status = SB_MEMORY;
        goto failure;
    }

    sb_inotify_fd = inotify_init1(
        IN_NONBLOCK | IN_CLOEXEC
    );

    if (sb_inotify_fd < 0) {
        status = sb_system_error("inotify_init1");
        goto failure;
    }

    sb_epoll_fd = epoll_create1(
        EPOLL_CLOEXEC
    );

    if (sb_epoll_fd < 0) {
        status = sb_system_error("epoll_create1");
        goto failure;
    }

    sb_wakeup_fd = eventfd(
        0,
        EFD_NONBLOCK | EFD_CLOEXEC
    );

    if (sb_wakeup_fd < 0) {
        status = sb_system_error("eventfd");
        goto failure;
    }

    struct epoll_event event;

    memset(&event, 0, sizeof(event));

    event.events = EPOLLIN;
    event.data.fd = sb_inotify_fd;

    if (epoll_ctl(
            sb_epoll_fd,
            EPOLL_CTL_ADD,
            sb_inotify_fd,
            &event
        ) != 0) {

        status = sb_system_error("epoll_ctl inotify");
        goto failure;
    }

    event.events = EPOLLIN;
    event.data.fd = sb_wakeup_fd;

    if (epoll_ctl(
            sb_epoll_fd,
            EPOLL_CTL_ADD,
            sb_wakeup_fd,
            &event
        ) != 0) {

        status = sb_system_error("epoll_ctl eventfd");
        goto failure;
    }

    memset(sb_watches, 0, sizeof(sb_watches));

    memset(
        &sb_statistics,
        0,
        sizeof(sb_statistics)
    );

    sb_queue_head = 0;
    sb_queue_count = 0;
    sb_directory_count = 0;
    sb_rename_count = 0;

    sb_sequence = 0;
    sb_next_watch_id = 1;

    sb_overflow = false;
    sb_shutting_down = false;
    sb_initialized = true;

    sb_clear_error();

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;

failure:

    if (sb_wakeup_fd >= 0) {
        close(sb_wakeup_fd);
    }

    if (sb_epoll_fd >= 0) {
        close(sb_epoll_fd);
    }

    if (sb_inotify_fd >= 0) {
        close(sb_inotify_fd);
    }

    sb_wakeup_fd = -1;
    sb_epoll_fd = -1;
    sb_inotify_fd = -1;

    free(sb_directories);
    free(sb_renames);
    free(sb_queue);

    sb_directories = NULL;
    sb_renames = NULL;
    sb_queue = NULL;

    pthread_mutex_unlock(&sb_mutex);

    return status;
}

/* ============================================================
 * Shutdown
 * ============================================================ */

void shoebill_linux_watcher_shutdown(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return;
    }

    sb_shutting_down = true;

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    /*
     * Wait for any epoll_wait() invocation to finish.
     */

    pthread_mutex_lock(&sb_poll_mutex);
    pthread_mutex_lock(&sb_mutex);

    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        free(sb_directories[i].path);
    }

    close(sb_wakeup_fd);
    close(sb_epoll_fd);
    close(sb_inotify_fd);

    sb_wakeup_fd = -1;
    sb_epoll_fd = -1;
    sb_inotify_fd = -1;

    free(sb_directories);
    free(sb_renames);
    free(sb_queue);

    sb_directories = NULL;
    sb_renames = NULL;
    sb_queue = NULL;

    memset(sb_watches, 0, sizeof(sb_watches));

    sb_queue_head = 0;
    sb_queue_count = 0;
    sb_directory_count = 0;
    sb_rename_count = 0;

    sb_initialized = false;
    sb_shutting_down = false;
    sb_overflow = false;

    pthread_mutex_unlock(&sb_mutex);
    pthread_mutex_unlock(&sb_poll_mutex);
}

bool shoebill_linux_watcher_initialized(void)
{
    pthread_mutex_lock(&sb_mutex);

    bool result =
        sb_initialized && !sb_shutting_down;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

/* ============================================================
 * Add watch
 * ============================================================ */

int32_t shoebill_linux_watcher_add_ex(
    const char *path,
    uint32_t flags,
    uint32_t event_mask
)
{
    if (!path ||
        !path[0] ||
        (flags & ~SB_FLAG_ALL) ||
        (event_mask & ~SB_MASK_ALL)) {

        return SB_INVALID;
    }

    char absolute[SB_MAX_PATH];

    int32_t status = sb_absolute_path(
        path,
        absolute
    );

    if (status != SB_OK) {
        return status;
    }

    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    SbWatch *watch = sb_allocate_watch();

    if (!watch) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_LIMIT;
    }

    int32_t id = sb_allocate_watch_id();

    if (id < 0) {
        pthread_mutex_unlock(&sb_mutex);
        return id;
    }

    memset(watch, 0, sizeof(*watch));

    watch->used = true;
    watch->id = id;
    watch->state = SB_STATE_ACTIVE;

    watch->flags = flags;
    watch->event_mask = event_mask;

    watch->created_ns = sb_now_ns();

    watch->next_restore_ns =
        watch->created_ns + SB_RESTORE_INTERVAL_NS;

    sb_copy_path(watch->path, absolute);

    status = sb_register_root(watch);

    if (status == SB_NOT_FOUND &&
        !watch->root_exists) {

        char parent[SB_MAX_PATH];

        if (sb_parent_path(absolute, parent)) {
            status = sb_register_directory(
                watch,
                parent
            );

            if (status == SB_OK) {
                watch->state = SB_STATE_MISSING;
                watch->rescan_required = true;
            }
        }
    }

    if (status != SB_OK) {
        sb_unregister_watch(id);

        memset(watch, 0, sizeof(*watch));

        pthread_mutex_unlock(&sb_mutex);

        return status;
    }

    ++sb_statistics.watches_created;

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return id;
}

int32_t shoebill_linux_watcher_add(
    const char *path,
    bool recursive
)
{
    uint32_t flags = SB_FLAG_DEFAULT;

    if (!recursive) {
        flags &= ~SB_FLAG_RECURSIVE;
    }

    return shoebill_linux_watcher_add_ex(
        path,
        flags,
        SB_MASK_DEFAULT
    );
}

int32_t shoebill_linux_watcher_watch_file(
    const char *path
)
{
    return shoebill_linux_watcher_add_ex(
        path,
        SB_FLAG_INCLUDE_HIDDEN,
        SB_MASK_DEFAULT
    );
}

int32_t shoebill_linux_watcher_watch_directory(
    const char *path,
    bool recursive
)
{
    return shoebill_linux_watcher_add(
        path,
        recursive
    );
}

int32_t shoebill_linux_watcher_watch_project(
    const char *path
)
{
    return shoebill_linux_watcher_add_ex(
        path,
        SB_FLAG_DEFAULT,
        SB_MASK_DEFAULT
    );
}

/* ============================================================
 * Remove watch
 * ============================================================ */

int32_t shoebill_linux_watcher_remove(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    sb_unregister_watch(watch_id);
    sb_clear_watch_renames(watch_id);

    memset(watch, 0, sizeof(*watch));

    ++sb_statistics.watches_removed;

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

int32_t shoebill_linux_watcher_remove_all(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (!sb_watches[i].used) {
            continue;
        }

        int32_t id = sb_watches[i].id;

        sb_unregister_watch(id);
        sb_clear_watch_renames(id);

        memset(
            &sb_watches[i],
            0,
            sizeof(sb_watches[i])
        );

        ++sb_statistics.watches_removed;
    }

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

/* ============================================================
 * Pause and resume
 * ============================================================ */

int32_t shoebill_linux_watcher_pause(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    watch->state = SB_STATE_PAUSED;
    watch->rescan_required = true;

    sb_clear_watch_renames(watch_id);

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

static int32_t sb_rescan_watch(SbWatch *watch)
{
    if (!watch) {
        return SB_INVALID;
    }

    ++sb_statistics.scans;

    watch->last_scan_ns = sb_now_ns();

    sb_unregister_watch(watch->id);
    sb_clear_watch_renames(watch->id);

    int32_t status = sb_register_root(watch);

    if (status == SB_OK) {
        watch->state = SB_STATE_ACTIVE;

        /*
         * The caller must reconcile its own filesystem
         * index before acknowledging the rescan.
         */

        watch->rescan_required = true;

        sb_emit(
            watch,
            SB_EVENT_RESCAN,
            watch->file_type,
            watch->path,
            NULL,
            0,
            0,
            0
        );

        return SB_OK;
    }

    ++sb_statistics.failed_scans;

    watch->rescan_required = true;

    watch->state =
        status == SB_NOT_FOUND
            ? SB_STATE_MISSING
            : SB_STATE_ERROR;

    watch->next_restore_ns =
        sb_now_ns() + SB_RESTORE_INTERVAL_NS;

    return status;
}

int32_t shoebill_linux_watcher_resume(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    int32_t result = sb_rescan_watch(watch);

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int32_t shoebill_linux_watcher_pause_all(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        SbWatch *watch = &sb_watches[i];

        if (watch->used) {
            watch->state = SB_STATE_PAUSED;
            watch->rescan_required = true;

            sb_clear_watch_renames(watch->id);
        }
    }

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

int32_t shoebill_linux_watcher_resume_all(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    int32_t result = SB_OK;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        SbWatch *watch = &sb_watches[i];

        if (!watch->used ||
            watch->state != SB_STATE_PAUSED) {

            continue;
        }

        int32_t status = sb_rescan_watch(watch);

        if (status != SB_OK) {
            result = status;
        }
    }

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

/* ============================================================
 * Watch configuration
 * ============================================================ */

int32_t shoebill_linux_watcher_set_event_mask(
    int32_t watch_id,
    uint32_t mask
)
{
    if (mask & ~SB_MASK_ALL) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    watch->event_mask = mask;

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

int32_t shoebill_linux_watcher_set_flags(
    int32_t watch_id,
    uint32_t flags
)
{
    if (flags & ~SB_FLAG_ALL) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    watch->flags = flags;

    int32_t status = SB_OK;

    if (watch->state != SB_STATE_PAUSED) {
        status = sb_rescan_watch(watch);
    }

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return status;
}

/* ============================================================
 * Polling
 * ============================================================ */

int32_t shoebill_linux_watcher_poll(
    int32_t timeout_ms
)
{
    if (timeout_ms < -1) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_poll_mutex);
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        pthread_mutex_unlock(&sb_poll_mutex);

        return SB_NOT_READY;
    }

    ++sb_statistics.poll_calls;

    /*
     * Bound the wait so unmatched renames and missing
     * roots are serviced even without new kernel events.
     */

    int32_t effective_timeout = timeout_ms;

    if (effective_timeout < 0 ||
        effective_timeout > 250) {

        effective_timeout = 250;
    }

    if (sb_queue_count > 0) {
        effective_timeout = 0;
    }

    int descriptor = sb_epoll_fd;

    pthread_mutex_unlock(&sb_mutex);

    struct epoll_event events[SB_EPOLL_BATCH_SIZE];

    int count = epoll_wait(
        descriptor,
        events,
        SB_EPOLL_BATCH_SIZE,
        effective_timeout
    );

    int saved_errno = errno;

    pthread_mutex_lock(&sb_mutex);

    if (sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        pthread_mutex_unlock(&sb_poll_mutex);

        return SB_NOT_READY;
    }

    if (count < 0) {
        pthread_mutex_unlock(&sb_mutex);
        pthread_mutex_unlock(&sb_poll_mutex);

        if (saved_errno == EINTR) {
            return SB_INTERRUPTED;
        }

        errno = saved_errno;

        return sb_system_error("epoll_wait");
    }

    int32_t processed = 0;

    for (int i = 0; i < count; ++i) {
        if (events[i].data.fd == sb_wakeup_fd) {
            sb_drain_wakeup();

        } else if (
            events[i].data.fd == sb_inotify_fd
        ) {
            int32_t result = sb_read_native();

            if (result < 0) {
                processed = result;
                break;
            }

            if (processed <= INT32_MAX - result) {
                processed += result;
            } else {
                processed = INT32_MAX;
            }
        }
    }

    sb_expire_renames();
    sb_restore_roots();

    pthread_mutex_unlock(&sb_mutex);
    pthread_mutex_unlock(&sb_poll_mutex);

    return processed;
}

int32_t shoebill_linux_watcher_update(void)
{
    return shoebill_linux_watcher_poll(0);
}

int32_t shoebill_linux_watcher_wakeup(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

/* ============================================================
 * Event retrieval
 *
 * Returns:
 *   1 : event available
 *   0 : queue empty
 *  <0 : error
 * ============================================================ */

int32_t shoebill_linux_watcher_next_event_ex(
    ShoebillLinuxWatchEvent *output,
    ShoebillLinuxWatchMetadata *metadata
)
{
    if (!output) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    SbQueueEntry entry;

    if (!sb_dequeue(&entry)) {
        pthread_mutex_unlock(&sb_mutex);
        return 0;
    }

    *output = entry.event;

    if (metadata) {
        *metadata = entry.metadata;
    }

    pthread_mutex_unlock(&sb_mutex);

    return 1;
}

int32_t shoebill_linux_watcher_next_event(
    ShoebillLinuxWatchEvent *output
)
{
    return shoebill_linux_watcher_next_event_ex(
        output,
        NULL
    );
}

int32_t shoebill_linux_watcher_peek_event(
    ShoebillLinuxWatchEvent *output
)
{
    if (!output) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    if (sb_queue_count == 0) {
        pthread_mutex_unlock(&sb_mutex);
        return 0;
    }

    *output = sb_queue[sb_queue_head].event;

    pthread_mutex_unlock(&sb_mutex);

    return 1;
}

int32_t shoebill_linux_watcher_read_events(
    ShoebillLinuxWatchEvent *output,
    uint32_t capacity
)
{
    if (!output && capacity != 0) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    uint32_t count = 0;

    SbQueueEntry entry;

    while (count < capacity &&
           sb_dequeue(&entry)) {

        output[count++] = entry.event;
    }

    pthread_mutex_unlock(&sb_mutex);

    return (int32_t)count;
}

/* ============================================================
 * Vitte-compatible field extraction
 * ============================================================ */

int32_t shoebill_linux_watcher_next_event_fields(
    int32_t *watch_id,
    int32_t *event_type,
    int32_t *file_type,
    uint64_t *sequence,
    int64_t *timestamp,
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
        !timestamp ||
        !size ||
        !path ||
        !old_path) {

        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    if (sb_queue_count == 0) {
        pthread_mutex_unlock(&sb_mutex);
        return 0;
    }

    const ShoebillLinuxWatchEvent *event =
        &sb_queue[sb_queue_head].event;

    size_t length = strlen(event->path);
    size_t old_length = strlen(event->old_path);

    /*
     * Preserve the event if the caller's buffers
     * are too small.
     */

    if (path_capacity <= length ||
        old_path_capacity <= old_length) {

        pthread_mutex_unlock(&sb_mutex);

        return SB_BUFFER_SMALL;
    }

    *watch_id = event->watch_id;
    *event_type = event->event_type;
    *file_type = event->file_type;

    *sequence = event->sequence;
    *timestamp = event->timestamp_ns;
    *size = event->size;

    memcpy(path, event->path, length + 1);

    memcpy(
        old_path,
        event->old_path,
        old_length + 1
    );

    sb_queue_head =
        (sb_queue_head + 1) % SB_MAX_EVENTS;

    --sb_queue_count;

    pthread_mutex_unlock(&sb_mutex);

    return 1;
}

/* ============================================================
 * Queue inspection
 * ============================================================ */

uint32_t shoebill_linux_watcher_pending_events(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint32_t count = sb_queue_count;

    pthread_mutex_unlock(&sb_mutex);

    return count;
}

bool shoebill_linux_watcher_has_events(void)
{
    return shoebill_linux_watcher_pending_events() > 0;
}

bool shoebill_linux_watcher_overflowed(void)
{
    pthread_mutex_lock(&sb_mutex);

    bool result = sb_overflow;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

void shoebill_linux_watcher_clear_events(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (sb_queue_count > 0) {
        sb_statistics.dropped_events +=
            sb_queue_count;

        sb_mark_all_rescan();
    }

    sb_queue_head = 0;
    sb_queue_count = 0;

    pthread_mutex_unlock(&sb_mutex);
}

/* ============================================================
 * Resynchronization
 * ============================================================ */

int32_t shoebill_linux_watcher_resync(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    if (watch->state == SB_STATE_PAUSED) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_BUSY;
    }

    int32_t result = sb_rescan_watch(watch);

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int32_t shoebill_linux_watcher_resync_all(void)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    int32_t result = SB_OK;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        SbWatch *watch = &sb_watches[i];

        if (!watch->used ||
            watch->state == SB_STATE_PAUSED) {

            continue;
        }

        int32_t status = sb_rescan_watch(watch);

        if (status != SB_OK) {
            result = status;
        }
    }

    sb_wakeup_locked();

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

bool shoebill_linux_watcher_rescan_required(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    bool result =
        watch && watch->rescan_required;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int32_t shoebill_linux_watcher_acknowledge_rescan(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    if (watch->state != SB_STATE_ACTIVE) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_BUSY;
    }

    watch->rescan_required = false;

    bool pending = false;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used &&
            sb_watches[i].rescan_required) {

            pending = true;
            break;
        }
    }

    if (!pending) {
        sb_overflow = false;
    }

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

/* ============================================================
 * Watch inspection
 * ============================================================ */

bool shoebill_linux_watcher_exists(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    bool result =
        sb_find_watch(watch_id) != NULL;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

bool shoebill_linux_watcher_active(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    bool result =
        watch && watch->state == SB_STATE_ACTIVE;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

bool shoebill_linux_watcher_root_exists(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    bool result =
        watch && watch->root_exists;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

bool shoebill_linux_watcher_recursive(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    bool result =
        watch &&
        (watch->flags & SB_FLAG_RECURSIVE);

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int32_t shoebill_linux_watcher_state(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    int32_t result = watch
        ? watch->state
        : SB_NOT_FOUND;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

uint32_t shoebill_linux_watcher_count(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint32_t count = 0;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used) {
            ++count;
        }
    }

    pthread_mutex_unlock(&sb_mutex);

    return count;
}

uint32_t shoebill_linux_watcher_active_count(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint32_t count = 0;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used &&
            sb_watches[i].state == SB_STATE_ACTIVE) {

            ++count;
        }
    }

    pthread_mutex_unlock(&sb_mutex);

    return count;
}

int32_t shoebill_linux_watcher_find_path(
    const char *path
)
{
    char absolute[SB_MAX_PATH];

    int32_t status = sb_absolute_path(
        path,
        absolute
    );

    if (status != SB_OK) {
        return status;
    }

    pthread_mutex_lock(&sb_mutex);

    int32_t result = SB_NOT_FOUND;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used &&
            sb_path_equal(
                sb_watches[i].path,
                absolute
            )) {

            result = sb_watches[i].id;
            break;
        }
    }

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int64_t shoebill_linux_watcher_copy_path(
    int32_t watch_id,
    uint8_t *output,
    uint64_t capacity
)
{
    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    size_t length = strlen(watch->path);

    if (!output && capacity == 0) {
        pthread_mutex_unlock(&sb_mutex);
        return (int64_t)length;
    }

    if (!output || capacity <= length) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_BUFFER_SMALL;
    }

    memcpy(output, watch->path, length + 1);

    pthread_mutex_unlock(&sb_mutex);

    return (int64_t)length;
}

/* ============================================================
 * Directory inspection
 * ============================================================ */

static uint32_t sb_watch_directory_count(
    int32_t watch_id
)
{
    uint32_t count = 0;

    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        if (sb_directories[i].used &&
            sb_directories[i].watch_id == watch_id) {

            ++count;
        }
    }

    return count;
}

uint32_t shoebill_linux_watcher_directory_count(
    int32_t watch_id
)
{
    pthread_mutex_lock(&sb_mutex);

    uint32_t result = 0;

    if (sb_initialized &&
        !sb_shutting_down &&
        sb_find_watch(watch_id)) {

        result = sb_watch_directory_count(
            watch_id
        );
    }

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

int64_t shoebill_linux_watcher_directory_path(
    int32_t watch_id,
    uint32_t index,
    uint8_t *output,
    uint64_t capacity
)
{
    pthread_mutex_lock(&sb_mutex);

    if (!sb_initialized || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_READY;
    }

    uint32_t current = 0;

    for (size_t i = 0; i < SB_MAX_DIRECTORIES; ++i) {
        SbDirectory *directory =
            &sb_directories[i];

        if (!directory->used ||
            directory->watch_id != watch_id) {

            continue;
        }

        if (current++ != index) {
            continue;
        }

        size_t length = strlen(directory->path);

        if (!output && capacity == 0) {
            pthread_mutex_unlock(&sb_mutex);
            return (int64_t)length;
        }

        if (!output || capacity <= length) {
            pthread_mutex_unlock(&sb_mutex);
            return SB_BUFFER_SMALL;
        }

        memcpy(
            output,
            directory->path,
            length + 1
        );

        pthread_mutex_unlock(&sb_mutex);

        return (int64_t)length;
    }

    pthread_mutex_unlock(&sb_mutex);

    return SB_NOT_FOUND;
}

/* ============================================================
 * Watch information
 * ============================================================ */

int32_t shoebill_linux_watcher_information(
    int32_t watch_id,
    ShoebillLinuxWatchInformation *output
)
{
    if (!output) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    SbWatch *watch = sb_find_watch(watch_id);

    if (!watch || sb_shutting_down) {
        pthread_mutex_unlock(&sb_mutex);
        return SB_NOT_FOUND;
    }

    memset(output, 0, sizeof(*output));

    output->id = watch->id;
    output->state = watch->state;
    output->file_type = watch->file_type;

    output->flags = watch->flags;
    output->event_mask = watch->event_mask;

    output->directory_count =
        sb_watch_directory_count(watch_id);

    output->event_count = watch->event_count;
    output->error_count = watch->error_count;

    output->created_ns = watch->created_ns;
    output->last_event_ns = watch->last_event_ns;
    output->last_scan_ns = watch->last_scan_ns;

    output->root_exists = watch->root_exists;

    output->rescan_required =
        watch->rescan_required;

    sb_copy_path(output->path, watch->path);

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

/* ============================================================
 * Kernel inotify limits
 * ============================================================ */

static int64_t sb_read_kernel_limit(
    const char *path
)
{
    FILE *file = fopen(path, "r");

    if (!file) {
        return sb_system_error("fopen");
    }

    unsigned long long value = 0;

    int result = fscanf(file, "%llu", &value);

    fclose(file);

    if (result != 1) {
        return SB_ERROR;
    }

    if (value > INT64_MAX) {
        return SB_OVERFLOW;
    }

    return (int64_t)value;
}

int64_t shoebill_linux_watcher_kernel_max_watches(
    void
)
{
    return sb_read_kernel_limit(
        "/proc/sys/fs/inotify/max_user_watches"
    );
}

int64_t shoebill_linux_watcher_kernel_max_instances(
    void
)
{
    return sb_read_kernel_limit(
        "/proc/sys/fs/inotify/max_user_instances"
    );
}

int64_t shoebill_linux_watcher_kernel_max_events(
    void
)
{
    return sb_read_kernel_limit(
        "/proc/sys/fs/inotify/max_queued_events"
    );
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_linux_watcher_statistics(
    ShoebillLinuxWatchStatistics *output
)
{
    if (!output) {
        return SB_INVALID;
    }

    pthread_mutex_lock(&sb_mutex);

    *output = sb_statistics;

    output->active_watches = 0;

    for (size_t i = 0; i < SB_MAX_WATCHES; ++i) {
        if (sb_watches[i].used &&
            sb_watches[i].state == SB_STATE_ACTIVE) {

            ++output->active_watches;
        }
    }

    output->native_directories =
        sb_directory_count;

    output->pending_events =
        sb_queue_count;

    output->pending_renames =
        sb_rename_count;

    pthread_mutex_unlock(&sb_mutex);

    return SB_OK;
}

void shoebill_linux_watcher_reset_statistics(void)
{
    pthread_mutex_lock(&sb_mutex);

    memset(
        &sb_statistics,
        0,
        sizeof(sb_statistics)
    );

    sb_statistics.peak_directories =
        sb_directory_count;

    sb_statistics.peak_events =
        sb_queue_count;

    pthread_mutex_unlock(&sb_mutex);
}

uint64_t shoebill_linux_watcher_total_events(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint64_t result =
        sb_statistics.emitted_events;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

uint64_t shoebill_linux_watcher_dropped_events(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint64_t result =
        sb_statistics.dropped_events;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

uint64_t shoebill_linux_watcher_native_events(void)
{
    pthread_mutex_lock(&sb_mutex);

    uint64_t result =
        sb_statistics.native_events;

    pthread_mutex_unlock(&sb_mutex);

    return result;
}

/* ============================================================
 * Event classification
 * ============================================================ */

bool shoebill_linux_watcher_event_is_change(
    int32_t event
)
{
    return event == SB_EVENT_CREATED ||
        event == SB_EVENT_MODIFIED ||
        event == SB_EVENT_DELETED ||
        event == SB_EVENT_RENAMED ||
        event == SB_EVENT_ATTRIBUTES ||
        event == SB_EVENT_REPLACED ||
        event == SB_EVENT_CLOSED_WRITE;
}

bool shoebill_linux_watcher_event_is_error(
    int32_t event
)
{
    return event == SB_EVENT_ERROR ||
        event == SB_EVENT_OVERFLOW ||
        event == SB_EVENT_REVOKED;
}

bool shoebill_linux_watcher_event_requires_rescan(
    int32_t event
)
{
    return event == SB_EVENT_OVERFLOW ||
        event == SB_EVENT_RESCAN ||
        event == SB_EVENT_ROOT_RESTORED ||
        event == SB_EVENT_REVOKED ||
        event == SB_EVENT_ERROR;
}

const char *shoebill_linux_watcher_event_name(
    int32_t event
)
{
    switch (event) {
        case SB_EVENT_NONE:
            return "none";

        case SB_EVENT_CREATED:
            return "created";

        case SB_EVENT_MODIFIED:
            return "modified";

        case SB_EVENT_DELETED:
            return "deleted";

        case SB_EVENT_RENAMED:
            return "renamed";

        case SB_EVENT_ATTRIBUTES:
            return "attributes";

        case SB_EVENT_REPLACED:
            return "replaced";

        case SB_EVENT_OVERFLOW:
            return "overflow";

        case SB_EVENT_ERROR:
            return "error";

        case SB_EVENT_ROOT_LOST:
            return "root_lost";

        case SB_EVENT_ROOT_RESTORED:
            return "root_restored";

        case SB_EVENT_DIRECTORY_CHANGED:
            return "directory_changed";

        case SB_EVENT_REVOKED:
            return "revoked";

        case SB_EVENT_CLOSED_WRITE:
            return "closed_write";

        case SB_EVENT_OPENED:
            return "opened";

        case SB_EVENT_ACCESSED:
            return "accessed";

        case SB_EVENT_RESCAN:
            return "rescan";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_watcher_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_STATE_FREE:
            return "free";

        case SB_STATE_ACTIVE:
            return "active";

        case SB_STATE_PAUSED:
            return "paused";

        case SB_STATE_MISSING:
            return "missing";

        case SB_STATE_ERROR:
            return "error";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_watcher_file_type_name(
    int32_t type
)
{
    switch (type) {
        case SB_FILE_REGULAR:
            return "regular";

        case SB_FILE_DIRECTORY:
            return "directory";

        case SB_FILE_SYMLINK:
            return "symlink";

        case SB_FILE_OTHER:
            return "other";

        default:
            return "unknown";
    }
}

const char *shoebill_linux_watcher_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_OK:
            return "ok";

        case SB_ERROR:
            return "error";

        case SB_INVALID:
            return "invalid";

        case SB_NOT_FOUND:
            return "not_found";

        case SB_LIMIT:
            return "limit_reached";

        case SB_MEMORY:
            return "out_of_memory";

        case SB_UNSUPPORTED:
            return "unsupported";

        case SB_BUFFER_SMALL:
            return "buffer_too_small";

        case SB_OVERFLOW:
            return "overflow";

        case SB_PERMISSION:
            return "permission_denied";

        case SB_BUSY:
            return "busy";

        case SB_INTERRUPTED:
            return "interrupted";

        case SB_NOT_READY:
            return "not_ready";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Error inspection
 * ============================================================ */

int32_t shoebill_linux_watcher_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_linux_watcher_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_linux_watcher_last_error(void)
{
    return sb_last_error;
}

void shoebill_linux_watcher_clear_error(void)
{
    sb_clear_error();
}

/* ============================================================
 * Backend capabilities
 * ============================================================ */

const char *shoebill_linux_watcher_backend(void)
{
    return "inotify-epoll";
}

int32_t shoebill_linux_watcher_backend_type(void)
{
    return SB_BACKEND_INOTIFY;
}

bool shoebill_linux_watcher_native_notifications(void)
{
    return true;
}

bool shoebill_linux_watcher_supports_recursive(void)
{
    return true;
}

bool shoebill_linux_watcher_supports_rename_detection(
    void
)
{
    return true;
}

bool shoebill_linux_watcher_supports_atomic_replacement(
    void
)
{
    return true;
}

bool shoebill_linux_watcher_supports_symlink_following(
    void
)
{
    return false;
}

bool shoebill_linux_watcher_supports_wakeup(void)
{
    return true;
}

/* ============================================================
 * ABI metadata
 * ============================================================ */

uint32_t shoebill_linux_watcher_abi_version(void)
{
    return SB_WATCHER_ABI_VERSION;
}

uint32_t shoebill_linux_watcher_max_watches(void)
{
    return SB_MAX_WATCHES;
}

uint32_t shoebill_linux_watcher_max_directories(void)
{
    return SB_MAX_DIRECTORIES;
}

uint32_t shoebill_linux_watcher_max_events(void)
{
    return SB_MAX_EVENTS;
}

uint32_t shoebill_linux_watcher_max_path(void)
{
    return SB_MAX_PATH;
}

uint32_t shoebill_linux_watcher_max_depth(void)
{
    return SB_MAX_DEPTH;
}

uint32_t shoebill_linux_watcher_event_size(void)
{
    return sizeof(ShoebillLinuxWatchEvent);
}

uint32_t shoebill_linux_watcher_metadata_size(void)
{
    return sizeof(ShoebillLinuxWatchMetadata);
}

uint32_t shoebill_linux_watcher_information_size(void)
{
    return sizeof(ShoebillLinuxWatchInformation);
}

uint32_t shoebill_linux_watcher_statistics_size(void)
{
    return sizeof(ShoebillLinuxWatchStatistics);
}

/* ============================================================
 * Unit tests
 * ============================================================ */

uint32_t shoebill_linux_watcher_self_test_count(void)
{
    return 30;
}

int32_t shoebill_linux_watcher_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    char path[SB_MAX_PATH];

    SB_TEST(sb_join_path(path, "/tmp", "test"));

    SB_TEST(strcmp(path, "/tmp/test") == 0);

    SB_TEST(sb_join_path(path, "/", "test"));

    SB_TEST(strcmp(path, "/test") == 0);

    SB_TEST(sb_parent_path("/tmp/test", path));

    SB_TEST(strcmp(path, "/tmp") == 0);

    SB_TEST(sb_parent_path("/test", path));

    SB_TEST(strcmp(path, "/") == 0);

    SB_TEST(sb_path_inside("/tmp/test", "/tmp"));

    SB_TEST(!sb_path_inside("/tmp2/test", "/tmp"));

    SB_TEST(sb_path_inside("/tmp", "/tmp"));

    SB_TEST(sb_path_inside("/tmp", "/"));

    SB_TEST(sb_suffix("main.vit", ".vit"));

    SB_TEST(!sb_suffix("main.vit", ".c"));

    SB_TEST(sb_git_name(".git"));

    SB_TEST(!sb_git_name("git"));

    SB_TEST(sb_build_name("build"));

    SB_TEST(sb_build_name("node_modules"));

    SB_TEST(sb_temporary_name("main.vit~"));

    SB_TEST(sb_temporary_name("main.tmp"));

    SB_TEST(!sb_temporary_name("main.vit"));

    SB_TEST(
        sb_event_mask(SB_EVENT_CREATED) ==
            SB_MASK_CREATED
    );

    SB_TEST(
        sb_event_mask(SB_EVENT_RENAMED) ==
            SB_MASK_RENAMED
    );

    SB_TEST(
        sb_event_mask(SB_EVENT_OVERFLOW) == 0
    );

    SB_TEST(
        shoebill_linux_watcher_event_is_change(
            SB_EVENT_MODIFIED
        )
    );

    SB_TEST(
        shoebill_linux_watcher_event_is_error(
            SB_EVENT_OVERFLOW
        )
    );

    SB_TEST(
        shoebill_linux_watcher_event_requires_rescan(
            SB_EVENT_RESCAN
        )
    );

    SB_TEST(
        strcmp(
            shoebill_linux_watcher_event_name(
                SB_EVENT_RENAMED
            ),
            "renamed"
        ) == 0
    );

    SB_TEST(
        shoebill_linux_watcher_abi_version() == 1
    );

    SB_TEST(sb_now_ns() > 0);

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Integration test
 *
 * Creates a temporary directory, watches it, creates
 * a file, renames it and deletes it.
 * ============================================================ */

int32_t shoebill_linux_watcher_integration_test(void)
{
    if (shoebill_linux_watcher_initialized()) {
        return SB_BUSY;
    }

    char directory[] =
        "/tmp/shoebill-watcher-XXXXXX";

    if (!mkdtemp(directory)) {
        return sb_system_error("mkdtemp");
    }

    char original[SB_MAX_PATH];
    char renamed[SB_MAX_PATH];

    if (!sb_join_path(
            original,
            directory,
            "original.vit"
        ) ||
        !sb_join_path(
            renamed,
            directory,
            "renamed.vit"
        )) {

        rmdir(directory);

        return SB_OVERFLOW;
    }

    int32_t result =
        shoebill_linux_watcher_init();

    if (result != SB_OK) {
        rmdir(directory);
        return result;
    }

    int32_t watch_id =
        shoebill_linux_watcher_add_ex(
            directory,
            SB_FLAG_DEFAULT,
            SB_MASK_ALL
        );

    if (watch_id < 0) {
        result = watch_id;
        goto cleanup;
    }

    int descriptor = open(
        original,
        O_CREAT | O_WRONLY | O_CLOEXEC,
        0600
    );

    if (descriptor < 0) {
        result = sb_system_error("open");
        goto cleanup;
    }

    const char content[] =
        "proc main()\n"
        "    return\n";

    ssize_t written = write(
        descriptor,
        content,
        sizeof(content) - 1
    );

    close(descriptor);

    if (written != sizeof(content) - 1) {
        result = SB_ERROR;
        goto cleanup;
    }

    if (rename(original, renamed) != 0) {
        result = sb_system_error("rename");
        goto cleanup;
    }

    if (unlink(renamed) != 0) {
        result = sb_system_error("unlink");
        goto cleanup;
    }

    bool created = false;
    bool moved = false;
    bool deleted = false;

    int64_t deadline =
        sb_now_ns() + INT64_C(2000000000);

    while (sb_now_ns() < deadline) {
        int32_t status =
            shoebill_linux_watcher_poll(50);

        if (status < 0 &&
            status != SB_INTERRUPTED) {

            result = status;
            goto cleanup;
        }

        ShoebillLinuxWatchEvent event;

        while (
            shoebill_linux_watcher_next_event(
                &event
            ) == 1
        ) {
            if (event.watch_id != watch_id) {
                continue;
            }

            if (event.event_type ==
                SB_EVENT_CREATED) {

                created = true;
            }

            if (event.event_type ==
                SB_EVENT_RENAMED &&
                strcmp(
                    event.old_path,
                    original
                ) == 0 &&
                strcmp(
                    event.path,
                    renamed
                ) == 0) {

                moved = true;
            }

            if (event.event_type ==
                SB_EVENT_DELETED) {

                deleted = true;
            }
        }

        if (created && moved && deleted) {
            break;
        }
    }

    result =
        created && moved && deleted
            ? SB_OK
            : SB_ERROR;

cleanup:

    shoebill_linux_watcher_shutdown();

    unlink(original);
    unlink(renamed);

    rmdir(directory);

    return result;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_LINUX_WATCHER_TEST_MAIN

int main(void)
{
    printf(
        "Shoebill Linux watcher\n"
        "Backend: %s\n"
        "ABI: %u\n",
        shoebill_linux_watcher_backend(),
        shoebill_linux_watcher_abi_version()
    );

    printf(
        "Kernel watch limit: %lld\n",
        (long long)
            shoebill_linux_watcher_kernel_max_watches()
    );

    printf(
        "Kernel instance limit: %lld\n",
        (long long)
            shoebill_linux_watcher_kernel_max_instances()
    );

    printf(
        "Kernel queue limit: %lld\n",
        (long long)
            shoebill_linux_watcher_kernel_max_events()
    );

    int32_t failures =
        shoebill_linux_watcher_self_test();

    printf(
        "Unit tests: %u, failures: %d\n",
        shoebill_linux_watcher_self_test_count(),
        failures
    );

    int32_t integration =
        shoebill_linux_watcher_integration_test();

    printf(
        "Integration test: %s\n",
        integration == SB_OK
            ? "PASS"
            : "FAIL"
    );

    return failures == 0 &&
        integration == SB_OK
            ? EXIT_SUCCESS
            : EXIT_FAILURE;
}

#endif

#endif /* __linux__ */
