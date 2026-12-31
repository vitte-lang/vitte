// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * POSIX filesystem backend
 *
 * File: native/posix/filesystem.c
 * Standard: C17 / POSIX.1-2008
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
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
#include <dirent.h>
#include <time.h>
#include <inttypes.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/mman.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_FS_ABI_VERSION 1
#define SB_FS_MAX_PATH 4096
#define SB_FS_MAX_NAME 256
#define SB_FS_MAX_DEPTH 64
#define SB_FS_COPY_BUFFER 65536
#define SB_FS_MAX_TRANSFER INT64_MAX

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_FS_OK = 0,
    SB_FS_EOF = 1,

    SB_FS_ERROR = -1,
    SB_FS_INVALID = -2,
    SB_FS_NOT_FOUND = -3,
    SB_FS_PERMISSION = -4,
    SB_FS_EXISTS = -5,
    SB_FS_NO_MEMORY = -6,
    SB_FS_OVERFLOW = -7,
    SB_FS_UNSUPPORTED = -8,
    SB_FS_NOT_DIRECTORY = -9,
    SB_FS_IS_DIRECTORY = -10,
    SB_FS_NOT_EMPTY = -11,
    SB_FS_NO_SPACE = -12,
    SB_FS_INTERRUPTED = -13,
    SB_FS_BUSY = -14,
    SB_FS_BUFFER_SMALL = -15,
    SB_FS_READ_ONLY = -16,
    SB_FS_TOO_MANY_FILES = -17,
    SB_FS_CROSS_DEVICE = -18,
    SB_FS_SYMLINK_LOOP = -19,
    SB_FS_WOULD_BLOCK = -20,
    SB_FS_LIMIT = -21
};

/* ============================================================
 * File types
 * ============================================================ */

enum {
    SB_FS_TYPE_UNKNOWN = 0,
    SB_FS_TYPE_REGULAR = 1,
    SB_FS_TYPE_DIRECTORY = 2,
    SB_FS_TYPE_SYMLINK = 3,
    SB_FS_TYPE_FIFO = 4,
    SB_FS_TYPE_SOCKET = 5,
    SB_FS_TYPE_CHARACTER = 6,
    SB_FS_TYPE_BLOCK = 7
};

/* ============================================================
 * Open flags
 * ============================================================ */

#define SB_FS_OPEN_READ       UINT32_C(1)
#define SB_FS_OPEN_WRITE      UINT32_C(2)
#define SB_FS_OPEN_CREATE     UINT32_C(4)
#define SB_FS_OPEN_TRUNCATE   UINT32_C(8)
#define SB_FS_OPEN_APPEND     UINT32_C(16)
#define SB_FS_OPEN_EXCLUSIVE  UINT32_C(32)
#define SB_FS_OPEN_NONBLOCK   UINT32_C(64)
#define SB_FS_OPEN_NOFOLLOW   UINT32_C(128)
#define SB_FS_OPEN_DIRECTORY  UINT32_C(256)
#define SB_FS_OPEN_SYNC       UINT32_C(512)

#define SB_FS_OPEN_ALL UINT32_C(1023)

/* ============================================================
 * Copy flags
 * ============================================================ */

#define SB_FS_COPY_OVERWRITE      UINT32_C(1)
#define SB_FS_COPY_PERMISSIONS    UINT32_C(2)
#define SB_FS_COPY_TIMESTAMPS     UINT32_C(4)
#define SB_FS_COPY_SYNC           UINT32_C(8)

#define SB_FS_COPY_ALL UINT32_C(15)

/* ============================================================
 * Access flags
 * ============================================================ */

#define SB_FS_ACCESS_READ     UINT32_C(1)
#define SB_FS_ACCESS_WRITE    UINT32_C(2)
#define SB_FS_ACCESS_EXECUTE  UINT32_C(4)

/* ============================================================
 * Seek origins
 * ============================================================ */

enum {
    SB_FS_SEEK_START = 0,
    SB_FS_SEEK_CURRENT = 1,
    SB_FS_SEEK_END = 2
};

/* ============================================================
 * Memory protection
 * ============================================================ */

#define SB_FS_PROTECT_READ  UINT32_C(1)
#define SB_FS_PROTECT_WRITE UINT32_C(2)

#define SB_FS_MAP_SHARED  UINT32_C(1)
#define SB_FS_MAP_PRIVATE UINT32_C(2)

/* ============================================================
 * Public structures
 * ============================================================ */

typedef struct {
    uint32_t type;
    uint32_t permissions;

    uint32_t uid;
    uint32_t gid;

    uint64_t size;
    uint64_t allocated_size;

    uint64_t device;
    uint64_t inode;
    uint64_t links;

    int64_t access_time_ns;
    int64_t modification_time_ns;
    int64_t change_time_ns;

    bool hidden;
    bool executable;
    bool symbolic_link;

} ShoebillPosixFileInformation;

typedef struct {
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;

    uint64_t block_size;
    uint64_t fragment_size;

    uint64_t total_inodes;
    uint64_t free_inodes;
    uint64_t available_inodes;

    uint64_t maximum_name_length;

    bool read_only;
    bool no_setuid;

} ShoebillPosixFilesystemInformation;

typedef struct {
    uint32_t type;
    uint32_t permissions;

    uint64_t inode;
    uint64_t size;

    bool hidden;

    char name[SB_FS_MAX_NAME];
    char path[SB_FS_MAX_PATH];

} ShoebillPosixDirectoryEntry;

typedef struct {
    DIR *handle;

    char path[SB_FS_MAX_PATH];

    uint64_t entries_read;
    bool finished;

} ShoebillPosixDirectory;

typedef struct {
    void *address;

    uint64_t length;
    uint64_t offset;

    uint32_t protection;
    uint32_t flags;

} ShoebillPosixMapping;

typedef struct {
    uint64_t files;
    uint64_t directories;
    uint64_t symbolic_links;
    uint64_t other_entries;

    uint64_t total_bytes;
    uint64_t allocated_bytes;

    uint64_t errors;

    bool truncated;

} ShoebillPosixTreeInformation;

/* ============================================================
 * Thread-local errors
 * ============================================================ */

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;
static _Thread_local char sb_last_error[512];

static int32_t sb_status_from_errno(int value)
{
    switch (value) {
        case 0:
            return SB_FS_OK;

        case EINVAL:
        case EBADF:
            return SB_FS_INVALID;

        case ENOENT:
            return SB_FS_NOT_FOUND;

        case EACCES:
        case EPERM:
            return SB_FS_PERMISSION;

        case EEXIST:
            return SB_FS_EXISTS;

        case ENOMEM:
            return SB_FS_NO_MEMORY;

        case EOVERFLOW:
        case EFBIG:
        case ENAMETOOLONG:
            return SB_FS_OVERFLOW;

        case ENOSYS:
        case ENOTSUP:
            return SB_FS_UNSUPPORTED;

        case ENOTDIR:
            return SB_FS_NOT_DIRECTORY;

        case EISDIR:
            return SB_FS_IS_DIRECTORY;

        case ENOTEMPTY:
            return SB_FS_NOT_EMPTY;

        case ENOSPC:
        case EDQUOT:
            return SB_FS_NO_SPACE;

        case EINTR:
            return SB_FS_INTERRUPTED;

        case EBUSY:
            return SB_FS_BUSY;

        case EROFS:
            return SB_FS_READ_ONLY;

        case EMFILE:
        case ENFILE:
            return SB_FS_TOO_MANY_FILES;

        case EXDEV:
            return SB_FS_CROSS_DEVICE;

        case ELOOP:
            return SB_FS_SYMLINK_LOOP;

        case EAGAIN:
            return SB_FS_WOULD_BLOCK;

#if EWOULDBLOCK != EAGAIN
        case EWOULDBLOCK:
            return SB_FS_WOULD_BLOCK;
#endif

        default:
            return SB_FS_ERROR;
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
        sb_status_from_errno(saved),
        saved,
        message
    );
}

static void sb_clear_error(void)
{
    sb_last_status = SB_FS_OK;
    sb_last_errno = 0;
    sb_last_error[0] = '\0';
}

/* ============================================================
 * Integer utilities
 * ============================================================ */

static uint64_t sb_saturating_add(
    uint64_t left,
    uint64_t right
)
{
    if (UINT64_MAX - left < right) {
        return UINT64_MAX;
    }

    return left + right;
}

static uint64_t sb_saturating_multiply(
    uint64_t left,
    uint64_t right
)
{
    if (right != 0 &&
        left > UINT64_MAX / right) {

        return UINT64_MAX;
    }

    return left * right;
}

static bool sb_valid_offset(int64_t value)
{
    if (value < 0) {
        return false;
    }

    off_t converted = (off_t)value;

    return converted >= 0 &&
        (uint64_t)converted == (uint64_t)value;
}

static int64_t sb_timespec_ns(struct timespec value)
{
    const int64_t scale = INT64_C(1000000000);

    if (value.tv_sec > INT64_MAX / scale) {
        return INT64_MAX;
    }

    if (value.tv_sec < INT64_MIN / scale) {
        return INT64_MIN;
    }

    int64_t seconds = (int64_t)value.tv_sec * scale;

    if (value.tv_nsec > 0 &&
        seconds > INT64_MAX - value.tv_nsec) {

        return INT64_MAX;
    }

    return seconds + value.tv_nsec;
}

/* ============================================================
 * Path validation
 * ============================================================ */

static bool sb_valid_path(const char *path)
{
    return path &&
        path[0] &&
        strlen(path) < SB_FS_MAX_PATH;
}

static bool sb_copy_path(
    char *destination,
    const char *source
)
{
    if (!destination || !sb_valid_path(source)) {
        return false;
    }

    memcpy(destination, source, strlen(source) + 1);

    return true;
}

static bool sb_join_path(
    char *output,
    const char *parent,
    const char *name
)
{
    if (!output ||
        !sb_valid_path(parent) ||
        !name) {

        return false;
    }

    size_t length = strlen(parent);

    int written = snprintf(
        output,
        SB_FS_MAX_PATH,
        "%s%s%s",
        parent,
        parent[length - 1] == '/' ? "" : "/",
        name
    );

    return written >= 0 &&
        written < SB_FS_MAX_PATH;
}

static const char *sb_basename(const char *path)
{
    const char *separator = strrchr(path, '/');

    return separator
        ? separator + 1
        : path;
}

static bool sb_parent_path(
    const char *path,
    char *output
)
{
    if (!sb_copy_path(output, path)) {
        return false;
    }

    size_t length = strlen(output);

    while (length > 1 &&
           output[length - 1] == '/') {

        output[--length] = '\0';
    }

    char *separator = strrchr(output, '/');

    if (!separator) {
        strcpy(output, ".");
        return true;
    }

    if (separator == output) {
        output[1] = '\0';
    } else {
        *separator = '\0';
    }

    return true;
}

