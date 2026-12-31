// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#if !defined(_WIN32)
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#define _FILE_OFFSET_BITS 64
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <sys/stat.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#include <io.h>
#include <direct.h>
#include <fcntl.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/types.h>
#include <sys/statvfs.h>
#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_FS_ABI_VERSION 1
#define SHOEBILL_FS_PATH_CAPACITY 32768
#define SHOEBILL_FS_ERROR_CAPACITY 1024
#define SHOEBILL_FS_BUFFER_CAPACITY 65536
#define SHOEBILL_FS_MAX_DIRECTORY_DEPTH 256

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_FS_OK                 0
#define SHOEBILL_FS_ERROR             -1
#define SHOEBILL_FS_INVALID           -2
#define SHOEBILL_FS_NOT_FOUND         -3
#define SHOEBILL_FS_PERMISSION        -4
#define SHOEBILL_FS_EXISTS            -5
#define SHOEBILL_FS_NO_MEMORY         -6
#define SHOEBILL_FS_OVERFLOW          -7
#define SHOEBILL_FS_NOT_DIRECTORY     -8
#define SHOEBILL_FS_IS_DIRECTORY      -9
#define SHOEBILL_FS_NOT_EMPTY        -10
#define SHOEBILL_FS_NO_SPACE         -11
#define SHOEBILL_FS_READ_ONLY        -12
#define SHOEBILL_FS_UNSUPPORTED      -13
#define SHOEBILL_FS_INTERRUPTED      -14
#define SHOEBILL_FS_BUSY             -15
#define SHOEBILL_FS_EOF              -16

/* ============================================================
 * File types
 * ============================================================ */

#define SHOEBILL_FS_TYPE_UNKNOWN       0
#define SHOEBILL_FS_TYPE_FILE          1
#define SHOEBILL_FS_TYPE_DIRECTORY     2
#define SHOEBILL_FS_TYPE_SYMLINK       3
#define SHOEBILL_FS_TYPE_BLOCK         4
#define SHOEBILL_FS_TYPE_CHARACTER     5
#define SHOEBILL_FS_TYPE_FIFO          6
#define SHOEBILL_FS_TYPE_SOCKET        7

/* ============================================================
 * Open flags
 * ============================================================ */

#define SHOEBILL_FS_OPEN_READ          1
#define SHOEBILL_FS_OPEN_WRITE         2
#define SHOEBILL_FS_OPEN_CREATE        4
#define SHOEBILL_FS_OPEN_TRUNCATE      8
#define SHOEBILL_FS_OPEN_APPEND       16
#define SHOEBILL_FS_OPEN_EXCLUSIVE    32

/* ============================================================
 * Seek origins
 * ============================================================ */

#define SHOEBILL_FS_SEEK_START         0
#define SHOEBILL_FS_SEEK_CURRENT       1
#define SHOEBILL_FS_SEEK_END           2

/* ============================================================
 * Permissions
 * ============================================================ */

#define SHOEBILL_FS_PERMISSION_READ     4
#define SHOEBILL_FS_PERMISSION_WRITE    2
#define SHOEBILL_FS_PERMISSION_EXECUTE  1

#define SHOEBILL_FS_DEFAULT_FILE_MODE      0644
#define SHOEBILL_FS_DEFAULT_DIRECTORY_MODE 0755

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    uint64_t size;
    uint64_t allocated_size;

    int64_t accessed_ns;
    int64_t modified_ns;
    int64_t changed_ns;
    int64_t created_ns;

    uint64_t inode;
    uint64_t device;
    uint64_t links;

    uint32_t mode;
    uint32_t uid;
    uint32_t gid;

    int32_t type;

    uint32_t readable;
    uint32_t writable;
    uint32_t executable;
    uint32_t hidden;

} ShoebillFilesystemInfo;

typedef struct {
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;

    uint64_t block_size;
    uint64_t total_blocks;
    uint64_t free_blocks;

} ShoebillFilesystemVolume;

typedef struct {
    uint64_t files;
    uint64_t directories;
    uint64_t symlinks;
    uint64_t other;
    uint64_t bytes;

} ShoebillFilesystemStatistics;

typedef struct {
    char name[SHOEBILL_FS_PATH_CAPACITY];
    uint64_t name_length;
    int32_t type;

} ShoebillFilesystemDirectoryEntry;

typedef struct {
#if defined(_WIN32)
    HANDLE handle;
    WIN32_FIND_DATAW data;
    bool first;
#else
    DIR *handle;
#endif

    char *path;

} ShoebillFilesystemDirectory;

/* ============================================================
 * Thread-local error state
 * ============================================================ */

#if defined(_MSC_VER)
#define SHOEBILL_FS_THREAD_LOCAL __declspec(thread)
#else
#define SHOEBILL_FS_THREAD_LOCAL _Thread_local
#endif

static SHOEBILL_FS_THREAD_LOCAL int32_t fs_last_status;
static SHOEBILL_FS_THREAD_LOCAL int32_t fs_last_native_error;

static SHOEBILL_FS_THREAD_LOCAL char
    fs_last_error[SHOEBILL_FS_ERROR_CAPACITY];

/* ============================================================
 * Platform abstraction
 * ============================================================ */

#if defined(_WIN32)

#define FS_CLOSE       _close
#define FS_READ        _read
#define FS_WRITE       _write
#define FS_SEEK        _lseeki64
#define FS_SYNC        _commit
#define FS_DUP         _dup

#else

#define FS_CLOSE       close
#define FS_READ        read
#define FS_WRITE       write
#define FS_SEEK        lseek
#define FS_SYNC        fsync
#define FS_DUP         dup

#endif

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t fs_map_errno(int value)
{
    switch (value) {
        case 0:
            return SHOEBILL_FS_OK;

        case ENOENT:
            return SHOEBILL_FS_NOT_FOUND;

        case EACCES:
        case EPERM:
            return SHOEBILL_FS_PERMISSION;

        case EEXIST:
            return SHOEBILL_FS_EXISTS;

        case ENOMEM:
            return SHOEBILL_FS_NO_MEMORY;

        case ENOTDIR:
            return SHOEBILL_FS_NOT_DIRECTORY;

        case EISDIR:
            return SHOEBILL_FS_IS_DIRECTORY;

        case ENOTEMPTY:
            return SHOEBILL_FS_NOT_EMPTY;

        case ENOSPC:
            return SHOEBILL_FS_NO_SPACE;

        case EROFS:
            return SHOEBILL_FS_READ_ONLY;

        case EINTR:
            return SHOEBILL_FS_INTERRUPTED;

        case EBUSY:
            return SHOEBILL_FS_BUSY;

        case EINVAL:
            return SHOEBILL_FS_INVALID;

#ifdef EOVERFLOW
        case EOVERFLOW:
            return SHOEBILL_FS_OVERFLOW;
#endif

#ifdef ENAMETOOLONG
        case ENAMETOOLONG:
            return SHOEBILL_FS_OVERFLOW;
#endif

#ifdef ENOSYS
        case ENOSYS:
            return SHOEBILL_FS_UNSUPPORTED;
#endif

        default:
            return SHOEBILL_FS_ERROR;
    }
}

static int32_t fs_set_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    fs_last_status = status;
    fs_last_native_error = native_error;

    snprintf(
        fs_last_error,
        sizeof(fs_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t fs_errno_error(void)
{
    int saved = errno;

    return fs_set_error(
        fs_map_errno(saved),
        saved,
        strerror(saved)
    );
}

static int32_t fs_success(void)
{
    return fs_set_error(
        SHOEBILL_FS_OK,
        0,
        ""
    );
}

static int32_t fs_invalid(const char *message)
{
    return fs_set_error(
        SHOEBILL_FS_INVALID,
        EINVAL,
        message
    );
}

#if defined(_WIN32)

static int32_t fs_windows_error(void)
{
    DWORD error = GetLastError();
    int32_t status = SHOEBILL_FS_ERROR;

    switch (error) {
        case ERROR_FILE_NOT_FOUND:
        case ERROR_PATH_NOT_FOUND:
            status = SHOEBILL_FS_NOT_FOUND;
            break;

        case ERROR_ACCESS_DENIED:
            status = SHOEBILL_FS_PERMISSION;
            break;

        case ERROR_ALREADY_EXISTS:
        case ERROR_FILE_EXISTS:
            status = SHOEBILL_FS_EXISTS;
            break;

        case ERROR_DISK_FULL:
            status = SHOEBILL_FS_NO_SPACE;
            break;

        case ERROR_DIR_NOT_EMPTY:
            status = SHOEBILL_FS_NOT_EMPTY;
            break;

        case ERROR_SHARING_VIOLATION:
        case ERROR_LOCK_VIOLATION:
            status = SHOEBILL_FS_BUSY;
            break;

        case ERROR_NOT_ENOUGH_MEMORY:
        case ERROR_OUTOFMEMORY:
            status = SHOEBILL_FS_NO_MEMORY;
            break;

        case ERROR_FILENAME_EXCED_RANGE:
            status = SHOEBILL_FS_OVERFLOW;
            break;

        case ERROR_WRITE_PROTECT:
            status = SHOEBILL_FS_READ_ONLY;
            break;

        case ERROR_DIRECTORY:
            status = SHOEBILL_FS_NOT_DIRECTORY;
            break;
    }

    char message[SHOEBILL_FS_ERROR_CAPACITY];

    snprintf(
        message,
        sizeof(message),
        "Windows filesystem error: %lu",
        (unsigned long)error
    );

    return fs_set_error(
        status,
        (int32_t)error,
        message
    );
}

#endif

/* ============================================================
 * String utilities
 * ============================================================ */

static bool fs_path_valid(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }

    size_t length = 0;

    while (length < SHOEBILL_FS_PATH_CAPACITY &&
           path[length] != '\0') {
        ++length;
    }

    return length < SHOEBILL_FS_PATH_CAPACITY;
}

static char *fs_duplicate(const char *text)
{
    if (text == NULL) {
        return NULL;
    }

    size_t length = strlen(text);

    char *copy = malloc(length + 1);

    if (copy == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate string"
        );

        return NULL;
    }

    memcpy(copy, text, length + 1);

    return copy;
}

static char *fs_duplicate_bytes(
    const uint8_t *source,
    uint64_t length
)
{
    if (source == NULL ||
        length == 0 ||
        length >= SHOEBILL_FS_PATH_CAPACITY) {
        fs_invalid("Invalid path buffer");
        return NULL;
    }

    if (memchr(source, 0, (size_t)length) != NULL) {
        fs_invalid("Embedded NUL in path");
        return NULL;
    }

    char *result = malloc((size_t)length + 1);

    if (result == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate path"
        );

        return NULL;
    }

    memcpy(result, source, (size_t)length);

    result[length] = '\0';

    return result;
}

static int64_t fs_copy_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (source == NULL) {
        return fs_invalid("Invalid source string");
    }

    size_t length = strlen(source);

    if (destination == NULL && capacity == 0) {
        fs_success();
        return (int64_t)length;
    }

    if (destination == NULL) {
        return fs_invalid("Invalid destination");
    }

    if (capacity <= length) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Destination buffer is too small"
        );
    }

    memcpy(destination, source, length + 1);

    fs_success();

    return (int64_t)length;
}

/* ============================================================
 * Windows Unicode paths
 * ============================================================ */

#if defined(_WIN32)

