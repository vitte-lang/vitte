// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * FreeBSD Native Filesystem Watcher
 *
 * Language: C17
 * ABI version: 1
 *
 * Native backend:
 *   kqueue
 *   kevent
 *   EVFILT_VNODE
 *
 * Dependencies:
 *   FreeBSD libc
 *   POSIX
 */

#if !defined(__FreeBSD__)
#error "This watcher backend requires FreeBSD"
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
#include <dirent.h>
#include <time.h>

#include <sys/types.h>
#include <sys/event.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/param.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_WATCHER_ABI_VERSION 1
#define SB_WATCHER_MAX_WATCHES 4096
#define SB_WATCHER_MAX_EVENTS 8192
#define SB_WATCHER_MAX_PATH 4096
#define SB_WATCHER_MAX_ERROR 1024
#define SB_WATCHER_MAX_BATCH 256
#define SB_WATCHER_MAX_DEPTH 64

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
    SB_WATCHER_INTERRUPTED = -11,
    SB_WATCHER_NOT_READY = -12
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
    SB_EVENT_REVOKED = 12
};

/* ============================================================
 * Event masks
 * ============================================================ */

enum {
    SB_MASK_CREATED = 1u << 0,
    SB_MASK_MODIFIED = 1u << 1,
    SB_MASK_DELETED = 1u << 2,
    SB_MASK_RENAMED = 1u << 3,
    SB_MASK_ATTRIBUTES = 1u << 4,
    SB_MASK_REPLACED = 1u << 5,
    SB_MASK_ROOT = 1u << 6,
    SB_MASK_DIRECTORY = 1u << 7,
    SB_MASK_REVOKED = 1u << 8,

    SB_MASK_ALL = 0x1FFu
};

/* ============================================================
 * Watch flags
 * ============================================================ */

enum {
    SB_WATCH_RECURSIVE = 1u << 0,
    SB_WATCH_INCLUDE_HIDDEN = 1u << 1,
    SB_WATCH_INCLUDE_DIRECTORIES = 1u << 2,
    SB_WATCH_IGNORE_GIT = 1u << 3,
    SB_WATCH_IGNORE_BUILD = 1u << 4,
    SB_WATCH_IGNORE_TEMPORARY = 1u << 5,

    SB_WATCH_DEFAULT =
        SB_WATCH_RECURSIVE |
        SB_WATCH_INCLUDE_DIRECTORIES |
        SB_WATCH_IGNORE_GIT |
        SB_WATCH_IGNORE_BUILD |
        SB_WATCH_IGNORE_TEMPORARY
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
 * Filesystem metadata
 * ============================================================ */

typedef struct {
    uint64_t device;
    uint64_t inode;
    uint64_t size;

    uint32_t mode;
    uint32_t uid;
    uint32_t gid;

    int32_t type;

    int64_t modified_ns;
    int64_t changed_ns;

} ShoebillFreeBSDFileMetadata;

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

    uint32_t native_flags;

    char path[SB_WATCHER_MAX_PATH];
    char old_path[SB_WATCHER_MAX_PATH];

} ShoebillFreeBSDWatchEvent;

/* ============================================================
 * Watch entry
 * ============================================================ */

typedef struct {
    bool occupied;
    bool seen;

    int32_t id;
    int32_t root_id;
    int32_t descriptor;
    int32_t state;

    uint32_t flags;
    uint32_t event_mask;
    uint32_t depth;

    uint64_t generation;

    int64_t created_ns;
    int64_t last_event_ns;

    ShoebillFreeBSDFileMetadata metadata;

    char path[SB_WATCHER_MAX_PATH];

} ShoebillFreeBSDWatch;

/* ============================================================
 * Public watch information
 * ============================================================ */

typedef struct {
    int32_t id;
    int32_t root_id;
    int32_t state;
    int32_t file_type;

    uint32_t flags;
    uint32_t event_mask;
    uint32_t depth;

    uint64_t generation;
    uint64_t size;
    uint64_t inode;
    uint64_t device;

    int64_t created_ns;
    int64_t last_event_ns;

    char path[SB_WATCHER_MAX_PATH];

} ShoebillFreeBSDWatchInformation;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct {
    uint64_t registered_watches;
    uint64_t removed_watches;

    uint64_t native_events;
    uint64_t emitted_events;
    uint64_t consumed_events;
    uint64_t dropped_events;

    uint64_t created_events;
    uint64_t modified_events;
    uint64_t deleted_events;
    uint64_t renamed_events;
    uint64_t replaced_events;
    uint64_t attribute_events;
    uint64_t directory_events;

    uint64_t rescans;
    uint64_t failed_rescans;
    uint64_t poll_calls;
    uint64_t errors;

    int64_t initialized_ns;

} ShoebillFreeBSDWatcherStatistics;

/* ============================================================
 * Global context
 * ============================================================ */

typedef struct {
    bool initialized;
    bool overflow;

    int32_t queue_descriptor;
    int32_t next_id;

    uint64_t sequence;
    uint64_t generation;

    uint32_t watch_count;
    uint32_t queue_head;
    uint32_t queue_count;

    ShoebillFreeBSDWatch *watches;
    ShoebillFreeBSDWatchEvent *events;

    ShoebillFreeBSDWatcherStatistics statistics;

} ShoebillFreeBSDWatcherContext;

static ShoebillFreeBSDWatcherContext sb_watcher = {
    .queue_descriptor = -1,
    .next_id = 1
};

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char
    sb_last_error[SB_WATCHER_MAX_ERROR];

/* ============================================================
 * Time utilities
 * ============================================================ */

static int64_t
sb_timespec_ns(struct timespec value)
{
    if (value.tv_sec < 0 ||
        value.tv_nsec < 0 ||
        value.tv_nsec >= 1000000000L) {

        return -1;
    }

    if ((uint64_t)value.tv_sec >
        (uint64_t)INT64_MAX / UINT64_C(1000000000)) {

        return -1;
    }

    int64_t seconds =
        (int64_t)value.tv_sec *
        INT64_C(1000000000);

    if (seconds > INT64_MAX - value.tv_nsec) {
        return -1;
    }

    return seconds + value.tv_nsec;
}

static int64_t
sb_now_ns(void)
{
    struct timespec value;

    if (clock_gettime(CLOCK_MONOTONIC, &value) < 0) {
        return -1;
    }

    return sb_timespec_ns(value);
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_error(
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

    if (status < 0) {
        ++sb_watcher.statistics.errors;
    }

    return status;
}

static int32_t
sb_success(void)
{
    return sb_error(SB_WATCHER_OK, 0, "");
}

static int32_t
sb_native_error(int error)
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

        case EACCES:
        case EPERM:
            status = SB_WATCHER_PERMISSION;
            break;

        case ENOMEM:
            status = SB_WATCHER_NO_MEMORY;
            break;

        case EMFILE:
        case ENFILE:
            status = SB_WATCHER_LIMIT;
            break;

        case ENAMETOOLONG:
        case EOVERFLOW:
            status = SB_WATCHER_OVERFLOW;
            break;

        case EINTR:
            status = SB_WATCHER_INTERRUPTED;
            break;

        case EBUSY:
            status = SB_WATCHER_BUSY;
            break;

        case ENOSYS:
        case ENOTSUP:
            status = SB_WATCHER_UNSUPPORTED;
            break;

        default:
            status = SB_WATCHER_ERROR;
            break;
    }

    return sb_error(status, error, strerror(error));
}

int32_t
shoebill_freebsd_watcher_last_status(void)
{
    return sb_last_status;
}

int32_t
shoebill_freebsd_watcher_last_errno(void)
{
    return sb_last_errno;
}

