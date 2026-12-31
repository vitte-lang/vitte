// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Application Launcher
 *
 * Language: ISO C17
 * Platforms: macOS, Linux, FreeBSD, Windows
 * Architecture: x86, x86_64, ARM, AArch64, RISC-V
 *
 * Copyright (c) Vitte Foundation
 */

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <time.h>

#if defined(_WIN32)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <direct.h>
#include <io.h>
#include <wchar.h>

#else

#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

#if defined(__FreeBSD__)
#include <sys/sysctl.h>
#endif

#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#ifndef SHOEBILL_VERSION
#define SHOEBILL_VERSION "1.0"
#endif

#ifndef SHOEBILL_APPLICATION_NAME
#define SHOEBILL_APPLICATION_NAME "Shoebill IDE"
#endif

#ifndef SHOEBILL_EXECUTABLE_NAME
#if defined(_WIN32)
#define SHOEBILL_EXECUTABLE_NAME "shoebill.exe"
#else
#define SHOEBILL_EXECUTABLE_NAME "shoebill"
#endif
#endif

#define SHOEBILL_LAUNCHER_ABI_VERSION 1

#define SHOEBILL_PATH_CAPACITY 32768
#define SHOEBILL_ERROR_CAPACITY 2048
#define SHOEBILL_MAX_ARGUMENTS 4096

#if defined(_WIN32)
#define SHOEBILL_SEPARATOR '\\'
#else
#define SHOEBILL_SEPARATOR '/'
#endif

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_LAUNCHER_OK = 0,
    SHOEBILL_LAUNCHER_ERROR = -1,
    SHOEBILL_LAUNCHER_INVALID = -2,
    SHOEBILL_LAUNCHER_NOT_FOUND = -3,
    SHOEBILL_LAUNCHER_NO_MEMORY = -4,
    SHOEBILL_LAUNCHER_OVERFLOW = -5,
    SHOEBILL_LAUNCHER_PERMISSION = -6,
    SHOEBILL_LAUNCHER_UNSUPPORTED = -7,
    SHOEBILL_LAUNCHER_ALREADY_INITIALIZED = -8,
    SHOEBILL_LAUNCHER_NOT_INITIALIZED = -9,
    SHOEBILL_LAUNCHER_PROCESS_ERROR = -10,
    SHOEBILL_LAUNCHER_RECURSION = -11
};

/* ============================================================
 * Launch modes
 * ============================================================ */

enum {
    SHOEBILL_LAUNCH_MODE_NORMAL = 0,
    SHOEBILL_LAUNCH_MODE_SAFE = 1,
    SHOEBILL_LAUNCH_MODE_DEBUG = 2,
    SHOEBILL_LAUNCH_MODE_HEADLESS = 3
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    char executable[SHOEBILL_PATH_CAPACITY];
    char executable_directory[SHOEBILL_PATH_CAPACITY];

    char application[SHOEBILL_PATH_CAPACITY];
    char installation[SHOEBILL_PATH_CAPACITY];

    char resources[SHOEBILL_PATH_CAPACITY];
    char configuration[SHOEBILL_PATH_CAPACITY];
    char cache[SHOEBILL_PATH_CAPACITY];
    char data[SHOEBILL_PATH_CAPACITY];
    char logs[SHOEBILL_PATH_CAPACITY];
    char extensions[SHOEBILL_PATH_CAPACITY];

    char home[SHOEBILL_PATH_CAPACITY];
    char working_directory[SHOEBILL_PATH_CAPACITY];
    char temporary[SHOEBILL_PATH_CAPACITY];

    char compiler[SHOEBILL_PATH_CAPACITY];
    char debugger[SHOEBILL_PATH_CAPACITY];
    char llvm[SHOEBILL_PATH_CAPACITY];
    char git[SHOEBILL_PATH_CAPACITY];

    bool initialized;
    bool portable;
    bool verbose;
    bool safe_mode;
    bool headless;
    bool disable_extensions;
    bool disable_session_restore;
    bool disable_gpu;

    int32_t mode;
} ShoebillLauncherContext;

typedef struct {
    char **values;
    size_t count;
    size_t capacity;
} ShoebillLauncherArguments;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillLauncherContext launcher_context;

static int32_t launcher_status;

static char launcher_error[
    SHOEBILL_ERROR_CAPACITY
];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t launcher_set_error(
    int32_t status,
    const char *format,
    ...
)
{
    launcher_status = status;

    if (format == NULL) {
        launcher_error[0] = '\0';
        return status;
    }

    va_list arguments;

    va_start(arguments, format);

    vsnprintf(
        launcher_error,
        sizeof(launcher_error),
        format,
        arguments
    );

    va_end(arguments);

    return status;
}

static int32_t launcher_success(void)
{
    return launcher_set_error(
        SHOEBILL_LAUNCHER_OK,
        NULL
    );
}

int32_t shoebill_launcher_last_status(void)
{
    return launcher_status;
}

const char *shoebill_launcher_last_error(void)
{
    return launcher_error;
}

/* ============================================================
 * Logging
 * ============================================================ */

static void launcher_log(
    const char *level,
    const char *format,
    ...
)
{
    fprintf(
        stderr,
        "[Shoebill Launcher] [%s] ",
        level
    );

    va_list arguments;

    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);

    fputc('\n', stderr);
}

static void launcher_debug(
    const char *format,
    ...
)
{
    if (!launcher_context.verbose) {
        return;
    }

    fprintf(
        stderr,
        "[Shoebill Launcher] [DEBUG] "
    );

    va_list arguments;

    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);

    fputc('\n', stderr);
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool launcher_copy(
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

    memmove(
        destination,
        source,
        length + 1
    );

    return true;
}

static char *launcher_duplicate(
    const char *source
)
{
    if (source == NULL) {
        return NULL;
    }

    size_t length = strlen(source);

    if (length == SIZE_MAX) {
        return NULL;
    }

    char *result = malloc(length + 1);

    if (result != NULL) {
        memcpy(result, source, length + 1);
    }

    return result;
}

static bool launcher_equals(
    const char *left,
    const char *right
)
{
    return left != NULL &&
           right != NULL &&
           strcmp(left, right) == 0;
}

static bool launcher_separator(char value)
{
#if defined(_WIN32)
    return value == '/' || value == '\\';
#else
    return value == '/';
#endif
}

static bool launcher_absolute(
    const char *path
)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }

#if defined(_WIN32)

    if (launcher_separator(path[0]) &&
        launcher_separator(path[1])) {

        return true;
    }

    return path[0] != '\0' &&
           path[1] == ':' &&
           launcher_separator(path[2]);

#else

    return path[0] == '/';

#endif
}

/* ============================================================
 * Windows UTF-8 conversion
 * ============================================================ */

#if defined(_WIN32)

static wchar_t *launcher_to_wide(
    const char *text
)
{
    if (text == NULL) {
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
        return NULL;
    }

    wchar_t *result = calloc(
        (size_t)length,
        sizeof(wchar_t)
    );

    if (result == NULL) {
        return NULL;
    }

    if (MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            text,
            -1,
            result,
            length
        ) == 0) {

        free(result);
        return NULL;
    }

    return result;
}

static bool launcher_from_wide(
    const wchar_t *source,
    char *destination,
    size_t capacity
)
{
    if (source == NULL ||
        destination == NULL ||
        capacity == 0 ||
        capacity > INT_MAX) {

        return false;
    }

    return WideCharToMultiByte(
        CP_UTF8,
        WC_ERR_INVALID_CHARS,
        source,
        -1,
        destination,
        (int)capacity,
        NULL,
        NULL
    ) > 0;
}

#endif

/* ============================================================
 * Path management
 * ============================================================ */

static bool launcher_join(
    char *destination,
    size_t capacity,
    const char *left,
    const char *right
)
{
    if (destination == NULL ||
        left == NULL ||
        right == NULL ||
        capacity == 0) {

        return false;
    }

    size_t left_length = strlen(left);
    size_t right_length = strlen(right);

    if (left_length == 0) {
        return launcher_copy(
            destination,
            capacity,
            right
        );
    }

    while (right_length > 0 &&
           launcher_separator(right[0])) {

        ++right;
        --right_length;
    }

    bool separator_required =
        !launcher_separator(left[left_length - 1]);

    size_t extra = separator_required ? 1 : 0;

    if (left_length >= capacity ||
        extra >= capacity - left_length ||
        right_length >= capacity - left_length - extra) {

        return false;
    }

    char *temporary = malloc(
        left_length + extra + right_length + 1
    );

    if (temporary == NULL) {
        return false;
    }

    memcpy(
        temporary,
        left,
        left_length
    );

    size_t position = left_length;

    if (separator_required) {
        temporary[position++] =
            SHOEBILL_SEPARATOR;
    }

    memcpy(
        temporary + position,
        right,
        right_length
    );

    position += right_length;
    temporary[position] = '\0';

    memcpy(
        destination,
        temporary,
        position + 1
    );

    free(temporary);

    return true;
}

static bool launcher_parent(
    char *destination,
    size_t capacity,
    const char *path
)
{
    if (!launcher_copy(
            destination,
            capacity,
            path
        )) {

        return false;
    }

    size_t length = strlen(destination);

    while (length > 1 &&
           launcher_separator(
               destination[length - 1]
           )) {

        destination[--length] = '\0';
    }

    while (length > 0 &&
           !launcher_separator(
               destination[length - 1]
           )) {

        --length;
    }

    if (length == 0) {
        return launcher_copy(
            destination,
            capacity,
            "."
        );
    }

#if defined(_WIN32)

    if (length == 3 &&
        destination[1] == ':') {

        destination[3] = '\0';
        return true;
    }

#endif

    destination[length > 1 ? length - 1 : 1] = '\0';

    return true;
}