static wchar_t *fs_utf8_to_wide(const char *text)
{
    if (text == NULL) {
        fs_invalid("Invalid UTF-8 string");
        return NULL;
    }

    int length = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        text,
        -1,
        NULL,
        0
    );

    if (length <= 0) {
        fs_windows_error();
        return NULL;
    }

    wchar_t *result = calloc(
        (size_t)length,
        sizeof(wchar_t)
    );

    if (result == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate Unicode path"
        );

        return NULL;
    }

    if (MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            text,
            -1,
            result,
            length
        ) <= 0) {

        fs_windows_error();
        free(result);

        return NULL;
    }

    return result;
}

static char *fs_wide_to_utf8(const wchar_t *text)
{
    int length = WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        text,
        -1,
        NULL,
        0,
        NULL,
        NULL
    );

    if (length <= 0) {
        fs_windows_error();
        return NULL;
    }

    char *result = malloc((size_t)length);

    if (result == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate UTF-8 path"
        );

        return NULL;
    }

    if (WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            text,
            -1,
            result,
            length,
            NULL,
            NULL
        ) <= 0) {

        fs_windows_error();
        free(result);

        return NULL;
    }

    return result;
}

#endif

/* ============================================================
 * Numeric utilities
 * ============================================================ */

static uint64_t fs_saturating_add(
    uint64_t left,
    uint64_t right
)
{
    if (right > UINT64_MAX - left) {
        return UINT64_MAX;
    }

    return left + right;
}

static uint64_t fs_saturating_multiply(
    uint64_t left,
    uint64_t right
)
{
    if (left != 0 && right > UINT64_MAX / left) {
        return UINT64_MAX;
    }

    return left * right;
}

static int64_t fs_timestamp_ns(
    int64_t seconds,
    int64_t nanoseconds
)
{
    const int64_t scale = INT64_C(1000000000);

    if (seconds > INT64_MAX / scale) {
        return INT64_MAX;
    }

    if (seconds < INT64_MIN / scale) {
        return INT64_MIN;
    }

    int64_t result = seconds * scale;

    if (nanoseconds > 0 &&
        result > INT64_MAX - nanoseconds) {
        return INT64_MAX;
    }

    return result + nanoseconds;
}

/* ============================================================
 * Path separators
 * ============================================================ */

static bool fs_is_separator(char value)
{
#if defined(_WIN32)
    return value == '/' || value == '\\';
#else
    return value == '/';
#endif
}

char shoebill_fs_path_separator(void)
{
#if defined(_WIN32)
    return '\\';
#else
    return '/';
#endif
}

char shoebill_fs_path_list_separator(void)
{
#if defined(_WIN32)
    return ';';
#else
    return ':';
#endif
}

/* ============================================================
 * Path classification
 * ============================================================ */

bool shoebill_fs_path_is_absolute(const char *path)
{
    if (!fs_path_valid(path)) {
        return false;
    }

#if defined(_WIN32)

    if (fs_is_separator(path[0]) &&
        fs_is_separator(path[1])) {
        return true;
    }

    bool drive =
        (path[0] >= 'A' && path[0] <= 'Z') ||
        (path[0] >= 'a' && path[0] <= 'z');

    return drive &&
           path[1] == ':' &&
           fs_is_separator(path[2]);

#else

    return path[0] == '/';

#endif
}

bool shoebill_fs_path_is_relative(const char *path)
{
    return fs_path_valid(path) &&
           !shoebill_fs_path_is_absolute(path);
}

static const char *fs_basename(const char *path)
{
    const char *result = path;

    for (const char *cursor = path;
         *cursor != '\0';
         ++cursor) {

        if (fs_is_separator(*cursor)) {
            result = cursor + 1;
        }
    }

    return result;
}

static const char *fs_extension(const char *path)
{
    const char *name = fs_basename(path);
    const char *dot = strrchr(name, '.');

    if (dot == NULL ||
        dot == name ||
        dot[1] == '\0') {
        return "";
    }

    return dot + 1;
}

int64_t shoebill_fs_path_basename(
    const char *path,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid path");
    }

    return fs_copy_output(
        fs_basename(path),
        destination,
        capacity
    );
}

int64_t shoebill_fs_path_extension(
    const char *path,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid path");
    }

    return fs_copy_output(
        fs_extension(path),
        destination,
        capacity
    );
}

bool shoebill_fs_path_has_extension(
    const char *path,
    const char *extension
)
{
    if (!fs_path_valid(path) || extension == NULL) {
        return false;
    }

    if (extension[0] == '.') {
        ++extension;
    }

    return strcmp(
        fs_extension(path),
        extension
    ) == 0;
}

bool shoebill_fs_path_is_vitte(const char *path)
{
    return shoebill_fs_path_has_extension(path, "vit") ||
           shoebill_fs_path_has_extension(path, "vitl");
}

bool shoebill_fs_path_is_hidden(const char *path)
{
    if (!fs_path_valid(path)) {
        return false;
    }

    const char *name = fs_basename(path);

    return name[0] == '.' &&
           strcmp(name, ".") != 0 &&
           strcmp(name, "..") != 0;
}

/* ============================================================
 * Path joining
 * ============================================================ */

static char *fs_join_alloc(
    const char *left,
    const char *right
)
{
    if (!fs_path_valid(left) ||
        !fs_path_valid(right)) {
        fs_invalid("Invalid path component");
        return NULL;
    }

    if (shoebill_fs_path_is_absolute(right)) {
        return fs_duplicate(right);
    }

#if defined(_WIN32)
    if (fs_is_separator(right[0]) ||
        (right[0] != '\0' && right[1] == ':')) {
        fs_invalid("Ambiguous Windows path component");
        return NULL;
    }
#endif

    size_t left_length = strlen(left);
    size_t right_length = strlen(right);

    bool separator =
        !fs_is_separator(left[left_length - 1]);

    size_t length =
        left_length + right_length + (separator ? 1 : 0);

    if (length >= SHOEBILL_FS_PATH_CAPACITY) {
        fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Joined path is too long"
        );

        return NULL;
    }

    char *result = malloc(length + 1);

    if (result == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate joined path"
        );

        return NULL;
    }

    memcpy(result, left, left_length);

    size_t position = left_length;

    if (separator) {
        result[position++] =
            shoebill_fs_path_separator();
    }

    memcpy(
        result + position,
        right,
        right_length + 1
    );

    return result;
}

int64_t shoebill_fs_path_join(
    const char *left,
    const char *right,
    uint8_t *destination,
    uint64_t capacity
)
{
    char *path = fs_join_alloc(left, right);

    if (path == NULL) {
        return fs_last_status;
    }

    int64_t result = fs_copy_output(
        path,
        destination,
        capacity
    );

    free(path);

    return result;
}

/* ============================================================
 * Parent path
 * ============================================================ */

static char *fs_parent_alloc(const char *path)
{
    if (!fs_path_valid(path)) {
        fs_invalid("Invalid path");
        return NULL;
    }

    char *result = fs_duplicate(path);

    if (result == NULL) {
        return NULL;
    }

    size_t length = strlen(result);
    size_t root = 0;

    if (fs_is_separator(result[0])) {
        root = 1;
    }

#if defined(_WIN32)
    if (length >= 3 &&
        result[1] == ':' &&
        fs_is_separator(result[2])) {
        root = 3;
    }

    if (length >= 2 &&
        fs_is_separator(result[0]) &&
        fs_is_separator(result[1])) {

        size_t index = 2;

        while (result[index] != '\0' &&
               !fs_is_separator(result[index])) {
            ++index;
        }

        if (result[index] == '\0') {
            free(result);
            fs_invalid("Invalid UNC path");
            return NULL;
        }

        ++index;

        while (result[index] != '\0' &&
               !fs_is_separator(result[index])) {
            ++index;
        }

        root = index;
    }
#endif

    while (length > root &&
           fs_is_separator(result[length - 1])) {
        result[--length] = '\0';
    }

    if (length == root && root != 0) {
        return result;
    }

    while (length > root &&
           !fs_is_separator(result[length - 1])) {
        --length;
    }

    if (length == 0) {
        free(result);
        return fs_duplicate(".");
    }

    while (length > root &&
           fs_is_separator(result[length - 1])) {
        --length;
    }

    result[length] = '\0';

    return result;
}

int64_t shoebill_fs_path_parent(
    const char *path,
    uint8_t *destination,
    uint64_t capacity
)
{
    char *parent = fs_parent_alloc(path);

    if (parent == NULL) {
        return fs_last_status;
    }

    int64_t result = fs_copy_output(
        parent,
        destination,
        capacity
    );

    free(parent);

    return result;
}

/* ============================================================
 * File information
 * ============================================================ */

#if !defined(_WIN32)

static int32_t fs_type_from_mode(mode_t mode)
{
    if (S_ISREG(mode)) {
        return SHOEBILL_FS_TYPE_FILE;
    }

    if (S_ISDIR(mode)) {
        return SHOEBILL_FS_TYPE_DIRECTORY;
    }

    if (S_ISLNK(mode)) {
        return SHOEBILL_FS_TYPE_SYMLINK;
    }

    if (S_ISBLK(mode)) {
        return SHOEBILL_FS_TYPE_BLOCK;
    }

    if (S_ISCHR(mode)) {
        return SHOEBILL_FS_TYPE_CHARACTER;
    }

    if (S_ISFIFO(mode)) {
        return SHOEBILL_FS_TYPE_FIFO;
    }

#ifdef S_ISSOCK
    if (S_ISSOCK(mode)) {
        return SHOEBILL_FS_TYPE_SOCKET;
    }
#endif

    return SHOEBILL_FS_TYPE_UNKNOWN;
}

#endif

#if defined(_WIN32)

static int64_t fs_filetime_ns(FILETIME value)
{
    ULARGE_INTEGER number;

    number.LowPart = value.dwLowDateTime;
    number.HighPart = value.dwHighDateTime;

    const uint64_t epoch =
        UINT64_C(116444736000000000);

    if (number.QuadPart >= epoch) {
        uint64_t ticks = number.QuadPart - epoch;

        if (ticks > (uint64_t)INT64_MAX / 100) {
            return INT64_MAX;
        }

        return (int64_t)(ticks * 100);
    }

    uint64_t ticks = epoch - number.QuadPart;

    if (ticks > (uint64_t)INT64_MAX / 100) {
        return INT64_MIN;
    }

    return -(int64_t)(ticks * 100);
}

#endif