const char *
shoebill_freebsd_watcher_last_error(void)
{
    return sb_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_copy(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (!destination ||
        !source ||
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

static int64_t
sb_output(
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
shoebill_freebsd_watcher_copy_last_error(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_output(
        sb_last_error,
        output,
        capacity
    );
}

/* ============================================================
 * Path utilities
 * ============================================================ */

static bool
sb_join_path(
    char *output,
    size_t capacity,
    const char *parent,
    const char *name
)
{
    if (!output ||
        !parent ||
        !parent[0] ||
        !name ||
        !name[0]) {

        return false;
    }

    size_t length = strlen(parent);

    int result = snprintf(
        output,
        capacity,
        "%s%s%s",
        parent,
        parent[length - 1] == '/' ? "" : "/",
        name
    );

    return result >= 0 &&
           (size_t)result < capacity;
}

static bool
sb_path_is_child(
    const char *parent,
    const char *child
)
{
    if (!parent || !child) {
        return false;
    }

    size_t length = strlen(parent);

    if (length == 0) {
        return false;
    }

    if (strcmp(parent, "/") == 0) {
        return child[0] == '/' &&
               child[1] != '\0';
    }

    return strncmp(parent, child, length) == 0 &&
           child[length] == '/';
}

static bool
sb_has_suffix(
    const char *value,
    const char *suffix
)
{
    size_t length = strlen(value);
    size_t suffix_length = strlen(suffix);

    if (suffix_length > length) {
        return false;
    }

    return strcmp(
        value + length - suffix_length,
        suffix
    ) == 0;
}

/* ============================================================
 * File filtering
 * ============================================================ */

static bool
sb_ignore_name(
    const char *name,
    uint32_t flags
)
{
    if (!name || !name[0]) {
        return true;
    }

    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {

        return true;
    }

    if (!(flags & SB_WATCH_INCLUDE_HIDDEN) &&
        name[0] == '.') {

        return true;
    }

    if (flags & SB_WATCH_IGNORE_GIT) {
        if (strcmp(name, ".git") == 0) {
            return true;
        }
    }

    if (flags & SB_WATCH_IGNORE_BUILD) {
        if (strcmp(name, "build") == 0 ||
            strcmp(name, "dist") == 0 ||
            strcmp(name, "target") == 0 ||
            strcmp(name, "node_modules") == 0 ||
            strcmp(name, ".cache") == 0 ||
            strcmp(name, "__pycache__") == 0) {

            return true;
        }
    }

    if (flags & SB_WATCH_IGNORE_TEMPORARY) {
        if (sb_has_suffix(name, ".tmp") ||
            sb_has_suffix(name, ".swp") ||
            sb_has_suffix(name, ".swo") ||
            sb_has_suffix(name, ".bak") ||
            sb_has_suffix(name, ".core") ||
            sb_has_suffix(name, "~") ||
            strcmp(name, ".DS_Store") == 0) {

            return true;
        }
    }

    return false;
}

/* ============================================================
 * Metadata
 * ============================================================ */

static int32_t
sb_file_type(mode_t mode)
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

static void
sb_metadata_from_stat(
    const struct stat *information,
    ShoebillFreeBSDFileMetadata *output
)
{
    memset(output, 0, sizeof(*output));

    output->device = (uint64_t)information->st_dev;
    output->inode = (uint64_t)information->st_ino;

    output->size =
        information->st_size > 0
            ? (uint64_t)information->st_size
            : 0;

    output->mode = (uint32_t)information->st_mode;
    output->uid = (uint32_t)information->st_uid;
    output->gid = (uint32_t)information->st_gid;

    output->type =
        sb_file_type(information->st_mode);

    output->modified_ns =
        sb_timespec_ns(information->st_mtim);

    output->changed_ns =
        sb_timespec_ns(information->st_ctim);
}

static bool
sb_read_metadata(
    const char *path,
    ShoebillFreeBSDFileMetadata *output
)
{
    struct stat information;

    if (lstat(path, &information) < 0) {
        return false;
    }

    sb_metadata_from_stat(
        &information,
        output
    );

    return true;
}

static bool
sb_same_identity(
    const ShoebillFreeBSDFileMetadata *left,
    const ShoebillFreeBSDFileMetadata *right
)
{
    return left->device == right->device &&
           left->inode == right->inode &&
           left->type == right->type;
}

static bool
sb_content_changed(
    const ShoebillFreeBSDFileMetadata *left,
    const ShoebillFreeBSDFileMetadata *right
)
{
    return left->size != right->size ||
           left->modified_ns != right->modified_ns;
}

static bool
sb_attributes_changed(
    const ShoebillFreeBSDFileMetadata *left,
    const ShoebillFreeBSDFileMetadata *right
)
{
    return left->mode != right->mode ||
           left->uid != right->uid ||
           left->gid != right->gid;
}

/* ============================================================
 * Watch lookup
 * ============================================================ */

static ShoebillFreeBSDWatch *
sb_find_watch(int32_t id)
{
    if (!sb_watcher.initialized || id <= 0) {
        return NULL;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied && watch->id == id) {
            return watch;
        }
    }

    return NULL;
}

static ShoebillFreeBSDWatch *
sb_find_path(
    int32_t root_id,
    const char *path
)
{
    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == root_id &&
            strcmp(watch->path, path) == 0) {

            return watch;
        }
    }

    return NULL;
}

static ShoebillFreeBSDWatch *
sb_find_free_watch(void)
{
    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (!sb_watcher.watches[i].occupied) {
            return &sb_watcher.watches[i];
        }
    }

    return NULL;
}

static int32_t
sb_allocate_id(void)
{
    /*
     * IDs are not reused during the current library lifetime.
     */

    if (sb_watcher.next_id <= 0 ||
        sb_watcher.next_id == INT32_MAX) {

        return SB_WATCHER_LIMIT;
    }

    return sb_watcher.next_id++;
}

/* ============================================================
 * Event masks
 * ============================================================ */

static uint32_t
sb_event_mask(int32_t event_type)
{
    switch (event_type) {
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

        default:
            return 0;
    }
}

/* ============================================================
 * Event queue
 * ============================================================ */

static void
sb_queue_push(
    const ShoebillFreeBSDWatchEvent *event
)
{
    if (sb_watcher.queue_count >=
        SB_WATCHER_MAX_EVENTS) {

        sb_watcher.overflow = true;

        ++sb_watcher.statistics.dropped_events;

        return;
    }

    uint32_t position =
        (sb_watcher.queue_head +
         sb_watcher.queue_count) %
        SB_WATCHER_MAX_EVENTS;

    sb_watcher.events[position] = *event;

    ++sb_watcher.queue_count;
    ++sb_watcher.statistics.emitted_events;
}

static void
sb_emit(
    ShoebillFreeBSDWatch *watch,
    int32_t event_type,
    uint32_t native_flags,
    int native_error,
    const char *old_path
)
{
    if (!watch) {
        return;
    }

    uint32_t mask = sb_event_mask(event_type);

    if (mask != 0 &&
        !(watch->event_mask & mask)) {

        return;
    }

    ShoebillFreeBSDWatchEvent event;

    memset(&event, 0, sizeof(event));

    event.watch_id = watch->root_id;
    event.event_type = event_type;
    event.file_type = watch->metadata.type;
    event.native_error = native_error;
    event.native_flags = native_flags;

    event.sequence = ++sb_watcher.sequence;
    event.timestamp_ns = sb_now_ns();
    event.size = watch->metadata.size;

    sb_copy(
        event.path,
        sizeof(event.path),
        watch->path
    );

    if (old_path) {
        sb_copy(
            event.old_path,
            sizeof(event.old_path),
            old_path
        );
    }

    watch->last_event_ns = event.timestamp_ns;
    ++watch->generation;

    switch (event_type) {
        case SB_EVENT_CREATED:
            ++sb_watcher.statistics.created_events;
            break;

        case SB_EVENT_MODIFIED:
            ++sb_watcher.statistics.modified_events;
            break;

        case SB_EVENT_DELETED:
            ++sb_watcher.statistics.deleted_events;
            break;

        case SB_EVENT_RENAMED:
            ++sb_watcher.statistics.renamed_events;
            break;

        case SB_EVENT_REPLACED:
            ++sb_watcher.statistics.replaced_events;
            break;

        case SB_EVENT_ATTRIBUTES:
            ++sb_watcher.statistics.attribute_events;
            break;

        case SB_EVENT_DIRECTORY_CHANGED:
            ++sb_watcher.statistics.directory_events;
            break;

        default:
            break;
    }

    sb_queue_push(&event);
}

static void
sb_emit_overflow(void)
{
    if (!sb_watcher.overflow ||
        sb_watcher.queue_count >=
            SB_WATCHER_MAX_EVENTS) {

        return;
    }

    ShoebillFreeBSDWatchEvent event;

    memset(&event, 0, sizeof(event));

    event.event_type = SB_EVENT_OVERFLOW;
    event.sequence = ++sb_watcher.sequence;
    event.timestamp_ns = sb_now_ns();

    sb_watcher.overflow = false;

    sb_queue_push(&event);
}

/* ============================================================
 * Native event registration
 * ============================================================ */

static uint32_t
sb_native_event_flags(void)
{
    return NOTE_DELETE |
           NOTE_WRITE |
           NOTE_EXTEND |
           NOTE_ATTRIB |
           NOTE_LINK |
           NOTE_RENAME |
           NOTE_REVOKE;
}