static const char *launcher_basename(
    const char *path
)
{
    if (path == NULL) {
        return "";
    }

    const char *result = path;

    for (const char *position = path;
         *position != '\0';
         ++position) {

        if (launcher_separator(*position)) {
            result = position + 1;
        }
    }

    return result;
}

static bool launcher_path_exists(
    const char *path
)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }

#if defined(_WIN32)

    wchar_t *wide = launcher_to_wide(path);

    if (wide == NULL) {
        return false;
    }

    DWORD attributes =
        GetFileAttributesW(wide);

    free(wide);

    return attributes != INVALID_FILE_ATTRIBUTES;

#else

    struct stat information;

    return stat(path, &information) == 0;

#endif
}

static bool launcher_is_directory(
    const char *path
)
{
#if defined(_WIN32)

    wchar_t *wide = launcher_to_wide(path);

    if (wide == NULL) {
        return false;
    }

    DWORD attributes =
        GetFileAttributesW(wide);

    free(wide);

    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

#else

    struct stat information;

    return path != NULL &&
           stat(path, &information) == 0 &&
           S_ISDIR(information.st_mode);

#endif
}

static bool launcher_is_executable(
    const char *path
)
{
#if defined(_WIN32)

    return launcher_path_exists(path) &&
           !launcher_is_directory(path);

#else

    struct stat information;

    return path != NULL &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode) &&
           access(path, X_OK) == 0;

#endif
}

static bool launcher_canonical_path(
    const char *path,
    char *destination,
    size_t capacity
)
{
    if (path == NULL ||
        destination == NULL ||
        capacity == 0) {

        return false;
    }

#if defined(_WIN32)

    wchar_t *wide = launcher_to_wide(path);

    if (wide == NULL) {
        return false;
    }

    DWORD required = GetFullPathNameW(
        wide,
        0,
        NULL,
        NULL
    );

    if (required == 0 ||
        required > SHOEBILL_PATH_CAPACITY) {

        free(wide);
        return false;
    }

    wchar_t *resolved = calloc(
        required,
        sizeof(wchar_t)
    );

    if (resolved == NULL) {
        free(wide);
        return false;
    }

    DWORD length = GetFullPathNameW(
        wide,
        required,
        resolved,
        NULL
    );

    bool result =
        length > 0 &&
        length < required &&
        launcher_from_wide(
            resolved,
            destination,
            capacity
        );

    free(resolved);
    free(wide);

    return result;

#else

    char *resolved = realpath(path, NULL);

    if (resolved == NULL) {
        return false;
    }

    bool result = launcher_copy(
        destination,
        capacity,
        resolved
    );

    free(resolved);

    return result;

#endif
}

/* ============================================================
 * Directory creation
 * ============================================================ */

static bool launcher_create_directory(
    const char *path
)
{
    if (launcher_is_directory(path)) {
        return true;
    }

#if defined(_WIN32)

    wchar_t *wide = launcher_to_wide(path);

    if (wide == NULL) {
        return false;
    }

    BOOL result = CreateDirectoryW(
        wide,
        NULL
    );

    free(wide);

    return result != 0 ||
           launcher_is_directory(path);

#else

    return mkdir(path, 0700) == 0 ||
           (errno == EEXIST &&
            launcher_is_directory(path));

#endif
}

static bool launcher_create_directories(
    const char *path
)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }

    if (launcher_is_directory(path)) {
        return true;
    }

    char *temporary = launcher_duplicate(path);

    if (temporary == NULL) {
        return false;
    }

    size_t length = strlen(temporary);
    size_t start = 0;

#if defined(_WIN32)

    if (length >= 3 &&
        temporary[1] == ':' &&
        launcher_separator(temporary[2])) {

        start = 3;
    } else if (length >= 2 &&
               launcher_separator(temporary[0]) &&
               launcher_separator(temporary[1])) {

        start = 2;

        unsigned int components = 0;

        while (start < length && components < 2) {
            if (launcher_separator(temporary[start])) {
                ++components;
            }

            ++start;
        }
    }

#else

    if (temporary[0] == '/') {
        start = 1;
    }

#endif

    for (size_t index = start;
         index < length;
         ++index) {

        if (!launcher_separator(temporary[index])) {
            continue;
        }

        char previous = temporary[index];

        temporary[index] = '\0';

        if (temporary[0] != '\0' &&
            !launcher_create_directory(temporary)) {

            free(temporary);
            return false;
        }

        temporary[index] = previous;
    }

    bool result =
        launcher_create_directory(temporary);

    free(temporary);

    return result;
}

/* ============================================================
 * Environment
 * ============================================================ */

static bool launcher_get_environment(
    const char *name,
    char *destination,
    size_t capacity
)
{
    if (name == NULL ||
        destination == NULL ||
        capacity == 0) {

        return false;
    }

#if defined(_WIN32)

    wchar_t *wide_name = launcher_to_wide(name);

    if (wide_name == NULL) {
        return false;
    }

    DWORD required = GetEnvironmentVariableW(
        wide_name,
        NULL,
        0
    );

    if (required == 0 ||
        required > SHOEBILL_PATH_CAPACITY) {

        free(wide_name);
        return false;
    }

    wchar_t *value = calloc(
        required,
        sizeof(wchar_t)
    );

    if (value == NULL) {
        free(wide_name);
        return false;
    }

    DWORD length = GetEnvironmentVariableW(
        wide_name,
        value,
        required
    );

    bool result =
        length > 0 &&
        length < required &&
        launcher_from_wide(
            value,
            destination,
            capacity
        );

    free(value);
    free(wide_name);

    return result;

#else

    const char *value = getenv(name);

    return value != NULL &&
           value[0] != '\0' &&
           launcher_copy(
               destination,
               capacity,
               value
           );

#endif
}

static bool launcher_set_environment(
    const char *name,
    const char *value
)
{
    if (name == NULL || value == NULL) {
        return false;
    }

#if defined(_WIN32)

    wchar_t *wide_name = launcher_to_wide(name);
    wchar_t *wide_value = launcher_to_wide(value);

    if (wide_name == NULL ||
        wide_value == NULL) {

        free(wide_name);
        free(wide_value);

        return false;
    }

    BOOL result = SetEnvironmentVariableW(
        wide_name,
        wide_value
    );

    free(wide_name);
    free(wide_value);

    return result != 0;

#else

    return setenv(name, value, 1) == 0;

#endif
}