int32_t shoebill_fs_info(
    const char *path,
    bool follow_symlinks,
    ShoebillFilesystemInfo *output
)
{
    if (!fs_path_valid(path) || output == NULL) {
        return fs_invalid("Invalid file information request");
    }

    memset(output, 0, sizeof(*output));

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    DWORD flags = FILE_FLAG_BACKUP_SEMANTICS;

    if (!follow_symlinks) {
        flags |= FILE_FLAG_OPEN_REPARSE_POINT;
    }

    HANDLE handle = CreateFileW(
        wide,
        FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ |
        FILE_SHARE_WRITE |
        FILE_SHARE_DELETE,
        NULL,
        OPEN_EXISTING,
        flags,
        NULL
    );

    free(wide);

    if (handle == INVALID_HANDLE_VALUE) {
        return fs_windows_error();
    }

    BY_HANDLE_FILE_INFORMATION info;

    if (!GetFileInformationByHandle(handle, &info)) {
        int32_t status = fs_windows_error();

        CloseHandle(handle);

        return status;
    }

    output->size =
        ((uint64_t)info.nFileSizeHigh << 32) |
        info.nFileSizeLow;

    output->inode =
        ((uint64_t)info.nFileIndexHigh << 32) |
        info.nFileIndexLow;

    output->device = info.dwVolumeSerialNumber;
    output->links = info.nNumberOfLinks;

    output->created_ns =
        fs_filetime_ns(info.ftCreationTime);

    output->accessed_ns =
        fs_filetime_ns(info.ftLastAccessTime);

    output->modified_ns =
        fs_filetime_ns(info.ftLastWriteTime);

    if (!follow_symlinks &&
        (info.dwFileAttributes &
         FILE_ATTRIBUTE_REPARSE_POINT)) {

        output->type = SHOEBILL_FS_TYPE_SYMLINK;

    } else if (info.dwFileAttributes &
               FILE_ATTRIBUTE_DIRECTORY) {

        output->type = SHOEBILL_FS_TYPE_DIRECTORY;

    } else {

        output->type = SHOEBILL_FS_TYPE_FILE;
    }

    output->hidden =
        (info.dwFileAttributes &
         FILE_ATTRIBUTE_HIDDEN) != 0;

    /*
     * Windows attributes are not equivalent to ACL access.
     * These fields describe basic attribute-level availability.
     */

    output->readable = 1;

    output->writable =
        (info.dwFileAttributes &
         FILE_ATTRIBUTE_READONLY) == 0;

    output->mode = output->writable ? 0666 : 0444;

    FILE_STANDARD_INFO standard_info;

    if (GetFileInformationByHandleEx(
            handle,
            FileStandardInfo,
            &standard_info,
            sizeof(standard_info)
        )) {

        if (standard_info.AllocationSize.QuadPart >= 0) {
            output->allocated_size =
                (uint64_t)standard_info.AllocationSize.QuadPart;
        }
    }

    CloseHandle(handle);

#else

    struct stat info;

    int result = follow_symlinks
        ? stat(path, &info)
        : lstat(path, &info);

    if (result != 0) {
        return fs_errno_error();
    }

    output->size =
        info.st_size < 0 ? 0 : (uint64_t)info.st_size;

    output->allocated_size =
        info.st_blocks < 0
        ? 0
        : fs_saturating_multiply(
            (uint64_t)info.st_blocks,
            512
        );

    output->inode = (uint64_t)info.st_ino;
    output->device = (uint64_t)info.st_dev;
    output->links = (uint64_t)info.st_nlink;

    output->mode = (uint32_t)info.st_mode;
    output->uid = (uint32_t)info.st_uid;
    output->gid = (uint32_t)info.st_gid;

    output->type = fs_type_from_mode(info.st_mode);

#if defined(__APPLE__)

    output->accessed_ns = fs_timestamp_ns(
        info.st_atimespec.tv_sec,
        info.st_atimespec.tv_nsec
    );

    output->modified_ns = fs_timestamp_ns(
        info.st_mtimespec.tv_sec,
        info.st_mtimespec.tv_nsec
    );

    output->changed_ns = fs_timestamp_ns(
        info.st_ctimespec.tv_sec,
        info.st_ctimespec.tv_nsec
    );

    output->created_ns = fs_timestamp_ns(
        info.st_birthtimespec.tv_sec,
        info.st_birthtimespec.tv_nsec
    );

#else

    output->accessed_ns = fs_timestamp_ns(
        info.st_atim.tv_sec,
        info.st_atim.tv_nsec
    );

    output->modified_ns = fs_timestamp_ns(
        info.st_mtim.tv_sec,
        info.st_mtim.tv_nsec
    );

    output->changed_ns = fs_timestamp_ns(
        info.st_ctim.tv_sec,
        info.st_ctim.tv_nsec
    );

#if defined(__FreeBSD__)

    output->created_ns = fs_timestamp_ns(
        info.st_birthtim.tv_sec,
        info.st_birthtim.tv_nsec
    );

#endif

#endif

    output->readable = access(path, R_OK) == 0;
    output->writable = access(path, W_OK) == 0;
    output->executable = access(path, X_OK) == 0;
    output->hidden = shoebill_fs_path_is_hidden(path);

#endif

    return fs_success();
}

/* ============================================================
 * File classification
 * ============================================================ */

bool shoebill_fs_exists(const char *path)
{
    ShoebillFilesystemInfo info;

    return shoebill_fs_info(
        path,
        false,
        &info
    ) == SHOEBILL_FS_OK;
}

int32_t shoebill_fs_type(const char *path)
{
    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        path,
        false,
        &info
    );

    return status == SHOEBILL_FS_OK
        ? info.type
        : status;
}

bool shoebill_fs_is_file(const char *path)
{
    return shoebill_fs_type(path) ==
           SHOEBILL_FS_TYPE_FILE;
}

bool shoebill_fs_is_directory(const char *path)
{
    return shoebill_fs_type(path) ==
           SHOEBILL_FS_TYPE_DIRECTORY;
}

bool shoebill_fs_is_symlink(const char *path)
{
    return shoebill_fs_type(path) ==
           SHOEBILL_FS_TYPE_SYMLINK;
}

int64_t shoebill_fs_size(const char *path)
{
    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        path,
        true,
        &info
    );

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    if (info.size > INT64_MAX) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "File size exceeds signed 64-bit range"
        );
    }

    return (int64_t)info.size;
}

int64_t shoebill_fs_modified_ns(const char *path)
{
    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        path,
        true,
        &info
    );

    return status == SHOEBILL_FS_OK
        ? info.modified_ns
        : status;
}

bool shoebill_fs_same_file(
    const char *left,
    const char *right
)
{
    ShoebillFilesystemInfo first;
    ShoebillFilesystemInfo second;

    if (shoebill_fs_info(
            left,
            true,
            &first
        ) != SHOEBILL_FS_OK) {
        return false;
    }

    if (shoebill_fs_info(
            right,
            true,
            &second
        ) != SHOEBILL_FS_OK) {
        return false;
    }

    return first.device == second.device &&
           first.inode == second.inode;
}

/* ============================================================
 * Descriptor opening
 * ============================================================ */

int32_t shoebill_fs_open(
    const char *path,
    uint32_t flags,
    uint32_t mode
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid file path");
    }

    const uint32_t supported =
        SHOEBILL_FS_OPEN_READ |
        SHOEBILL_FS_OPEN_WRITE |
        SHOEBILL_FS_OPEN_CREATE |
        SHOEBILL_FS_OPEN_TRUNCATE |
        SHOEBILL_FS_OPEN_APPEND |
        SHOEBILL_FS_OPEN_EXCLUSIVE;

    if ((flags & ~supported) != 0) {
        return fs_invalid("Unsupported open flags");
    }

    bool readable =
        (flags & SHOEBILL_FS_OPEN_READ) != 0;

    bool writable =
        (flags & SHOEBILL_FS_OPEN_WRITE) != 0;

    if (!readable && !writable) {
        return fs_invalid("Missing access mode");
    }

    if (!writable &&
        (flags & (
            SHOEBILL_FS_OPEN_TRUNCATE |
            SHOEBILL_FS_OPEN_APPEND |
            SHOEBILL_FS_OPEN_CREATE
        ))) {
        return fs_invalid("Write access is required");
    }

    if ((flags & SHOEBILL_FS_OPEN_EXCLUSIVE) &&
        !(flags & SHOEBILL_FS_OPEN_CREATE)) {
        return fs_invalid("Exclusive mode requires creation");
    }

    int native_flags = 0;

    if (readable && writable) {
        native_flags |= O_RDWR;
    } else if (writable) {
        native_flags |= O_WRONLY;
    } else {
        native_flags |= O_RDONLY;
    }

    if (flags & SHOEBILL_FS_OPEN_CREATE) {
        native_flags |= O_CREAT;
    }

    if (flags & SHOEBILL_FS_OPEN_TRUNCATE) {
        native_flags |= O_TRUNC;
    }

    if (flags & SHOEBILL_FS_OPEN_APPEND) {
        native_flags |= O_APPEND;
    }

    if (flags & SHOEBILL_FS_OPEN_EXCLUSIVE) {
        native_flags |= O_EXCL;
    }

#if defined(_WIN32)

    native_flags |= _O_BINARY | _O_NOINHERIT;

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    int descriptor = _wopen(
        wide,
        native_flags,
        (mode & 0222) ? (_S_IREAD | _S_IWRITE) : _S_IREAD
    );

    int saved = errno;

    free(wide);

    errno = saved;

#else

#ifdef O_CLOEXEC
    native_flags |= O_CLOEXEC;
#endif

    int descriptor;

    do {
        descriptor = open(
            path,
            native_flags,
            (mode_t)(mode & 0777)
        );
    } while (descriptor < 0 && errno == EINTR);

#ifndef O_CLOEXEC
    if (descriptor >= 0 &&
        fcntl(descriptor, F_SETFD, FD_CLOEXEC) < 0) {

        int saved = errno;

        close(descriptor);

        errno = saved;

        return fs_errno_error();
    }
#endif

#endif

    if (descriptor < 0) {
        return fs_errno_error();
    }

    fs_success();

    return descriptor;
}

int32_t shoebill_fs_open_read(const char *path)
{
    return shoebill_fs_open(
        path,
        SHOEBILL_FS_OPEN_READ,
        0
    );
}

int32_t shoebill_fs_open_write(const char *path)
{
    return shoebill_fs_open(
        path,
        SHOEBILL_FS_OPEN_WRITE |
        SHOEBILL_FS_OPEN_CREATE |
        SHOEBILL_FS_OPEN_TRUNCATE,
        SHOEBILL_FS_DEFAULT_FILE_MODE
    );
}

int32_t shoebill_fs_open_append(const char *path)
{
    return shoebill_fs_open(
        path,
        SHOEBILL_FS_OPEN_WRITE |
        SHOEBILL_FS_OPEN_CREATE |
        SHOEBILL_FS_OPEN_APPEND,
        SHOEBILL_FS_DEFAULT_FILE_MODE
    );
}

int32_t shoebill_fs_open_read_write(const char *path)
{
    return shoebill_fs_open(
        path,
        SHOEBILL_FS_OPEN_READ |
        SHOEBILL_FS_OPEN_WRITE,
        0
    );
}

int32_t shoebill_fs_create_exclusive(const char *path)
{
    return shoebill_fs_open(
        path,
        SHOEBILL_FS_OPEN_WRITE |
        SHOEBILL_FS_OPEN_CREATE |
        SHOEBILL_FS_OPEN_EXCLUSIVE,
        SHOEBILL_FS_DEFAULT_FILE_MODE
    );
}

/* ============================================================
 * Descriptor lifecycle
 * ============================================================ */

int32_t shoebill_fs_close(int32_t descriptor)
{
    if (descriptor < 0) {
        return fs_invalid("Invalid file descriptor");
    }

    /*
     * Never retry close() automatically after EINTR:
     * the descriptor may already have been released.
     */

    if (FS_CLOSE(descriptor) != 0) {
        return fs_errno_error();
    }

    return fs_success();
}

int32_t shoebill_fs_duplicate(int32_t descriptor)
{
    if (descriptor < 0) {
        return fs_invalid("Invalid file descriptor");
    }

#if !defined(_WIN32) && defined(F_DUPFD_CLOEXEC)

    int result = fcntl(
        descriptor,
        F_DUPFD_CLOEXEC,
        0
    );

#else

    int result = FS_DUP(descriptor);

#if !defined(_WIN32)
    if (result >= 0 &&
        fcntl(result, F_SETFD, FD_CLOEXEC) < 0) {

        int saved = errno;

        close(result);

        errno = saved;

        return fs_errno_error();
    }
#endif

#endif

    if (result < 0) {
        return fs_errno_error();
    }

    fs_success();

    return result;
}