static int32_t
sb_register_descriptor(
    ShoebillFreeBSDWatch *watch
)
{
    int flags =
        O_RDONLY |
        O_NONBLOCK |
        O_CLOEXEC |
        O_NOFOLLOW;

#ifdef O_EVTONLY
    flags |= O_EVTONLY;
#endif

    if (watch->metadata.type == SB_FILE_DIRECTORY) {
        flags |= O_DIRECTORY;
    }

    int descriptor = open(watch->path, flags);

    if (descriptor < 0) {
        return sb_native_error(errno);
    }

    /*
     * Verify the opened object to reduce path replacement races.
     */

    struct stat information;

    if (fstat(descriptor, &information) < 0) {
        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    ShoebillFreeBSDFileMetadata metadata;

    sb_metadata_from_stat(
        &information,
        &metadata
    );

    if (!sb_same_identity(
            &watch->metadata,
            &metadata
        )) {

        close(descriptor);

        return sb_error(
            SB_WATCHER_BUSY,
            EAGAIN,
            "Filesystem object changed during registration"
        );
    }

    struct kevent change;

    EV_SET(
        &change,
        (uintptr_t)descriptor,
        EVFILT_VNODE,
        EV_ADD | EV_ENABLE | EV_CLEAR,
        sb_native_event_flags(),
        0,
        (void *)(uintptr_t)watch->id
    );

    if (kevent(
            sb_watcher.queue_descriptor,
            &change,
            1,
            NULL,
            0,
            NULL
        ) < 0) {

        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    watch->descriptor = descriptor;
    watch->state = SB_STATE_ACTIVE;
    watch->metadata = metadata;

    return SB_WATCHER_OK;
}

static void
sb_unregister_descriptor(
    ShoebillFreeBSDWatch *watch
)
{
    if (!watch || watch->descriptor < 0) {
        return;
    }

    struct kevent change;

    EV_SET(
        &change,
        (uintptr_t)watch->descriptor,
        EVFILT_VNODE,
        EV_DELETE,
        0,
        0,
        NULL
    );

    kevent(
        sb_watcher.queue_descriptor,
        &change,
        1,
        NULL,
        0,
        NULL
    );

    close(watch->descriptor);

    watch->descriptor = -1;
}

/* ============================================================
 * Watch registration
 * ============================================================ */

static int32_t
sb_add_entry(
    const char *path,
    int32_t root_id,
    uint32_t flags,
    uint32_t event_mask,
    uint32_t depth,
    bool emit_created
)
{
    if (depth > SB_WATCHER_MAX_DEPTH) {
        return SB_WATCHER_LIMIT;
    }

    if (root_id > 0) {
        ShoebillFreeBSDWatch *existing =
            sb_find_path(root_id, path);

        if (existing) {
            existing->seen = true;

            return existing->id;
        }
    }

    ShoebillFreeBSDFileMetadata metadata;

    if (!sb_read_metadata(path, &metadata)) {
        return sb_native_error(errno);
    }

    /*
     * Never follow symbolic links.
     * Special files are deliberately excluded.
     */

    if (metadata.type != SB_FILE_REGULAR &&
        metadata.type != SB_FILE_DIRECTORY) {

        return SB_WATCHER_UNSUPPORTED;
    }

    ShoebillFreeBSDWatch *watch =
        sb_find_free_watch();

    if (!watch) {
        return SB_WATCHER_LIMIT;
    }

    int32_t id = sb_allocate_id();

    if (id < 0) {
        return id;
    }

    memset(watch, 0, sizeof(*watch));

    watch->occupied = true;
    watch->seen = true;

    watch->id = id;
    watch->root_id = root_id > 0 ? root_id : id;
    watch->descriptor = -1;
    watch->state = SB_STATE_ACTIVE;

    watch->flags = flags;
    watch->event_mask = event_mask;
    watch->depth = depth;

    watch->metadata = metadata;
    watch->created_ns = sb_now_ns();

    if (!sb_copy(
            watch->path,
            sizeof(watch->path),
            path
        )) {

        memset(watch, 0, sizeof(*watch));

        return SB_WATCHER_OVERFLOW;
    }

    int32_t status =
        sb_register_descriptor(watch);

    if (status != SB_WATCHER_OK) {
        memset(watch, 0, sizeof(*watch));

        return status;
    }

    ++sb_watcher.watch_count;
    ++sb_watcher.statistics.registered_watches;

    if (emit_created) {
        sb_emit(
            watch,
            SB_EVENT_CREATED,
            0,
            0,
            NULL
        );
    }

    return id;
}

/* ============================================================
 * Watch removal
 * ============================================================ */

static void
sb_remove_entry(ShoebillFreeBSDWatch *watch)
{
    if (!watch || !watch->occupied) {
        return;
    }

    sb_unregister_descriptor(watch);

    memset(watch, 0, sizeof(*watch));

    if (sb_watcher.watch_count > 0) {
        --sb_watcher.watch_count;
    }

    ++sb_watcher.statistics.removed_watches;
}

static void
sb_remove_descendants(
    int32_t root_id,
    const char *parent,
    bool emit_deleted
)
{
    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied ||
            watch->root_id != root_id ||
            !sb_path_is_child(parent, watch->path)) {

            continue;
        }

        if (emit_deleted) {
            sb_emit(
                watch,
                SB_EVENT_DELETED,
                0,
                0,
                NULL
            );
        }

        sb_remove_entry(watch);
    }
}

/* ============================================================
 * Refresh existing watch
 * ============================================================ */

static int32_t
sb_refresh_entry(
    ShoebillFreeBSDWatch *watch,
    bool emit_changes
)
{
    ShoebillFreeBSDFileMetadata current;

    if (!sb_read_metadata(
            watch->path,
            &current
        )) {

        return sb_native_error(errno);
    }

    if (!sb_same_identity(
            &watch->metadata,
            &current
        )) {

        if (watch->metadata.type ==
            SB_FILE_DIRECTORY) {

            sb_remove_descendants(
                watch->root_id,
                watch->path,
                emit_changes
            );
        }

        sb_unregister_descriptor(watch);

        watch->metadata = current;

        if (current.type != SB_FILE_REGULAR &&
            current.type != SB_FILE_DIRECTORY) {

            watch->state = SB_STATE_ERROR;

            return SB_WATCHER_UNSUPPORTED;
        }

        int32_t status =
            sb_register_descriptor(watch);

        if (status != SB_WATCHER_OK) {
            watch->state = SB_STATE_ERROR;

            return status;
        }

        if (emit_changes) {
            sb_emit(
                watch,
                SB_EVENT_REPLACED,
                0,
                0,
                NULL
            );
        }

        return SB_WATCHER_OK;
    }

    bool content_changed =
        sb_content_changed(
            &watch->metadata,
            &current
        );

    bool attributes_changed =
        sb_attributes_changed(
            &watch->metadata,
            &current
        );

    watch->metadata = current;

    if (watch->descriptor < 0) {
        int32_t status =
            sb_register_descriptor(watch);

        if (status != SB_WATCHER_OK) {
            watch->state = SB_STATE_ERROR;

            return status;
        }
    }

    if (emit_changes && content_changed) {
        sb_emit(
            watch,
            SB_EVENT_MODIFIED,
            0,
            0,
            NULL
        );
    }

    if (emit_changes && attributes_changed) {
        sb_emit(
            watch,
            SB_EVENT_ATTRIBUTES,
            0,
            0,
            NULL
        );
    }

    return SB_WATCHER_OK;
}

/* ============================================================
 * Recursive directory scanning
 * ============================================================ */