static bool launcher_environment_enabled(
    const char *name
)
{
    char value[32];

    if (!launcher_get_environment(
            name,
            value,
            sizeof(value)
        )) {

        return false;
    }

    return launcher_equals(value, "1") ||
           launcher_equals(value, "true") ||
           launcher_equals(value, "yes");
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_launcher_platform(void)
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

const char *shoebill_launcher_architecture(void)
{
#if defined(__aarch64__) || defined(__arm64__) || defined(_M_ARM64)
    return "aarch64";
#elif defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__i386__) || defined(_M_IX86)
    return "i386";
#elif defined(__arm__) || defined(_M_ARM)
    return "arm";
#elif defined(__riscv) && __riscv_xlen == 64
    return "riscv64";
#elif defined(__riscv) && __riscv_xlen == 32
    return "riscv32";
#elif defined(__powerpc64__)
    return "powerpc64";
#else
    return "unknown";
#endif
}

const char *shoebill_launcher_version(void)
{
    return SHOEBILL_VERSION;
}

uint32_t shoebill_launcher_abi_version(void)
{
    return SHOEBILL_LAUNCHER_ABI_VERSION;
}

uint32_t shoebill_launcher_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static bool launcher_find_in_path(
    const char *name,
    char *destination,
    size_t capacity
)
{
    if (name == NULL || name[0] == '\0') {
        return false;
    }

    if (launcher_absolute(name) ||
        strchr(name, '/') != NULL
#if defined(_WIN32)
        || strchr(name, '\\') != NULL
#endif
    ) {

        return launcher_is_executable(name) &&
               launcher_canonical_path(
                   name,
                   destination,
                   capacity
               );
    }

#if defined(_WIN32)

    wchar_t *wide_name = launcher_to_wide(name);

    if (wide_name == NULL) {
        return false;
    }

    wchar_t result[SHOEBILL_PATH_CAPACITY];

    DWORD length = SearchPathW(
        NULL,
        wide_name,
        L".exe",
        SHOEBILL_PATH_CAPACITY,
        result,
        NULL
    );

    free(wide_name);

    return length > 0 &&
           length < SHOEBILL_PATH_CAPACITY &&
           launcher_from_wide(
               result,
               destination,
               capacity
           ) &&
           launcher_is_executable(destination);

#else

    const char *path = getenv("PATH");

    if (path == NULL) {
        path = "/usr/local/bin:/usr/bin:/bin";
    }

    const char *position = path;

    while (*position != '\0') {
        const char *separator =
            strchr(position, ':');

        size_t length = separator != NULL
            ? (size_t)(separator - position)
            : strlen(position);

        if (length > 0 &&
            length < SHOEBILL_PATH_CAPACITY) {

            char directory[SHOEBILL_PATH_CAPACITY];
            char candidate[SHOEBILL_PATH_CAPACITY];

            memcpy(directory, position, length);
            directory[length] = '\0';

            if (launcher_join(
                    candidate,
                    sizeof(candidate),
                    directory,
                    name
                ) &&
                launcher_is_executable(candidate) &&
                launcher_canonical_path(
                    candidate,
                    destination,
                    capacity
                )) {

                return true;
            }
        }

        if (separator == NULL) {
            break;
        }

        position = separator + 1;
    }

    return false;

#endif
}

static bool launcher_current_executable(
    const char *argv0,
    char *destination,
    size_t capacity
)
{
#if defined(_WIN32)

    wchar_t path[SHOEBILL_PATH_CAPACITY];

    DWORD length = GetModuleFileNameW(
        NULL,
        path,
        SHOEBILL_PATH_CAPACITY
    );

    if (length > 0 &&
        length < SHOEBILL_PATH_CAPACITY) {

        return launcher_from_wide(
            path,
            destination,
            capacity
        );
    }

#elif defined(__APPLE__)

    char path[SHOEBILL_PATH_CAPACITY];

    uint32_t length = sizeof(path);

    if (_NSGetExecutablePath(
            path,
            &length
        ) == 0) {

        return launcher_canonical_path(
            path,
            destination,
            capacity
        );
    }

#elif defined(__linux__)

    if (capacity > 1) {
        ssize_t length = readlink(
            "/proc/self/exe",
            destination,
            capacity - 1
        );

        if (length > 0 &&
            (size_t)length < capacity - 1) {

            destination[length] = '\0';

            return true;
        }
    }

#elif defined(__FreeBSD__)

    int mib[4] = {
        CTL_KERN,
        KERN_PROC,
        KERN_PROC_PATHNAME,
        -1
    };

    size_t length = capacity;

    if (sysctl(
            mib,
            4,
            destination,
            &length,
            NULL,
            0
        ) == 0 &&
        length > 0 &&
        length <= capacity) {

        destination[capacity - 1] = '\0';

        return true;
    }

#endif

    return launcher_find_in_path(
        argv0,
        destination,
        capacity
    );
}

/* ============================================================
 * Working directory
 * ============================================================ */

static bool launcher_get_working_directory(
    char *destination,
    size_t capacity
)
{
#if defined(_WIN32)

    wchar_t path[SHOEBILL_PATH_CAPACITY];

    DWORD length = GetCurrentDirectoryW(
        SHOEBILL_PATH_CAPACITY,
        path
    );

    return length > 0 &&
           length < SHOEBILL_PATH_CAPACITY &&
           launcher_from_wide(
               path,
               destination,
               capacity
           );

#else

    return getcwd(destination, capacity) != NULL;

#endif
}

static bool launcher_change_directory(
    const char *path
)
{
    if (!launcher_is_directory(path)) {
        return false;
    }

#if defined(_WIN32)

    wchar_t *wide = launcher_to_wide(path);

    if (wide == NULL) {
        return false;
    }

    BOOL result = SetCurrentDirectoryW(wide);

    free(wide);

    return result != 0;

#else

    return chdir(path) == 0;

#endif
}

/* ============================================================
 * Home directory
 * ============================================================ */

static bool launcher_discover_home(void)
{
#if defined(_WIN32)

    return launcher_get_environment(
        "USERPROFILE",
        launcher_context.home,
        sizeof(launcher_context.home)
    );

#else

    return launcher_get_environment(
        "HOME",
        launcher_context.home,
        sizeof(launcher_context.home)
    );

#endif
}

/* ============================================================
 * Installation discovery
 * ============================================================ */

static bool launcher_discover_installation(void)
{
    char override[SHOEBILL_PATH_CAPACITY];

    if (launcher_get_environment(
            "SHOEBILL_HOME",
            override,
            sizeof(override)
        )) {

        if (!launcher_is_directory(override)) {
            return false;
        }

        return launcher_canonical_path(
            override,
            launcher_context.installation,
            sizeof(launcher_context.installation)
        );
    }

    const char *directory =
        launcher_context.executable_directory;

#if defined(__APPLE__)

    /*
     * Shoebill IDE.app/
     *     Contents/
     *         MacOS/
     *         Resources/
     */

    if (launcher_equals(
            launcher_basename(directory),
            "MacOS"
        )) {

        return launcher_parent(
            launcher_context.installation,
            sizeof(launcher_context.installation),
            directory
        );
    }

#endif

    if (launcher_equals(
            launcher_basename(directory),
            "bin"
        )) {

        char parent[SHOEBILL_PATH_CAPACITY];

        if (!launcher_parent(
                parent,
                sizeof(parent),
                directory
            )) {

            return false;
        }

        /*
         * Development layout:
         * shoebill-editor/build/bin/
         */

        if (launcher_equals(
                launcher_basename(parent),
                "build"
            )) {

            return launcher_parent(
                launcher_context.installation,
                sizeof(launcher_context.installation),
                parent
            );
        }

        return launcher_copy(
            launcher_context.installation,
            sizeof(launcher_context.installation),
            parent
        );
    }

    return launcher_copy(
        launcher_context.installation,
        sizeof(launcher_context.installation),
        directory
    );
}

/* ============================================================
 * Application binary discovery
 * ============================================================ */

static bool launcher_same_executable(
    const char *candidate
)
{
#if !defined(_WIN32)

    struct stat first;
    struct stat second;

    if (stat(candidate, &first) == 0 &&
        stat(
            launcher_context.executable,
            &second
        ) == 0) {

        return first.st_dev == second.st_dev &&
               first.st_ino == second.st_ino;
    }

#endif

    char resolved[SHOEBILL_PATH_CAPACITY];

    if (!launcher_canonical_path(
            candidate,
            resolved,
            sizeof(resolved)
        )) {

        return false;
    }

#if defined(_WIN32)

    wchar_t *left = launcher_to_wide(resolved);

    wchar_t *right = launcher_to_wide(
        launcher_context.executable
    );

    bool result =
        left != NULL &&
        right != NULL &&
        CompareStringOrdinal(
            left,
            -1,
            right,
            -1,
            TRUE
        ) == CSTR_EQUAL;

    free(left);
    free(right);

    return result;

#else

    return launcher_equals(
        resolved,
        launcher_context.executable
    );

#endif
}

static bool launcher_application_candidate(
    const char *path
)
{
    if (!launcher_is_executable(path) ||
        launcher_same_executable(path)) {

        return false;
    }

    return launcher_canonical_path(
        path,
        launcher_context.application,
        sizeof(launcher_context.application)
    );
}

static bool launcher_discover_application(void)
{
    char override[SHOEBILL_PATH_CAPACITY];

    if (launcher_get_environment(
            "SHOEBILL_BINARY",
            override,
            sizeof(override)
        )) {

        return launcher_application_candidate(
            override
        );
    }

    static const char *const relative_paths[] = {
        SHOEBILL_EXECUTABLE_NAME,

#if defined(_WIN32)
        "shoebill-core.exe",
        "shoebill-editor.exe",
        "bin/shoebill.exe",
        "bin/shoebill-core.exe",
        "build/bin/shoebill.exe",
#else
        "shoebill-core",
        "shoebill-editor",
        "bin/shoebill",
        "bin/shoebill-core",
        "build/bin/shoebill",
        "build/bin/shoebill-core",
        "libexec/shoebill",
        "libexec/shoebill-core",
        "MacOS/shoebill",
        "MacOS/shoebill-core",
#endif
    };

    const char *roots[] = {
        launcher_context.executable_directory,
        launcher_context.installation
    };

    char candidate[SHOEBILL_PATH_CAPACITY];

    for (size_t root = 0;
         root < sizeof(roots) / sizeof(roots[0]);
         ++root) {

        for (size_t index = 0;
             index < sizeof(relative_paths) /
                     sizeof(relative_paths[0]);
             ++index) {

            if (launcher_join(
                    candidate,
                    sizeof(candidate),
                    roots[root],
                    relative_paths[index]
                ) &&
                launcher_application_candidate(candidate)) {

                return true;
            }
        }
    }

    return false;
}

/* ============================================================
 * Resource discovery
 * ============================================================ */

static bool launcher_discover_resources(void)
{
    char override[SHOEBILL_PATH_CAPACITY];

    if (launcher_get_environment(
            "SHOEBILL_RESOURCES",
            override,
            sizeof(override)
        )) {

        return launcher_is_directory(override) &&
               launcher_canonical_path(
                   override,
                   launcher_context.resources,
                   sizeof(launcher_context.resources)
               );
    }

    static const char *const candidates[] = {
        "Resources",
        "resources",
        "share/shoebill",
        "share/shoebill/resources"
    };

    char path[SHOEBILL_PATH_CAPACITY];

    for (size_t index = 0;
         index < sizeof(candidates) /
                 sizeof(candidates[0]);
         ++index) {

        if (launcher_join(
                path,
                sizeof(path),
                launcher_context.installation,
                candidates[index]
            ) &&
            launcher_is_directory(path)) {

            return launcher_canonical_path(
                path,
                launcher_context.resources,
                sizeof(launcher_context.resources)
            );
        }
    }

    return false;
}

/* ============================================================
 * Portable mode
 * ============================================================ */

static bool launcher_detect_portable(void)
{
    if (launcher_context.portable ||
        launcher_environment_enabled(
            "SHOEBILL_PORTABLE"
        )) {

        return true;
    }

    char marker[SHOEBILL_PATH_CAPACITY];

    return launcher_join(
               marker,
               sizeof(marker),
               launcher_context.installation,
               ".portable"
           ) &&
           launcher_path_exists(marker);
}

static bool launcher_portable_directories(void)
{
    char root[SHOEBILL_PATH_CAPACITY];

    if (!launcher_join(
            root,
            sizeof(root),
            launcher_context.installation,
            "portable-data"
        )) {

        return false;
    }

    return launcher_join(
               launcher_context.configuration,
               sizeof(launcher_context.configuration),
               root,
               "config"
           ) &&
           launcher_join(
               launcher_context.cache,
               sizeof(launcher_context.cache),
               root,
               "cache"
           ) &&
           launcher_join(
               launcher_context.data,
               sizeof(launcher_context.data),
               root,
               "data"
           ) &&
           launcher_join(
               launcher_context.logs,
               sizeof(launcher_context.logs),
               root,
               "logs"
           ) &&
           launcher_join(
               launcher_context.extensions,
               sizeof(launcher_context.extensions),
               root,
               "extensions"
           );
}

/* ============================================================
 * XDG directory discovery
 * ============================================================ */

#if !defined(_WIN32) && !defined(__APPLE__)

static bool launcher_xdg_directory(
    const char *variable,
    const char *fallback,
    char *destination,
    size_t capacity
)
{
    char root[SHOEBILL_PATH_CAPACITY];

    if (!launcher_get_environment(
            variable,
            root,
            sizeof(root)
        ) ||
        !launcher_absolute(root)) {

        if (!launcher_join(
                root,
                sizeof(root),
                launcher_context.home,
                fallback
            )) {

            return false;
        }
    }

    return launcher_join(
        destination,
        capacity,
        root,
        "shoebill"
    );
}

#endif

/* ============================================================
 * Platform-specific user directories
 * ============================================================ */

static bool launcher_discover_user_directories(void)
{
    if (launcher_context.portable) {
        return launcher_portable_directories();
    }

    if (launcher_context.home[0] == '\0') {
        return false;
    }

#if defined(__APPLE__)

    char support[SHOEBILL_PATH_CAPACITY];

    if (!launcher_join(
            support,
            sizeof(support),
            launcher_context.home,
            "Library/Application Support/Shoebill"
        )) {

        return false;
    }

    return launcher_join(
               launcher_context.configuration,
               sizeof(launcher_context.configuration),
               support,
               "config"
           ) &&
           launcher_join(
               launcher_context.data,
               sizeof(launcher_context.data),
               support,
               "data"
           ) &&
           launcher_join(
               launcher_context.extensions,
               sizeof(launcher_context.extensions),
               support,
               "extensions"
           ) &&
           launcher_join(
               launcher_context.cache,
               sizeof(launcher_context.cache),
               launcher_context.home,
               "Library/Caches/Shoebill"
           ) &&
           launcher_join(
               launcher_context.logs,
               sizeof(launcher_context.logs),
               launcher_context.home,
               "Library/Logs/Shoebill"
           );

#elif defined(_WIN32)

    char roaming[SHOEBILL_PATH_CAPACITY];
    char local[SHOEBILL_PATH_CAPACITY];

    if (!launcher_get_environment(
            "APPDATA",
            roaming,
            sizeof(roaming)
        ) &&
        !launcher_join(
            roaming,
            sizeof(roaming),
            launcher_context.home,
            "AppData/Roaming"
        )) {

        return false;
    }

    if (!launcher_get_environment(
            "LOCALAPPDATA",
            local,
            sizeof(local)
        ) &&
        !launcher_join(
            local,
            sizeof(local),
            launcher_context.home,
            "AppData/Local"
        )) {

        return false;
    }

    return launcher_join(
               launcher_context.configuration,
               sizeof(launcher_context.configuration),
               roaming,
               "Shoebill/config"
           ) &&
           launcher_join(
               launcher_context.data,
               sizeof(launcher_context.data),
               roaming,
               "Shoebill/data"
           ) &&
           launcher_join(
               launcher_context.extensions,
               sizeof(launcher_context.extensions),
               roaming,
               "Shoebill/extensions"
           ) &&
           launcher_join(
               launcher_context.cache,
               sizeof(launcher_context.cache),
               local,
               "Shoebill/cache"
           ) &&
           launcher_join(
               launcher_context.logs,
               sizeof(launcher_context.logs),
               local,
               "Shoebill/logs"
           );

#else

    char state[SHOEBILL_PATH_CAPACITY];

    return launcher_xdg_directory(
               "XDG_CONFIG_HOME",
               ".config",
               launcher_context.configuration,
               sizeof(launcher_context.configuration)
           ) &&
           launcher_xdg_directory(
               "XDG_CACHE_HOME",
               ".cache",
               launcher_context.cache,
               sizeof(launcher_context.cache)
           ) &&
           launcher_xdg_directory(
               "XDG_DATA_HOME",
               ".local/share",
               launcher_context.data,
               sizeof(launcher_context.data)
           ) &&
           launcher_xdg_directory(
               "XDG_STATE_HOME",
               ".local/state",
               state,
               sizeof(state)
           ) &&
           launcher_join(
               launcher_context.logs,
               sizeof(launcher_context.logs),
               state,
               "logs"
           ) &&
           launcher_join(
               launcher_context.extensions,
               sizeof(launcher_context.extensions),
               launcher_context.data,
               "extensions"
           );

#endif
}

/* ============================================================
 * Temporary directory
 * ============================================================ */

static bool launcher_discover_temporary(void)
{
#if defined(_WIN32)

    wchar_t path[SHOEBILL_PATH_CAPACITY];

    DWORD length = GetTempPathW(
        SHOEBILL_PATH_CAPACITY,
        path
    );

    return length > 0 &&
           length < SHOEBILL_PATH_CAPACITY &&
           launcher_from_wide(
               path,
               launcher_context.temporary,
               sizeof(launcher_context.temporary)
           );

#else

    if (launcher_get_environment(
            "TMPDIR",
            launcher_context.temporary,
            sizeof(launcher_context.temporary)
        ) &&
        launcher_is_directory(
            launcher_context.temporary
        )) {

        return true;
    }

    return launcher_copy(
        launcher_context.temporary,
        sizeof(launcher_context.temporary),
        "/tmp"
    );

#endif
}

/* ============================================================
 * Directory overrides
 * ============================================================ */

static bool launcher_override_directory(
    const char *variable,
    char *destination,
    size_t capacity
)
{
    char value[SHOEBILL_PATH_CAPACITY];

    if (!launcher_get_environment(
            variable,
            value,
            sizeof(value)
        )) {

        return true;
    }

    if (!launcher_absolute(value)) {
        return false;
    }

    return launcher_copy(
        destination,
        capacity,
        value
    );
}

static bool launcher_apply_directory_overrides(void)
{
    return launcher_override_directory(
               "SHOEBILL_CONFIG",
               launcher_context.configuration,
               sizeof(launcher_context.configuration)
           ) &&
           launcher_override_directory(
               "SHOEBILL_CACHE",
               launcher_context.cache,
               sizeof(launcher_context.cache)
           ) &&
           launcher_override_directory(
               "SHOEBILL_DATA",
               launcher_context.data,
               sizeof(launcher_context.data)
           ) &&
           launcher_override_directory(
               "SHOEBILL_LOGS",
               launcher_context.logs,
               sizeof(launcher_context.logs)
           ) &&
           launcher_override_directory(
               "SHOEBILL_EXTENSIONS",
               launcher_context.extensions,
               sizeof(launcher_context.extensions)
           );
}

static bool launcher_prepare_directories(void)
{
    const char *directories[] = {
        launcher_context.configuration,
        launcher_context.cache,
        launcher_context.data,
        launcher_context.logs,
        launcher_context.extensions
    };

    for (size_t index = 0;
         index < sizeof(directories) /
                 sizeof(directories[0]);
         ++index) {

        if (!launcher_create_directories(
                directories[index]
            )) {

            launcher_set_error(
                SHOEBILL_LAUNCHER_PERMISSION,
                "Cannot create directory: %s",
                directories[index]
            );

            return false;
        }
    }

    return true;
}

/* ============================================================
 * Development tool discovery
 * ============================================================ */

static bool launcher_discover_tool(
    const char *environment_name,
    const char *const *names,
    size_t count,
    char *destination,
    size_t capacity
)
{
    destination[0] = '\0';

    char override[SHOEBILL_PATH_CAPACITY];

    if (launcher_get_environment(
            environment_name,
            override,
            sizeof(override)
        )) {

        return launcher_find_in_path(
            override,
            destination,
            capacity
        );
    }

    for (size_t index = 0;
         index < count;
         ++index) {

        if (launcher_find_in_path(
                names[index],
                destination,
                capacity
            )) {

            return true;
        }
    }

    return false;
}

static void launcher_discover_tools(void)
{
    static const char *const compilers[] = {
        "vitte",
        "vittec",

#if !defined(_WIN32)
        "/usr/local/bin/vitte",
        "/usr/local/bin/vittec",
        "/opt/local/bin/vitte",
        "/opt/homebrew/bin/vitte"
#endif
    };

    static const char *const debuggers[] = {
        "lldb-dap",
        "lldb-vscode",
        "gdb",

#if defined(__APPLE__)
        "/opt/local/bin/lldb-dap",
        "/opt/homebrew/opt/llvm/bin/lldb-dap",
        "/Library/Developer/CommandLineTools/usr/bin/lldb-dap",
        "/Applications/Xcode.app/Contents/Developer/Toolchains/"
            "XcodeDefault.xctoolchain/usr/bin/lldb-dap"
#endif
    };

    static const char *const backends[] = {
        "llvm-config",

#if !defined(_WIN32)
        "/usr/local/bin/llvm-config",
        "/opt/local/bin/llvm-config",
        "/opt/homebrew/opt/llvm/bin/llvm-config"
#endif
    };

    static const char *const git_tools[] = {
        "git"
    };

    launcher_discover_tool(
        "SHOEBILL_COMPILER",
        compilers,
        sizeof(compilers) / sizeof(compilers[0]),
        launcher_context.compiler,
        sizeof(launcher_context.compiler)
    );

    launcher_discover_tool(
        "SHOEBILL_DEBUGGER",
        debuggers,
        sizeof(debuggers) / sizeof(debuggers[0]),
        launcher_context.debugger,
        sizeof(launcher_context.debugger)
    );

    launcher_discover_tool(
        "SHOEBILL_LLVM_CONFIG",
        backends,
        sizeof(backends) / sizeof(backends[0]),
        launcher_context.llvm,
        sizeof(launcher_context.llvm)
    );

    launcher_discover_tool(
        "SHOEBILL_GIT",
        git_tools,
        sizeof(git_tools) / sizeof(git_tools[0]),
        launcher_context.git,
        sizeof(launcher_context.git)
    );
}

/* ============================================================
 * Argument management
 * ============================================================ */

static void launcher_arguments_destroy(
    ShoebillLauncherArguments *arguments
)
{
    if (arguments == NULL) {
        return;
    }

    for (size_t index = 0;
         index < arguments->count;
         ++index) {

        free(arguments->values[index]);
    }

    free(arguments->values);

    memset(arguments, 0, sizeof(*arguments));
}

static bool launcher_arguments_reserve(
    ShoebillLauncherArguments *arguments,
    size_t required
)
{
    if (required > SHOEBILL_MAX_ARGUMENTS + 1) {
        return false;
    }

    if (required <= arguments->capacity) {
        return true;
    }

    size_t capacity =
        arguments->capacity > 0
            ? arguments->capacity
            : 16;

    while (capacity < required) {
        capacity *= 2;
    }

    if (capacity > SHOEBILL_MAX_ARGUMENTS + 1) {
        capacity = SHOEBILL_MAX_ARGUMENTS + 1;
    }

    char **replacement = realloc(
        arguments->values,
        capacity * sizeof(char *)
    );

    if (replacement == NULL) {
        return false;
    }

    arguments->values = replacement;
    arguments->capacity = capacity;

    return true;
}

static bool launcher_arguments_push(
    ShoebillLauncherArguments *arguments,
    const char *value
)
{
    if (arguments == NULL ||
        value == NULL ||
        arguments->count >= SHOEBILL_MAX_ARGUMENTS) {

        return false;
    }

    if (!launcher_arguments_reserve(
            arguments,
            arguments->count + 2
        )) {

        return false;
    }

    char *copy = launcher_duplicate(value);

    if (copy == NULL) {
        return false;
    }

    arguments->values[arguments->count++] = copy;

    arguments->values[arguments->count] = NULL;

    return true;
}

/* ============================================================
 * Launcher command-line options
 * ============================================================ */

typedef struct {
    bool help;
    bool version;
    bool information;
    bool doctor;
    bool print_paths;
    bool dry_run;
    bool self_test;

    const char *working_directory;
} ShoebillLauncherOptions;

static bool launcher_parse_arguments(
    int argc,
    char **argv,
    ShoebillLauncherOptions *options,
    ShoebillLauncherArguments *forwarded
)
{
    bool passthrough = false;

    for (int index = 1; index < argc; ++index) {
        const char *argument = argv[index];

        if (passthrough) {
            if (!launcher_arguments_push(
                    forwarded,
                    argument
                )) {

                return false;
            }

            continue;
        }

        if (launcher_equals(argument, "--")) {
            passthrough = true;

            if (!launcher_arguments_push(
                    forwarded,
                    argument
                )) {

                return false;
            }

            continue;
        }

        if (launcher_equals(argument, "--launcher-help")) {
            options->help = true;
        } else if (launcher_equals(argument, "--launcher-version")) {
            options->version = true;
        } else if (launcher_equals(argument, "--launcher-info")) {
            options->information = true;
        } else if (launcher_equals(argument, "--launcher-doctor")) {
            options->doctor = true;
        } else if (launcher_equals(argument, "--launcher-paths")) {
            options->print_paths = true;
        } else if (launcher_equals(argument, "--launcher-dry-run")) {
            options->dry_run = true;
        } else if (launcher_equals(argument, "--launcher-self-test")) {
            options->self_test = true;
        } else if (launcher_equals(argument, "--launcher-verbose")) {
            launcher_context.verbose = true;
        } else if (launcher_equals(argument, "--portable")) {
            launcher_context.portable = true;
        } else if (launcher_equals(argument, "--safe-mode")) {
            launcher_context.safe_mode = true;
        } else if (launcher_equals(argument, "--headless")) {
            launcher_context.headless = true;
        } else if (launcher_equals(argument, "--debug-launch")) {
            launcher_context.mode =
                SHOEBILL_LAUNCH_MODE_DEBUG;
        } else if (launcher_equals(argument, "--disable-extensions")) {
            launcher_context.disable_extensions = true;
        } else if (launcher_equals(argument, "--disable-session-restore")) {
            launcher_context.disable_session_restore = true;
        } else if (launcher_equals(argument, "--disable-gpu")) {
            launcher_context.disable_gpu = true;
        } else if (launcher_equals(argument, "--launcher-cwd")) {

            if (index + 1 >= argc) {
                launcher_set_error(
                    SHOEBILL_LAUNCHER_INVALID,
                    "--launcher-cwd requires a directory"
                );

                return false;
            }

            options->working_directory = argv[++index];

        } else {
            if (!launcher_arguments_push(
                    forwarded,
                    argument
                )) {

                return false;
            }
        }
    }

    return true;
}

/* ============================================================
 * Launch mode configuration
 * ============================================================ */

static void launcher_configure_mode(void)
{
    launcher_context.safe_mode =
        launcher_context.safe_mode ||
        launcher_environment_enabled(
            "SHOEBILL_SAFE_MODE"
        );

    launcher_context.headless =
        launcher_context.headless ||
        launcher_environment_enabled(
            "SHOEBILL_HEADLESS"
        );

    launcher_context.disable_extensions =
        launcher_context.disable_extensions ||
        launcher_environment_enabled(
            "SHOEBILL_DISABLE_EXTENSIONS"
        );

    launcher_context.disable_session_restore =
        launcher_context.disable_session_restore ||
        launcher_environment_enabled(
            "SHOEBILL_DISABLE_SESSION_RESTORE"
        );

    launcher_context.disable_gpu =
        launcher_context.disable_gpu ||
        launcher_environment_enabled(
            "SHOEBILL_DISABLE_GPU"
        );

    if (launcher_context.safe_mode) {
        launcher_context.mode =
            SHOEBILL_LAUNCH_MODE_SAFE;

        launcher_context.disable_extensions = true;
        launcher_context.disable_session_restore = true;
        launcher_context.disable_gpu = true;
    }

    if (launcher_context.headless) {
        launcher_context.mode =
            SHOEBILL_LAUNCH_MODE_HEADLESS;
    }
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_launcher_initialize(
    const char *argv0
)
{
    if (launcher_context.initialized) {
        return SHOEBILL_LAUNCHER_ALREADY_INITIALIZED;
    }

    if (!launcher_current_executable(
            argv0,
            launcher_context.executable,
            sizeof(launcher_context.executable)
        )) {

        return launcher_set_error(
            SHOEBILL_LAUNCHER_NOT_FOUND,
            "Cannot determine launcher executable"
        );
    }

    if (!launcher_parent(
            launcher_context.executable_directory,
            sizeof(launcher_context.executable_directory),
            launcher_context.executable
        )) {

        return launcher_set_error(
            SHOEBILL_LAUNCHER_ERROR,
            "Cannot determine executable directory"
        );
    }

    if (!launcher_get_working_directory(
            launcher_context.working_directory,
            sizeof(launcher_context.working_directory)
        )) {

        return launcher_set_error(
            SHOEBILL_LAUNCHER_ERROR,
            "Cannot determine working directory"
        );
    }

    launcher_discover_home();

    if (!launcher_discover_installation()) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_NOT_FOUND,
            "Cannot determine installation directory"
        );
    }

    launcher_context.portable =
        launcher_detect_portable();

    launcher_configure_mode();

    if (!launcher_discover_user_directories()) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_ERROR,
            "Cannot determine user directories"
        );
    }

    if (!launcher_apply_directory_overrides()) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_INVALID,
            "Invalid directory override"
        );
    }

    if (!launcher_discover_temporary()) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_ERROR,
            "Cannot determine temporary directory"
        );
    }

    launcher_discover_application();
    launcher_discover_resources();
    launcher_discover_tools();

    launcher_context.initialized = true;

    return launcher_success();
}