static int64_t sb_output_string(
    const char *value,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!value) {
        return SB_FS_INVALID;
    }

    size_t length = strlen(value);

    if (!output && capacity == 0) {
        return (int64_t)length;
    }

    if (!output || capacity <= length) {
        return SB_FS_BUFFER_SMALL;
    }

    memcpy(output, value, length + 1);

    return (int64_t)length;
}

/* ============================================================
 * Path API
 * ============================================================ */

bool shoebill_posix_fs_path_valid(const char *path)
{
    return sb_valid_path(path);
}

bool shoebill_posix_fs_path_absolute(const char *path)
{
    return path && path[0] == '/';
}

int64_t shoebill_posix_fs_path_join(
    const char *parent,
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_FS_MAX_PATH];

    if (!sb_join_path(path, parent, name)) {
        return SB_FS_INVALID;
    }

    return sb_output_string(path, output, capacity);
}

int64_t shoebill_posix_fs_path_parent(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    char parent[SB_FS_MAX_PATH];

    if (!sb_parent_path(path, parent)) {
        return SB_FS_INVALID;
    }

    return sb_output_string(parent, output, capacity);
}

int64_t shoebill_posix_fs_path_basename(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    char copy[SB_FS_MAX_PATH];

    sb_copy_path(copy, path);

    size_t length = strlen(copy);

    while (length > 1 &&
           copy[length - 1] == '/') {

        copy[--length] = '\0';
    }

    if (strcmp(copy, "/") == 0) {
        return sb_output_string(
            "/",
            output,
            capacity
        );
    }

    return sb_output_string(
        sb_basename(copy),
        output,
        capacity
    );
}

int64_t shoebill_posix_fs_path_extension(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    const char *name = sb_basename(path);
    const char *extension = strrchr(name, '.');

    if (!extension || extension == name) {
        extension = "";
    } else {
        ++extension;
    }

    return sb_output_string(
        extension,
        output,
        capacity
    );
}

int64_t shoebill_posix_fs_realpath(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_system_error("realpath");
    }

    int64_t result = sb_output_string(
        resolved,
        output,
        capacity
    );

    free(resolved);

    return result;
}

int64_t shoebill_posix_fs_working_directory(
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_FS_MAX_PATH];

    if (!getcwd(path, sizeof(path))) {
        return sb_system_error("getcwd");
    }

    return sb_output_string(
        path,
        output,
        capacity
    );
}

int32_t shoebill_posix_fs_change_directory(
    const char *path
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    if (chdir(path) != 0) {
        return sb_system_error("chdir");
    }

    return SB_FS_OK;
}

/* ============================================================
 * File type detection
 * ============================================================ */

static uint32_t sb_file_type(mode_t mode)
{
    if (S_ISREG(mode)) {
        return SB_FS_TYPE_REGULAR;
    }

    if (S_ISDIR(mode)) {
        return SB_FS_TYPE_DIRECTORY;
    }

    if (S_ISLNK(mode)) {
        return SB_FS_TYPE_SYMLINK;
    }

    if (S_ISFIFO(mode)) {
        return SB_FS_TYPE_FIFO;
    }

    if (S_ISSOCK(mode)) {
        return SB_FS_TYPE_SOCKET;
    }

    if (S_ISCHR(mode)) {
        return SB_FS_TYPE_CHARACTER;
    }

    if (S_ISBLK(mode)) {
        return SB_FS_TYPE_BLOCK;
    }

    return SB_FS_TYPE_UNKNOWN;
}

bool shoebill_posix_fs_exists(const char *path)
{
    struct stat information;

    return sb_valid_path(path) &&
        lstat(path, &information) == 0;
}

bool shoebill_posix_fs_is_file(const char *path)
{
    struct stat information;

    return sb_valid_path(path) &&
        stat(path, &information) == 0 &&
        S_ISREG(information.st_mode);
}

bool shoebill_posix_fs_is_directory(const char *path)
{
    struct stat information;

    return sb_valid_path(path) &&
        stat(path, &information) == 0 &&
        S_ISDIR(information.st_mode);
}

bool shoebill_posix_fs_is_symlink(const char *path)
{
    struct stat information;

    return sb_valid_path(path) &&
        lstat(path, &information) == 0 &&
        S_ISLNK(information.st_mode);
}

bool shoebill_posix_fs_is_hidden(const char *path)
{
    if (!sb_valid_path(path)) {
        return false;
    }

    const char *name = sb_basename(path);

    return name[0] == '.' &&
        strcmp(name, ".") != 0 &&
        strcmp(name, "..") != 0;
}

int32_t shoebill_posix_fs_type(
    const char *path,
    bool follow_links
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    struct stat information;

    int result = follow_links
        ? stat(path, &information)
        : lstat(path, &information);

    if (result != 0) {
        return sb_system_error("stat");
    }

    return (int32_t)sb_file_type(
        information.st_mode
    );
}

/* ============================================================
 * Metadata
 * ============================================================ */

static void sb_fill_information(
    const struct stat *native,
    const char *path,
    ShoebillPosixFileInformation *output
)
{
    memset(output, 0, sizeof(*output));

    output->type = sb_file_type(native->st_mode);

    output->permissions =
        (uint32_t)(native->st_mode & 07777);

    output->uid = (uint32_t)native->st_uid;
    output->gid = (uint32_t)native->st_gid;

    output->size = native->st_size >= 0
        ? (uint64_t)native->st_size
        : 0;

    output->allocated_size =
        native->st_blocks >= 0
            ? sb_saturating_multiply(
                (uint64_t)native->st_blocks,
                512
            )
            : 0;

    output->device = (uint64_t)native->st_dev;
    output->inode = (uint64_t)native->st_ino;
    output->links = (uint64_t)native->st_nlink;

#if defined(__APPLE__)

    output->access_time_ns =
        sb_timespec_ns(native->st_atimespec);

    output->modification_time_ns =
        sb_timespec_ns(native->st_mtimespec);

    output->change_time_ns =
        sb_timespec_ns(native->st_ctimespec);

#else

    output->access_time_ns =
        sb_timespec_ns(native->st_atim);

    output->modification_time_ns =
        sb_timespec_ns(native->st_mtim);

    output->change_time_ns =
        sb_timespec_ns(native->st_ctim);

#endif

    output->hidden =
        path && shoebill_posix_fs_is_hidden(path);

    output->executable =
        (native->st_mode & 0111) != 0;

    output->symbolic_link =
        S_ISLNK(native->st_mode);
}

int32_t shoebill_posix_fs_information(
    const char *path,
    bool follow_links,
    ShoebillPosixFileInformation *output
)
{
    if (!sb_valid_path(path) || !output) {
        return SB_FS_INVALID;
    }

    struct stat information;

    int result = follow_links
        ? stat(path, &information)
        : lstat(path, &information);

    if (result != 0) {
        return sb_system_error("stat");
    }

    sb_fill_information(
        &information,
        path,
        output
    );

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_descriptor_information(
    int32_t descriptor,
    ShoebillPosixFileInformation *output
)
{
    if (descriptor < 0 || !output) {
        return SB_FS_INVALID;
    }

    struct stat information;

    if (fstat(descriptor, &information) != 0) {
        return sb_system_error("fstat");
    }

    sb_fill_information(
        &information,
        NULL,
        output
    );

    return SB_FS_OK;
}

int64_t shoebill_posix_fs_size(const char *path)
{
    struct stat information;

    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    if (stat(path, &information) != 0) {
        return sb_system_error("stat");
    }

    if (information.st_size < 0 ||
        (uintmax_t)information.st_size > INT64_MAX) {

        return SB_FS_OVERFLOW;
    }

    return (int64_t)information.st_size;
}

int64_t shoebill_posix_fs_modification_time(
    const char *path
)
{
    ShoebillPosixFileInformation information;

    int32_t status = shoebill_posix_fs_information(
        path,
        true,
        &information
    );

    return status == SB_FS_OK
        ? information.modification_time_ns
        : status;
}

bool shoebill_posix_fs_same_file(
    const char *left,
    const char *right
)
{
    struct stat a;
    struct stat b;

    if (!sb_valid_path(left) ||
        !sb_valid_path(right)) {

        return false;
    }

    if (stat(left, &a) != 0 ||
        stat(right, &b) != 0) {

        return false;
    }

    return a.st_dev == b.st_dev &&
        a.st_ino == b.st_ino;
}

/* ============================================================
 * Permissions
 * ============================================================ */

int32_t shoebill_posix_fs_access(
    const char *path,
    uint32_t flags
)
{
    if (!sb_valid_path(path) ||
        (flags & ~UINT32_C(7))) {

        return SB_FS_INVALID;
    }

    int mode = F_OK;

    if (flags & SB_FS_ACCESS_READ) {
        mode |= R_OK;
    }

    if (flags & SB_FS_ACCESS_WRITE) {
        mode |= W_OK;
    }

    if (flags & SB_FS_ACCESS_EXECUTE) {
        mode |= X_OK;
    }

    if (access(path, mode) != 0) {
        return sb_system_error("access");
    }

    return SB_FS_OK;
}

bool shoebill_posix_fs_readable(const char *path)
{
    return shoebill_posix_fs_access(
        path,
        SB_FS_ACCESS_READ
    ) == SB_FS_OK;
}

bool shoebill_posix_fs_writable(const char *path)
{
    return shoebill_posix_fs_access(
        path,
        SB_FS_ACCESS_WRITE
    ) == SB_FS_OK;
}

bool shoebill_posix_fs_executable(const char *path)
{
    return shoebill_posix_fs_access(
        path,
        SB_FS_ACCESS_EXECUTE
    ) == SB_FS_OK;
}

int32_t shoebill_posix_fs_permissions(
    const char *path
)
{
    struct stat information;

    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    if (stat(path, &information) != 0) {
        return sb_system_error("stat");
    }

    return (int32_t)(information.st_mode & 07777);
}

int32_t shoebill_posix_fs_set_permissions(
    const char *path,
    uint32_t permissions
)
{
    if (!sb_valid_path(path) ||
        (permissions & ~UINT32_C(07777))) {

        return SB_FS_INVALID;
    }

    if (chmod(path, (mode_t)permissions) != 0) {
        return sb_system_error("chmod");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_set_descriptor_permissions(
    int32_t descriptor,
    uint32_t permissions
)
{
    if (descriptor < 0 ||
        (permissions & ~UINT32_C(07777))) {

        return SB_FS_INVALID;
    }

    if (fchmod(
            descriptor,
            (mode_t)permissions
        ) != 0) {

        return sb_system_error("fchmod");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Descriptor opening
 * ============================================================ */

int32_t shoebill_posix_fs_open(
    const char *path,
    uint32_t flags,
    uint32_t permissions
)
{
    if (!sb_valid_path(path) ||
        (flags & ~SB_FS_OPEN_ALL) ||
        (permissions & ~UINT32_C(07777))) {

        return SB_FS_INVALID;
    }

    bool read_access =
        (flags & SB_FS_OPEN_READ) != 0;

    bool write_access =
        (flags & SB_FS_OPEN_WRITE) != 0;

    if (!read_access && !write_access) {
        return SB_FS_INVALID;
    }

    if (!write_access &&
        (flags & (
            SB_FS_OPEN_TRUNCATE |
            SB_FS_OPEN_APPEND
        ))) {

        return SB_FS_INVALID;
    }

    if ((flags & SB_FS_OPEN_EXCLUSIVE) &&
        !(flags & SB_FS_OPEN_CREATE)) {

        return SB_FS_INVALID;
    }

    int native_flags = O_CLOEXEC;

    if (read_access && write_access) {
        native_flags |= O_RDWR;
    } else if (write_access) {
        native_flags |= O_WRONLY;
    } else {
        native_flags |= O_RDONLY;
    }

    if (flags & SB_FS_OPEN_CREATE) {
        native_flags |= O_CREAT;
    }

    if (flags & SB_FS_OPEN_TRUNCATE) {
        native_flags |= O_TRUNC;
    }

    if (flags & SB_FS_OPEN_APPEND) {
        native_flags |= O_APPEND;
    }

    if (flags & SB_FS_OPEN_EXCLUSIVE) {
        native_flags |= O_EXCL;
    }

    if (flags & SB_FS_OPEN_NONBLOCK) {
        native_flags |= O_NONBLOCK;
    }

    if (flags & SB_FS_OPEN_NOFOLLOW) {
        native_flags |= O_NOFOLLOW;
    }

    if (flags & SB_FS_OPEN_DIRECTORY) {
        native_flags |= O_DIRECTORY;
    }

    if (flags & SB_FS_OPEN_SYNC) {
        native_flags |= O_SYNC;
    }

    int descriptor;

    do {
        descriptor = open(
            path,
            native_flags,
            (mode_t)permissions
        );

    } while (descriptor < 0 && errno == EINTR);

    if (descriptor < 0) {
        return sb_system_error("open");
    }

    return descriptor;
}

int32_t shoebill_posix_fs_open_read(
    const char *path
)
{
    return shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_READ,
        0
    );
}

int32_t shoebill_posix_fs_open_write(
    const char *path
)
{
    return shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_WRITE |
        SB_FS_OPEN_CREATE |
        SB_FS_OPEN_TRUNCATE,
        0644
    );
}

int32_t shoebill_posix_fs_open_append(
    const char *path
)
{
    return shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_WRITE |
        SB_FS_OPEN_CREATE |
        SB_FS_OPEN_APPEND,
        0644
    );
}

int32_t shoebill_posix_fs_open_read_write(
    const char *path
)
{
    return shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_READ |
        SB_FS_OPEN_WRITE,
        0
    );
}

int32_t shoebill_posix_fs_create_exclusive(
    const char *path,
    uint32_t permissions
)
{
    return shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_WRITE |
        SB_FS_OPEN_CREATE |
        SB_FS_OPEN_EXCLUSIVE |
        SB_FS_OPEN_NOFOLLOW,
        permissions
    );
}