static int32_t
sb_scan_directory(
    const char *path,
    int32_t root_id,
    uint32_t flags,
    uint32_t event_mask,
    uint32_t depth,
    bool emit_changes
)
{
    if (depth >= SB_WATCHER_MAX_DEPTH) {
        return SB_WATCHER_LIMIT;
    }

    int descriptor = open(
        path,
        O_RDONLY |
        O_DIRECTORY |
        O_NOFOLLOW |
        O_CLOEXEC
    );

    if (descriptor < 0) {
        return sb_native_error(errno);
    }

    DIR *directory = fdopendir(descriptor);

    if (!directory) {
        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    int32_t status = SB_WATCHER_OK;

    for (;;) {
        errno = 0;

        struct dirent *entry =
            readdir(directory);

        if (!entry) {
            if (errno != 0) {
                status = sb_native_error(errno);
            }

            break;
        }

        if (sb_ignore_name(
                entry->d_name,
                flags
            )) {

            continue;
        }

        char child[SB_WATCHER_MAX_PATH];

        if (!sb_join_path(
                child,
                sizeof(child),
                path,
                entry->d_name
            )) {

            status = SB_WATCHER_OVERFLOW;
            break;
        }

        ShoebillFreeBSDFileMetadata metadata;

        if (!sb_read_metadata(
                child,
                &metadata
            )) {

            if (errno == ENOENT) {
                continue;
            }

            status = sb_native_error(errno);
            break;
        }

        if (metadata.type != SB_FILE_REGULAR &&
            metadata.type != SB_FILE_DIRECTORY) {

            continue;
        }

        bool is_directory =
            metadata.type == SB_FILE_DIRECTORY;

        if (is_directory &&
            !(flags & SB_WATCH_RECURSIVE) &&
            !(flags & SB_WATCH_INCLUDE_DIRECTORIES)) {

            continue;
        }

        ShoebillFreeBSDWatch *existing =
            sb_find_path(root_id, child);

        if (existing) {
            existing->seen = true;

            status = sb_refresh_entry(
                existing,
                emit_changes
            );

            if (status != SB_WATCHER_OK) {
                break;
            }

        } else {
            int32_t id = sb_add_entry(
                child,
                root_id,
                flags,
                event_mask,
                depth + 1,
                emit_changes
            );

            if (id < 0) {
                status = id;
                break;
            }
        }

        if (is_directory &&
            (flags & SB_WATCH_RECURSIVE)) {

            status = sb_scan_directory(
                child,
                root_id,
                flags,
                event_mask,
                depth + 1,
                emit_changes
            );

            if (status != SB_WATCHER_OK) {
                break;
            }
        }
    }

    closedir(directory);

    return status;
}

/* ============================================================
 * Root resynchronization
 * ============================================================ */

static int32_t
sb_rescan_root(
    ShoebillFreeBSDWatch *root,
    bool emit_changes
)
{
    if (!root ||
        root->id != root->root_id) {

        return SB_WATCHER_INVALID;
    }

    if (root->state == SB_STATE_PAUSED) {
        return SB_WATCHER_OK;
    }

    ++sb_watcher.statistics.rescans;

    ShoebillFreeBSDFileMetadata metadata;

    if (!sb_read_metadata(
            root->path,
            &metadata
        )) {

        int error = errno;

        if (error == ENOENT || error == ENOTDIR) {
            if (root->state != SB_STATE_MISSING) {
                sb_unregister_descriptor(root);

                sb_remove_descendants(
                    root->id,
                    root->path,
                    emit_changes
                );

                root->state = SB_STATE_MISSING;

                if (emit_changes) {
                    sb_emit(
                        root,
                        SB_EVENT_ROOT_LOST,
                        0,
                        error,
                        NULL
                    );
                }
            }

            return SB_WATCHER_OK;
        }

        ++sb_watcher.statistics.failed_rescans;

        return sb_native_error(error);
    }

    if (root->state == SB_STATE_MISSING) {
        root->metadata = metadata;

        int32_t status =
            sb_register_descriptor(root);

        if (status != SB_WATCHER_OK) {
            ++sb_watcher.statistics.failed_rescans;

            return status;
        }

        if (emit_changes) {
            sb_emit(
                root,
                SB_EVENT_ROOT_RESTORED,
                0,
                0,
                NULL
            );
        }
    }

    int32_t status = sb_refresh_entry(
        root,
        emit_changes
    );

    if (status != SB_WATCHER_OK) {
        ++sb_watcher.statistics.failed_rescans;

        return status;
    }

    if (root->metadata.type != SB_FILE_DIRECTORY) {
        return SB_WATCHER_OK;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == root->id) {

            watch->seen = watch->id == root->id;
        }
    }

    status = sb_scan_directory(
        root->path,
        root->id,
        root->flags,
        root->event_mask,
        0,
        emit_changes
    );

    if (status != SB_WATCHER_OK) {
        /*
         * An incomplete scan must not produce false deletions.
         */

        ++sb_watcher.statistics.failed_rescans;

        return status;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied ||
            watch->root_id != root->id ||
            watch->id == root->id ||
            watch->seen) {

            continue;
        }

        if (emit_changes) {
            sb_emit(
                watch,
                SB_EVENT_DELETED,
                0,
                0,
                NULL
            );
        }

        sb_remove_entry(watch);
    }

    return SB_WATCHER_OK;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_init(void)
{
    if (sb_watcher.initialized) {
        return SB_WATCHER_OK;
    }

    int descriptor = kqueue();

    if (descriptor < 0) {
        return sb_native_error(errno);
    }

    if (fcntl(
            descriptor,
            F_SETFD,
            FD_CLOEXEC
        ) < 0) {

        int error = errno;

        close(descriptor);

        return sb_native_error(error);
    }

    ShoebillFreeBSDWatch *watches = calloc(
        SB_WATCHER_MAX_WATCHES,
        sizeof(*watches)
    );

    if (!watches) {
        close(descriptor);

        return SB_WATCHER_NO_MEMORY;
    }

    ShoebillFreeBSDWatchEvent *events = calloc(
        SB_WATCHER_MAX_EVENTS,
        sizeof(*events)
    );

    if (!events) {
        free(watches);
        close(descriptor);

        return SB_WATCHER_NO_MEMORY;
    }

    memset(&sb_watcher, 0, sizeof(sb_watcher));

    sb_watcher.queue_descriptor = descriptor;
    sb_watcher.next_id = 1;

    sb_watcher.watches = watches;
    sb_watcher.events = events;

    sb_watcher.statistics.initialized_ns =
        sb_now_ns();

    sb_watcher.initialized = true;

    return sb_success();
}

bool
shoebill_freebsd_watcher_initialized(void)
{
    return sb_watcher.initialized;
}

/* ============================================================
 * Shutdown
 * ============================================================ */

void
shoebill_freebsd_watcher_shutdown(void)
{
    if (!sb_watcher.initialized) {
        return;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied) {
            sb_remove_entry(
                &sb_watcher.watches[i]
            );
        }
    }

    close(sb_watcher.queue_descriptor);

    free(sb_watcher.watches);
    free(sb_watcher.events);

    memset(&sb_watcher, 0, sizeof(sb_watcher));

    sb_watcher.queue_descriptor = -1;
    sb_watcher.next_id = 1;
}

/* ============================================================
 * Public watch registration
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_add_ex(
    const char *path,
    uint32_t flags,
    uint32_t event_mask
)
{
    if (!path || !path[0] ||
        (flags & ~UINT32_C(63)) ||
        (event_mask & ~SB_MASK_ALL)) {

        return SB_WATCHER_INVALID;
    }

    if (!sb_watcher.initialized) {
        int32_t status =
            shoebill_freebsd_watcher_init();

        if (status != SB_WATCHER_OK) {
            return status;
        }
    }

    struct stat original;

    if (lstat(path, &original) < 0) {
        return sb_native_error(errno);
    }

    if (S_ISLNK(original.st_mode)) {
        return SB_WATCHER_UNSUPPORTED;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_native_error(errno);
    }

    if (strlen(resolved) >= SB_WATCHER_MAX_PATH) {
        free(resolved);

        return SB_WATCHER_OVERFLOW;
    }

    int32_t id = sb_add_entry(
        resolved,
        0,
        flags,
        event_mask,
        0,
        false
    );

    free(resolved);

    if (id < 0) {
        return id;
    }

    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (root->metadata.type == SB_FILE_DIRECTORY) {
        int32_t status =
            sb_rescan_root(root, false);

        if (status != SB_WATCHER_OK) {
            sb_remove_descendants(
                id,
                root->path,
                false
            );

            sb_remove_entry(root);

            return status;
        }
    }

    sb_success();

    return id;
}

int32_t
shoebill_freebsd_watcher_add(
    const char *path,
    bool recursive
)
{
    uint32_t flags = SB_WATCH_DEFAULT;

    if (!recursive) {
        flags &= ~SB_WATCH_RECURSIVE;
    }

    return shoebill_freebsd_watcher_add_ex(
        path,
        flags,
        SB_MASK_ALL
    );
}

int32_t
shoebill_freebsd_watcher_watch_file(
    const char *path
)
{
    if (!path) {
        return SB_WATCHER_INVALID;
    }

    struct stat information;

    if (lstat(path, &information) < 0) {
        return sb_native_error(errno);
    }

    if (!S_ISREG(information.st_mode)) {
        return SB_WATCHER_INVALID;
    }

    return shoebill_freebsd_watcher_add_ex(
        path,
        0,
        SB_MASK_ALL
    );
}

int32_t
shoebill_freebsd_watcher_watch_directory(
    const char *path
)
{
    if (!path) {
        return SB_WATCHER_INVALID;
    }

    struct stat information;

    if (lstat(path, &information) < 0) {
        return sb_native_error(errno);
    }

    if (!S_ISDIR(information.st_mode)) {
        return SB_WATCHER_INVALID;
    }

    return shoebill_freebsd_watcher_add(
        path,
        false
    );
}

int32_t
shoebill_freebsd_watcher_watch_project(
    const char *path
)
{
    if (!path) {
        return SB_WATCHER_INVALID;
    }

    struct stat information;

    if (lstat(path, &information) < 0) {
        return sb_native_error(errno);
    }

    if (!S_ISDIR(information.st_mode)) {
        return SB_WATCHER_INVALID;
    }

    return shoebill_freebsd_watcher_add_ex(
        path,
        SB_WATCH_DEFAULT,
        SB_MASK_ALL
    );
}

/* ============================================================
 * Byte-based Vitte interface
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_add_bytes(
    const uint8_t *path,
    uint64_t length,
    uint32_t flags,
    uint32_t event_mask
)
{
    if (!path ||
        length == 0 ||
        length >= SB_WATCHER_MAX_PATH ||
        memchr(path, 0, (size_t)length)) {

        return SB_WATCHER_INVALID;
    }

    char buffer[SB_WATCHER_MAX_PATH];

    memcpy(buffer, path, (size_t)length);

    buffer[length] = '\0';

    return shoebill_freebsd_watcher_add_ex(
        buffer,
        flags,
        event_mask
    );
}

/* ============================================================
 * Public removal
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_remove(int32_t id)
{
    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (!root || root->id != root->root_id) {
        return SB_WATCHER_NOT_FOUND;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == id &&
            watch->id != id) {

            sb_remove_entry(watch);
        }
    }

    sb_remove_entry(root);

    return sb_success();
}

void
shoebill_freebsd_watcher_remove_all(void)
{
    if (!sb_watcher.initialized) {
        return;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied) {
            sb_remove_entry(
                &sb_watcher.watches[i]
            );
        }
    }
}

/* ============================================================
 * Native event processing
 * ============================================================ */