int32_t shoebill_fs_flush(int32_t descriptor)
{
    if (descriptor < 0) {
        return fs_invalid("Invalid file descriptor");
    }

    int result;

    do {
        result = FS_SYNC(descriptor);
    } while (result != 0 && errno == EINTR);

    if (result != 0) {
        return fs_errno_error();
    }

    return fs_success();
}

/* ============================================================
 * Reading
 * ============================================================ */

int64_t shoebill_fs_read(
    int32_t descriptor,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (descriptor < 0 ||
        (destination == NULL && capacity != 0)) {
        return fs_invalid("Invalid read request");
    }

    if (capacity == 0) {
        fs_success();
        return 0;
    }

#if defined(_WIN32)

    unsigned int length =
        capacity > INT_MAX
        ? INT_MAX
        : (unsigned int)capacity;

    int result;

#else

    size_t length =
        capacity > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)capacity;

    ssize_t result;

#endif

    do {
        result = FS_READ(
            descriptor,
            destination,
            length
        );
    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return fs_errno_error();
    }

    fs_success();

    return (int64_t)result;
}

int32_t shoebill_fs_read_exact(
    int32_t descriptor,
    uint8_t *destination,
    uint64_t length,
    uint64_t *read_count
)
{
    if (read_count == NULL ||
        length > SIZE_MAX ||
        (destination == NULL && length != 0)) {
        return fs_invalid("Invalid exact read request");
    }

    *read_count = 0;

    while (*read_count < length) {
        int64_t result = shoebill_fs_read(
            descriptor,
            destination + (size_t)*read_count,
            length - *read_count
        );

        if (result < 0) {
            return (int32_t)result;
        }

        if (result == 0) {
            return fs_set_error(
                SHOEBILL_FS_EOF,
                0,
                "Unexpected end of file"
            );
        }

        *read_count += (uint64_t)result;
    }

    return fs_success();
}

int32_t shoebill_fs_read_byte(int32_t descriptor)
{
    uint8_t value;

    int64_t result = shoebill_fs_read(
        descriptor,
        &value,
        1
    );

    if (result < 0) {
        return (int32_t)result;
    }

    if (result == 0) {
        return fs_set_error(
            SHOEBILL_FS_EOF,
            0,
            "End of file"
        );
    }

    return value;
}

/* ============================================================
 * Writing
 * ============================================================ */

int64_t shoebill_fs_write(
    int32_t descriptor,
    const uint8_t *source,
    uint64_t length
)
{
    if (descriptor < 0 ||
        (source == NULL && length != 0)) {
        return fs_invalid("Invalid write request");
    }

    if (length == 0) {
        fs_success();
        return 0;
    }

#if defined(_WIN32)

    unsigned int count =
        length > INT_MAX
        ? INT_MAX
        : (unsigned int)length;

    int result;

#else

    size_t count =
        length > (uint64_t)SSIZE_MAX
        ? (size_t)SSIZE_MAX
        : (size_t)length;

    ssize_t result;

#endif

    do {
        result = FS_WRITE(
            descriptor,
            source,
            count
        );
    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return fs_errno_error();
    }

    fs_success();

    return (int64_t)result;
}

int32_t shoebill_fs_write_all(
    int32_t descriptor,
    const uint8_t *source,
    uint64_t length,
    uint64_t *written_count
)
{
    if (written_count == NULL ||
        length > SIZE_MAX ||
        (source == NULL && length != 0)) {
        return fs_invalid("Invalid complete write request");
    }

    *written_count = 0;

    while (*written_count < length) {
        int64_t result = shoebill_fs_write(
            descriptor,
            source + (size_t)*written_count,
            length - *written_count
        );

        if (result < 0) {
            return (int32_t)result;
        }

        if (result == 0) {
            return fs_set_error(
                SHOEBILL_FS_ERROR,
                0,
                "Write operation made no progress"
            );
        }

        *written_count += (uint64_t)result;
    }

    return fs_success();
}

int32_t shoebill_fs_write_byte(
    int32_t descriptor,
    uint8_t value
)
{
    uint64_t written;

    return shoebill_fs_write_all(
        descriptor,
        &value,
        1,
        &written
    );
}

int32_t shoebill_fs_write_string(
    int32_t descriptor,
    const char *text
)
{
    if (text == NULL) {
        return fs_invalid("Invalid string");
    }

    uint64_t written;

    return shoebill_fs_write_all(
        descriptor,
        (const uint8_t *)text,
        strlen(text),
        &written
    );
}

/* ============================================================
 * Seeking
 * ============================================================ */

int64_t shoebill_fs_seek(
    int32_t descriptor,
    int64_t offset,
    int32_t origin
)
{
    if (descriptor < 0) {
        return fs_invalid("Invalid file descriptor");
    }

    int native_origin;

    switch (origin) {
        case SHOEBILL_FS_SEEK_START:
            native_origin = SEEK_SET;
            break;

        case SHOEBILL_FS_SEEK_CURRENT:
            native_origin = SEEK_CUR;
            break;

        case SHOEBILL_FS_SEEK_END:
            native_origin = SEEK_END;
            break;

        default:
            return fs_invalid("Invalid seek origin");
    }

#if defined(_WIN32)

    int64_t result = FS_SEEK(
        descriptor,
        offset,
        native_origin
    );

#else

    off_t native_offset = (off_t)offset;

    if ((int64_t)native_offset != offset) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Seek offset exceeds platform range"
        );
    }

    off_t result = FS_SEEK(
        descriptor,
        native_offset,
        native_origin
    );

#endif

    if (result < 0) {
        return fs_errno_error();
    }

    fs_success();

    return (int64_t)result;
}

int64_t shoebill_fs_tell(int32_t descriptor)
{
    return shoebill_fs_seek(
        descriptor,
        0,
        SHOEBILL_FS_SEEK_CURRENT
    );
}

int64_t shoebill_fs_rewind(int32_t descriptor)
{
    return shoebill_fs_seek(
        descriptor,
        0,
        SHOEBILL_FS_SEEK_START
    );
}

int32_t shoebill_fs_truncate(
    int32_t descriptor,
    uint64_t length
)
{
    if (descriptor < 0 || length > INT64_MAX) {
        return fs_invalid("Invalid truncate request");
    }

#if defined(_WIN32)

    errno_t result = _chsize_s(
        descriptor,
        length
    );

    if (result != 0) {
        errno = (int)result;
        return fs_errno_error();
    }

#else

    off_t native_length = (off_t)length;

    if (native_length < 0 ||
        (uint64_t)native_length != length) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "File length exceeds platform range"
        );
    }

    if (ftruncate(descriptor, native_length) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * Whole-file operations
 * ============================================================ */

int32_t shoebill_fs_read_file(
    const char *path,
    uint8_t *destination,
    uint64_t capacity,
    uint64_t *read_count
)
{
    if (read_count == NULL ||
        capacity > SIZE_MAX ||
        (destination == NULL && capacity != 0)) {
        return fs_invalid("Invalid file read request");
    }

    *read_count = 0;

    int32_t descriptor = shoebill_fs_open_read(path);

    if (descriptor < 0) {
        return descriptor;
    }

    int32_t status = SHOEBILL_FS_OK;

    while (*read_count < capacity) {
        int64_t result = shoebill_fs_read(
            descriptor,
            destination + (size_t)*read_count,
            capacity - *read_count
        );

        if (result < 0) {
            status = (int32_t)result;
            break;
        }

        if (result == 0) {
            break;
        }

        *read_count += (uint64_t)result;
    }

    if (status == SHOEBILL_FS_OK &&
        *read_count == capacity) {

        uint8_t extra;

        int64_t result = shoebill_fs_read(
            descriptor,
            &extra,
            1
        );

        if (result > 0) {
            status = fs_set_error(
                SHOEBILL_FS_OVERFLOW,
                0,
                "File exceeds destination capacity"
            );
        } else if (result < 0) {
            status = (int32_t)result;
        }
    }

    if (status != SHOEBILL_FS_OK) {
        FS_CLOSE(descriptor);
        return status;
    }

    return shoebill_fs_close(descriptor);
}

uint8_t *shoebill_fs_read_file_alloc(
    const char *path,
    uint64_t maximum,
    uint64_t *length
)
{
    if (length == NULL || maximum >= SIZE_MAX) {
        fs_invalid("Invalid allocation request");
        return NULL;
    }

    *length = 0;

    int64_t size = shoebill_fs_size(path);

    if (size < 0) {
        return NULL;
    }

    if ((uint64_t)size > maximum) {
        fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "File exceeds allocation limit"
        );

        return NULL;
    }

    uint8_t *buffer = malloc((size_t)size + 1);

    if (buffer == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate file buffer"
        );

        return NULL;
    }

    int32_t status = shoebill_fs_read_file(
        path,
        buffer,
        (uint64_t)size,
        length
    );

    if (status != SHOEBILL_FS_OK) {
        free(buffer);
        return NULL;
    }

    buffer[*length] = 0;

    return buffer;
}

static int32_t fs_write_file_mode(
    const char *path,
    const uint8_t *source,
    uint64_t length,
    bool append
)
{
    if (length > SIZE_MAX ||
        (source == NULL && length != 0)) {
        return fs_invalid("Invalid file write request");
    }

    int32_t descriptor = append
        ? shoebill_fs_open_append(path)
        : shoebill_fs_open_write(path);

    if (descriptor < 0) {
        return descriptor;
    }

    uint64_t written;

    int32_t status = shoebill_fs_write_all(
        descriptor,
        source,
        length,
        &written
    );

    if (status != SHOEBILL_FS_OK) {
        FS_CLOSE(descriptor);
        return status;
    }

    return shoebill_fs_close(descriptor);
}

int32_t shoebill_fs_write_file(
    const char *path,
    const uint8_t *source,
    uint64_t length
)
{
    return fs_write_file_mode(
        path,
        source,
        length,
        false
    );
}

int32_t shoebill_fs_append_file(
    const char *path,
    const uint8_t *source,
    uint64_t length
)
{
    return fs_write_file_mode(
        path,
        source,
        length,
        true
    );
}

/* ============================================================
 * File deletion
 * ============================================================ */