/* ============================================================
 * Descriptor lifecycle
 * ============================================================ */

int32_t shoebill_posix_fs_close(
    int32_t descriptor
)
{
    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    /*
     * Do not blindly retry close() after EINTR:
     * the descriptor may already have been released.
     */

    if (close(descriptor) != 0) {
        return sb_system_error("close");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_duplicate(
    int32_t descriptor
)
{
    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    int result = fcntl(
        descriptor,
        F_DUPFD_CLOEXEC,
        0
    );

    if (result < 0) {
        return sb_system_error("fcntl");
    }

    return result;
}

bool shoebill_posix_fs_descriptor_valid(
    int32_t descriptor
)
{
    return descriptor >= 0 &&
        fcntl(descriptor, F_GETFD) != -1;
}

int32_t shoebill_posix_fs_set_nonblocking(
    int32_t descriptor,
    bool enabled
)
{
    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return sb_system_error("fcntl");
    }

    if (enabled) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }

    if (fcntl(descriptor, F_SETFL, flags) < 0) {
        return sb_system_error("fcntl");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Reading and writing
 * ============================================================ */

int64_t shoebill_posix_fs_read(
    int32_t descriptor,
    uint8_t *buffer,
    uint64_t length
)
{
    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX) {

        return SB_FS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    size_t amount = length > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)length;

    ssize_t result;

    do {
        result = read(descriptor, buffer, amount);

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("read");
    }

    return (int64_t)result;
}

int64_t shoebill_posix_fs_write(
    int32_t descriptor,
    const uint8_t *buffer,
    uint64_t length
)
{
    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX) {

        return SB_FS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    size_t amount = length > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)length;

    ssize_t result;

    do {
        result = write(descriptor, buffer, amount);

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("write");
    }

    return (int64_t)result;
}

int64_t shoebill_posix_fs_read_all(
    int32_t descriptor,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (descriptor < 0 ||
        (!buffer && capacity != 0) ||
        capacity > SIZE_MAX ||
        capacity > INT64_MAX) {

        return SB_FS_INVALID;
    }

    uint64_t total = 0;

    while (total < capacity) {
        int64_t result = shoebill_posix_fs_read(
            descriptor,
            buffer + (size_t)total,
            capacity - total
        );

        if (result < 0) {
            return total > 0
                ? (int64_t)total
                : result;
        }

        if (result == 0) {
            break;
        }

        total += (uint64_t)result;
    }

    return (int64_t)total;
}

int64_t shoebill_posix_fs_write_all(
    int32_t descriptor,
    const uint8_t *buffer,
    uint64_t length
)
{
    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_FS_INVALID;
    }

    uint64_t total = 0;

    while (total < length) {
        int64_t result = shoebill_posix_fs_write(
            descriptor,
            buffer + (size_t)total,
            length - total
        );

        if (result < 0) {
            return total > 0
                ? (int64_t)total
                : result;
        }

        if (result == 0) {
            sb_error(
                SB_FS_ERROR,
                EIO,
                "write returned zero"
            );

            return total > 0
                ? (int64_t)total
                : SB_FS_ERROR;
        }

        total += (uint64_t)result;
    }

    return (int64_t)total;
}

int32_t shoebill_posix_fs_read_exact(
    int32_t descriptor,
    uint8_t *buffer,
    uint64_t length,
    uint64_t *read_count
)
{
    if (!read_count) {
        return SB_FS_INVALID;
    }

    *read_count = 0;

    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_FS_INVALID;
    }

    while (*read_count < length) {
        int64_t result = shoebill_posix_fs_read(
            descriptor,
            buffer + (size_t)*read_count,
            length - *read_count
        );

        if (result < 0) {
            return (int32_t)result;
        }

        if (result == 0) {
            return SB_FS_EOF;
        }

        *read_count += (uint64_t)result;
    }

    return SB_FS_OK;
}

/* ============================================================
 * Positioned I/O
 * ============================================================ */

int64_t shoebill_posix_fs_pread(
    int32_t descriptor,
    uint8_t *buffer,
    uint64_t length,
    int64_t offset
)
{
    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX ||
        !sb_valid_offset(offset)) {

        return SB_FS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    size_t amount = length > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)length;

    ssize_t result;

    do {
        result = pread(
            descriptor,
            buffer,
            amount,
            (off_t)offset
        );

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("pread");
    }

    return (int64_t)result;
}

int64_t shoebill_posix_fs_pwrite(
    int32_t descriptor,
    const uint8_t *buffer,
    uint64_t length,
    int64_t offset
)
{
    if (descriptor < 0 ||
        (!buffer && length != 0) ||
        length > SIZE_MAX ||
        !sb_valid_offset(offset)) {

        return SB_FS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return sb_system_error("fcntl");
    }

    /*
     * Linux pwrite() may append when O_APPEND is set.
     * Reject this combination for portable semantics.
     */

    if (flags & O_APPEND) {
        return SB_FS_INVALID;
    }

    size_t amount = length > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)length;

    ssize_t result;

    do {
        result = pwrite(
            descriptor,
            buffer,
            amount,
            (off_t)offset
        );

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("pwrite");
    }

    return (int64_t)result;
}

/* ============================================================
 * Seeking
 * ============================================================ */

int64_t shoebill_posix_fs_seek(
    int32_t descriptor,
    int64_t offset,
    int32_t origin
)
{
    if (descriptor < 0 ||
        (int64_t)(off_t)offset != offset) {

        return SB_FS_INVALID;
    }

    int native_origin;

    switch (origin) {
        case SB_FS_SEEK_START:
            native_origin = SEEK_SET;
            break;

        case SB_FS_SEEK_CURRENT:
            native_origin = SEEK_CUR;
            break;

        case SB_FS_SEEK_END:
            native_origin = SEEK_END;
            break;

        default:
            return SB_FS_INVALID;
    }

    off_t result = lseek(
        descriptor,
        (off_t)offset,
        native_origin
    );

    if (result == (off_t)-1) {
        return sb_system_error("lseek");
    }

    return (int64_t)result;
}

int64_t shoebill_posix_fs_tell(
    int32_t descriptor
)
{
    return shoebill_posix_fs_seek(
        descriptor,
        0,
        SB_FS_SEEK_CURRENT
    );
}

int64_t shoebill_posix_fs_rewind(
    int32_t descriptor
)
{
    return shoebill_posix_fs_seek(
        descriptor,
        0,
        SB_FS_SEEK_START
    );
}

int64_t shoebill_posix_fs_descriptor_size(
    int32_t descriptor
)
{
    struct stat information;

    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    if (fstat(descriptor, &information) != 0) {
        return sb_system_error("fstat");
    }

    if (information.st_size < 0 ||
        (uintmax_t)information.st_size > INT64_MAX) {

        return SB_FS_OVERFLOW;
    }

    return (int64_t)information.st_size;
}

int64_t shoebill_posix_fs_remaining(
    int32_t descriptor
)
{
    int64_t size =
        shoebill_posix_fs_descriptor_size(descriptor);

    if (size < 0) {
        return size;
    }

    int64_t position =
        shoebill_posix_fs_tell(descriptor);

    if (position < 0) {
        return position;
    }

    return position >= size
        ? 0
        : size - position;
}

/* ============================================================
 * Synchronization
 * ============================================================ */