/* ============================================================
 * Environment export
 * ============================================================ */

static bool launcher_export_environment(void)
{
    const struct {
        const char *name;
        const char *value;
    } variables[] = {
        {
            "SHOEBILL_HOME",
            launcher_context.installation
        },
        {
            "SHOEBILL_BINARY",
            launcher_context.application
        },
        {
            "SHOEBILL_RESOURCES",
            launcher_context.resources
        },
        {
            "SHOEBILL_CONFIG",
            launcher_context.configuration
        },
        {
            "SHOEBILL_CACHE",
            launcher_context.cache
        },
        {
            "SHOEBILL_DATA",
            launcher_context.data
        },
        {
            "SHOEBILL_LOGS",
            launcher_context.logs
        },
        {
            "SHOEBILL_EXTENSIONS",
            launcher_context.extensions
        },
        {
            "SHOEBILL_TEMP",
            launcher_context.temporary
        },
        {
            "SHOEBILL_COMPILER",
            launcher_context.compiler
        },
        {
            "SHOEBILL_DEBUGGER",
            launcher_context.debugger
        },
        {
            "SHOEBILL_LLVM_CONFIG",
            launcher_context.llvm
        },
        {
            "SHOEBILL_GIT",
            launcher_context.git
        },
        {
            "SHOEBILL_VERSION",
            SHOEBILL_VERSION
        },
        {
            "SHOEBILL_PLATFORM",
            shoebill_launcher_platform()
        },
        {
            "SHOEBILL_ARCH",
            shoebill_launcher_architecture()
        },
        {
            "SHOEBILL_PORTABLE",
            launcher_context.portable ? "1" : "0"
        },
        {
            "SHOEBILL_SAFE_MODE",
            launcher_context.safe_mode ? "1" : "0"
        },
        {
            "SHOEBILL_HEADLESS",
            launcher_context.headless ? "1" : "0"
        },
        {
            "SHOEBILL_DISABLE_EXTENSIONS",
            launcher_context.disable_extensions ? "1" : "0"
        },
        {
            "SHOEBILL_DISABLE_SESSION_RESTORE",
            launcher_context.disable_session_restore ? "1" : "0"
        },
        {
            "SHOEBILL_DISABLE_GPU",
            launcher_context.disable_gpu ? "1" : "0"
        },
        {
            "SHOEBILL_LAUNCHED",
            "1"
        }
    };

    for (size_t index = 0;
         index < sizeof(variables) /
                 sizeof(variables[0]);
         ++index) {

        if (!launcher_set_environment(
                variables[index].name,
                variables[index].value
            )) {

            launcher_set_error(
                SHOEBILL_LAUNCHER_ERROR,
                "Cannot export environment variable: %s",
                variables[index].name
            );

            return false;
        }
    }

    return true;
}