static void
sb_process_native_event(
    const struct kevent *event,
    int32_t *dirty_roots,
    uint32_t *dirty_count
)
{
    if (event->filter != EVFILT_VNODE) {
        return;
    }

    int32_t id =
        (int32_t)(uintptr_t)event->udata;

    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    if (!watch ||
        watch->state != SB_STATE_ACTIVE ||
        watch->descriptor < 0 ||
        event->ident !=
            (uintptr_t)watch->descriptor) {

        return;
    }

    ++sb_watcher.statistics.native_events;

    uint32_t flags = event->fflags;

    if (event->flags & EV_ERROR) {
        sb_emit(
            watch,
            SB_EVENT_ERROR,
            flags,
            (int)event->data,
            NULL
        );

        return;
    }

    if (flags & NOTE_REVOKE) {
        sb_emit(
            watch,
            SB_EVENT_REVOKED,
            flags,
            0,
            NULL
        );

        sb_unregister_descriptor(watch);

        watch->state = SB_STATE_ERROR;
    }

    if (flags & NOTE_RENAME) {
        /*
         * kqueue does not provide the destination pathname.
         * Do not fabricate a rename destination.
         */

        sb_emit(
            watch,
            SB_EVENT_RENAMED,
            flags,
            0,
            watch->path
        );
    }

    if (flags & (NOTE_WRITE | NOTE_EXTEND)) {
        if (watch->metadata.type ==
            SB_FILE_DIRECTORY) {

            sb_emit(
                watch,
                SB_EVENT_DIRECTORY_CHANGED,
                flags,
                0,
                NULL
            );

        } else {
            sb_emit(
                watch,
                SB_EVENT_MODIFIED,
                flags,
                0,
                NULL
            );
        }
    }

    if (flags & (NOTE_ATTRIB | NOTE_LINK)) {
        sb_emit(
            watch,
            SB_EVENT_ATTRIBUTES,
            flags,
            0,
            NULL
        );
    }

    /*
     * Rescan once per root after processing the native batch.
     */

    for (uint32_t i = 0; i < *dirty_count; ++i) {
        if (dirty_roots[i] == watch->root_id) {
            return;
        }
    }

    if (*dirty_count < SB_WATCHER_MAX_BATCH) {
        dirty_roots[*dirty_count] =
            watch->root_id;

        ++(*dirty_count);
    }
}

/* ============================================================
 * Polling
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_poll(
    int32_t timeout_ms
)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    if (timeout_ms < -1) {
        return SB_WATCHER_INVALID;
    }

    ++sb_watcher.statistics.poll_calls;

    /*
     * Missing roots require periodic checks because their
     * original vnode descriptors no longer exist.
     */

    bool has_missing_root = false;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id &&
            (watch->state == SB_STATE_MISSING ||
             watch->state == SB_STATE_ERROR)) {

            has_missing_root = true;
            break;
        }
    }

    if (has_missing_root &&
        (timeout_ms < 0 || timeout_ms > 250)) {

        timeout_ms = 250;
    }

    struct timespec timeout;

    struct timespec *timeout_pointer = NULL;

    if (timeout_ms >= 0) {
        timeout.tv_sec = timeout_ms / 1000;

        timeout.tv_nsec =
            (long)(timeout_ms % 1000) *
            1000000L;

        timeout_pointer = &timeout;
    }

    struct kevent events[SB_WATCHER_MAX_BATCH];

    int received = kevent(
        sb_watcher.queue_descriptor,
        NULL,
        0,
        events,
        SB_WATCHER_MAX_BATCH,
        timeout_pointer
    );

    if (received < 0) {
        if (errno == EINTR) {
            return 0;
        }

        return sb_native_error(errno);
    }

    int32_t dirty_roots[SB_WATCHER_MAX_BATCH];

    uint32_t dirty_count = 0;

    for (int i = 0; i < received; ++i) {
        sb_process_native_event(
            &events[i],
            dirty_roots,
            &dirty_count
        );
    }

    for (uint32_t i = 0; i < dirty_count; ++i) {
        ShoebillFreeBSDWatch *root =
            sb_find_watch(dirty_roots[i]);

        if (!root) {
            continue;
        }

        int32_t status =
            sb_rescan_root(root, true);

        if (status != SB_WATCHER_OK) {
            sb_emit(
                root,
                SB_EVENT_ERROR,
                0,
                sb_last_errno,
                NULL
            );
        }
    }

    if (has_missing_root) {
        for (uint32_t i = 0;
             i < SB_WATCHER_MAX_WATCHES;
             ++i) {

            ShoebillFreeBSDWatch *root =
                &sb_watcher.watches[i];

            if (root->occupied &&
                root->id == root->root_id &&
                (root->state == SB_STATE_MISSING ||
                 root->state == SB_STATE_ERROR)) {

                sb_rescan_root(root, true);
            }
        }
    }

    sb_emit_overflow();

    return received;
}

int32_t
shoebill_freebsd_watcher_update(void)
{
    return shoebill_freebsd_watcher_poll(0);
}

/* ============================================================
 * Manual resynchronization
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_resync(int32_t id)
{
    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (!root || root->id != root->root_id) {
        return SB_WATCHER_NOT_FOUND;
    }

    return sb_rescan_root(root, true);
}

int32_t
shoebill_freebsd_watcher_resync_all(void)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    int32_t failures = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id) {

            if (sb_rescan_root(
                    watch,
                    true
                ) != SB_WATCHER_OK) {

                ++failures;
            }
        }
    }

    return failures;
}

/* ============================================================
 * Pause and resume
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_pause(int32_t id)
{
    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (!root || root->id != root->root_id) {
        return SB_WATCHER_NOT_FOUND;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == id) {

            sb_unregister_descriptor(watch);

            watch->state = SB_STATE_PAUSED;
        }
    }

    return SB_WATCHER_OK;
}

int32_t
shoebill_freebsd_watcher_resume(int32_t id)
{
    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (!root || root->id != root->root_id) {
        return SB_WATCHER_NOT_FOUND;
    }

    if (root->state != SB_STATE_PAUSED) {
        return SB_WATCHER_OK;
    }

    root->state = SB_STATE_MISSING;

    return sb_rescan_root(root, true);
}

int32_t
shoebill_freebsd_watcher_pause_all(void)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id) {

            shoebill_freebsd_watcher_pause(
                watch->id
            );
        }
    }

    return SB_WATCHER_OK;
}

int32_t
shoebill_freebsd_watcher_resume_all(void)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    int32_t failures = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id &&
            watch->state == SB_STATE_PAUSED) {

            if (shoebill_freebsd_watcher_resume(
                    watch->id
                ) != SB_WATCHER_OK) {

                ++failures;
            }
        }
    }

    return failures;
}

/* ============================================================
 * Event mask configuration
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_set_event_mask(
    int32_t id,
    uint32_t mask
)
{
    if (mask & ~SB_MASK_ALL) {
        return SB_WATCHER_INVALID;
    }

    ShoebillFreeBSDWatch *root =
        sb_find_watch(id);

    if (!root || root->id != root->root_id) {
        return SB_WATCHER_NOT_FOUND;
    }

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == id) {

            watch->event_mask = mask;
        }
    }

    return SB_WATCHER_OK;
}

uint32_t
shoebill_freebsd_watcher_event_mask(
    int32_t id
)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch ? watch->event_mask : 0;
}

/* ============================================================
 * Event consumption
 * ============================================================ */

uint32_t
shoebill_freebsd_watcher_pending_events(void)
{
    return sb_watcher.queue_count;
}

bool
shoebill_freebsd_watcher_has_events(void)
{
    return sb_watcher.queue_count != 0 ||
           sb_watcher.overflow;
}

bool
shoebill_freebsd_watcher_overflowed(void)
{
    return sb_watcher.overflow;
}

int32_t
shoebill_freebsd_watcher_peek_event(
    ShoebillFreeBSDWatchEvent *output
)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    if (!output) {
        return SB_WATCHER_INVALID;
    }

    sb_emit_overflow();

    if (sb_watcher.queue_count == 0) {
        return 0;
    }

    *output =
        sb_watcher.events[sb_watcher.queue_head];

    return 1;
}