int32_t shoebill_fs_remove_file(const char *path)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid file path");
    }

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    BOOL result = DeleteFileW(wide);
    DWORD saved = GetLastError();

    free(wide);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (unlink(path) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * File renaming
 * ============================================================ */

int32_t shoebill_fs_rename(
    const char *source,
    const char *destination
)
{
    if (!fs_path_valid(source) ||
        !fs_path_valid(destination)) {
        return fs_invalid("Invalid rename request");
    }

#if defined(_WIN32)

    wchar_t *wide_source = fs_utf8_to_wide(source);

    if (wide_source == NULL) {
        return fs_last_status;
    }

    wchar_t *wide_destination =
        fs_utf8_to_wide(destination);

    if (wide_destination == NULL) {
        free(wide_source);
        return fs_last_status;
    }

    BOOL result = MoveFileExW(
        wide_source,
        wide_destination,
        MOVEFILE_REPLACE_EXISTING
    );

    DWORD saved = GetLastError();

    free(wide_source);
    free(wide_destination);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (rename(source, destination) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * Temporary files
 * ============================================================ */

static int32_t fs_create_temporary(
    const char *directory,
    char **output_path
)
{
    if (output_path == NULL ||
        !fs_path_valid(directory)) {
        return fs_invalid("Invalid temporary file request");
    }

    *output_path = NULL;

#if defined(_WIN32)

    wchar_t *wide_directory =
        fs_utf8_to_wide(directory);

    if (wide_directory == NULL) {
        return fs_last_status;
    }

    wchar_t temporary[MAX_PATH];

    UINT result = GetTempFileNameW(
        wide_directory,
        L"shb",
        0,
        temporary
    );

    DWORD saved = GetLastError();

    free(wide_directory);

    if (result == 0) {
        SetLastError(saved);
        return fs_windows_error();
    }

    char *path = fs_wide_to_utf8(temporary);

    if (path == NULL) {
        DeleteFileW(temporary);
        return fs_last_status;
    }

    int descriptor = _wopen(
        temporary,
        _O_RDWR |
        _O_BINARY |
        _O_NOINHERIT
    );

    if (descriptor < 0) {
        int32_t status = fs_errno_error();

        DeleteFileW(temporary);
        free(path);

        return status;
    }

#else

    char *path = fs_join_alloc(
        directory,
        ".shoebill-XXXXXX"
    );

    if (path == NULL) {
        return fs_last_status;
    }

    int descriptor = mkstemp(path);

    if (descriptor < 0) {
        int32_t status = fs_errno_error();

        free(path);

        return status;
    }

    if (fcntl(
            descriptor,
            F_SETFD,
            FD_CLOEXEC
        ) < 0) {

        int32_t status = fs_errno_error();

        close(descriptor);
        unlink(path);
        free(path);

        return status;
    }

#endif

    *output_path = path;

    fs_success();

    return descriptor;
}

/* ============================================================
 * Atomic file saving
 * ============================================================ */

int32_t shoebill_fs_write_atomic(
    const char *path,
    const uint8_t *source,
    uint64_t length
)
{
    if (!fs_path_valid(path) ||
        length > SIZE_MAX ||
        (source == NULL && length != 0)) {
        return fs_invalid("Invalid atomic write request");
    }

    ShoebillFilesystemInfo existing;

    int32_t existing_status = shoebill_fs_info(
        path,
        false,
        &existing
    );

    if (existing_status == SHOEBILL_FS_OK) {
        if (existing.type != SHOEBILL_FS_TYPE_FILE) {
            return fs_invalid(
                "Atomic save requires a regular file"
            );
        }
    } else if (existing_status != SHOEBILL_FS_NOT_FOUND) {
        return existing_status;
    }

    char *directory = fs_parent_alloc(path);

    if (directory == NULL) {
        return fs_last_status;
    }

    char *temporary = NULL;

    int32_t descriptor = fs_create_temporary(
        directory,
        &temporary
    );

    if (descriptor < 0) {
        free(directory);
        return descriptor;
    }

    uint64_t written;

    int32_t status = shoebill_fs_write_all(
        descriptor,
        source,
        length,
        &written
    );

#if !defined(_WIN32)

    if (status == SHOEBILL_FS_OK &&
        existing_status == SHOEBILL_FS_OK) {

        if (fchmod(
                descriptor,
                (mode_t)(existing.mode & 0777)
            ) != 0) {

            status = fs_errno_error();
        }
    }

#endif

    if (status == SHOEBILL_FS_OK) {
        status = shoebill_fs_flush(descriptor);
    }

    if (status == SHOEBILL_FS_OK) {
        status = shoebill_fs_close(descriptor);
    } else {
        FS_CLOSE(descriptor);
    }

    if (status == SHOEBILL_FS_OK) {
        status = shoebill_fs_rename(
            temporary,
            path
        );
    }

    if (status != SHOEBILL_FS_OK) {
        int32_t saved_status = fs_last_status;
        int32_t saved_native = fs_last_native_error;

        char saved_message[SHOEBILL_FS_ERROR_CAPACITY];

        memcpy(
            saved_message,
            fs_last_error,
            sizeof(saved_message)
        );

        shoebill_fs_remove_file(temporary);

        free(temporary);
        free(directory);

        return fs_set_error(
            saved_status,
            saved_native,
            saved_message
        );
    }

    free(temporary);
    free(directory);

    return fs_success();
}

/* ============================================================
 * File copying
 * ============================================================ */

int32_t shoebill_fs_copy_file(
    const char *source,
    const char *destination,
    bool overwrite
)
{
    if (!fs_path_valid(source) ||
        !fs_path_valid(destination)) {
        return fs_invalid("Invalid copy request");
    }

    if (shoebill_fs_same_file(source, destination)) {
        return fs_invalid(
            "Source and destination are the same file"
        );
    }

    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        source,
        true,
        &info
    );

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    if (info.type != SHOEBILL_FS_TYPE_FILE) {
        return fs_invalid("Source is not a regular file");
    }

#if defined(_WIN32)

    wchar_t *wide_source = fs_utf8_to_wide(source);

    if (wide_source == NULL) {
        return fs_last_status;
    }

    wchar_t *wide_destination =
        fs_utf8_to_wide(destination);

    if (wide_destination == NULL) {
        free(wide_source);
        return fs_last_status;
    }

    BOOL result = CopyFileW(
        wide_source,
        wide_destination,
        overwrite ? FALSE : TRUE
    );

    DWORD saved = GetLastError();

    free(wide_source);
    free(wide_destination);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    int input = shoebill_fs_open_read(source);

    if (input < 0) {
        return input;
    }

    int flags = O_WRONLY | O_CREAT;

    if (!overwrite) {
        flags |= O_EXCL;
    }

#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif

#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif

    int output = open(
        destination,
        flags,
        (mode_t)(info.mode & 0777)
    );

    if (output < 0) {
        status = fs_errno_error();

        close(input);

        return status;
    }

    struct stat source_info;
    struct stat destination_info;

    if (fstat(input, &source_info) != 0 ||
        fstat(output, &destination_info) != 0) {

        status = fs_errno_error();

        close(input);
        close(output);

        return status;
    }

    if (!S_ISREG(source_info.st_mode) ||
        !S_ISREG(destination_info.st_mode) ||
        (source_info.st_dev == destination_info.st_dev &&
         source_info.st_ino == destination_info.st_ino)) {

        close(input);
        close(output);

        return fs_invalid("Unsafe copy destination");
    }

    if (ftruncate(output, 0) != 0) {
        status = fs_errno_error();

        close(input);
        close(output);

        return status;
    }

    uint8_t *buffer = malloc(
        SHOEBILL_FS_BUFFER_CAPACITY
    );

    if (buffer == NULL) {
        close(input);
        close(output);

        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate copy buffer"
        );
    }

    status = SHOEBILL_FS_OK;

    for (;;) {
        int64_t count = shoebill_fs_read(
            input,
            buffer,
            SHOEBILL_FS_BUFFER_CAPACITY
        );

        if (count < 0) {
            status = (int32_t)count;
            break;
        }

        if (count == 0) {
            break;
        }

        uint64_t written;

        status = shoebill_fs_write_all(
            output,
            buffer,
            (uint64_t)count,
            &written
        );

        if (status != SHOEBILL_FS_OK) {
            break;
        }
    }

    free(buffer);

    close(input);

    if (status != SHOEBILL_FS_OK) {
        close(output);
        return status;
    }

    status = shoebill_fs_close(output);

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

#endif

    return fs_success();
}

/* ============================================================
 * File comparison
 * ============================================================ */

int32_t shoebill_fs_compare_files(
    const char *left,
    const char *right,
    uint32_t *equal
)
{
    if (equal == NULL) {
        return fs_invalid("Missing comparison output");
    }

    *equal = 0;

    int64_t left_size = shoebill_fs_size(left);

    if (left_size < 0) {
        return (int32_t)left_size;
    }

    int64_t right_size = shoebill_fs_size(right);

    if (right_size < 0) {
        return (int32_t)right_size;
    }

    if (left_size != right_size) {
        return fs_success();
    }

    int32_t first = shoebill_fs_open_read(left);

    if (first < 0) {
        return first;
    }

    int32_t second = shoebill_fs_open_read(right);

    if (second < 0) {
        FS_CLOSE(first);
        return second;
    }

    uint8_t *buffer = malloc(
        SHOEBILL_FS_BUFFER_CAPACITY * 2
    );

    if (buffer == NULL) {
        FS_CLOSE(first);
        FS_CLOSE(second);

        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate comparison buffer"
        );
    }

    uint8_t *other =
        buffer + SHOEBILL_FS_BUFFER_CAPACITY;

    uint64_t remaining = (uint64_t)left_size;

    int32_t status = SHOEBILL_FS_OK;

    *equal = 1;

    while (remaining > 0) {
        uint64_t length =
            remaining > SHOEBILL_FS_BUFFER_CAPACITY
            ? SHOEBILL_FS_BUFFER_CAPACITY
            : remaining;

        uint64_t first_count;
        uint64_t second_count;

        status = shoebill_fs_read_exact(
            first,
            buffer,
            length,
            &first_count
        );

        if (status != SHOEBILL_FS_OK) {
            *equal = 0;
            break;
        }

        status = shoebill_fs_read_exact(
            second,
            other,
            length,
            &second_count
        );

        if (status != SHOEBILL_FS_OK) {
            *equal = 0;
            break;
        }

        if (memcmp(
                buffer,
                other,
                (size_t)length
            ) != 0) {

            *equal = 0;
            break;
        }

        remaining -= length;
    }

    free(buffer);

    FS_CLOSE(first);
    FS_CLOSE(second);

    return status;
}

/* ============================================================
 * Directory creation
 * ============================================================ */

int32_t shoebill_fs_create_directory(
    const char *path,
    uint32_t mode
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid directory path");
    }

#if defined(_WIN32)

    (void)mode;

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    BOOL result = CreateDirectoryW(wide, NULL);
    DWORD saved = GetLastError();

    free(wide);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (mkdir(path, (mode_t)(mode & 0777)) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

static int32_t fs_create_directories_internal(
    const char *path,
    uint32_t mode,
    uint32_t depth
)
{
    if (depth >= SHOEBILL_FS_MAX_DIRECTORY_DEPTH) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Directory depth limit exceeded"
        );
    }

    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        path,
        true,
        &info
    );

    if (status == SHOEBILL_FS_OK) {
        if (info.type == SHOEBILL_FS_TYPE_DIRECTORY) {
            return fs_success();
        }

        return fs_set_error(
            SHOEBILL_FS_NOT_DIRECTORY,
            0,
            "Path exists and is not a directory"
        );
    }

    if (status != SHOEBILL_FS_NOT_FOUND) {
        return status;
    }

    char *parent = fs_parent_alloc(path);

    if (parent == NULL) {
        return fs_last_status;
    }

    if (strcmp(parent, path) == 0) {
        free(parent);

        return fs_invalid(
            "Unable to resolve directory parent"
        );
    }

    status = fs_create_directories_internal(
        parent,
        mode,
        depth + 1
    );

    free(parent);

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    status = shoebill_fs_create_directory(
        path,
        mode
    );

    if (status == SHOEBILL_FS_EXISTS &&
        shoebill_fs_is_directory(path)) {
        return fs_success();
    }

    return status;
}

int32_t shoebill_fs_create_directories(
    const char *path,
    uint32_t mode
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid directory path");
    }

    return fs_create_directories_internal(
        path,
        mode,
        0
    );
}

/* ============================================================
 * Empty directory removal
 * ============================================================ */