/* ============================================================
 * Diagnostic output
 * ============================================================ */

static const char *launcher_display_path(
    const char *path
)
{
    return path != NULL && path[0] != '\0'
        ? path
        : "(not found)";
}

static void launcher_print_version(void)
{
    printf(
        "%s %s\n"
        "Platform: %s\n"
        "Architecture: %s\n"
        "Launcher ABI: %u\n",
        SHOEBILL_APPLICATION_NAME,
        SHOEBILL_VERSION,
        shoebill_launcher_platform(),
        shoebill_launcher_architecture(),
        SHOEBILL_LAUNCHER_ABI_VERSION
    );
}

static void launcher_print_help(void)
{
    printf(
        "Shoebill IDE Launcher\n"
        "\n"
        "Usage:\n"
        "  shoebill-launcher [options] [files...]\n"
        "\n"
        "Launcher options:\n"
        "  --launcher-help\n"
        "  --launcher-version\n"
        "  --launcher-info\n"
        "  --launcher-paths\n"
        "  --launcher-doctor\n"
        "  --launcher-dry-run\n"
        "  --launcher-self-test\n"
        "  --launcher-verbose\n"
        "  --launcher-cwd DIRECTORY\n"
        "\n"
        "Application modes:\n"
        "  --portable\n"
        "  --safe-mode\n"
        "  --headless\n"
        "  --debug-launch\n"
        "  --disable-extensions\n"
        "  --disable-session-restore\n"
        "  --disable-gpu\n"
        "\n"
        "Environment overrides:\n"
        "  SHOEBILL_HOME\n"
        "  SHOEBILL_BINARY\n"
        "  SHOEBILL_RESOURCES\n"
        "  SHOEBILL_CONFIG\n"
        "  SHOEBILL_CACHE\n"
        "  SHOEBILL_DATA\n"
        "  SHOEBILL_LOGS\n"
        "  SHOEBILL_EXTENSIONS\n"
        "  SHOEBILL_COMPILER\n"
        "  SHOEBILL_DEBUGGER\n"
        "  SHOEBILL_LLVM_CONFIG\n"
        "  SHOEBILL_GIT\n"
        "\n"
        "All unrecognized arguments are forwarded "
        "to Shoebill IDE.\n"
    );
}