int32_t
shoebill_freebsd_watcher_next_event(
    ShoebillFreeBSDWatchEvent *output
)
{
    int32_t status =
        shoebill_freebsd_watcher_peek_event(
            output
        );

    if (status != 1) {
        return status;
    }

    sb_watcher.queue_head =
        (sb_watcher.queue_head + 1) %
        SB_WATCHER_MAX_EVENTS;

    --sb_watcher.queue_count;

    ++sb_watcher.statistics.consumed_events;

    sb_emit_overflow();

    return 1;
}

int32_t
shoebill_freebsd_watcher_discard_event(void)
{
    ShoebillFreeBSDWatchEvent event;

    return shoebill_freebsd_watcher_next_event(
        &event
    );
}

int32_t
shoebill_freebsd_watcher_read_events(
    ShoebillFreeBSDWatchEvent *output,
    uint32_t capacity
)
{
    if (!output && capacity != 0) {
        return SB_WATCHER_INVALID;
    }

    uint32_t count = 0;

    while (count < capacity) {
        int32_t status =
            shoebill_freebsd_watcher_next_event(
                &output[count]
            );

        if (status < 0) {
            return count > 0
                ? (int32_t)count
                : status;
        }

        if (status == 0) {
            break;
        }

        ++count;
    }

    return (int32_t)count;
}

void
shoebill_freebsd_watcher_clear_events(void)
{
    sb_watcher.queue_head = 0;
    sb_watcher.queue_count = 0;
    sb_watcher.overflow = false;
}

/* ============================================================
 * Vitte-compatible event extraction
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_next_event_fields(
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
        !old_path) {

        return SB_WATCHER_INVALID;
    }

    ShoebillFreeBSDWatchEvent event;

    int32_t status =
        shoebill_freebsd_watcher_peek_event(
            &event
        );

    if (status != 1) {
        return status;
    }

    if (strlen(event.path) >= path_capacity ||
        strlen(event.old_path) >= old_path_capacity) {

        /*
         * Leave the event queued if the caller's buffer
         * is too small.
         */

        return SB_WATCHER_BUFFER_SMALL;
    }

    status =
        shoebill_freebsd_watcher_next_event(
            &event
        );

    if (status != 1) {
        return status;
    }

    *watch_id = event.watch_id;
    *event_type = event.event_type;
    *file_type = event.file_type;
    *sequence = event.sequence;
    *timestamp_ns = event.timestamp_ns;
    *size = event.size;

    memcpy(
        path,
        event.path,
        strlen(event.path) + 1
    );

    memcpy(
        old_path,
        event.old_path,
        strlen(event.old_path) + 1
    );

    return 1;
}

/* ============================================================
 * Watch queries
 * ============================================================ */

bool
shoebill_freebsd_watcher_exists(int32_t id)
{
    return sb_find_watch(id) != NULL;
}

bool
shoebill_freebsd_watcher_active(int32_t id)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch &&
           watch->state == SB_STATE_ACTIVE;
}

bool
shoebill_freebsd_watcher_paused(int32_t id)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch &&
           watch->state == SB_STATE_PAUSED;
}

bool
shoebill_freebsd_watcher_missing(int32_t id)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch &&
           watch->state == SB_STATE_MISSING;
}

bool
shoebill_freebsd_watcher_recursive(int32_t id)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch &&
           (watch->flags & SB_WATCH_RECURSIVE);
}

int32_t
shoebill_freebsd_watcher_state(int32_t id)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch
        ? watch->state
        : SB_WATCHER_NOT_FOUND;
}

uint32_t
shoebill_freebsd_watcher_count(void)
{
    return sb_watcher.watch_count;
}

uint32_t
shoebill_freebsd_watcher_root_count(void)
{
    if (!sb_watcher.initialized) {
        return 0;
    }

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id) {

            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_freebsd_watcher_entry_count(int32_t id)
{
    if (!sb_watcher.initialized) {
        return 0;
    }

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->root_id == id) {

            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_freebsd_watcher_active_count(void)
{
    if (!sb_watcher.initialized) {
        return 0;
    }

    uint32_t count = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        if (sb_watcher.watches[i].occupied &&
            sb_watcher.watches[i].state ==
                SB_STATE_ACTIVE) {

            ++count;
        }
    }

    return count;
}

uint32_t
shoebill_freebsd_watcher_available(void)
{
    return SB_WATCHER_MAX_WATCHES -
           sb_watcher.watch_count;
}

/* ============================================================
 * Path queries
 * ============================================================ */

int64_t
shoebill_freebsd_watcher_copy_path(
    int32_t id,
    uint8_t *output,
    uint64_t capacity
)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    if (!watch) {
        return SB_WATCHER_NOT_FOUND;
    }

    return sb_output(
        watch->path,
        output,
        capacity
    );
}

int32_t
shoebill_freebsd_watcher_find_path(
    const char *path
)
{
    if (!sb_watcher.initialized ||
        !path ||
        !path[0]) {

        return SB_WATCHER_INVALID;
    }

    char *resolved = realpath(path, NULL);

    const char *candidate =
        resolved ? resolved : path;

    int32_t result = SB_WATCHER_NOT_FOUND;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (watch->occupied &&
            watch->id == watch->root_id &&
            strcmp(watch->path, candidate) == 0) {

            result = watch->id;

            break;
        }
    }

    free(resolved);

    return result;
}

/* ============================================================
 * Watch information
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_information(
    int32_t id,
    ShoebillFreeBSDWatchInformation *output
)
{
    if (!output) {
        return SB_WATCHER_INVALID;
    }

    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    if (!watch) {
        return SB_WATCHER_NOT_FOUND;
    }

    memset(output, 0, sizeof(*output));

    output->id = watch->id;
    output->root_id = watch->root_id;
    output->state = watch->state;
    output->file_type = watch->metadata.type;

    output->flags = watch->flags;
    output->event_mask = watch->event_mask;
    output->depth = watch->depth;

    output->generation = watch->generation;
    output->size = watch->metadata.size;
    output->inode = watch->metadata.inode;
    output->device = watch->metadata.device;

    output->created_ns = watch->created_ns;
    output->last_event_ns = watch->last_event_ns;

    sb_copy(
        output->path,
        sizeof(output->path),
        watch->path
    );

    return SB_WATCHER_OK;
}

uint64_t
shoebill_freebsd_watcher_generation(
    int32_t id
)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch ? watch->generation : 0;
}

int64_t
shoebill_freebsd_watcher_last_event_ns(
    int32_t id
)
{
    ShoebillFreeBSDWatch *watch =
        sb_find_watch(id);

    return watch
        ? watch->last_event_ns
        : SB_WATCHER_NOT_FOUND;
}

/* ============================================================
 * Watch enumeration
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_root_at(
    uint32_t index
)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    uint32_t current = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied ||
            watch->id != watch->root_id) {

            continue;
        }

        if (current == index) {
            return watch->id;
        }

        ++current;
    }

    return SB_WATCHER_NOT_FOUND;
}

int32_t
shoebill_freebsd_watcher_entry_at(
    int32_t root_id,
    uint32_t index
)
{
    if (!sb_watcher.initialized) {
        return SB_WATCHER_NOT_READY;
    }

    uint32_t current = 0;

    for (uint32_t i = 0;
         i < SB_WATCHER_MAX_WATCHES;
         ++i) {

        ShoebillFreeBSDWatch *watch =
            &sb_watcher.watches[i];

        if (!watch->occupied ||
            watch->root_id != root_id) {

            continue;
        }

        if (current == index) {
            return watch->id;
        }

        ++current;
    }

    return SB_WATCHER_NOT_FOUND;
}

/* ============================================================
 * Event classification
 * ============================================================ */

bool
shoebill_freebsd_watcher_event_is_content(
    int32_t event_type
)
{
    return event_type == SB_EVENT_MODIFIED ||
           event_type == SB_EVENT_REPLACED;
}

bool
shoebill_freebsd_watcher_event_is_structural(
    int32_t event_type
)
{
    return event_type == SB_EVENT_CREATED ||
           event_type == SB_EVENT_DELETED ||
           event_type == SB_EVENT_RENAMED ||
           event_type == SB_EVENT_REPLACED ||
           event_type == SB_EVENT_DIRECTORY_CHANGED;
}

bool
shoebill_freebsd_watcher_event_is_error(
    int32_t event_type
)
{
    return event_type == SB_EVENT_ERROR ||
           event_type == SB_EVENT_OVERFLOW ||
           event_type == SB_EVENT_REVOKED;
}

bool
shoebill_freebsd_watcher_event_requires_reload(
    int32_t event_type
)
{
    return event_type == SB_EVENT_MODIFIED ||
           event_type == SB_EVENT_REPLACED ||
           event_type == SB_EVENT_ROOT_RESTORED;
}

bool
shoebill_freebsd_watcher_event_requires_rescan(
    int32_t event_type
)
{
    return event_type == SB_EVENT_OVERFLOW ||
           event_type == SB_EVENT_DIRECTORY_CHANGED ||
           event_type == SB_EVENT_ROOT_RESTORED;
}