int32_t shoebill_fs_remove_directory(const char *path)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid directory path");
    }

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    BOOL result = RemoveDirectoryW(wide);
    DWORD saved = GetLastError();

    free(wide);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (rmdir(path) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * Directory enumeration
 * ============================================================ */

ShoebillFilesystemDirectory *shoebill_fs_directory_open(
    const char *path
)
{
    if (!fs_path_valid(path)) {
        fs_invalid("Invalid directory path");
        return NULL;
    }

    ShoebillFilesystemDirectory *directory =
        calloc(1, sizeof(*directory));

    if (directory == NULL) {
        fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate directory handle"
        );

        return NULL;
    }

    directory->path = fs_duplicate(path);

    if (directory->path == NULL) {
        free(directory);
        return NULL;
    }

#if defined(_WIN32)

    char *pattern = fs_join_alloc(path, "*");

    if (pattern == NULL) {
        free(directory->path);
        free(directory);
        return NULL;
    }

    wchar_t *wide = fs_utf8_to_wide(pattern);

    free(pattern);

    if (wide == NULL) {
        free(directory->path);
        free(directory);
        return NULL;
    }

    directory->handle = FindFirstFileW(
        wide,
        &directory->data
    );

    DWORD saved = GetLastError();

    free(wide);

    if (directory->handle == INVALID_HANDLE_VALUE) {
        SetLastError(saved);

        fs_windows_error();

        free(directory->path);
        free(directory);

        return NULL;
    }

    directory->first = true;

#else

    directory->handle = opendir(path);

    if (directory->handle == NULL) {
        fs_errno_error();

        free(directory->path);
        free(directory);

        return NULL;
    }

#endif

    fs_success();

    return directory;
}

int32_t shoebill_fs_directory_next(
    ShoebillFilesystemDirectory *directory,
    ShoebillFilesystemDirectoryEntry *entry
)
{
    if (directory == NULL || entry == NULL) {
        return fs_invalid("Invalid directory iterator");
    }

    memset(entry, 0, sizeof(*entry));

    for (;;) {

#if defined(_WIN32)

        if (directory->first) {
            directory->first = false;
        } else {
            if (!FindNextFileW(
                    directory->handle,
                    &directory->data
                )) {

                if (GetLastError() == ERROR_NO_MORE_FILES) {
                    return fs_set_error(
                        SHOEBILL_FS_EOF,
                        0,
                        "End of directory"
                    );
                }

                return fs_windows_error();
            }
        }

        char *name = fs_wide_to_utf8(
            directory->data.cFileName
        );

        if (name == NULL) {
            return fs_last_status;
        }

#else

        errno = 0;

        struct dirent *native_entry =
            readdir(directory->handle);

        if (native_entry == NULL) {
            if (errno != 0) {
                return fs_errno_error();
            }

            return fs_set_error(
                SHOEBILL_FS_EOF,
                0,
                "End of directory"
            );
        }

        const char *name = native_entry->d_name;

#endif

        if (strcmp(name, ".") == 0 ||
            strcmp(name, "..") == 0) {

#if defined(_WIN32)
            free(name);
#endif

            continue;
        }

        size_t length = strlen(name);

        if (length >= sizeof(entry->name)) {

#if defined(_WIN32)
            free(name);
#endif

            return fs_set_error(
                SHOEBILL_FS_OVERFLOW,
                0,
                "Directory entry name is too long"
            );
        }

        memcpy(entry->name, name, length + 1);

        entry->name_length = length;

#if defined(_WIN32)

        DWORD attributes =
            directory->data.dwFileAttributes;

        if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            entry->type = SHOEBILL_FS_TYPE_SYMLINK;
        } else if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
            entry->type = SHOEBILL_FS_TYPE_DIRECTORY;
        } else {
            entry->type = SHOEBILL_FS_TYPE_FILE;
        }

        free(name);

#else

        char *full_path = fs_join_alloc(
            directory->path,
            name
        );

        if (full_path == NULL) {
            return fs_last_status;
        }

        ShoebillFilesystemInfo info;

        int32_t status = shoebill_fs_info(
            full_path,
            false,
            &info
        );

        free(full_path);

        entry->type =
            status == SHOEBILL_FS_OK
            ? info.type
            : SHOEBILL_FS_TYPE_UNKNOWN;

#endif

        return fs_success();
    }
}

int32_t shoebill_fs_directory_close(
    ShoebillFilesystemDirectory *directory
)
{
    if (directory == NULL) {
        return fs_invalid("Invalid directory handle");
    }

    int32_t status = SHOEBILL_FS_OK;

#if defined(_WIN32)

    if (!FindClose(directory->handle)) {
        status = fs_windows_error();
    }

#else

    if (closedir(directory->handle) != 0) {
        status = fs_errno_error();
    }

#endif

    free(directory->path);
    free(directory);

    return status == SHOEBILL_FS_OK
        ? fs_success()
        : status;
}

/* ============================================================
 * Vitte-compatible directory iterator
 * ============================================================ */

int32_t shoebill_fs_directory_read(
    ShoebillFilesystemDirectory *directory,
    uint8_t *name,
    uint64_t capacity,
    uint64_t *length,
    int32_t *type
)
{
    if (name == NULL ||
        length == NULL ||
        type == NULL ||
        capacity < SHOEBILL_FS_PATH_CAPACITY) {
        return fs_invalid(
            "Directory iterator requires a full-size name buffer"
        );
    }

    *length = 0;
    *type = SHOEBILL_FS_TYPE_UNKNOWN;

    ShoebillFilesystemDirectoryEntry *entry =
        malloc(sizeof(*entry));

    if (entry == NULL) {
        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate directory entry"
        );
    }

    int32_t status = shoebill_fs_directory_next(
        directory,
        entry
    );

    if (status == SHOEBILL_FS_OK) {
        memcpy(
            name,
            entry->name,
            (size_t)entry->name_length + 1
        );

        *length = entry->name_length;
        *type = entry->type;
    }

    free(entry);

    return status;
}

/* ============================================================
 * Directory counting
 * ============================================================ */

int64_t shoebill_fs_directory_count(const char *path)
{
    ShoebillFilesystemDirectory *directory =
        shoebill_fs_directory_open(path);

    if (directory == NULL) {
        return fs_last_status;
    }

    ShoebillFilesystemDirectoryEntry *entry =
        malloc(sizeof(*entry));

    if (entry == NULL) {
        shoebill_fs_directory_close(directory);

        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate directory entry"
        );
    }

    int64_t count = 0;
    int32_t status;

    while ((status = shoebill_fs_directory_next(
                directory,
                entry
            )) == SHOEBILL_FS_OK) {

        if (count == INT64_MAX) {
            status = SHOEBILL_FS_OVERFLOW;
            break;
        }

        ++count;
    }

    free(entry);

    shoebill_fs_directory_close(directory);

    if (status != SHOEBILL_FS_EOF) {
        return fs_set_error(
            status,
            0,
            "Directory enumeration failed"
        );
    }

    fs_success();

    return count;
}

bool shoebill_fs_directory_is_empty(const char *path)
{
    return shoebill_fs_directory_count(path) == 0;
}

/* ============================================================
 * Recursive directory statistics
 * ============================================================ */

static int32_t fs_directory_statistics_internal(
    const char *path,
    ShoebillFilesystemStatistics *statistics,
    uint32_t depth
)
{
    if (depth >= SHOEBILL_FS_MAX_DIRECTORY_DEPTH) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Directory recursion limit exceeded"
        );
    }

    ShoebillFilesystemDirectory *directory =
        shoebill_fs_directory_open(path);

    if (directory == NULL) {
        return fs_last_status;
    }

    ShoebillFilesystemDirectoryEntry *entry =
        malloc(sizeof(*entry));

    if (entry == NULL) {
        shoebill_fs_directory_close(directory);

        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate directory entry"
        );
    }

    int32_t status = SHOEBILL_FS_OK;

    for (;;) {
        status = shoebill_fs_directory_next(
            directory,
            entry
        );

        if (status == SHOEBILL_FS_EOF) {
            status = SHOEBILL_FS_OK;
            break;
        }

        if (status != SHOEBILL_FS_OK) {
            break;
        }

        char *child = fs_join_alloc(
            path,
            entry->name
        );

        if (child == NULL) {
            status = fs_last_status;
            break;
        }

        ShoebillFilesystemInfo info;

        status = shoebill_fs_info(
            child,
            false,
            &info
        );

        if (status != SHOEBILL_FS_OK) {
            free(child);
            break;
        }

        switch (info.type) {
            case SHOEBILL_FS_TYPE_FILE:

                statistics->files = fs_saturating_add(
                    statistics->files,
                    1
                );

                statistics->bytes = fs_saturating_add(
                    statistics->bytes,
                    info.size
                );

                break;

            case SHOEBILL_FS_TYPE_DIRECTORY:

                statistics->directories =
                    fs_saturating_add(
                        statistics->directories,
                        1
                    );

                status = fs_directory_statistics_internal(
                    child,
                    statistics,
                    depth + 1
                );

                break;

            case SHOEBILL_FS_TYPE_SYMLINK:

                statistics->symlinks =
                    fs_saturating_add(
                        statistics->symlinks,
                        1
                    );

                break;

            default:

                statistics->other =
                    fs_saturating_add(
                        statistics->other,
                        1
                    );

                break;
        }

        free(child);

        if (status != SHOEBILL_FS_OK) {
            break;
        }
    }

    free(entry);

    int32_t close_status =
        shoebill_fs_directory_close(directory);

    if (status != SHOEBILL_FS_OK) {
        return fs_set_error(
            status,
            0,
            "Recursive directory scan failed"
        );
    }

    return close_status;
}

int32_t shoebill_fs_directory_statistics(
    const char *path,
    ShoebillFilesystemStatistics *output
)
{
    if (!fs_path_valid(path) || output == NULL) {
        return fs_invalid("Invalid statistics request");
    }

    memset(output, 0, sizeof(*output));

    return fs_directory_statistics_internal(
        path,
        output,
        0
    );
}

/* ============================================================
 * Working directory
 * ============================================================ */

int64_t shoebill_fs_get_working_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
#if defined(_WIN32)

    DWORD required = GetCurrentDirectoryW(0, NULL);

    if (required == 0) {
        return fs_windows_error();
    }

    wchar_t *wide = calloc(
        required,
        sizeof(wchar_t)
    );

    if (wide == NULL) {
        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate working directory"
        );
    }

    DWORD result = GetCurrentDirectoryW(
        required,
        wide
    );

    if (result == 0 || result >= required) {
        free(wide);

        return fs_set_error(
            SHOEBILL_FS_ERROR,
            0,
            "Unable to obtain working directory"
        );
    }

    char *path = fs_wide_to_utf8(wide);

    free(wide);

    if (path == NULL) {
        return fs_last_status;
    }

#else

    char *path = malloc(
        SHOEBILL_FS_PATH_CAPACITY
    );

    if (path == NULL) {
        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate working directory"
        );
    }

    if (getcwd(
            path,
            SHOEBILL_FS_PATH_CAPACITY
        ) == NULL) {

        int32_t status = fs_errno_error();

        free(path);

        return status;
    }

#endif

    int64_t length = fs_copy_output(
        path,
        destination,
        capacity
    );

    free(path);

    return length;
}

int32_t shoebill_fs_set_working_directory(
    const char *path
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid working directory");
    }

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    BOOL result = SetCurrentDirectoryW(wide);
    DWORD saved = GetLastError();

    free(wide);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (chdir(path) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * Home directory
 * ============================================================ */

int64_t shoebill_fs_get_home_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
#if defined(_WIN32)

    DWORD required = GetEnvironmentVariableW(
        L"USERPROFILE",
        NULL,
        0
    );

    if (required == 0) {
        return fs_windows_error();
    }

    wchar_t *wide = calloc(
        required,
        sizeof(wchar_t)
    );

    if (wide == NULL) {
        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate home directory"
        );
    }

    DWORD count = GetEnvironmentVariableW(
        L"USERPROFILE",
        wide,
        required
    );

    if (count == 0 || count >= required) {
        free(wide);

        return fs_set_error(
            SHOEBILL_FS_ERROR,
            0,
            "Unable to obtain home directory"
        );
    }

    char *path = fs_wide_to_utf8(wide);

    free(wide);

    if (path == NULL) {
        return fs_last_status;
    }

    int64_t result = fs_copy_output(
        path,
        destination,
        capacity
    );

    free(path);

    return result;