static void launcher_print_paths(void)
{
    printf(
        "Launcher:       %s\n"
        "Application:    %s\n"
        "Installation:   %s\n"
        "Resources:      %s\n"
        "Configuration:  %s\n"
        "Cache:          %s\n"
        "Data:           %s\n"
        "Logs:           %s\n"
        "Extensions:     %s\n"
        "Home:           %s\n"
        "Temporary:      %s\n"
        "Working dir:    %s\n",
        launcher_display_path(launcher_context.executable),
        launcher_display_path(launcher_context.application),
        launcher_display_path(launcher_context.installation),
        launcher_display_path(launcher_context.resources),
        launcher_display_path(launcher_context.configuration),
        launcher_display_path(launcher_context.cache),
        launcher_display_path(launcher_context.data),
        launcher_display_path(launcher_context.logs),
        launcher_display_path(launcher_context.extensions),
        launcher_display_path(launcher_context.home),
        launcher_display_path(launcher_context.temporary),
        launcher_display_path(launcher_context.working_directory)
    );
}

static void launcher_print_information(void)
{
    launcher_print_version();

    printf("\n");

    launcher_print_paths();

    printf(
        "\n"
        "Compiler:       %s\n"
        "Debugger:       %s\n"
        "LLVM:            %s\n"
        "Git:            %s\n"
        "\n"
        "Portable:       %s\n"
        "Safe mode:      %s\n"
        "Headless:       %s\n"
        "Extensions:     %s\n"
        "Session restore:%s\n"
        "GPU:            %s\n",
        launcher_display_path(launcher_context.compiler),
        launcher_display_path(launcher_context.debugger),
        launcher_display_path(launcher_context.llvm),
        launcher_display_path(launcher_context.git),
        launcher_context.portable ? "enabled" : "disabled",
        launcher_context.safe_mode ? "enabled" : "disabled",
        launcher_context.headless ? "enabled" : "disabled",
        launcher_context.disable_extensions ? "disabled" : "enabled",
        launcher_context.disable_session_restore ? "disabled" : "enabled",
        launcher_context.disable_gpu ? "disabled" : "enabled"
    );
}

/* ============================================================
 * Doctor
 * ============================================================ */

static void launcher_doctor_check(
    const char *name,
    bool available,
    const char *detail
)
{
    printf(
        "[%s] %-20s %s\n",
        available ? "OK" : "MISSING",
        name,
        launcher_display_path(detail)
    );
}

static int32_t launcher_doctor(void)
{
    int32_t failures = 0;

    bool application =
        launcher_is_executable(
            launcher_context.application
        );

    bool resources =
        launcher_is_directory(
            launcher_context.resources
        );

    bool installation =
        launcher_is_directory(
            launcher_context.installation
        );

    bool compiler =
        launcher_is_executable(
            launcher_context.compiler
        );

    bool debugger =
        launcher_is_executable(
            launcher_context.debugger
        );

    bool llvm =
        launcher_is_executable(
            launcher_context.llvm
        );

    bool git =
        launcher_is_executable(
            launcher_context.git
        );

    printf("Shoebill IDE diagnostic report\n\n");

    launcher_doctor_check(
        "Application",
        application,
        launcher_context.application
    );

    launcher_doctor_check(
        "Installation",
        installation,
        launcher_context.installation
    );

    launcher_doctor_check(
        "Resources",
        resources,
        launcher_context.resources
    );

    launcher_doctor_check(
        "Vitte compiler",
        compiler,
        launcher_context.compiler
    );

    launcher_doctor_check(
        "Debugger",
        debugger,
        launcher_context.debugger
    );

    launcher_doctor_check(
        "LLVM backend",
        llvm,
        launcher_context.llvm
    );

    launcher_doctor_check(
        "Git",
        git,
        launcher_context.git
    );

    failures += !application;
    failures += !installation;
    failures += !resources;

    printf(
        "\n"
        "Required components missing: %d\n"
        "Optional development tools missing: %d\n",
        failures,
        !compiler + !debugger + !llvm + !git
    );

    return failures;
}

/* ============================================================
 * Windows command-line escaping
 * ============================================================ */

#if defined(_WIN32)

static bool launcher_wide_append(
    wchar_t *buffer,
    size_t capacity,
    size_t *position,
    wchar_t value
)
{
    if (*position >= capacity - 1) {
        return false;
    }

    buffer[(*position)++] = value;
    buffer[*position] = L'\0';

    return true;
}

static bool launcher_quote_windows_argument(
    wchar_t *buffer,
    size_t capacity,
    size_t *position,
    const wchar_t *argument
)
{
    if (!launcher_wide_append(
            buffer,
            capacity,
            position,
            L'"'
        )) {

        return false;
    }

    size_t backslashes = 0;

    for (size_t index = 0;; ++index) {
        wchar_t value = argument[index];

        if (value == L'\\') {
            ++backslashes;
            continue;
        }

        if (value == L'"' || value == L'\0') {
            size_t count =
                backslashes * 2 +
                (value == L'"' ? 1 : 0);

            for (size_t slash = 0;
                 slash < count;
                 ++slash) {

                if (!launcher_wide_append(
                        buffer,
                        capacity,
                        position,
                        L'\\'
                    )) {

                    return false;
                }
            }

            backslashes = 0;

            if (value == L'\0') {
                break;
            }

        } else {
            for (size_t slash = 0;
                 slash < backslashes;
                 ++slash) {

                if (!launcher_wide_append(
                        buffer,
                        capacity,
                        position,
                        L'\\'
                    )) {

                    return false;
                }
            }

            backslashes = 0;
        }

        if (!launcher_wide_append(
                buffer,
                capacity,
                position,
                value
            )) {

            return false;
        }
    }

    return launcher_wide_append(
        buffer,
        capacity,
        position,
        L'"'
    );
}

static wchar_t *launcher_windows_command_line(
    const ShoebillLauncherArguments *arguments
)
{
    const size_t capacity = 32767;

    wchar_t *buffer = calloc(
        capacity,
        sizeof(wchar_t)
    );

    if (buffer == NULL) {
        return NULL;
    }

    size_t position = 0;

    for (size_t index = 0;
         index < arguments->count;
         ++index) {

        wchar_t *argument = launcher_to_wide(
            arguments->values[index]
        );

        if (argument == NULL) {
            free(buffer);
            return NULL;
        }

        bool success = true;

        if (index > 0) {
            success = launcher_wide_append(
                buffer,
                capacity,
                &position,
                L' '
            );
        }

        if (success) {
            success = launcher_quote_windows_argument(
                buffer,
                capacity,
                &position,
                argument
            );
        }

        free(argument);

        if (!success) {
            free(buffer);
            return NULL;
        }
    }

    return buffer;
}