/* ============================================================
 * Native flag classification
 * ============================================================ */

bool
shoebill_freebsd_watcher_native_write(
    uint32_t flags
)
{
    return (flags & NOTE_WRITE) != 0;
}

bool
shoebill_freebsd_watcher_native_extend(
    uint32_t flags
)
{
    return (flags & NOTE_EXTEND) != 0;
}

bool
shoebill_freebsd_watcher_native_delete(
    uint32_t flags
)
{
    return (flags & NOTE_DELETE) != 0;
}

bool
shoebill_freebsd_watcher_native_rename(
    uint32_t flags
)
{
    return (flags & NOTE_RENAME) != 0;
}

bool
shoebill_freebsd_watcher_native_attributes(
    uint32_t flags
)
{
    return (flags & NOTE_ATTRIB) != 0;
}

bool
shoebill_freebsd_watcher_native_revoke(
    uint32_t flags
)
{
    return (flags & NOTE_REVOKE) != 0;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_freebsd_watcher_statistics(
    ShoebillFreeBSDWatcherStatistics *output
)
{
    if (!output) {
        return SB_WATCHER_INVALID;
    }

    *output = sb_watcher.statistics;

    return SB_WATCHER_OK;
}

void
shoebill_freebsd_watcher_reset_statistics(void)
{
    int64_t initialized =
        sb_watcher.statistics.initialized_ns;

    memset(
        &sb_watcher.statistics,
        0,
        sizeof(sb_watcher.statistics)
    );

    sb_watcher.statistics.initialized_ns =
        initialized;
}

uint64_t
shoebill_freebsd_watcher_total_native_events(void)
{
    return sb_watcher.statistics.native_events;
}

uint64_t
shoebill_freebsd_watcher_total_events(void)
{
    return sb_watcher.statistics.emitted_events;
}

uint64_t
shoebill_freebsd_watcher_dropped_events(void)
{
    return sb_watcher.statistics.dropped_events;
}

uint64_t
shoebill_freebsd_watcher_total_rescans(void)
{
    return sb_watcher.statistics.rescans;
}

uint64_t
shoebill_freebsd_watcher_failed_rescans(void)
{
    return sb_watcher.statistics.failed_rescans;
}

uint64_t
shoebill_freebsd_watcher_memory_usage(void)
{
    if (!sb_watcher.initialized) {
        return sizeof(sb_watcher);
    }

    return sizeof(sb_watcher) +
        (uint64_t)SB_WATCHER_MAX_WATCHES *
            sizeof(ShoebillFreeBSDWatch) +
        (uint64_t)SB_WATCHER_MAX_EVENTS *
            sizeof(ShoebillFreeBSDWatchEvent);
}

/* ============================================================
 * Event descriptions
 * ============================================================ */

const char *
shoebill_freebsd_watcher_event_name(
    int32_t event_type
)
{
    switch (event_type) {
        case SB_EVENT_NONE:
            return "NONE";

        case SB_EVENT_CREATED:
            return "CREATED";

        case SB_EVENT_MODIFIED:
            return "MODIFIED";

        case SB_EVENT_DELETED:
            return "DELETED";

        case SB_EVENT_RENAMED:
            return "RENAMED";

        case SB_EVENT_ATTRIBUTES:
            return "ATTRIBUTES";

        case SB_EVENT_REPLACED:
            return "REPLACED";

        case SB_EVENT_OVERFLOW:
            return "OVERFLOW";

        case SB_EVENT_ERROR:
            return "ERROR";

        case SB_EVENT_ROOT_LOST:
            return "ROOT_LOST";

        case SB_EVENT_ROOT_RESTORED:
            return "ROOT_RESTORED";

        case SB_EVENT_DIRECTORY_CHANGED:
            return "DIRECTORY_CHANGED";

        case SB_EVENT_REVOKED:
            return "REVOKED";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_freebsd_watcher_state_name(
    int32_t state
)
{
    switch (state) {
        case SB_STATE_FREE:
            return "FREE";

        case SB_STATE_ACTIVE:
            return "ACTIVE";

        case SB_STATE_PAUSED:
            return "PAUSED";

        case SB_STATE_MISSING:
            return "MISSING";

        case SB_STATE_ERROR:
            return "ERROR";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_freebsd_watcher_file_type_name(
    int32_t type
)
{
    switch (type) {
        case SB_FILE_REGULAR:
            return "REGULAR";

        case SB_FILE_DIRECTORY:
            return "DIRECTORY";

        case SB_FILE_SYMLINK:
            return "SYMLINK";

        case SB_FILE_OTHER:
            return "OTHER";

        default:
            return "UNKNOWN";
    }
}

const char *
shoebill_freebsd_watcher_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_WATCHER_OK:
            return "OK";

        case SB_WATCHER_ERROR:
            return "ERROR";

        case SB_WATCHER_INVALID:
            return "INVALID";

        case SB_WATCHER_NOT_FOUND:
            return "NOT_FOUND";

        case SB_WATCHER_LIMIT:
            return "LIMIT";

        case SB_WATCHER_NO_MEMORY:
            return "NO_MEMORY";

        case SB_WATCHER_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_WATCHER_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SB_WATCHER_OVERFLOW:
            return "OVERFLOW";

        case SB_WATCHER_PERMISSION:
            return "PERMISSION";

        case SB_WATCHER_BUSY:
            return "BUSY";

        case SB_WATCHER_INTERRUPTED:
            return "INTERRUPTED";

        case SB_WATCHER_NOT_READY:
            return "NOT_READY";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Backend capabilities
 * ============================================================ */

const char *
shoebill_freebsd_watcher_backend(void)
{
    return "FreeBSD kqueue/EVFILT_VNODE";
}

bool
shoebill_freebsd_watcher_native_notifications(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_recursive(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_rename_detection(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_rename_destination(void)
{
    return false;
}

bool
shoebill_freebsd_watcher_supports_attributes(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_replacement(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_root_recovery(void)
{
    return true;
}

bool
shoebill_freebsd_watcher_supports_symlink_following(void)
{
    return false;
}

bool
shoebill_freebsd_watcher_supports_background_thread(void)
{
    return false;
}

/* ============================================================
 * ABI
 * ============================================================ */

uint32_t
shoebill_freebsd_watcher_abi_version(void)
{
    return SB_WATCHER_ABI_VERSION;
}

uint32_t
shoebill_freebsd_watcher_max_watches(void)
{
    return SB_WATCHER_MAX_WATCHES;
}

uint32_t
shoebill_freebsd_watcher_max_events(void)
{
    return SB_WATCHER_MAX_EVENTS;
}

uint32_t
shoebill_freebsd_watcher_max_path(void)
{
    return SB_WATCHER_MAX_PATH;
}

uint32_t
shoebill_freebsd_watcher_max_depth(void)
{
    return SB_WATCHER_MAX_DEPTH;
}

uint64_t
shoebill_freebsd_watcher_event_size(void)
{
    return sizeof(ShoebillFreeBSDWatchEvent);
}

uint64_t
shoebill_freebsd_watcher_information_size(void)
{
    return sizeof(ShoebillFreeBSDWatchInformation);
}

uint64_t
shoebill_freebsd_watcher_statistics_size(void)
{
    return sizeof(ShoebillFreeBSDWatcherStatistics);
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_test_path_join(void)
{
    char output[128];

    return sb_join_path(
        output,
        sizeof(output),
        "/usr/local",
        "bin"
    ) &&
    strcmp(output, "/usr/local/bin") == 0;
}

static bool
sb_test_root_path_join(void)
{
    char output[128];

    return sb_join_path(
        output,
        sizeof(output),
        "/",
        "tmp"
    ) &&
    strcmp(output, "/tmp") == 0;
}

static bool
sb_test_child_path(void)
{
    return sb_path_is_child(
        "/project",
        "/project/src/main.vit"
    );
}

static bool
sb_test_unrelated_path(void)
{
    return !sb_path_is_child(
        "/project",
        "/project2/main.vit"
    );
}

static bool
sb_test_root_child(void)
{
    return sb_path_is_child(
        "/",
        "/tmp"
    );
}

static bool
sb_test_suffix(void)
{
    return sb_has_suffix("main.vit", ".vit") &&
           !sb_has_suffix("main.c", ".vit");
}

static bool
sb_test_git_filter(void)
{
    return sb_ignore_name(
        ".git",
        SB_WATCH_INCLUDE_HIDDEN |
        SB_WATCH_IGNORE_GIT
    );
}

static bool
sb_test_build_filter(void)
{
    return sb_ignore_name(
        "build",
        SB_WATCH_IGNORE_BUILD
    );
}

static bool
sb_test_temporary_filter(void)
{
    return sb_ignore_name(
        "main.vit.swp",
        SB_WATCH_IGNORE_TEMPORARY
    );
}

static bool
sb_test_source_filter(void)
{
    return !sb_ignore_name(
        "main.vit",
        SB_WATCH_DEFAULT
    );
}

static bool
sb_test_hidden_filter(void)
{
    return sb_ignore_name(
        ".hidden",
        0
    );
}

static bool
sb_test_hidden_enabled(void)
{
    return !sb_ignore_name(
        ".hidden",
        SB_WATCH_INCLUDE_HIDDEN
    );
}

static bool
sb_test_metadata_identity(void)
{
    ShoebillFreeBSDFileMetadata left = {
        .device = 1,
        .inode = 10,
        .type = SB_FILE_REGULAR
    };

    ShoebillFreeBSDFileMetadata right = left;

    return sb_same_identity(&left, &right);
}

static bool
sb_test_metadata_replacement(void)
{
    ShoebillFreeBSDFileMetadata left = {
        .device = 1,
        .inode = 10,
        .type = SB_FILE_REGULAR
    };

    ShoebillFreeBSDFileMetadata right = left;

    right.inode = 11;

    return !sb_same_identity(&left, &right);
}

static bool
sb_test_content_change(void)
{
    ShoebillFreeBSDFileMetadata left = {
        .size = 10
    };

    ShoebillFreeBSDFileMetadata right = {
        .size = 20
    };

    return sb_content_changed(&left, &right);
}

static bool
sb_test_attribute_change(void)
{
    ShoebillFreeBSDFileMetadata left = {
        .mode = 0644
    };

    ShoebillFreeBSDFileMetadata right = {
        .mode = 0600
    };

    return sb_attributes_changed(&left, &right);
}

static bool
sb_test_event_mask(void)
{
    return sb_event_mask(SB_EVENT_CREATED) ==
           SB_MASK_CREATED;
}

static bool
sb_test_event_name(void)
{
    return strcmp(
        shoebill_freebsd_watcher_event_name(
            SB_EVENT_MODIFIED
        ),
        "MODIFIED"
    ) == 0;
}

static bool
sb_test_event_classification(void)
{
    return shoebill_freebsd_watcher_event_is_content(
        SB_EVENT_MODIFIED
    ) &&
    shoebill_freebsd_watcher_event_is_structural(
        SB_EVENT_CREATED
    );
}

static bool
sb_test_native_flags(void)
{
    return shoebill_freebsd_watcher_native_write(
        NOTE_WRITE | NOTE_EXTEND
    ) &&
    shoebill_freebsd_watcher_native_extend(
        NOTE_WRITE | NOTE_EXTEND
    );
}

static bool
sb_test_clock(void)
{
    int64_t first = sb_now_ns();
    int64_t second = sb_now_ns();

    return first >= 0 && second >= first;
}

static bool
sb_test_abi(void)
{
    return shoebill_freebsd_watcher_abi_version() ==
           SB_WATCHER_ABI_VERSION;
}

static bool
sb_test_native_capability(void)
{
    return
        shoebill_freebsd_watcher_native_notifications() &&
        shoebill_freebsd_watcher_supports_recursive();
}

static bool
sb_test_output_size(void)
{
    return sb_output(
        "Shoebill",
        NULL,
        0
    ) == 8;
}

static bool
sb_test_output_small_buffer(void)
{
    uint8_t output[2];

    return sb_output(
        "Shoebill",
        output,
        sizeof(output)
    ) == SB_WATCHER_BUFFER_SMALL;
}

/* ============================================================
 * Integration test
 * ============================================================ */

static bool
sb_test_native_integration(void)
{
    /*
     * Run only with an isolated watcher context.
     */

    if (sb_watcher.initialized) {
        return false;
    }

    char directory[] =
        "/tmp/shoebill-watcher-XXXXXX";

    if (!mkdtemp(directory)) {
        return false;
    }

    char path[SB_WATCHER_MAX_PATH];

    bool success = false;

    int descriptor = -1;
    int32_t id = -1;

    if (!sb_join_path(
            path,
            sizeof(path),
            directory,
            "document.vit"
        )) {

        rmdir(directory);

        return false;
    }

    if (shoebill_freebsd_watcher_init() !=
        SB_WATCHER_OK) {

        goto cleanup;
    }

    id = shoebill_freebsd_watcher_watch_project(
        directory
    );

    if (id < 0) {
        goto cleanup;
    }

    descriptor = open(
        path,
        O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC,
        0600
    );

    if (descriptor < 0) {
        goto cleanup;
    }

    const char source[] =
        "proc main()\n"
        "    println(\"Shoebill\")\n";

    if (write(
            descriptor,
            source,
            sizeof(source) - 1
        ) != (ssize_t)(sizeof(source) - 1)) {

        goto cleanup;
    }

    close(descriptor);

    descriptor = -1;

    bool created = false;

    for (uint32_t attempt = 0;
         attempt < 20 && !created;
         ++attempt) {

        if (shoebill_freebsd_watcher_poll(100) < 0) {
            goto cleanup;
        }

        ShoebillFreeBSDWatchEvent event;

        while (
            shoebill_freebsd_watcher_next_event(
                &event
            ) == 1
        ) {
            if (event.event_type == SB_EVENT_CREATED &&
                strcmp(event.path, path) == 0) {

                created = true;
            }
        }
    }

    if (!created) {
        goto cleanup;
    }

    if (unlink(path) < 0) {
        goto cleanup;
    }

    bool deleted = false;

    for (uint32_t attempt = 0;
         attempt < 20 && !deleted;
         ++attempt) {

        if (shoebill_freebsd_watcher_poll(100) < 0) {
            goto cleanup;
        }

        ShoebillFreeBSDWatchEvent event;

        while (
            shoebill_freebsd_watcher_next_event(
                &event
            ) == 1
        ) {
            if (event.event_type == SB_EVENT_DELETED &&
                strcmp(event.path, path) == 0) {

                deleted = true;
            }
        }
    }

    success = created && deleted;

cleanup:

    if (descriptor >= 0) {
        close(descriptor);
    }

    if (id > 0) {
        shoebill_freebsd_watcher_remove(id);
    }

    shoebill_freebsd_watcher_shutdown();

    unlink(path);
    rmdir(directory);

    return success;
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillFreeBSDWatcherTest;

static const ShoebillFreeBSDWatcherTest sb_tests[] = {
    {"path_join", sb_test_path_join},
    {"root_path_join", sb_test_root_path_join},
    {"child_path", sb_test_child_path},
    {"unrelated_path", sb_test_unrelated_path},
    {"root_child", sb_test_root_child},
    {"suffix", sb_test_suffix},
    {"git_filter", sb_test_git_filter},
    {"build_filter", sb_test_build_filter},
    {"temporary_filter", sb_test_temporary_filter},
    {"source_filter", sb_test_source_filter},
    {"hidden_filter", sb_test_hidden_filter},
    {"hidden_enabled", sb_test_hidden_enabled},
    {"metadata_identity", sb_test_metadata_identity},
    {"metadata_replacement", sb_test_metadata_replacement},
    {"content_change", sb_test_content_change},
    {"attribute_change", sb_test_attribute_change},
    {"event_mask", sb_test_event_mask},
    {"event_name", sb_test_event_name},
    {"event_classification", sb_test_event_classification},
    {"native_flags", sb_test_native_flags},
    {"clock", sb_test_clock},
    {"abi", sb_test_abi},
    {"native_capability", sb_test_native_capability},
    {"output_size", sb_test_output_size},
    {"output_small_buffer", sb_test_output_small_buffer}
};

uint32_t
shoebill_freebsd_watcher_self_test_count(void)
{
    return sizeof(sb_tests) / sizeof(sb_tests[0]);
}

int32_t
shoebill_freebsd_watcher_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_watcher_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_freebsd_watcher_integration_test(void)
{
    if (sb_watcher.initialized) {
        return SB_WATCHER_BUSY;
    }

    return sb_test_native_integration() ? 0 : 1;
}

int32_t
shoebill_freebsd_watcher_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_watcher_self_test_count();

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

#ifdef SHOEBILL_FREEBSD_WATCHER_TEST_MAIN

int main(void)
{
    printf("Shoebill FreeBSD Filesystem Watcher\n");
    printf("==================================\n\n");

    printf(
        "Backend: %s\n",
        shoebill_freebsd_watcher_backend()
    );

    printf(
        "ABI: %u\n",
        shoebill_freebsd_watcher_abi_version()
    );

    printf(
        "Maximum watches: %u\n",
        shoebill_freebsd_watcher_max_watches()
    );

    printf(
        "Maximum events: %u\n\n",
        shoebill_freebsd_watcher_max_events()
    );

    int32_t failures =
        shoebill_freebsd_watcher_self_test_verbose();

    int32_t integration =
        shoebill_freebsd_watcher_integration_test();

    printf(
        "\n[%s] native integration\n",
        integration == 0 ? "PASS" : "FAIL"
    );

    if (integration != 0) {
        ++failures;
    }

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