#else

    const char *path = getenv("HOME");

    if (path == NULL || path[0] == '\0') {
        return fs_set_error(
            SHOEBILL_FS_NOT_FOUND,
            0,
            "HOME environment variable is unavailable"
        );
    }

    return fs_copy_output(
        path,
        destination,
        capacity
    );

#endif
}

/* ============================================================
 * Temporary directory
 * ============================================================ */

int64_t shoebill_fs_get_temporary_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
#if defined(_WIN32)

    wchar_t wide[SHOEBILL_FS_PATH_CAPACITY];

    DWORD length = GetTempPathW(
        SHOEBILL_FS_PATH_CAPACITY,
        wide
    );

    if (length == 0) {
        return fs_windows_error();
    }

    if (length >= SHOEBILL_FS_PATH_CAPACITY) {
        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Temporary directory path is too long"
        );
    }

    char *path = fs_wide_to_utf8(wide);

    if (path == NULL) {
        return fs_last_status;
    }

    int64_t result = fs_copy_output(
        path,
        destination,
        capacity
    );

    free(path);

    return result;

#else

    const char *path = getenv("TMPDIR");

    if (path == NULL || path[0] == '\0') {
        path = "/tmp";
    }

    return fs_copy_output(
        path,
        destination,
        capacity
    );

#endif
}

/* ============================================================
 * Volume information
 * ============================================================ */

int32_t shoebill_fs_volume_info(
    const char *path,
    ShoebillFilesystemVolume *output
)
{
    if (!fs_path_valid(path) || output == NULL) {
        return fs_invalid("Invalid volume information request");
    }

    memset(output, 0, sizeof(*output));

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    ULARGE_INTEGER available;
    ULARGE_INTEGER total;
    ULARGE_INTEGER free_bytes;

    BOOL result = GetDiskFreeSpaceExW(
        wide,
        &available,
        &total,
        &free_bytes
    );

    DWORD saved = GetLastError();

    free(wide);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

    output->total_bytes = total.QuadPart;
    output->free_bytes = free_bytes.QuadPart;
    output->available_bytes = available.QuadPart;

#else

    struct statvfs info;

    if (statvfs(path, &info) != 0) {
        return fs_errno_error();
    }

    uint64_t block_size = info.f_frsize != 0
        ? (uint64_t)info.f_frsize
        : (uint64_t)info.f_bsize;

    output->block_size = block_size;
    output->total_blocks = (uint64_t)info.f_blocks;
    output->free_blocks = (uint64_t)info.f_bfree;

    output->total_bytes = fs_saturating_multiply(
        info.f_blocks,
        block_size
    );

    output->free_bytes = fs_saturating_multiply(
        info.f_bfree,
        block_size
    );

    output->available_bytes = fs_saturating_multiply(
        info.f_bavail,
        block_size
    );

#endif

    return fs_success();
}

/* ============================================================
 * Permissions
 * ============================================================ */

int32_t shoebill_fs_set_permissions(
    const char *path,
    uint32_t mode
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid permissions request");
    }

#if defined(_WIN32)

    wchar_t *wide = fs_utf8_to_wide(path);

    if (wide == NULL) {
        return fs_last_status;
    }

    int native_mode = _S_IREAD;

    if (mode & 0222) {
        native_mode |= _S_IWRITE;
    }

    int result = _wchmod(wide, native_mode);
    int saved = errno;

    free(wide);

    errno = saved;

    if (result != 0) {
        return fs_errno_error();
    }

#else

    if (chmod(path, (mode_t)(mode & 0777)) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

int32_t shoebill_fs_get_permissions(const char *path)
{
    ShoebillFilesystemInfo info;

    int32_t status = shoebill_fs_info(
        path,
        true,
        &info
    );

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    return (int32_t)(info.mode & 0777);
}

/* ============================================================
 * Symbolic links
 * ============================================================ */

int32_t shoebill_fs_create_symlink(
    const char *target,
    const char *path,
    bool directory
)
{
    if (!fs_path_valid(target) ||
        !fs_path_valid(path)) {
        return fs_invalid("Invalid symbolic link request");
    }

#if defined(_WIN32)

    wchar_t *wide_target = fs_utf8_to_wide(target);

    if (wide_target == NULL) {
        return fs_last_status;
    }

    wchar_t *wide_path = fs_utf8_to_wide(path);

    if (wide_path == NULL) {
        free(wide_target);
        return fs_last_status;
    }

    DWORD flags = directory
        ? SYMBOLIC_LINK_FLAG_DIRECTORY
        : 0;

    BOOL result = CreateSymbolicLinkW(
        wide_path,
        wide_target,
        flags
    );

    DWORD saved = GetLastError();

    free(wide_target);
    free(wide_path);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    (void)directory;

    if (symlink(target, path) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

int64_t shoebill_fs_read_symlink(
    const char *path,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!fs_path_valid(path)) {
        return fs_invalid("Invalid symbolic link path");
    }

#if defined(_WIN32)

    (void)destination;
    (void)capacity;

    return fs_set_error(
        SHOEBILL_FS_UNSUPPORTED,
        0,
        "Windows reparse-point decoding is not implemented"
    );

#else

    char *buffer = malloc(
        SHOEBILL_FS_PATH_CAPACITY
    );

    if (buffer == NULL) {
        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate symbolic link buffer"
        );
    }

    ssize_t length = readlink(
        path,
        buffer,
        SHOEBILL_FS_PATH_CAPACITY - 1
    );

    if (length < 0) {
        int32_t status = fs_errno_error();

        free(buffer);

        return status;
    }

    if (length >= SHOEBILL_FS_PATH_CAPACITY - 1) {
        free(buffer);

        return fs_set_error(
            SHOEBILL_FS_OVERFLOW,
            0,
            "Symbolic link target is too long"
        );
    }

    buffer[length] = '\0';

    int64_t result = fs_copy_output(
        buffer,
        destination,
        capacity
    );

    free(buffer);

    return result;

#endif
}

/* ============================================================
 * Hard links
 * ============================================================ */

int32_t shoebill_fs_create_hardlink(
    const char *target,
    const char *path
)
{
    if (!fs_path_valid(target) ||
        !fs_path_valid(path)) {
        return fs_invalid("Invalid hard link request");
    }

#if defined(_WIN32)

    wchar_t *wide_target = fs_utf8_to_wide(target);

    if (wide_target == NULL) {
        return fs_last_status;
    }

    wchar_t *wide_path = fs_utf8_to_wide(path);

    if (wide_path == NULL) {
        free(wide_target);
        return fs_last_status;
    }

    BOOL result = CreateHardLinkW(
        wide_path,
        wide_target,
        NULL
    );

    DWORD saved = GetLastError();

    free(wide_target);
    free(wide_path);

    if (!result) {
        SetLastError(saved);
        return fs_windows_error();
    }

#else

    if (link(target, path) != 0) {
        return fs_errno_error();
    }

#endif

    return fs_success();
}

/* ============================================================
 * Binary file detection
 * ============================================================ */

int32_t shoebill_fs_is_binary(
    const char *path,
    uint32_t *binary
)
{
    if (binary == NULL) {
        return fs_invalid("Missing binary detection output");
    }

    *binary = 0;

    int32_t descriptor = shoebill_fs_open_read(path);

    if (descriptor < 0) {
        return descriptor;
    }

    uint8_t buffer[4096];

    int64_t length = shoebill_fs_read(
        descriptor,
        buffer,
        sizeof(buffer)
    );

    if (length < 0) {
        FS_CLOSE(descriptor);
        return (int32_t)length;
    }

    int32_t status = shoebill_fs_close(descriptor);

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    /*
     * UTF-16 and UTF-32 BOMs are recognized as text.
     */

    if (length >= 2 &&
        ((buffer[0] == 0xFF && buffer[1] == 0xFE) ||
         (buffer[0] == 0xFE && buffer[1] == 0xFF))) {
        return fs_success();
    }

    if (length >= 4 &&
        buffer[0] == 0 &&
        buffer[1] == 0 &&
        buffer[2] == 0xFE &&
        buffer[3] == 0xFF) {
        return fs_success();
    }

    for (int64_t index = 0;
         index < length;
         ++index) {

        if (buffer[index] == 0) {
            *binary = 1;
            break;
        }
    }

    return fs_success();
}

/* ============================================================
 * File checksum: FNV-1a 64-bit
 * ============================================================ */

int32_t shoebill_fs_checksum(
    const char *path,
    uint64_t *output
)
{
    if (output == NULL) {
        return fs_invalid("Missing checksum output");
    }

    *output = 0;

    int32_t descriptor = shoebill_fs_open_read(path);

    if (descriptor < 0) {
        return descriptor;
    }

    uint8_t *buffer = malloc(
        SHOEBILL_FS_BUFFER_CAPACITY
    );

    if (buffer == NULL) {
        FS_CLOSE(descriptor);

        return fs_set_error(
            SHOEBILL_FS_NO_MEMORY,
            ENOMEM,
            "Unable to allocate checksum buffer"
        );
    }

    uint64_t hash =
        UINT64_C(14695981039346656037);

    const uint64_t prime =
        UINT64_C(1099511628211);

    for (;;) {
        int64_t length = shoebill_fs_read(
            descriptor,
            buffer,
            SHOEBILL_FS_BUFFER_CAPACITY
        );

        if (length < 0) {
            free(buffer);
            FS_CLOSE(descriptor);

            return (int32_t)length;
        }

        if (length == 0) {
            break;
        }

        for (int64_t index = 0;
             index < length;
             ++index) {

            hash ^= buffer[index];
            hash *= prime;
        }
    }

    free(buffer);

    int32_t status = shoebill_fs_close(descriptor);

    if (status != SHOEBILL_FS_OK) {
        return status;
    }

    *output = hash;

    return fs_success();
}

/* ============================================================
 * Vitte ABI: explicit UTF-8 path buffers
 * ============================================================ */

int32_t shoebill_fs_open_bytes(
    const uint8_t *path,
    uint64_t length,
    uint32_t flags,
    uint32_t mode
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t result = shoebill_fs_open(
        copy,
        flags,
        mode
    );

    free(copy);

    return result;
}

bool shoebill_fs_exists_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return false;
    }

    bool result = shoebill_fs_exists(copy);

    free(copy);

    return result;
}

int64_t shoebill_fs_size_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return fs_last_status;
    }

    int64_t result = shoebill_fs_size(copy);

    free(copy);

    return result;
}

int32_t shoebill_fs_read_file_bytes(
    const uint8_t *path,
    uint64_t path_length,
    uint8_t *destination,
    uint64_t capacity,
    uint64_t *read_count
)
{
    char *copy = fs_duplicate_bytes(
        path,
        path_length
    );

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t status = shoebill_fs_read_file(
        copy,
        destination,
        capacity,
        read_count
    );

    free(copy);

    return status;
}