int32_t shoebill_posix_fs_sync(
    int32_t descriptor
)
{
    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    int result;

    do {
        result = fsync(descriptor);

    } while (result < 0 && errno == EINTR);

    if (result != 0) {
        return sb_system_error("fsync");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_sync_directory(
    const char *path
)
{
    int32_t descriptor = shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_READ |
        SB_FS_OPEN_DIRECTORY,
        0
    );

    if (descriptor < 0) {
        return descriptor;
    }

    int32_t status =
        shoebill_posix_fs_sync(descriptor);

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    return status == SB_FS_OK
        ? closed
        : status;
}

/* ============================================================
 * File truncation
 * ============================================================ */

int32_t shoebill_posix_fs_truncate(
    const char *path,
    int64_t length
)
{
    if (!sb_valid_path(path) ||
        !sb_valid_offset(length)) {

        return SB_FS_INVALID;
    }

    if (truncate(path, (off_t)length) != 0) {
        return sb_system_error("truncate");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_descriptor_truncate(
    int32_t descriptor,
    int64_t length
)
{
    if (descriptor < 0 ||
        !sb_valid_offset(length)) {

        return SB_FS_INVALID;
    }

    if (ftruncate(
            descriptor,
            (off_t)length
        ) != 0) {

        return sb_system_error("ftruncate");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Whole-file operations
 * ============================================================ */

int64_t shoebill_posix_fs_read_file(
    const char *path,
    uint8_t *buffer,
    uint64_t capacity
)
{
    int32_t descriptor =
        shoebill_posix_fs_open_read(path);

    if (descriptor < 0) {
        return descriptor;
    }

    int64_t result = shoebill_posix_fs_read_all(
        descriptor,
        buffer,
        capacity
    );

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    return result >= 0 && closed < 0
        ? closed
        : result;
}

int32_t shoebill_posix_fs_read_file_alloc(
    const char *path,
    uint64_t maximum_size,
    uint8_t **output,
    uint64_t *output_length
)
{
    if (!output ||
        !output_length ||
        maximum_size > SIZE_MAX - 1 ||
        maximum_size > INT64_MAX) {

        return SB_FS_INVALID;
    }

    *output = NULL;
    *output_length = 0;

    int32_t descriptor =
        shoebill_posix_fs_open_read(path);

    if (descriptor < 0) {
        return descriptor;
    }

    struct stat information;

    if (fstat(descriptor, &information) != 0) {
        int32_t status = sb_system_error("fstat");
        close(descriptor);
        return status;
    }

    if (!S_ISREG(information.st_mode)) {
        close(descriptor);
        return SB_FS_UNSUPPORTED;
    }

    if (information.st_size < 0 ||
        (uintmax_t)information.st_size > maximum_size) {

        close(descriptor);
        return SB_FS_LIMIT;
    }

    uint64_t capacity =
        (uint64_t)information.st_size;

    if (capacity < 4096) {
        capacity = maximum_size < 4096
            ? maximum_size
            : 4096;
    }

    uint8_t *buffer = malloc((size_t)capacity + 1);

    if (!buffer) {
        close(descriptor);
        return SB_FS_NO_MEMORY;
    }

    uint64_t length = 0;
    int32_t status = SB_FS_OK;

    for (;;) {
        if (length == capacity) {
            if (capacity == maximum_size) {
                uint8_t extra;

                int64_t result =
                    shoebill_posix_fs_read(
                        descriptor,
                        &extra,
                        1
                    );

                if (result < 0) {
                    status = (int32_t)result;
                } else if (result > 0) {
                    status = SB_FS_LIMIT;
                }

                break;
            }

            uint64_t next =
                capacity > maximum_size / 2
                    ? maximum_size
                    : capacity * 2;

            if (next == 0) {
                next = 1;
            }

            uint8_t *replacement = realloc(
                buffer,
                (size_t)next + 1
            );

            if (!replacement) {
                status = SB_FS_NO_MEMORY;
                break;
            }

            buffer = replacement;
            capacity = next;
        }

        int64_t result = shoebill_posix_fs_read(
            descriptor,
            buffer + (size_t)length,
            capacity - length
        );

        if (result < 0) {
            status = (int32_t)result;
            break;
        }

        if (result == 0) {
            break;
        }

        length += (uint64_t)result;
    }

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    if (status == SB_FS_OK && closed < 0) {
        status = closed;
    }

    if (status != SB_FS_OK) {
        free(buffer);
        return status;
    }

    buffer[length] = 0;

    *output = buffer;
    *output_length = length;

    return SB_FS_OK;
}

void shoebill_posix_fs_free(void *memory)
{
    free(memory);
}

int32_t shoebill_posix_fs_write_file(
    const char *path,
    const uint8_t *buffer,
    uint64_t length
)
{
    if ((!buffer && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_FS_INVALID;
    }

    int32_t descriptor =
        shoebill_posix_fs_open_write(path);

    if (descriptor < 0) {
        return descriptor;
    }

    int64_t result = shoebill_posix_fs_write_all(
        descriptor,
        buffer,
        length
    );

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    if (result < 0) {
        return (int32_t)result;
    }

    if ((uint64_t)result != length) {
        return SB_FS_ERROR;
    }

    return closed;
}

int32_t shoebill_posix_fs_append_file(
    const char *path,
    const uint8_t *buffer,
    uint64_t length
)
{
    if ((!buffer && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_FS_INVALID;
    }

    int32_t descriptor =
        shoebill_posix_fs_open_append(path);

    if (descriptor < 0) {
        return descriptor;
    }

    int64_t result = shoebill_posix_fs_write_all(
        descriptor,
        buffer,
        length
    );

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    if (result < 0) {
        return (int32_t)result;
    }

    if ((uint64_t)result != length) {
        return SB_FS_ERROR;
    }

    return closed;
}

/* ============================================================
 * Temporary files
 * ============================================================ */

static int32_t sb_temporary_descriptor(
    char *template_path
)
{
    int descriptor = mkstemp(template_path);

    if (descriptor < 0) {
        return sb_system_error("mkstemp");
    }

    if (fcntl(
            descriptor,
            F_SETFD,
            FD_CLOEXEC
        ) < 0) {

        int32_t status = sb_system_error("fcntl");

        close(descriptor);
        unlink(template_path);

        return status;
    }

    return descriptor;
}

int32_t shoebill_posix_fs_temporary_file(
    const char *directory,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!output ||
        !sb_valid_path(directory)) {

        return SB_FS_INVALID;
    }

    char path[SB_FS_MAX_PATH];

    if (!sb_join_path(
            path,
            directory,
            ".shoebill-XXXXXX"
        )) {

        return SB_FS_OVERFLOW;
    }

    if (capacity <= strlen(path)) {
        return SB_FS_BUFFER_SMALL;
    }

    int32_t descriptor =
        sb_temporary_descriptor(path);

    if (descriptor < 0) {
        return descriptor;
    }

    memcpy(output, path, strlen(path) + 1);

    return descriptor;
}

int32_t shoebill_posix_fs_temporary_directory(
    const char *directory,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!output ||
        !sb_valid_path(directory)) {

        return SB_FS_INVALID;
    }

    char path[SB_FS_MAX_PATH];

    if (!sb_join_path(
            path,
            directory,
            "shoebill-XXXXXX"
        )) {

        return SB_FS_OVERFLOW;
    }

    if (capacity <= strlen(path)) {
        return SB_FS_BUFFER_SMALL;
    }

    if (!mkdtemp(path)) {
        return sb_system_error("mkdtemp");
    }

    memcpy(output, path, strlen(path) + 1);

    return SB_FS_OK;
}

int64_t shoebill_posix_fs_temporary_path(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *directory = getenv("TMPDIR");

    if (!directory ||
        directory[0] != '/' ||
        !shoebill_posix_fs_is_directory(directory)) {

        directory = "/tmp";
    }

    return sb_output_string(
        directory,
        output,
        capacity
    );
}

/* ============================================================
 * Atomic editor saves
 *
 * Temporary file is created in the destination directory.
 * The final rename is therefore on the same filesystem.
 * ============================================================ */

int32_t shoebill_posix_fs_write_atomic(
    const char *path,
    const uint8_t *buffer,
    uint64_t length,
    bool durable
)
{
    if (!sb_valid_path(path) ||
        (!buffer && length != 0) ||
        length > SIZE_MAX ||
        length > INT64_MAX) {

        return SB_FS_INVALID;
    }

    char parent[SB_FS_MAX_PATH];
    char temporary[SB_FS_MAX_PATH];

    if (!sb_parent_path(path, parent)) {
        return SB_FS_INVALID;
    }

    if (!sb_join_path(
            temporary,
            parent,
            ".shoebill-save-XXXXXX"
        )) {

        return SB_FS_OVERFLOW;
    }

    struct stat previous;

    mode_t permissions = 0600;

    if (lstat(path, &previous) == 0) {
        /*
         * Avoid silently replacing a symbolic link.
         * Atomic replacement also changes inode identity.
         */

        if (!S_ISREG(previous.st_mode)) {
            return SB_FS_UNSUPPORTED;
        }

        permissions = previous.st_mode & 0777;

    } else if (errno != ENOENT) {
        return sb_system_error("lstat");
    }

    int32_t descriptor =
        sb_temporary_descriptor(temporary);

    if (descriptor < 0) {
        return descriptor;
    }

    int32_t status = SB_FS_OK;

    int64_t written = shoebill_posix_fs_write_all(
        descriptor,
        buffer,
        length
    );

    if (written < 0) {
        status = (int32_t)written;
        goto failure;
    }

    if ((uint64_t)written != length) {
        status = SB_FS_ERROR;
        goto failure;
    }

    if (fchmod(descriptor, permissions) != 0) {
        status = sb_system_error("fchmod");
        goto failure;
    }

    if (durable) {
        status = shoebill_posix_fs_sync(
            descriptor
        );

        if (status != SB_FS_OK) {
            goto failure;
        }
    }

    status = shoebill_posix_fs_close(descriptor);

    descriptor = -1;

    if (status != SB_FS_OK) {
        goto failure;
    }

    if (rename(temporary, path) != 0) {
        status = sb_system_error("rename");
        goto failure;
    }

    /*
     * Once rename succeeds, the new content is visible.
     * A subsequent sync failure does not undo the save.
     */

    if (durable) {
        return shoebill_posix_fs_sync_directory(
            parent
        );
    }

    return SB_FS_OK;

failure:

    if (descriptor >= 0) {
        close(descriptor);
    }

    unlink(temporary);

    return status;
}

/* ============================================================
 * File creation and timestamps
 * ============================================================ */

int32_t shoebill_posix_fs_touch(
    const char *path
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    int32_t descriptor = shoebill_posix_fs_open(
        path,
        SB_FS_OPEN_WRITE |
        SB_FS_OPEN_CREATE |
        SB_FS_OPEN_NOFOLLOW,
        0644
    );

    if (descriptor < 0) {
        return descriptor;
    }

    int32_t status = SB_FS_OK;

    if (futimens(descriptor, NULL) != 0) {
        status = sb_system_error("futimens");
    }

    int32_t closed =
        shoebill_posix_fs_close(descriptor);

    return status == SB_FS_OK
        ? closed
        : status;
}

static bool sb_ns_timespec(
    int64_t nanoseconds,
    struct timespec *output
)
{
    int64_t seconds =
        nanoseconds / INT64_C(1000000000);

    int64_t remainder =
        nanoseconds % INT64_C(1000000000);

    if (remainder < 0) {
        --seconds;
        remainder += INT64_C(1000000000);
    }

    time_t converted = (time_t)seconds;

    if ((int64_t)converted != seconds) {
        return false;
    }

    output->tv_sec = converted;
    output->tv_nsec = (long)remainder;

    return true;
}

int32_t shoebill_posix_fs_set_times(
    const char *path,
    int64_t access_ns,
    int64_t modification_ns,
    bool follow_links
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    struct timespec times[2];

    if (!sb_ns_timespec(access_ns, &times[0]) ||
        !sb_ns_timespec(
            modification_ns,
            &times[1]
        )) {

        return SB_FS_OVERFLOW;
    }

    int flags = follow_links
        ? 0
        : AT_SYMLINK_NOFOLLOW;

    if (utimensat(
            AT_FDCWD,
            path,
            times,
            flags
        ) != 0) {

        return sb_system_error("utimensat");
    }

    return SB_FS_OK;
}

/* ============================================================
 * File removal and rename
 * ============================================================ */

int32_t shoebill_posix_fs_unlink(
    const char *path
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    if (unlink(path) != 0) {
        return sb_system_error("unlink");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_rename(
    const char *source,
    const char *destination
)
{
    if (!sb_valid_path(source) ||
        !sb_valid_path(destination)) {

        return SB_FS_INVALID;
    }

    if (rename(source, destination) != 0) {
        return sb_system_error("rename");
    }

    return SB_FS_OK;
}

/* ============================================================
 * File copying
 * ============================================================ */

int32_t shoebill_posix_fs_copy(
    const char *source,
    const char *destination,
    uint32_t flags
)
{
    if (!sb_valid_path(source) ||
        !sb_valid_path(destination) ||
        (flags & ~SB_FS_COPY_ALL)) {

        return SB_FS_INVALID;
    }

    int input = open(
        source,
        O_RDONLY | O_CLOEXEC | O_NOFOLLOW
    );

    if (input < 0) {
        return sb_system_error("open source");
    }

    struct stat source_info;

    if (fstat(input, &source_info) != 0) {
        int32_t status = sb_system_error("fstat");
        close(input);
        return status;
    }

    if (!S_ISREG(source_info.st_mode)) {
        close(input);
        return SB_FS_UNSUPPORTED;
    }

    struct stat destination_info;

    if (lstat(destination, &destination_info) == 0) {
        if (!(flags & SB_FS_COPY_OVERWRITE)) {
            close(input);
            return SB_FS_EXISTS;
        }

        if (!S_ISREG(destination_info.st_mode)) {
            close(input);
            return SB_FS_UNSUPPORTED;
        }

        if (source_info.st_dev ==
                destination_info.st_dev &&
            source_info.st_ino ==
                destination_info.st_ino) {

            close(input);
            return SB_FS_INVALID;
        }

    } else if (errno != ENOENT) {
        int32_t status = sb_system_error("lstat");
        close(input);
        return status;
    }

    char parent[SB_FS_MAX_PATH];
    char temporary[SB_FS_MAX_PATH];

    if (!sb_parent_path(destination, parent) ||
        !sb_join_path(
            temporary,
            parent,
            ".shoebill-copy-XXXXXX"
        )) {

        close(input);
        return SB_FS_OVERFLOW;
    }

    int output = sb_temporary_descriptor(
        temporary
    );

    if (output < 0) {
        close(input);
        return output;
    }

    int32_t status = SB_FS_OK;

    uint8_t *buffer = malloc(SB_FS_COPY_BUFFER);

    if (!buffer) {
        status = SB_FS_NO_MEMORY;
        goto cleanup;
    }

    for (;;) {
        int64_t count = shoebill_posix_fs_read(
            input,
            buffer,
            SB_FS_COPY_BUFFER
        );

        if (count < 0) {
            status = (int32_t)count;
            break;
        }

        if (count == 0) {
            break;
        }

        int64_t written =
            shoebill_posix_fs_write_all(
                output,
                buffer,
                (uint64_t)count
            );

        if (written != count) {
            status = written < 0
                ? (int32_t)written
                : SB_FS_ERROR;

            break;
        }
    }

    if (status != SB_FS_OK) {
        goto cleanup;
    }

    if (flags & SB_FS_COPY_PERMISSIONS) {
        if (fchmod(
                output,
                source_info.st_mode & 0777
            ) != 0) {

            status = sb_system_error("fchmod");
            goto cleanup;
        }
    }

    if (flags & SB_FS_COPY_TIMESTAMPS) {
        struct timespec times[2];

#if defined(__APPLE__)
        times[0] = source_info.st_atimespec;
        times[1] = source_info.st_mtimespec;
#else
        times[0] = source_info.st_atim;
        times[1] = source_info.st_mtim;
#endif

        if (futimens(output, times) != 0) {
            status = sb_system_error("futimens");
            goto cleanup;
        }
    }

    if (flags & SB_FS_COPY_SYNC) {
        status = shoebill_posix_fs_sync(output);

        if (status != SB_FS_OK) {
            goto cleanup;
        }
    }

    status = shoebill_posix_fs_close(output);

    output = -1;

    if (status != SB_FS_OK) {
        goto cleanup;
    }

    if (flags & SB_FS_COPY_OVERWRITE) {
        if (rename(temporary, destination) != 0) {
            status = sb_system_error("rename");
            goto cleanup;
        }
    } else {
        /*
         * link() provides atomic no-overwrite publication.
         */

        if (link(temporary, destination) != 0) {
            status = sb_system_error("link");
            goto cleanup;
        }

        if (unlink(temporary) != 0) {
            status = sb_system_error("unlink");
            goto cleanup;
        }
    }

    if (flags & SB_FS_COPY_SYNC) {
        status = shoebill_posix_fs_sync_directory(
            parent
        );
    }

cleanup:

    free(buffer);

    close(input);

    if (output >= 0) {
        close(output);
    }

    if (status != SB_FS_OK) {
        unlink(temporary);
    }

    return status;
}

/* ============================================================
 * Symbolic and hard links
 * ============================================================ */

int32_t shoebill_posix_fs_symlink(
    const char *target,
    const char *link_path
)
{
    if (!sb_valid_path(target) ||
        !sb_valid_path(link_path)) {

        return SB_FS_INVALID;
    }

    if (symlink(target, link_path) != 0) {
        return sb_system_error("symlink");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_hardlink(
    const char *source,
    const char *destination
)
{
    if (!sb_valid_path(source) ||
        !sb_valid_path(destination)) {

        return SB_FS_INVALID;
    }

    if (link(source, destination) != 0) {
        return sb_system_error("link");
    }

    return SB_FS_OK;
}

int64_t shoebill_posix_fs_readlink(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    char target[SB_FS_MAX_PATH];

    ssize_t length = readlink(
        path,
        target,
        sizeof(target)
    );

    if (length < 0) {
        return sb_system_error("readlink");
    }

    if ((size_t)length >= sizeof(target)) {
        return SB_FS_OVERFLOW;
    }

    target[length] = '\0';

    return sb_output_string(
        target,
        output,
        capacity
    );
}

/* ============================================================
 * Directory creation
 * ============================================================ */

int32_t shoebill_posix_fs_mkdir(
    const char *path,
    uint32_t permissions
)
{
    if (!sb_valid_path(path) ||
        (permissions & ~UINT32_C(07777))) {

        return SB_FS_INVALID;
    }

    if (mkdir(path, (mode_t)permissions) != 0) {
        return sb_system_error("mkdir");
    }

    return SB_FS_OK;
}

static int32_t sb_ensure_directory(
    const char *path,
    mode_t permissions
)
{
    if (mkdir(path, permissions) == 0) {
        return SB_FS_OK;
    }

    if (errno != EEXIST) {
        return sb_system_error("mkdir");
    }

    struct stat information;

    if (lstat(path, &information) != 0) {
        return sb_system_error("lstat");
    }

    return S_ISDIR(information.st_mode)
        ? SB_FS_OK
        : SB_FS_NOT_DIRECTORY;
}

int32_t shoebill_posix_fs_mkdir_recursive(
    const char *path,
    uint32_t permissions
)
{
    if (!sb_valid_path(path) ||
        (permissions & ~UINT32_C(07777))) {

        return SB_FS_INVALID;
    }

    char copy[SB_FS_MAX_PATH];

    sb_copy_path(copy, path);

    size_t length = strlen(copy);

    while (length > 1 &&
           copy[length - 1] == '/') {

        copy[--length] = '\0';
    }

    for (char *cursor = copy + 1;
         *cursor;
         ++cursor) {

        if (*cursor != '/') {
            continue;
        }

        *cursor = '\0';

        int32_t status = sb_ensure_directory(
            copy,
            (mode_t)permissions
        );

        *cursor = '/';

        if (status != SB_FS_OK) {
            return status;
        }
    }

    return sb_ensure_directory(
        copy,
        (mode_t)permissions
    );
}

int32_t shoebill_posix_fs_rmdir(
    const char *path
)
{
    if (!sb_valid_path(path)) {
        return SB_FS_INVALID;
    }

    if (rmdir(path) != 0) {
        return sb_system_error("rmdir");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Directory iteration
 * ============================================================ */

ShoebillPosixDirectory *
shoebill_posix_fs_directory_open(
    const char *path
)
{
    if (!sb_valid_path(path)) {
        sb_error(
            SB_FS_INVALID,
            EINVAL,
            "invalid directory path"
        );

        return NULL;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        sb_system_error("realpath");
        return NULL;
    }

    if (strlen(resolved) >= SB_FS_MAX_PATH) {
        free(resolved);

        sb_error(
            SB_FS_OVERFLOW,
            ENAMETOOLONG,
            "directory path too long"
        );

        return NULL;
    }

    DIR *handle = opendir(resolved);

    if (!handle) {
        sb_system_error("opendir");
        free(resolved);
        return NULL;
    }

    ShoebillPosixDirectory *directory = calloc(
        1,
        sizeof(*directory)
    );

    if (!directory) {
        closedir(handle);
        free(resolved);

        sb_error(
            SB_FS_NO_MEMORY,
            ENOMEM,
            "directory allocation failed"
        );

        return NULL;
    }

    directory->handle = handle;

    sb_copy_path(directory->path, resolved);

    free(resolved);

    return directory;
}

int32_t shoebill_posix_fs_directory_next(
    ShoebillPosixDirectory *directory,
    ShoebillPosixDirectoryEntry *output
)
{
    if (!directory ||
        !directory->handle ||
        !output) {

        return SB_FS_INVALID;
    }

    if (directory->finished) {
        return 0;
    }

    for (;;) {
        errno = 0;

        struct dirent *entry =
            readdir(directory->handle);

        if (!entry) {
            if (errno != 0) {
                return sb_system_error("readdir");
            }

            directory->finished = true;

            return 0;
        }

        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0) {

            continue;
        }

        size_t length = strlen(entry->d_name);

        if (length >= SB_FS_MAX_NAME) {
            return SB_FS_OVERFLOW;
        }

        memset(output, 0, sizeof(*output));

        memcpy(
            output->name,
            entry->d_name,
            length + 1
        );

        if (!sb_join_path(
                output->path,
                directory->path,
                entry->d_name
            )) {

            return SB_FS_OVERFLOW;
        }

        struct stat information;

        if (fstatat(
                dirfd(directory->handle),
                entry->d_name,
                &information,
                AT_SYMLINK_NOFOLLOW
            ) != 0) {

            if (errno == ENOENT) {
                continue;
            }

            return sb_system_error("fstatat");
        }

        output->type =
            sb_file_type(information.st_mode);

        output->permissions =
            (uint32_t)(information.st_mode & 07777);

        output->inode =
            (uint64_t)information.st_ino;

        output->size = information.st_size >= 0
            ? (uint64_t)information.st_size
            : 0;

        output->hidden =
            entry->d_name[0] == '.';

        ++directory->entries_read;

        return 1;
    }
}

int32_t shoebill_posix_fs_directory_rewind(
    ShoebillPosixDirectory *directory
)
{
    if (!directory || !directory->handle) {
        return SB_FS_INVALID;
    }

    rewinddir(directory->handle);

    directory->entries_read = 0;
    directory->finished = false;

    return SB_FS_OK;
}

uint64_t shoebill_posix_fs_directory_entries_read(
    const ShoebillPosixDirectory *directory
)
{
    return directory
        ? directory->entries_read
        : 0;
}

int32_t shoebill_posix_fs_directory_close(
    ShoebillPosixDirectory *directory
)
{
    if (!directory) {
        return SB_FS_INVALID;
    }

    int result = directory->handle
        ? closedir(directory->handle)
        : 0;

    int saved = errno;

    free(directory);

    if (result != 0) {
        errno = saved;
        return sb_system_error("closedir");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Directory field extraction for Vitte FFI
 * ============================================================ */

int32_t shoebill_posix_fs_directory_next_fields(
    ShoebillPosixDirectory *directory,
    uint8_t *name,
    uint32_t name_capacity,
    uint8_t *path,
    uint32_t path_capacity,
    uint32_t *type,
    uint64_t *size,
    uint64_t *inode,
    uint32_t *permissions
)
{
    if (!name ||
        !path ||
        !type ||
        !size ||
        !inode ||
        !permissions) {

        return SB_FS_INVALID;
    }

    /*
     * Validate maximum buffer sizes before consuming
     * an entry from the directory iterator.
     */

    if (name_capacity < SB_FS_MAX_NAME ||
        path_capacity < SB_FS_MAX_PATH) {

        return SB_FS_BUFFER_SMALL;
    }

    ShoebillPosixDirectoryEntry entry;

    int32_t result =
        shoebill_posix_fs_directory_next(
            directory,
            &entry
        );

    if (result != 1) {
        return result;
    }

    memcpy(
        name,
        entry.name,
        strlen(entry.name) + 1
    );

    memcpy(
        path,
        entry.path,
        strlen(entry.path) + 1
    );

    *type = entry.type;
    *size = entry.size;
    *inode = entry.inode;
    *permissions = entry.permissions;

    return 1;
}

/* ============================================================
 * Directory counting
 * ============================================================ */

int64_t shoebill_posix_fs_directory_count(
    const char *path,
    bool include_hidden
)
{
    ShoebillPosixDirectory *directory =
        shoebill_posix_fs_directory_open(path);

    if (!directory) {
        return sb_last_status;
    }

    uint64_t count = 0;

    ShoebillPosixDirectoryEntry entry;

    int32_t status;

    while (
        (status = shoebill_posix_fs_directory_next(
            directory,
            &entry
        )) == 1
    ) {
        if (!include_hidden && entry.hidden) {
            continue;
        }

        if (count == INT64_MAX) {
            status = SB_FS_OVERFLOW;
            break;
        }

        ++count;
    }

    int32_t closed =
        shoebill_posix_fs_directory_close(
            directory
        );

    if (status < 0) {
        return status;
    }

    if (closed < 0) {
        return closed;
    }

    return (int64_t)count;
}

bool shoebill_posix_fs_directory_empty(
    const char *path
)
{
    return shoebill_posix_fs_directory_count(
        path,
        true
    ) == 0;
}

/* ============================================================
 * Recursive tree inspection
 *
 * Symbolic links are never followed.
 * Hard-linked files are counted per directory entry.
 * ============================================================ */

static int32_t sb_scan_tree(
    int descriptor,
    uint32_t depth,
    uint32_t maximum_depth,
    bool include_hidden,
    ShoebillPosixTreeInformation *output
)
{
    if (depth > maximum_depth) {
        output->truncated = true;
        return SB_FS_LIMIT;
    }

    int duplicate = fcntl(
        descriptor,
        F_DUPFD_CLOEXEC,
        0
    );

    if (duplicate < 0) {
        ++output->errors;
        return sb_system_error("fcntl");
    }

    DIR *directory = fdopendir(duplicate);

    if (!directory) {
        int32_t status =
            sb_system_error("fdopendir");

        close(duplicate);

        ++output->errors;

        return status;
    }

    int32_t status = SB_FS_OK;

    for (;;) {
        errno = 0;

        struct dirent *entry = readdir(directory);

        if (!entry) {
            if (errno != 0) {
                ++output->errors;
                status = sb_system_error("readdir");
            }

            break;
        }

        const char *name = entry->d_name;

        if (strcmp(name, ".") == 0 ||
            strcmp(name, "..") == 0) {

            continue;
        }

        if (!include_hidden && name[0] == '.') {
            continue;
        }

        struct stat information;

        if (fstatat(
                descriptor,
                name,
                &information,
                AT_SYMLINK_NOFOLLOW
            ) != 0) {

            ++output->errors;

            status = sb_system_error("fstatat");

            continue;
        }

        if (S_ISDIR(information.st_mode)) {
            ++output->directories;

            if (depth == maximum_depth) {
                output->truncated = true;
                status = SB_FS_LIMIT;
                continue;
            }

            int child = openat(
                descriptor,
                name,
                O_RDONLY |
                O_DIRECTORY |
                O_NOFOLLOW |
                O_CLOEXEC
            );

            if (child < 0) {
                ++output->errors;
                status = sb_system_error("openat");
                continue;
            }

            int32_t result = sb_scan_tree(
                child,
                depth + 1,
                maximum_depth,
                include_hidden,
                output
            );

            close(child);

            if (result != SB_FS_OK) {
                status = result;
            }

        } else if (S_ISREG(information.st_mode)) {
            ++output->files;

            if (information.st_size >= 0) {
                output->total_bytes =
                    sb_saturating_add(
                        output->total_bytes,
                        (uint64_t)information.st_size
                    );
            }

            if (information.st_blocks >= 0) {
                output->allocated_bytes =
                    sb_saturating_add(
                        output->allocated_bytes,
                        sb_saturating_multiply(
                            (uint64_t)
                                information.st_blocks,
                            512
                        )
                    );
            }

        } else if (S_ISLNK(information.st_mode)) {
            ++output->symbolic_links;

        } else {
            ++output->other_entries;
        }
    }

    closedir(directory);

    return status;
}

int32_t shoebill_posix_fs_tree_information(
    const char *path,
    uint32_t maximum_depth,
    bool include_hidden,
    ShoebillPosixTreeInformation *output
)
{
    if (!sb_valid_path(path) ||
        !output ||
        maximum_depth > SB_FS_MAX_DEPTH) {

        return SB_FS_INVALID;
    }

    memset(output, 0, sizeof(*output));

    int descriptor = open(
        path,
        O_RDONLY |
        O_DIRECTORY |
        O_NOFOLLOW |
        O_CLOEXEC
    );

    if (descriptor < 0) {
        return sb_system_error("open");
    }

    int32_t result = sb_scan_tree(
        descriptor,
        0,
        maximum_depth,
        include_hidden,
        output
    );

    close(descriptor);

    return result;
}

/* ============================================================
 * Filesystem capacity
 * ============================================================ */

int32_t shoebill_posix_fs_filesystem_information(
    const char *path,
    ShoebillPosixFilesystemInformation *output
)
{
    if (!sb_valid_path(path) || !output) {
        return SB_FS_INVALID;
    }

    struct statvfs information;

    if (statvfs(path, &information) != 0) {
        return sb_system_error("statvfs");
    }

    memset(output, 0, sizeof(*output));

    uint64_t block_size =
        information.f_frsize != 0
            ? (uint64_t)information.f_frsize
            : (uint64_t)information.f_bsize;

    output->block_size =
        (uint64_t)information.f_bsize;

    output->fragment_size = block_size;

    output->total_bytes =
        sb_saturating_multiply(
            (uint64_t)information.f_blocks,
            block_size
        );

    output->free_bytes =
        sb_saturating_multiply(
            (uint64_t)information.f_bfree,
            block_size
        );

    output->available_bytes =
        sb_saturating_multiply(
            (uint64_t)information.f_bavail,
            block_size
        );

    output->total_inodes =
        (uint64_t)information.f_files;

    output->free_inodes =
        (uint64_t)information.f_ffree;

    output->available_inodes =
        (uint64_t)information.f_favail;

    output->maximum_name_length =
        (uint64_t)information.f_namemax;

    output->read_only =
        (information.f_flag & ST_RDONLY) != 0;

    output->no_setuid =
        (information.f_flag & ST_NOSUID) != 0;

    return SB_FS_OK;
}

int64_t shoebill_posix_fs_total_space(
    const char *path
)
{
    ShoebillPosixFilesystemInformation information;

    int32_t status =
        shoebill_posix_fs_filesystem_information(
            path,
            &information
        );

    if (status != SB_FS_OK) {
        return status;
    }

    return information.total_bytes > INT64_MAX
        ? SB_FS_OVERFLOW
        : (int64_t)information.total_bytes;
}

int64_t shoebill_posix_fs_free_space(
    const char *path
)
{
    ShoebillPosixFilesystemInformation information;

    int32_t status =
        shoebill_posix_fs_filesystem_information(
            path,
            &information
        );

    if (status != SB_FS_OK) {
        return status;
    }

    return information.free_bytes > INT64_MAX
        ? SB_FS_OVERFLOW
        : (int64_t)information.free_bytes;
}

int64_t shoebill_posix_fs_available_space(
    const char *path
)
{
    ShoebillPosixFilesystemInformation information;

    int32_t status =
        shoebill_posix_fs_filesystem_information(
            path,
            &information
        );

    if (status != SB_FS_OK) {
        return status;
    }

    return information.available_bytes > INT64_MAX
        ? SB_FS_OVERFLOW
        : (int64_t)information.available_bytes;
}

bool shoebill_posix_fs_read_only(
    const char *path
)
{
    ShoebillPosixFilesystemInformation information;

    return shoebill_posix_fs_filesystem_information(
        path,
        &information
    ) == SB_FS_OK &&
        information.read_only;
}

/* ============================================================
 * Advisory file locking
 * ============================================================ */

int32_t shoebill_posix_fs_lock(
    int32_t descriptor,
    bool exclusive,
    bool blocking
)
{
    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    struct flock lock;

    memset(&lock, 0, sizeof(lock));

    lock.l_type = exclusive
        ? F_WRLCK
        : F_RDLCK;

    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    int command = blocking
        ? F_SETLKW
        : F_SETLK;

    int result;

    do {
        result = fcntl(
            descriptor,
            command,
            &lock
        );

    } while (
        result < 0 &&
        errno == EINTR &&
        blocking
    );

    if (result < 0) {
        if (errno == EACCES ||
            errno == EAGAIN) {

            return SB_FS_BUSY;
        }

        return sb_system_error("fcntl lock");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_unlock(
    int32_t descriptor
)
{
    if (descriptor < 0) {
        return SB_FS_INVALID;
    }

    struct flock lock;

    memset(&lock, 0, sizeof(lock));

    lock.l_type = F_UNLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = 0;
    lock.l_len = 0;

    if (fcntl(
            descriptor,
            F_SETLK,
            &lock
        ) < 0) {

        return sb_system_error("fcntl unlock");
    }

    return SB_FS_OK;
}

/* ============================================================
 * Memory mapping
 * ============================================================ */

int64_t shoebill_posix_fs_page_size(void)
{
    long result = sysconf(_SC_PAGESIZE);

    return result > 0
        ? (int64_t)result
        : SB_FS_ERROR;
}

int32_t shoebill_posix_fs_map(
    int32_t descriptor,
    uint64_t length,
    uint64_t offset,
    uint32_t protection,
    uint32_t flags,
    ShoebillPosixMapping *output
)
{
    if (descriptor < 0 ||
        !output ||
        length == 0 ||
        length > SIZE_MAX ||
        offset > INT64_MAX ||
        !sb_valid_offset((int64_t)offset) ||
        protection == 0 ||
        (protection & ~UINT32_C(3)) ||
        (flags != SB_FS_MAP_SHARED &&
         flags != SB_FS_MAP_PRIVATE)) {

        return SB_FS_INVALID;
    }

    int64_t page_size =
        shoebill_posix_fs_page_size();

    if (page_size <= 0 ||
        offset % (uint64_t)page_size != 0) {

        return SB_FS_INVALID;
    }

    struct stat information;

    if (fstat(descriptor, &information) != 0) {
        return sb_system_error("fstat");
    }

    if (!S_ISREG(information.st_mode) ||
        information.st_size < 0) {

        return SB_FS_UNSUPPORTED;
    }

    uint64_t file_size =
        (uint64_t)information.st_size;

    if (offset > file_size ||
        length > file_size - offset) {

        return SB_FS_INVALID;
    }

    int native_protection = PROT_NONE;

    if (protection & SB_FS_PROTECT_READ) {
        native_protection |= PROT_READ;
    }

    if (protection & SB_FS_PROTECT_WRITE) {
        native_protection |= PROT_WRITE;
    }

    int native_flags =
        flags == SB_FS_MAP_SHARED
            ? MAP_SHARED
            : MAP_PRIVATE;

    void *address = mmap(
        NULL,
        (size_t)length,
        native_protection,
        native_flags,
        descriptor,
        (off_t)offset
    );

    if (address == MAP_FAILED) {
        return sb_system_error("mmap");
    }

    output->address = address;
    output->length = length;
    output->offset = offset;
    output->protection = protection;
    output->flags = flags;

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_map_sync(
    ShoebillPosixMapping *mapping,
    bool blocking
)
{
    if (!mapping ||
        !mapping->address ||
        mapping->length == 0 ||
        mapping->length > SIZE_MAX) {

        return SB_FS_INVALID;
    }

    if (mapping->flags != SB_FS_MAP_SHARED) {
        return SB_FS_UNSUPPORTED;
    }

    if (msync(
            mapping->address,
            (size_t)mapping->length,
            blocking ? MS_SYNC : MS_ASYNC
        ) != 0) {

        return sb_system_error("msync");
    }

    return SB_FS_OK;
}

int32_t shoebill_posix_fs_unmap(
    ShoebillPosixMapping *mapping
)
{
    if (!mapping ||
        !mapping->address ||
        mapping->length == 0 ||
        mapping->length > SIZE_MAX) {

        return SB_FS_INVALID;
    }

    if (munmap(
            mapping->address,
            (size_t)mapping->length
        ) != 0) {

        return sb_system_error("munmap");
    }

    memset(mapping, 0, sizeof(*mapping));

    return SB_FS_OK;
}

/* ============================================================
 * Content comparison
 * ============================================================ */

int32_t shoebill_posix_fs_compare(
    const char *left,
    const char *right,
    bool *equal
)
{
    if (!equal ||
        !sb_valid_path(left) ||
        !sb_valid_path(right)) {

        return SB_FS_INVALID;
    }

    *equal = false;

    int32_t a = shoebill_posix_fs_open_read(left);

    if (a < 0) {
        return a;
    }

    int32_t b = shoebill_posix_fs_open_read(right);

    if (b < 0) {
        close(a);
        return b;
    }

    struct stat a_info;
    struct stat b_info;

    int32_t status = SB_FS_OK;

    if (fstat(a, &a_info) != 0 ||
        fstat(b, &b_info) != 0) {

        status = sb_system_error("fstat");
        goto finish;
    }

    if (!S_ISREG(a_info.st_mode) ||
        !S_ISREG(b_info.st_mode)) {

        status = SB_FS_UNSUPPORTED;
        goto finish;
    }

    if (a_info.st_size != b_info.st_size) {
        goto finish;
    }

    uint8_t *buffer_a = malloc(SB_FS_COPY_BUFFER);
    uint8_t *buffer_b = malloc(SB_FS_COPY_BUFFER);

    if (!buffer_a || !buffer_b) {
        free(buffer_a);
        free(buffer_b);

        status = SB_FS_NO_MEMORY;

        goto finish;
    }

    for (;;) {
        uint64_t count_a = 0;
        uint64_t count_b = 0;

        int32_t read_a =
            shoebill_posix_fs_read_exact(
                a,
                buffer_a,
                SB_FS_COPY_BUFFER,
                &count_a
            );

        int32_t read_b =
            shoebill_posix_fs_read_exact(
                b,
                buffer_b,
                SB_FS_COPY_BUFFER,
                &count_b
            );

        if (read_a < 0 || read_b < 0) {
            status = read_a < 0
                ? read_a
                : read_b;

            break;
        }

        if (count_a != count_b) {
            break;
        }

        if (memcmp(
                buffer_a,
                buffer_b,
                (size_t)count_a
            ) != 0) {

            break;
        }

        if (read_a == SB_FS_EOF &&
            read_b == SB_FS_EOF) {

            *equal = true;
            break;
        }

        if (read_a != read_b) {
            break;
        }
    }

    free(buffer_a);
    free(buffer_b);

finish:

    close(a);
    close(b);

    return status;
}

/* ============================================================
 * Error inspection
 * ============================================================ */

int32_t shoebill_posix_fs_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_posix_fs_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_posix_fs_last_error(void)
{
    return sb_last_error;
}

void shoebill_posix_fs_clear_error(void)
{
    sb_clear_error();
}

int64_t shoebill_posix_fs_copy_error(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_output_string(
        sb_last_error,
        output,
        capacity
    );
}

/* ============================================================
 * Status names
 * ============================================================ */

const char *shoebill_posix_fs_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_FS_OK:
            return "ok";

        case SB_FS_EOF:
            return "end_of_file";

        case SB_FS_ERROR:
            return "error";

        case SB_FS_INVALID:
            return "invalid_argument";

        case SB_FS_NOT_FOUND:
            return "not_found";

        case SB_FS_PERMISSION:
            return "permission_denied";

        case SB_FS_EXISTS:
            return "already_exists";

        case SB_FS_NO_MEMORY:
            return "out_of_memory";

        case SB_FS_OVERFLOW:
            return "overflow";

        case SB_FS_UNSUPPORTED:
            return "unsupported";

        case SB_FS_NOT_DIRECTORY:
            return "not_directory";

        case SB_FS_IS_DIRECTORY:
            return "is_directory";

        case SB_FS_NOT_EMPTY:
            return "directory_not_empty";

        case SB_FS_NO_SPACE:
            return "no_space";

        case SB_FS_INTERRUPTED:
            return "interrupted";

        case SB_FS_BUSY:
            return "busy";

        case SB_FS_BUFFER_SMALL:
            return "buffer_too_small";

        case SB_FS_READ_ONLY:
            return "read_only";

        case SB_FS_TOO_MANY_FILES:
            return "too_many_open_files";

        case SB_FS_CROSS_DEVICE:
            return "cross_device";

        case SB_FS_SYMLINK_LOOP:
            return "symlink_loop";

        case SB_FS_WOULD_BLOCK:
            return "would_block";

        case SB_FS_LIMIT:
            return "limit_reached";

        default:
            return "unknown";
    }
}

const char *shoebill_posix_fs_type_name(
    uint32_t type
)
{
    switch (type) {
        case SB_FS_TYPE_REGULAR:
            return "regular";

        case SB_FS_TYPE_DIRECTORY:
            return "directory";

        case SB_FS_TYPE_SYMLINK:
            return "symlink";

        case SB_FS_TYPE_FIFO:
            return "fifo";

        case SB_FS_TYPE_SOCKET:
            return "socket";

        case SB_FS_TYPE_CHARACTER:
            return "character_device";

        case SB_FS_TYPE_BLOCK:
            return "block_device";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Backend metadata
 * ============================================================ */

const char *shoebill_posix_fs_backend(void)
{
#if defined(__APPLE__)
    return "posix-darwin";
#elif defined(__linux__)
    return "posix-linux";
#elif defined(__FreeBSD__)
    return "posix-freebsd";
#else
    return "posix";
#endif
}

uint32_t shoebill_posix_fs_abi_version(void)
{
    return SB_FS_ABI_VERSION;
}

uint32_t shoebill_posix_fs_max_path(void)
{
    return SB_FS_MAX_PATH;
}

uint32_t shoebill_posix_fs_max_name(void)
{
    return SB_FS_MAX_NAME;
}

uint32_t shoebill_posix_fs_max_depth(void)
{
    return SB_FS_MAX_DEPTH;
}

uint32_t shoebill_posix_fs_copy_buffer_size(void)
{
    return SB_FS_COPY_BUFFER;
}

uint32_t shoebill_posix_fs_information_size(void)
{
    return sizeof(ShoebillPosixFileInformation);
}

uint32_t shoebill_posix_fs_filesystem_information_size(
    void
)
{
    return sizeof(
        ShoebillPosixFilesystemInformation
    );
}

uint32_t shoebill_posix_fs_directory_entry_size(void)
{
    return sizeof(ShoebillPosixDirectoryEntry);
}

uint32_t shoebill_posix_fs_mapping_size(void)
{
    return sizeof(ShoebillPosixMapping);
}

uint32_t shoebill_posix_fs_tree_information_size(void)
{
    return sizeof(ShoebillPosixTreeInformation);
}

bool shoebill_posix_fs_supports_atomic_rename(void)
{
    return true;
}

bool shoebill_posix_fs_supports_memory_mapping(void)
{
    return true;
}

bool shoebill_posix_fs_supports_symbolic_links(void)
{
    return true;
}

bool shoebill_posix_fs_supports_hard_links(void)
{
    return true;
}

bool shoebill_posix_fs_supports_file_locking(void)
{
    return true;
}

bool shoebill_posix_fs_supports_positioned_io(void)
{
    return true;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

int32_t shoebill_posix_fs_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    char path[SB_FS_MAX_PATH];

    SB_TEST(sb_valid_path("/tmp"));

    SB_TEST(!sb_valid_path(NULL));

    SB_TEST(!sb_valid_path(""));

    SB_TEST(sb_join_path(path, "/tmp", "main.vit"));

    SB_TEST(strcmp(path, "/tmp/main.vit") == 0);

    SB_TEST(sb_join_path(path, "/", "main.vit"));

    SB_TEST(strcmp(path, "/main.vit") == 0);

    SB_TEST(sb_parent_path("/tmp/main.vit", path));

    SB_TEST(strcmp(path, "/tmp") == 0);

    SB_TEST(sb_parent_path("/main.vit", path));

    SB_TEST(strcmp(path, "/") == 0);

    SB_TEST(sb_parent_path("main.vit", path));

    SB_TEST(strcmp(path, ".") == 0);

    SB_TEST(
        strcmp(
            sb_basename("/tmp/main.vit"),
            "main.vit"
        ) == 0
    );

    SB_TEST(
        shoebill_posix_fs_path_absolute("/tmp")
    );

    SB_TEST(
        !shoebill_posix_fs_path_absolute("tmp")
    );

    SB_TEST(
        shoebill_posix_fs_is_hidden(".gitignore")
    );

    SB_TEST(
        !shoebill_posix_fs_is_hidden("main.vit")
    );

    SB_TEST(
        sb_status_from_errno(ENOENT) ==
            SB_FS_NOT_FOUND
    );

    SB_TEST(
        sb_status_from_errno(EACCES) ==
            SB_FS_PERMISSION
    );

    SB_TEST(
        sb_status_from_errno(ENOSPC) ==
            SB_FS_NO_SPACE
    );

    SB_TEST(
        sb_status_from_errno(EXDEV) ==
            SB_FS_CROSS_DEVICE
    );

    SB_TEST(
        sb_saturating_add(UINT64_MAX, 1) ==
            UINT64_MAX
    );

    SB_TEST(
        sb_saturating_multiply(UINT64_MAX, 2) ==
            UINT64_MAX
    );

    SB_TEST(sb_saturating_multiply(8, 8) == 64);

    SB_TEST(sb_valid_offset(0));

    SB_TEST(!sb_valid_offset(-1));

    struct timespec timestamp;

    SB_TEST(sb_ns_timespec(0, &timestamp));

    SB_TEST(timestamp.tv_sec == 0);

    SB_TEST(timestamp.tv_nsec == 0);

    SB_TEST(sb_ns_timespec(-1, &timestamp));

    SB_TEST(timestamp.tv_sec == -1);

    SB_TEST(timestamp.tv_nsec == 999999999);

    SB_TEST(
        sb_timespec_ns(timestamp) == -1
    );

    SB_TEST(
        shoebill_posix_fs_page_size() > 0
    );

    SB_TEST(
        shoebill_posix_fs_abi_version() == 1
    );

    SB_TEST(
        sb_output_string("Vitte", NULL, 0) == 5
    );

    uint8_t small[2];

    SB_TEST(
        sb_output_string(
            "Vitte",
            small,
            sizeof(small)
        ) == SB_FS_BUFFER_SMALL
    );

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Integration tests
 * ============================================================ */

int32_t shoebill_posix_fs_integration_test(void)
{
    char directory[] =
        "/tmp/shoebill-filesystem-XXXXXX";

    if (!mkdtemp(directory)) {
        return sb_system_error("mkdtemp");
    }

    char original[SB_FS_MAX_PATH];
    char copied[SB_FS_MAX_PATH];
    char symbolic[SB_FS_MAX_PATH];
    char nested[SB_FS_MAX_PATH];

    if (!sb_join_path(
            original,
            directory,
            "main.vit"
        ) ||
        !sb_join_path(
            copied,
            directory,
            "copy.vit"
        ) ||
        !sb_join_path(
            symbolic,
            directory,
            "link.vit"
        ) ||
        !sb_join_path(
            nested,
            directory,
            "src"
        )) {

        rmdir(directory);

        return SB_FS_OVERFLOW;
    }

    const uint8_t content[] =
        "proc main()\n"
        "    println(\"Shoebill IDE\")\n";

    uint8_t buffer[256];

    uint8_t *allocated = NULL;
    uint64_t allocated_length = 0;

    bool equal = false;

    int32_t descriptor = -1;

    ShoebillPosixMapping mapping;

    memset(&mapping, 0, sizeof(mapping));

    int32_t status = SB_FS_ERROR;

#define SB_CHECK(condition) \
    do { \
        if (!(condition)) { \
            goto cleanup; \
        } \
    } while (0)

    SB_CHECK(
        shoebill_posix_fs_write_atomic(
            original,
            content,
            sizeof(content) - 1,
            false
        ) == SB_FS_OK
    );

    SB_CHECK(
        shoebill_posix_fs_exists(original)
    );

    SB_CHECK(
        shoebill_posix_fs_is_file(original)
    );

    SB_CHECK(
        shoebill_posix_fs_size(original) ==
            (int64_t)(sizeof(content) - 1)
    );

    SB_CHECK(
        shoebill_posix_fs_read_file(
            original,
            buffer,
            sizeof(buffer)
        ) == (int64_t)(sizeof(content) - 1)
    );

    SB_CHECK(
        memcmp(
            buffer,
            content,
            sizeof(content) - 1
        ) == 0
    );

    SB_CHECK(
        shoebill_posix_fs_read_file_alloc(
            original,
            4096,
            &allocated,
            &allocated_length
        ) == SB_FS_OK
    );

    SB_CHECK(
        allocated_length == sizeof(content) - 1
    );

    SB_CHECK(
        allocated[allocated_length] == 0
    );

    SB_CHECK(
        shoebill_posix_fs_copy(
            original,
            copied,
            SB_FS_COPY_PERMISSIONS |
            SB_FS_COPY_TIMESTAMPS
        ) == SB_FS_OK
    );

    SB_CHECK(
        shoebill_posix_fs_compare(
            original,
            copied,
            &equal
        ) == SB_FS_OK
    );

    SB_CHECK(equal);

    SB_CHECK(
        shoebill_posix_fs_copy(
            original,
            copied,
            0
        ) == SB_FS_EXISTS
    );

    SB_CHECK(
        shoebill_posix_fs_symlink(
            "main.vit",
            symbolic
        ) == SB_FS_OK
    );

    SB_CHECK(
        shoebill_posix_fs_is_symlink(symbolic)
    );

    SB_CHECK(
        shoebill_posix_fs_same_file(
            original,
            symbolic
        )
    );

    SB_CHECK(
        shoebill_posix_fs_mkdir(
            nested,
            0700
        ) == SB_FS_OK
    );

    SB_CHECK(
        shoebill_posix_fs_directory_empty(nested)
    );

    SB_CHECK(
        shoebill_posix_fs_directory_count(
            directory,
            true
        ) == 4
    );

    ShoebillPosixTreeInformation tree;

    SB_CHECK(
        shoebill_posix_fs_tree_information(
            directory,
            16,
            true,
            &tree
        ) == SB_FS_OK
    );

    SB_CHECK(tree.files == 2);
    SB_CHECK(tree.directories == 1);
    SB_CHECK(tree.symbolic_links == 1);

    descriptor =
        shoebill_posix_fs_open_read(original);

    SB_CHECK(descriptor >= 0);

    SB_CHECK(
        shoebill_posix_fs_map(
            descriptor,
            sizeof(content) - 1,
            0,
            SB_FS_PROTECT_READ,
            SB_FS_MAP_PRIVATE,
            &mapping
        ) == SB_FS_OK
    );

    SB_CHECK(
        memcmp(
            mapping.address,
            content,
            sizeof(content) - 1
        ) == 0
    );

    SB_CHECK(
        shoebill_posix_fs_unmap(
            &mapping
        ) == SB_FS_OK
    );

    SB_CHECK(
        shoebill_posix_fs_total_space(
            directory
        ) > 0
    );

    status = SB_FS_OK;

cleanup:

    if (mapping.address) {
        shoebill_posix_fs_unmap(&mapping);
    }

    if (descriptor >= 0) {
        close(descriptor);
    }

    free(allocated);

    unlink(symbolic);
    unlink(copied);
    unlink(original);

    rmdir(nested);
    rmdir(directory);

#undef SB_CHECK

    return status;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_POSIX_FILESYSTEM_TEST_MAIN

int main(void)
{
    printf(
        "Shoebill POSIX filesystem\n"
        "Backend: %s\n"
        "ABI: %u\n"
        "Page size: %" PRId64 "\n",
        shoebill_posix_fs_backend(),
        shoebill_posix_fs_abi_version(),
        shoebill_posix_fs_page_size()
    );

    int32_t failures =
        shoebill_posix_fs_self_test();

    printf(
        "Unit test failures: %d\n",
        failures
    );

    int32_t integration =
        shoebill_posix_fs_integration_test();

    printf(
        "Integration test: %s\n",
        integration == SB_FS_OK
            ? "PASS"
            : "FAIL"
    );

    if (integration != SB_FS_OK) {
        fprintf(
            stderr,
            "Last error: %s\n",
            shoebill_posix_fs_last_error()
        );
    }

    return failures == 0 &&
        integration == SB_FS_OK
            ? EXIT_SUCCESS
            : EXIT_FAILURE;
}

#endif

#endif /* POSIX */