#endif

/* ============================================================
 * Process execution
 * ============================================================ */

static int32_t launcher_execute(
    ShoebillLauncherArguments *arguments
)
{
    if (!launcher_context.initialized) {
        return SHOEBILL_LAUNCHER_NOT_INITIALIZED;
    }

    if (!launcher_is_executable(
            launcher_context.application
        )) {

        return launcher_set_error(
            SHOEBILL_LAUNCHER_NOT_FOUND,
            "Shoebill application executable not found"
        );
    }

    if (launcher_same_executable(
            launcher_context.application
        )) {

        return launcher_set_error(
            SHOEBILL_LAUNCHER_RECURSION,
            "Recursive launcher execution refused"
        );
    }

    if (arguments == NULL ||
        arguments->count == 0 ||
        arguments->values == NULL) {

        return SHOEBILL_LAUNCHER_INVALID;
    }

#if defined(_WIN32)

    wchar_t *application = launcher_to_wide(
        launcher_context.application
    );

    wchar_t *command_line =
        launcher_windows_command_line(arguments);

    if (application == NULL ||
        command_line == NULL) {

        free(application);
        free(command_line);

        return launcher_set_error(
            SHOEBILL_LAUNCHER_INVALID,
            "Cannot construct Windows command line"
        );
    }

    STARTUPINFOW startup;
    PROCESS_INFORMATION process;

    memset(&startup, 0, sizeof(startup));
    memset(&process, 0, sizeof(process));

    startup.cb = sizeof(startup);

    BOOL result = CreateProcessW(
        application,
        command_line,
        NULL,
        NULL,
        FALSE,
        0,
        NULL,
        NULL,
        &startup,
        &process
    );

    free(application);
    free(command_line);

    if (!result) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_PROCESS_ERROR,
            "CreateProcessW failed: %lu",
            (unsigned long)GetLastError()
        );
    }

    CloseHandle(process.hThread);

    DWORD wait_result = WaitForSingleObject(
        process.hProcess,
        INFINITE
    );

    DWORD exit_code = 1;

    bool success =
        wait_result == WAIT_OBJECT_0 &&
        GetExitCodeProcess(
            process.hProcess,
            &exit_code
        );

    CloseHandle(process.hProcess);

    if (!success) {
        return launcher_set_error(
            SHOEBILL_LAUNCHER_PROCESS_ERROR,
            "Cannot obtain application exit status"
        );
    }

    return exit_code <= INT32_MAX
        ? (int32_t)exit_code
        : 1;

#else

    /*
     * Replace the launcher process with Shoebill.
     * No intermediate shell or supervisor is required.
     */

    execv(
        launcher_context.application,
        arguments->values
    );

    int saved = errno;

    return launcher_set_error(
        SHOEBILL_LAUNCHER_PROCESS_ERROR,
        "Cannot execute %s: %s",
        launcher_context.application,
        strerror(saved)
    );

#endif
}

/* ============================================================
 * Public path interface
 * ============================================================ */

enum {
    SHOEBILL_PATH_EXECUTABLE = 0,
    SHOEBILL_PATH_APPLICATION = 1,
    SHOEBILL_PATH_INSTALLATION = 2,
    SHOEBILL_PATH_RESOURCES = 3,
    SHOEBILL_PATH_CONFIGURATION = 4,
    SHOEBILL_PATH_CACHE = 5,
    SHOEBILL_PATH_DATA = 6,
    SHOEBILL_PATH_LOGS = 7,
    SHOEBILL_PATH_EXTENSIONS = 8,
    SHOEBILL_PATH_HOME = 9,
    SHOEBILL_PATH_TEMPORARY = 10,
    SHOEBILL_PATH_WORKING_DIRECTORY = 11,
    SHOEBILL_PATH_COMPILER = 12,
    SHOEBILL_PATH_DEBUGGER = 13,
    SHOEBILL_PATH_LLVM = 14,
    SHOEBILL_PATH_GIT = 15
};

static const char *launcher_path_by_type(
    int32_t type
)
{
    switch (type) {
        case SHOEBILL_PATH_EXECUTABLE:
            return launcher_context.executable;

        case SHOEBILL_PATH_APPLICATION:
            return launcher_context.application;

        case SHOEBILL_PATH_INSTALLATION:
            return launcher_context.installation;

        case SHOEBILL_PATH_RESOURCES:
            return launcher_context.resources;

        case SHOEBILL_PATH_CONFIGURATION:
            return launcher_context.configuration;

        case SHOEBILL_PATH_CACHE:
            return launcher_context.cache;

        case SHOEBILL_PATH_DATA:
            return launcher_context.data;

        case SHOEBILL_PATH_LOGS:
            return launcher_context.logs;

        case SHOEBILL_PATH_EXTENSIONS:
            return launcher_context.extensions;

        case SHOEBILL_PATH_HOME:
            return launcher_context.home;

        case SHOEBILL_PATH_TEMPORARY:
            return launcher_context.temporary;

        case SHOEBILL_PATH_WORKING_DIRECTORY:
            return launcher_context.working_directory;

        case SHOEBILL_PATH_COMPILER:
            return launcher_context.compiler;

        case SHOEBILL_PATH_DEBUGGER:
            return launcher_context.debugger;

        case SHOEBILL_PATH_LLVM:
            return launcher_context.llvm;

        case SHOEBILL_PATH_GIT:
            return launcher_context.git;

        default:
            return NULL;
    }
}

int64_t shoebill_launcher_get_path(
    int32_t type,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!launcher_context.initialized) {
        return SHOEBILL_LAUNCHER_NOT_INITIALIZED;
    }

    const char *path =
        launcher_path_by_type(type);

    if (path == NULL) {
        return SHOEBILL_LAUNCHER_INVALID;
    }

    if (path[0] == '\0') {
        return SHOEBILL_LAUNCHER_NOT_FOUND;
    }

    size_t length = strlen(path);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity <= length) {

        return SHOEBILL_LAUNCHER_OVERFLOW;
    }

    memcpy(
        destination,
        path,
        length + 1
    );

    return (int64_t)length;
}

bool shoebill_launcher_has_path(
    int32_t type
)
{
    const char *path =
        launcher_path_by_type(type);

    return launcher_context.initialized &&
           path != NULL &&
           path[0] != '\0';
}

/* ============================================================
 * Public state interface
 * ============================================================ */

bool shoebill_launcher_is_initialized(void)
{
    return launcher_context.initialized;
}

bool shoebill_launcher_is_portable(void)
{
    return launcher_context.portable;
}

bool shoebill_launcher_is_safe_mode(void)
{
    return launcher_context.safe_mode;
}

bool shoebill_launcher_is_headless(void)
{
    return launcher_context.headless;
}

bool shoebill_launcher_extensions_enabled(void)
{
    return !launcher_context.disable_extensions;
}

bool shoebill_launcher_session_restore_enabled(void)
{
    return !launcher_context.disable_session_restore;
}

bool shoebill_launcher_gpu_enabled(void)
{
    return !launcher_context.disable_gpu;
}

int32_t shoebill_launcher_mode(void)
{
    return launcher_context.mode;
}

bool shoebill_launcher_has_compiler(void)
{
    return launcher_is_executable(
        launcher_context.compiler
    );
}

bool shoebill_launcher_has_debugger(void)
{
    return launcher_is_executable(
        launcher_context.debugger
    );
}

bool shoebill_launcher_has_llvm(void)
{
    return launcher_is_executable(
        launcher_context.llvm
    );
}