int32_t shoebill_fs_write_file_bytes(
    const uint8_t *path,
    uint64_t path_length,
    const uint8_t *source,
    uint64_t source_length
)
{
    char *copy = fs_duplicate_bytes(
        path,
        path_length
    );

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t status = shoebill_fs_write_file(
        copy,
        source,
        source_length
    );

    free(copy);

    return status;
}

int32_t shoebill_fs_write_atomic_bytes(
    const uint8_t *path,
    uint64_t path_length,
    const uint8_t *source,
    uint64_t source_length
)
{
    char *copy = fs_duplicate_bytes(
        path,
        path_length
    );

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t status = shoebill_fs_write_atomic(
        copy,
        source,
        source_length
    );

    free(copy);

    return status;
}

int32_t shoebill_fs_remove_file_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t status = shoebill_fs_remove_file(copy);

    free(copy);

    return status;
}

int32_t shoebill_fs_create_directories_bytes(
    const uint8_t *path,
    uint64_t length,
    uint32_t mode
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return fs_last_status;
    }

    int32_t status = shoebill_fs_create_directories(
        copy,
        mode
    );

    free(copy);

    return status;
}

ShoebillFilesystemDirectory *
shoebill_fs_directory_open_bytes(
    const uint8_t *path,
    uint64_t length
)
{
    char *copy = fs_duplicate_bytes(path, length);

    if (copy == NULL) {
        return NULL;
    }

    ShoebillFilesystemDirectory *directory =
        shoebill_fs_directory_open(copy);

    free(copy);

    return directory;
}

int32_t shoebill_fs_rename_bytes(
    const uint8_t *source,
    uint64_t source_length,
    const uint8_t *destination,
    uint64_t destination_length
)
{
    char *first = fs_duplicate_bytes(
        source,
        source_length
    );

    if (first == NULL) {
        return fs_last_status;
    }

    char *second = fs_duplicate_bytes(
        destination,
        destination_length
    );

    if (second == NULL) {
        free(first);
        return fs_last_status;
    }

    int32_t status = shoebill_fs_rename(
        first,
        second
    );

    free(first);
    free(second);

    return status;
}

/* ============================================================
 * Memory management
 * ============================================================ */

void shoebill_fs_free(void *pointer)
{
    free(pointer);
}

/* ============================================================
 * Error access
 * ============================================================ */

int32_t shoebill_fs_last_status(void)
{
    return fs_last_status;
}

int32_t shoebill_fs_last_native_error(void)
{
    return fs_last_native_error;
}

const char *shoebill_fs_last_error(void)
{
    return fs_last_error;
}

int64_t shoebill_fs_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(fs_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_FS_INVALID;
    }

    if (capacity <= length) {
        return SHOEBILL_FS_OVERFLOW;
    }

    memcpy(
        destination,
        fs_last_error,
        length + 1
    );

    return (int64_t)length;
}

void shoebill_fs_clear_error(void)
{
    fs_success();
}

/* ============================================================
 * Status names
 * ============================================================ */

const char *shoebill_fs_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_FS_OK:
            return "OK";

        case SHOEBILL_FS_ERROR:
            return "ERROR";

        case SHOEBILL_FS_INVALID:
            return "INVALID";

        case SHOEBILL_FS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_FS_PERMISSION:
            return "PERMISSION_DENIED";

        case SHOEBILL_FS_EXISTS:
            return "ALREADY_EXISTS";

        case SHOEBILL_FS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_FS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_FS_NOT_DIRECTORY:
            return "NOT_DIRECTORY";

        case SHOEBILL_FS_IS_DIRECTORY:
            return "IS_DIRECTORY";

        case SHOEBILL_FS_NOT_EMPTY:
            return "NOT_EMPTY";

        case SHOEBILL_FS_NO_SPACE:
            return "NO_SPACE";

        case SHOEBILL_FS_READ_ONLY:
            return "READ_ONLY";

        case SHOEBILL_FS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_FS_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_FS_BUSY:
            return "BUSY";

        case SHOEBILL_FS_EOF:
            return "EOF";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_fs_type_name(int32_t type)
{
    switch (type) {
        case SHOEBILL_FS_TYPE_FILE:
            return "FILE";

        case SHOEBILL_FS_TYPE_DIRECTORY:
            return "DIRECTORY";

        case SHOEBILL_FS_TYPE_SYMLINK:
            return "SYMLINK";

        case SHOEBILL_FS_TYPE_BLOCK:
            return "BLOCK_DEVICE";

        case SHOEBILL_FS_TYPE_CHARACTER:
            return "CHARACTER_DEVICE";

        case SHOEBILL_FS_TYPE_FIFO:
            return "FIFO";

        case SHOEBILL_FS_TYPE_SOCKET:
            return "SOCKET";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_fs_platform(void)
{
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#elif defined(__FreeBSD__)
    return "FreeBSD";
#elif defined(__OpenBSD__)
    return "OpenBSD";
#elif defined(__NetBSD__)
    return "NetBSD";
#elif defined(__sun)
    return "Solaris";
#else
    return "Unknown";
#endif
}

const char *shoebill_fs_backend(void)
{
#if defined(_WIN32)
    return "Win32";
#else
    return "POSIX";
#endif
}

uint32_t shoebill_fs_abi_version(void)
{
    return SHOEBILL_FS_ABI_VERSION;
}

uint64_t shoebill_fs_path_capacity(void)
{
    return SHOEBILL_FS_PATH_CAPACITY;
}

uint64_t shoebill_fs_buffer_capacity(void)
{
    return SHOEBILL_FS_BUFFER_CAPACITY;
}

uint64_t shoebill_fs_info_size(void)
{
    return sizeof(ShoebillFilesystemInfo);
}

uint64_t shoebill_fs_volume_size(void)
{
    return sizeof(ShoebillFilesystemVolume);
}

uint64_t shoebill_fs_statistics_size(void)
{
    return sizeof(ShoebillFilesystemStatistics);
}

/* ============================================================
 * Internal tests
 * ============================================================ */

static bool fs_test_basename(void)
{
    return strcmp(
        fs_basename("/tmp/project/main.vit"),
        "main.vit"
    ) == 0;
}

static bool fs_test_extension(void)
{
    return strcmp(
        fs_extension("main.vitl"),
        "vitl"
    ) == 0;
}

static bool fs_test_hidden_extension(void)
{
    return strcmp(
        fs_extension(".gitignore"),
        ""
    ) == 0;
}

static bool fs_test_multiple_extensions(void)
{
    return strcmp(
        fs_extension("archive.tar.gz"),
        "gz"
    ) == 0;
}

static bool fs_test_vitte_source(void)
{
    return shoebill_fs_path_is_vitte("main.vit");
}

static bool fs_test_vitte_library(void)
{
    return shoebill_fs_path_is_vitte("core.vitl");
}

static bool fs_test_invalid_path(void)
{
    return !fs_path_valid(NULL) &&
           !fs_path_valid("");
}

static bool fs_test_hidden_file(void)
{
    return shoebill_fs_path_is_hidden(".gitignore") &&
           !shoebill_fs_path_is_hidden(".") &&
           !shoebill_fs_path_is_hidden("..");
}

static bool fs_test_join(void)
{
    char *path = fs_join_alloc(
        "project",
        "main.vit"
    );

    if (path == NULL) {
        return false;
    }

#if defined(_WIN32)
    bool result =
        strcmp(path, "project\\main.vit") == 0;
#else
    bool result =
        strcmp(path, "project/main.vit") == 0;
#endif

    free(path);

    return result;
}

static bool fs_test_parent(void)
{
    char *path = fs_parent_alloc(
        "/tmp/project/main.vit"
    );

    if (path == NULL) {
        return false;
    }

    bool result =
        strcmp(path, "/tmp/project") == 0;

    free(path);

    return result;
}

static bool fs_test_relative_parent(void)
{
    char *path = fs_parent_alloc("main.vit");

    if (path == NULL) {
        return false;
    }

    bool result = strcmp(path, ".") == 0;

    free(path);

    return result;
}

static bool fs_test_copy_output(void)
{
    uint8_t buffer[32];

    return fs_copy_output(
        "Shoebill",
        buffer,
        sizeof(buffer)
    ) == 8 &&
    strcmp((const char *)buffer, "Shoebill") == 0;
}

static bool fs_test_copy_overflow(void)
{
    uint8_t buffer[2];

    return fs_copy_output(
        "Shoebill",
        buffer,
        sizeof(buffer)
    ) == SHOEBILL_FS_OVERFLOW;
}

static bool fs_test_size_query(void)
{
    return fs_copy_output(
        "Shoebill",
        NULL,
        0
    ) == 8;
}

static bool fs_test_embedded_null(void)
{
    const uint8_t input[] = {
        'A', 0, 'B'
    };

    char *result = fs_duplicate_bytes(
        input,
        sizeof(input)
    );

    bool valid = result == NULL;

    free(result);

    return valid;
}

static bool fs_test_saturating_add(void)
{
    return fs_saturating_add(100, 200) == 300 &&
           fs_saturating_add(UINT64_MAX, 1) ==
               UINT64_MAX;
}

static bool fs_test_saturating_multiply(void)
{
    return fs_saturating_multiply(100, 200) == 20000 &&
           fs_saturating_multiply(UINT64_MAX, 2) ==
               UINT64_MAX;
}

static bool fs_test_timestamp(void)
{
    return fs_timestamp_ns(1, 500) ==
           INT64_C(1000000500);
}

static bool fs_test_status(void)
{
    return fs_map_errno(ENOENT) ==
               SHOEBILL_FS_NOT_FOUND &&
           fs_map_errno(EACCES) ==
               SHOEBILL_FS_PERMISSION &&
           fs_map_errno(EEXIST) ==
               SHOEBILL_FS_EXISTS;
}

static bool fs_test_type_names(void)
{
    return strcmp(
        shoebill_fs_type_name(SHOEBILL_FS_TYPE_FILE),
        "FILE"
    ) == 0 &&
    strcmp(
        shoebill_fs_type_name(SHOEBILL_FS_TYPE_DIRECTORY),
        "DIRECTORY"
    ) == 0;
}

/* ============================================================
 * Self-test entry point
 * ============================================================ */

int32_t shoebill_fs_self_test(void)
{
    int32_t failures = 0;

    if (!fs_test_basename()) {
        ++failures;
    }

    if (!fs_test_extension()) {
        ++failures;
    }

    if (!fs_test_hidden_extension()) {
        ++failures;
    }

    if (!fs_test_multiple_extensions()) {
        ++failures;
    }

    if (!fs_test_vitte_source()) {
        ++failures;
    }

    if (!fs_test_vitte_library()) {
        ++failures;
    }

    if (!fs_test_invalid_path()) {
        ++failures;
    }

    if (!fs_test_hidden_file()) {
        ++failures;
    }

    if (!fs_test_join()) {
        ++failures;
    }

    if (!fs_test_parent()) {
        ++failures;
    }

    if (!fs_test_relative_parent()) {
        ++failures;
    }

    if (!fs_test_copy_output()) {
        ++failures;
    }

    if (!fs_test_copy_overflow()) {
        ++failures;
    }

    if (!fs_test_size_query()) {
        ++failures;
    }

    if (!fs_test_embedded_null()) {
        ++failures;
    }

    if (!fs_test_saturating_add()) {
        ++failures;
    }

    if (!fs_test_saturating_multiply()) {
        ++failures;
    }

    if (!fs_test_timestamp()) {
        ++failures;
    }

    if (!fs_test_status()) {
        ++failures;
    }

    if (!fs_test_type_names()) {
        ++failures;
    }

    fs_success();

    return failures;
}

uint32_t shoebill_fs_self_test_count(void)
{
    return 20;
}