bool shoebill_launcher_has_git(void)
{
    return launcher_is_executable(
        launcher_context.git
    );
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *shoebill_launcher_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_LAUNCHER_OK:
            return "OK";

        case SHOEBILL_LAUNCHER_ERROR:
            return "ERROR";

        case SHOEBILL_LAUNCHER_INVALID:
            return "INVALID";

        case SHOEBILL_LAUNCHER_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_LAUNCHER_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_LAUNCHER_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_LAUNCHER_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_LAUNCHER_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_LAUNCHER_ALREADY_INITIALIZED:
            return "ALREADY_INITIALIZED";

        case SHOEBILL_LAUNCHER_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_LAUNCHER_PROCESS_ERROR:
            return "PROCESS_ERROR";

        case SHOEBILL_LAUNCHER_RECURSION:
            return "RECURSION";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool launcher_test_copy(void)
{
    char buffer[32];

    return launcher_copy(
               buffer,
               sizeof(buffer),
               "Shoebill"
           ) &&
           strcmp(buffer, "Shoebill") == 0;
}

static bool launcher_test_copy_overflow(void)
{
    char buffer[4];

    return !launcher_copy(
        buffer,
        sizeof(buffer),
        "Shoebill"
    );
}

static bool launcher_test_duplicate(void)
{
    char *value = launcher_duplicate("Vitte");

    bool result =
        value != NULL &&
        strcmp(value, "Vitte") == 0;

    free(value);

    return result;
}

static bool launcher_test_join(void)
{
    char buffer[128];

    if (!launcher_join(
            buffer,
            sizeof(buffer),
            "shoebill",
            "resources"
        )) {

        return false;
    }

#if defined(_WIN32)
    return strcmp(
        buffer,
        "shoebill\\resources"
    ) == 0;
#else
    return strcmp(
        buffer,
        "shoebill/resources"
    ) == 0;
#endif
}

static bool launcher_test_join_overflow(void)
{
    char buffer[4];

    return !launcher_join(
        buffer,
        sizeof(buffer),
        "shoebill",
        "resources"
    );
}

static bool launcher_test_parent(void)
{
    char buffer[128];

    return launcher_parent(
               buffer,
               sizeof(buffer),
               "shoebill/resources"
           ) &&
           strcmp(buffer, "shoebill") == 0;
}

static bool launcher_test_basename(void)
{
    return strcmp(
        launcher_basename(
            "shoebill/resources/fonts"
        ),
        "fonts"
    ) == 0;
}

static bool launcher_test_absolute(void)
{
#if defined(_WIN32)

    return launcher_absolute("C:\\Shoebill") &&
           !launcher_absolute("Shoebill");

#else

    return launcher_absolute("/usr/local/bin") &&
           !launcher_absolute("usr/local/bin");

#endif
}

static bool launcher_test_arguments(void)
{
    ShoebillLauncherArguments arguments = {0};

    bool result =
        launcher_arguments_push(
            &arguments,
            "shoebill"
        ) &&
        launcher_arguments_push(
            &arguments,
            "hello.vit"
        );

    result = result &&
             arguments.count == 2 &&
             arguments.values[2] == NULL &&
             strcmp(
                 arguments.values[1],
                 "hello.vit"
             ) == 0;

    launcher_arguments_destroy(&arguments);

    return result;
}

static bool launcher_test_argument_growth(void)
{
    ShoebillLauncherArguments arguments = {0};

    bool result = true;

    for (size_t index = 0;
         index < 256;
         ++index) {

        if (!launcher_arguments_push(
                &arguments,
                "argument"
            )) {

            result = false;
            break;
        }
    }

    result = result &&
             arguments.count == 256 &&
             arguments.values[256] == NULL;

    launcher_arguments_destroy(&arguments);

    return result;
}

static bool launcher_test_status_name(void)
{
    return strcmp(
        shoebill_launcher_status_name(
            SHOEBILL_LAUNCHER_RECURSION
        ),
        "RECURSION"
    ) == 0;
}

static bool launcher_test_platform(void)
{
    return strlen(
        shoebill_launcher_platform()
    ) > 0;
}

static bool launcher_test_architecture(void)
{
    return strlen(
        shoebill_launcher_architecture()
    ) > 0;
}

static bool launcher_test_pointer_bits(void)
{
    uint32_t bits =
        shoebill_launcher_pointer_bits();

    return bits == 32 || bits == 64;
}

static bool launcher_test_working_directory(void)
{
    char directory[SHOEBILL_PATH_CAPACITY];

    return launcher_get_working_directory(
               directory,
               sizeof(directory)
           ) &&
           launcher_is_directory(directory);
}

static bool launcher_test_invalid_path(void)
{
    return !launcher_path_exists(NULL) &&
           !launcher_path_exists("");
}

int32_t shoebill_launcher_self_test(void)
{
    int32_t failures = 0;

    failures += !launcher_test_copy();
    failures += !launcher_test_copy_overflow();
    failures += !launcher_test_duplicate();

    failures += !launcher_test_join();
    failures += !launcher_test_join_overflow();
    failures += !launcher_test_parent();
    failures += !launcher_test_basename();
    failures += !launcher_test_absolute();

    failures += !launcher_test_arguments();
    failures += !launcher_test_argument_growth();

    failures += !launcher_test_status_name();
    failures += !launcher_test_platform();
    failures += !launcher_test_architecture();
    failures += !launcher_test_pointer_bits();

    failures += !launcher_test_working_directory();
    failures += !launcher_test_invalid_path();

    return failures;
}

uint32_t shoebill_launcher_self_test_count(void)
{
    return 16;
}

/* ============================================================
 * Main launcher entry point
 * ============================================================ */

int shoebill_launcher_main(
    int argc,
    char **argv
)
{
    if (argc <= 0 ||
        argv == NULL ||
        argv[0] == NULL) {

        return 2;
    }

    ShoebillLauncherOptions options = {0};

    ShoebillLauncherArguments forwarded = {0};
    ShoebillLauncherArguments application = {0};

    int exit_code = 1;

    launcher_context.verbose =
        launcher_environment_enabled(
            "SHOEBILL_VERBOSE"
        );

    if (!launcher_parse_arguments(
            argc,
            argv,
            &options,
            &forwarded
        )) {

        launcher_log(
            "ERROR",
            "%s",
            launcher_error[0] != '\0'
                ? launcher_error
                : "Cannot parse arguments"
        );

        exit_code = 2;
        goto cleanup;
    }

    if (options.help) {
        launcher_print_help();
        exit_code = 0;
        goto cleanup;
    }

    if (options.version) {
        launcher_print_version();
        exit_code = 0;
        goto cleanup;
    }

    if (options.self_test) {
        int32_t failures =
            shoebill_launcher_self_test();

        printf(
            "Shoebill Launcher: %u tests, %d failures\n",
            shoebill_launcher_self_test_count(),
            failures
        );

        exit_code = failures == 0 ? 0 : 1;
        goto cleanup;
    }

    if (shoebill_launcher_initialize(
            argv[0]
        ) != SHOEBILL_LAUNCHER_OK) {

        launcher_log(
            "ERROR",
            "%s",
            shoebill_launcher_last_error()
        );

        goto cleanup;
    }

    if (options.information) {
        launcher_print_information();
        exit_code = 0;
        goto cleanup;
    }

    if (options.print_paths) {
        launcher_print_paths();
        exit_code = 0;
        goto cleanup;
    }

    if (options.doctor) {
        exit_code =
            launcher_doctor() == 0 ? 0 : 1;

        goto cleanup;
    }

    if (launcher_environment_enabled(
            "SHOEBILL_LAUNCHED"
        )) {

        launcher_log(
            "ERROR",
            "Recursive launcher invocation refused"
        );

        goto cleanup;
    }

    if (launcher_context.application[0] == '\0') {
        launcher_log(
            "ERROR",
            "Shoebill application executable not found"
        );

        goto cleanup;
    }

    if (!launcher_context.headless &&
        launcher_context.resources[0] == '\0') {

        launcher_log(
            "ERROR",
            "Shoebill resources directory not found"
        );

        goto cleanup;
    }

    if (!launcher_arguments_push(
            &application,
            launcher_context.application
        )) {

        goto cleanup;
    }

    for (size_t index = 0;
         index < forwarded.count;
         ++index) {

        if (!launcher_arguments_push(
                &application,
                forwarded.values[index]
            )) {

            goto cleanup;
        }
    }

    if (options.dry_run) {
        launcher_print_information();

        printf("\nApplication arguments:\n");

        for (size_t index = 0;
             index < application.count;
             ++index) {

            printf(
                "  argv[%zu] = %s\n",
                index,
                application.values[index]
            );
        }

        if (options.working_directory != NULL) {
            printf(
                "\nRequested working directory: %s\n",
                options.working_directory
            );
        }

        exit_code = 0;
        goto cleanup;
    }

    if (options.working_directory != NULL) {
        if (!launcher_change_directory(
                options.working_directory
            )) {

            launcher_log(
                "ERROR",
                "Cannot change working directory: %s",
                options.working_directory
            );

            goto cleanup;
        }

        if (!launcher_get_working_directory(
                launcher_context.working_directory,
                sizeof(launcher_context.working_directory)
            )) {

            launcher_log(
                "ERROR",
                "Cannot resolve new working directory"
            );

            goto cleanup;
        }
    }

    if (!launcher_prepare_directories()) {
        launcher_log(
            "ERROR",
            "%s",
            shoebill_launcher_last_error()
        );

        goto cleanup;
    }

    if (!launcher_export_environment()) {
        launcher_log(
            "ERROR",
            "%s",
            shoebill_launcher_last_error()
        );

        goto cleanup;
    }

    launcher_debug(
        "Starting application: %s",
        launcher_context.application
    );

    launcher_debug(
        "Resources: %s",
        launcher_context.resources
    );

    launcher_debug(
        "Configuration: %s",
        launcher_context.configuration
    );

    launcher_debug(
        "Platform: %s/%s",
        shoebill_launcher_platform(),
        shoebill_launcher_architecture()
    );

    int32_t result =
        launcher_execute(&application);

    if (result < 0) {
        launcher_log(
            "ERROR",
            "%s",
            shoebill_launcher_last_error()
        );

        exit_code = 1;
    } else {
        exit_code = result;
    }

cleanup:

    launcher_arguments_destroy(&forwarded);
    launcher_arguments_destroy(&application);

    return exit_code;
}

/* ============================================================
 * Standalone executable entry point
 * ============================================================ */

#ifndef SHOEBILL_LAUNCHER_NO_MAIN

#if defined(_WIN32)

int wmain(int argc, wchar_t **wide_argv)
{
    if (argc <= 0 ||
        argc > SHOEBILL_MAX_ARGUMENTS) {

        return 2;
    }

    char **argv = calloc(
        (size_t)argc + 1,
        sizeof(char *)
    );

    if (argv == NULL) {
        return 1;
    }

    int result = 1;

    for (int index = 0; index < argc; ++index) {
        int length = WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            wide_argv[index],
            -1,
            NULL,
            0,
            NULL,
            NULL
        );

        if (length <= 0) {
            goto cleanup;
        }

        argv[index] = malloc((size_t)length);

        if (argv[index] == NULL) {
            goto cleanup;
        }

        if (WideCharToMultiByte(
                CP_UTF8,
                WC_ERR_INVALID_CHARS,
                wide_argv[index],
                -1,
                argv[index],
                length,
                NULL,
                NULL
            ) <= 0) {

            goto cleanup;
        }
    }

    result = shoebill_launcher_main(
        argc,
        argv
    );

cleanup:

    for (int index = 0; index < argc; ++index) {
        free(argv[index]);
    }

    free(argv);

    return result;
}

#else

int main(int argc, char **argv)
{
    return shoebill_launcher_main(
        argc,
        argv
    );
}

#endif

#endif
