// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native platform interface
 *
 * File: native/include/shoebill_platform.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_PLATFORM_H
#define SHOEBILL_PLATFORM_H

#include "shoebill_abi.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>

SHOEBILL_EXTERN_C_BEGIN

/* ============================================================
 * Version
 * ============================================================ */

#define SHOEBILL_PLATFORM_ABI_VERSION UINT32_C(1)

#define SHOEBILL_PLATFORM_VERSION_MAJOR 1
#define SHOEBILL_PLATFORM_VERSION_MINOR 0
#define SHOEBILL_PLATFORM_VERSION_PATCH 0

#define SHOEBILL_PLATFORM_VERSION "1.0.0"

/* ============================================================
 * Platform detection
 * ============================================================ */

#if defined(_WIN32)
    #define SHOEBILL_PLATFORM_WINDOWS 1
    #define SHOEBILL_PLATFORM_NAME "Windows"
#elif defined(__APPLE__) && defined(__MACH__)
    #define SHOEBILL_PLATFORM_DARWIN 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "macOS"
#elif defined(__FreeBSD__)
    #define SHOEBILL_PLATFORM_FREEBSD 1
    #define SHOEBILL_PLATFORM_BSD 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "FreeBSD"
#elif defined(__linux__)
    #define SHOEBILL_PLATFORM_LINUX 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "Linux"
#elif defined(__OpenBSD__)
    #define SHOEBILL_PLATFORM_OPENBSD 1
    #define SHOEBILL_PLATFORM_BSD 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "OpenBSD"
#elif defined(__NetBSD__)
    #define SHOEBILL_PLATFORM_NETBSD 1
    #define SHOEBILL_PLATFORM_BSD 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "NetBSD"
#elif defined(__DragonFly__)
    #define SHOEBILL_PLATFORM_DRAGONFLY 1
    #define SHOEBILL_PLATFORM_BSD 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "DragonFly BSD"
#elif defined(__sun)
    #define SHOEBILL_PLATFORM_SOLARIS 1
    #define SHOEBILL_PLATFORM_POSIX 1
    #define SHOEBILL_PLATFORM_UNIX 1
    #define SHOEBILL_PLATFORM_NAME "Solaris"
#else
    #define SHOEBILL_PLATFORM_UNKNOWN 1
    #define SHOEBILL_PLATFORM_NAME "Unknown"
#endif

/* ============================================================
 * Architecture detection
 * ============================================================ */

#if defined(__x86_64__) || defined(_M_X64)
    #define SHOEBILL_ARCH_X86_64 1
    #define SHOEBILL_ARCH_NAME "x86_64"
#elif defined(__i386__) || defined(_M_IX86)
    #define SHOEBILL_ARCH_I386 1
    #define SHOEBILL_ARCH_NAME "i386"
#elif defined(__aarch64__) || defined(_M_ARM64)
    #define SHOEBILL_ARCH_AARCH64 1
    #define SHOEBILL_ARCH_NAME "aarch64"
#elif defined(__arm__) || defined(_M_ARM)
    #define SHOEBILL_ARCH_ARM 1
    #define SHOEBILL_ARCH_NAME "arm"
#elif defined(__riscv) && __riscv_xlen == 64
    #define SHOEBILL_ARCH_RISCV64 1
    #define SHOEBILL_ARCH_NAME "riscv64"
#elif defined(__riscv) && __riscv_xlen == 32
    #define SHOEBILL_ARCH_RISCV32 1
    #define SHOEBILL_ARCH_NAME "riscv32"
#elif defined(__powerpc64__)
    #define SHOEBILL_ARCH_PPC64 1
    #define SHOEBILL_ARCH_NAME "powerpc64"
#elif defined(__powerpc__)
    #define SHOEBILL_ARCH_PPC 1
    #define SHOEBILL_ARCH_NAME "powerpc"
#elif defined(__mips64)
    #define SHOEBILL_ARCH_MIPS64 1
    #define SHOEBILL_ARCH_NAME "mips64"
#elif defined(__mips__)
    #define SHOEBILL_ARCH_MIPS 1
    #define SHOEBILL_ARCH_NAME "mips"
#elif defined(__sparc__) && defined(__arch64__)
    #define SHOEBILL_ARCH_SPARC64 1
    #define SHOEBILL_ARCH_NAME "sparc64"
#else
    #define SHOEBILL_ARCH_UNKNOWN 1
    #define SHOEBILL_ARCH_NAME "unknown"
#endif

/* ============================================================
 * Compiler detection
 * ============================================================ */

#if defined(__clang__)
    #define SHOEBILL_COMPILER_CLANG 1
    #define SHOEBILL_COMPILER_NAME "Clang"
#elif defined(_MSC_VER)
    #define SHOEBILL_COMPILER_MSVC 1
    #define SHOEBILL_COMPILER_NAME "MSVC"
#elif defined(__GNUC__)
    #define SHOEBILL_COMPILER_GCC 1
    #define SHOEBILL_COMPILER_NAME "GCC"
#else
    #define SHOEBILL_COMPILER_NAME "Unknown"
#endif

/* ============================================================
 * Platform constants
 * ============================================================ */

#define SHOEBILL_PLATFORM_MAX_PATH 4096
#define SHOEBILL_PLATFORM_MAX_FILENAME 255
#define SHOEBILL_PLATFORM_MAX_HOSTNAME 256
#define SHOEBILL_PLATFORM_MAX_USERNAME 256
#define SHOEBILL_PLATFORM_MAX_ENVIRONMENT 65536
#define SHOEBILL_PLATFORM_MAX_ARGUMENTS 4096
#define SHOEBILL_PLATFORM_MAX_PROCESSORS 4096
#define SHOEBILL_PLATFORM_MAX_DISPLAYS 32
#define SHOEBILL_PLATFORM_MAX_THREADS 4096
#define SHOEBILL_PLATFORM_MAX_WATCHERS 256
#define SHOEBILL_PLATFORM_MAX_CHILDREN 256

#define SHOEBILL_PLATFORM_INVALID_HANDLE UINT64_C(0)
#define SHOEBILL_PLATFORM_INVALID_PID INT64_C(-1)

#define SHOEBILL_PLATFORM_POINTER_BITS \
    (sizeof(void *) * CHAR_BIT)

#if defined(_WIN32)
    #define SHOEBILL_PATH_SEPARATOR '\\'
    #define SHOEBILL_PATH_SEPARATOR_STRING "\\"
    #define SHOEBILL_PATH_LIST_SEPARATOR ';'
    #define SHOEBILL_EXECUTABLE_EXTENSION ".exe"
    #define SHOEBILL_LIBRARY_EXTENSION ".dll"
    #define SHOEBILL_NEWLINE "\r\n"
#else
    #define SHOEBILL_PATH_SEPARATOR '/'
    #define SHOEBILL_PATH_SEPARATOR_STRING "/"
    #define SHOEBILL_PATH_LIST_SEPARATOR ':'
    #define SHOEBILL_EXECUTABLE_EXTENSION ""
    #define SHOEBILL_NEWLINE "\n"

    #if defined(__APPLE__)
        #define SHOEBILL_LIBRARY_EXTENSION ".dylib"
    #else
        #define SHOEBILL_LIBRARY_EXTENSION ".so"
    #endif
#endif

/* ============================================================
 * ABI types
 * ============================================================ */

typedef int32_t ShoebillPlatformStatus;
typedef int32_t ShoebillOperatingSystem;
typedef int32_t ShoebillArchitecture;
typedef int32_t ShoebillDirectoryKind;

typedef uint64_t ShoebillPlatformCapabilities;
typedef uint64_t ShoebillNativeHandle;
typedef uint64_t ShoebillProcessHandle;
typedef uint64_t ShoebillThreadHandle;
typedef uint64_t ShoebillLibraryHandle;
typedef uint64_t ShoebillWatcherHandle;
typedef uint64_t ShoebillMutexHandle;
typedef uint64_t ShoebillSemaphoreHandle;
typedef uint64_t ShoebillConditionHandle;

typedef int64_t ShoebillProcessId;
typedef int64_t ShoebillThreadId;

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_PLATFORM_OK = 0,
    SHOEBILL_PLATFORM_EOF = 1,

    SHOEBILL_PLATFORM_ERROR = -1,
    SHOEBILL_PLATFORM_INVALID = -2,
    SHOEBILL_PLATFORM_NOT_FOUND = -3,
    SHOEBILL_PLATFORM_PERMISSION = -4,
    SHOEBILL_PLATFORM_NO_MEMORY = -5,
    SHOEBILL_PLATFORM_UNSUPPORTED = -6,
    SHOEBILL_PLATFORM_NOT_READY = -7,
    SHOEBILL_PLATFORM_OVERFLOW = -8,
    SHOEBILL_PLATFORM_BUSY = -9,
    SHOEBILL_PLATFORM_BUFFER_SMALL = -10,
    SHOEBILL_PLATFORM_TIMEOUT = -11,
    SHOEBILL_PLATFORM_INTERRUPTED = -12,
    SHOEBILL_PLATFORM_WOULD_BLOCK = -13,
    SHOEBILL_PLATFORM_ALREADY_EXISTS = -14,
    SHOEBILL_PLATFORM_NOT_DIRECTORY = -15,
    SHOEBILL_PLATFORM_IS_DIRECTORY = -16,
    SHOEBILL_PLATFORM_READ_ONLY = -17,
    SHOEBILL_PLATFORM_NO_SPACE = -18,
    SHOEBILL_PLATFORM_CLOSED = -19,
    SHOEBILL_PLATFORM_CANCELLED = -20,
    SHOEBILL_PLATFORM_WRONG_THREAD = -21,
    SHOEBILL_PLATFORM_LIMIT = -22,
    SHOEBILL_PLATFORM_INVALID_HANDLE_ERROR = -23,
    SHOEBILL_PLATFORM_NOT_INITIALIZED = -24
};

/* ============================================================
 * Operating system identifiers
 * ============================================================ */

enum {
    SHOEBILL_OS_UNKNOWN = 0,
    SHOEBILL_OS_WINDOWS = 1,
    SHOEBILL_OS_MACOS = 2,
    SHOEBILL_OS_LINUX = 3,
    SHOEBILL_OS_FREEBSD = 4,
    SHOEBILL_OS_OPENBSD = 5,
    SHOEBILL_OS_NETBSD = 6,
    SHOEBILL_OS_DRAGONFLY = 7,
    SHOEBILL_OS_SOLARIS = 8,
    SHOEBILL_OS_ANDROID = 9,
    SHOEBILL_OS_IOS = 10
};

/* ============================================================
 * Architecture identifiers
 * ============================================================ */

enum {
    SHOEBILL_CPU_UNKNOWN = 0,
    SHOEBILL_CPU_X86_64 = 1,
    SHOEBILL_CPU_I386 = 2,
    SHOEBILL_CPU_AARCH64 = 3,
    SHOEBILL_CPU_ARM = 4,
    SHOEBILL_CPU_RISCV64 = 5,
    SHOEBILL_CPU_RISCV32 = 6,
    SHOEBILL_CPU_PPC64 = 7,
    SHOEBILL_CPU_PPC = 8,
    SHOEBILL_CPU_MIPS64 = 9,
    SHOEBILL_CPU_MIPS = 10,
    SHOEBILL_CPU_SPARC64 = 11
};

/* ============================================================
 * Endianness
 * ============================================================ */

enum {
    SHOEBILL_ENDIAN_UNKNOWN = 0,
    SHOEBILL_ENDIAN_LITTLE = 1,
    SHOEBILL_ENDIAN_BIG = 2
};

/* ============================================================
 * Platform capabilities
 * ============================================================ */

#define SHOEBILL_PLATFORM_CAP_FILESYSTEM       (UINT64_C(1) << 0)
#define SHOEBILL_PLATFORM_CAP_PROCESS          (UINT64_C(1) << 1)
#define SHOEBILL_PLATFORM_CAP_THREADS          (UINT64_C(1) << 2)
#define SHOEBILL_PLATFORM_CAP_MUTEX            (UINT64_C(1) << 3)
#define SHOEBILL_PLATFORM_CAP_SEMAPHORE        (UINT64_C(1) << 4)
#define SHOEBILL_PLATFORM_CAP_CONDITION        (UINT64_C(1) << 5)
#define SHOEBILL_PLATFORM_CAP_ATOMICS          (UINT64_C(1) << 6)
#define SHOEBILL_PLATFORM_CAP_MEMORY_MAP       (UINT64_C(1) << 7)
#define SHOEBILL_PLATFORM_CAP_SHARED_MEMORY    (UINT64_C(1) << 8)
#define SHOEBILL_PLATFORM_CAP_DYNAMIC_LIBRARY  (UINT64_C(1) << 9)
#define SHOEBILL_PLATFORM_CAP_SOCKET           (UINT64_C(1) << 10)
#define SHOEBILL_PLATFORM_CAP_IPV6             (UINT64_C(1) << 11)
#define SHOEBILL_PLATFORM_CAP_UNIX_SOCKET      (UINT64_C(1) << 12)
#define SHOEBILL_PLATFORM_CAP_PIPE             (UINT64_C(1) << 13)
#define SHOEBILL_PLATFORM_CAP_PTY              (UINT64_C(1) << 14)
#define SHOEBILL_PLATFORM_CAP_TERMINAL         (UINT64_C(1) << 15)
#define SHOEBILL_PLATFORM_CAP_DEBUGGER         (UINT64_C(1) << 16)
#define SHOEBILL_PLATFORM_CAP_PTRACE           (UINT64_C(1) << 17)
#define SHOEBILL_PLATFORM_CAP_SIGNALS          (UINT64_C(1) << 18)
#define SHOEBILL_PLATFORM_CAP_FILE_WATCHER     (UINT64_C(1) << 19)
#define SHOEBILL_PLATFORM_CAP_RECURSIVE_WATCH  (UINT64_C(1) << 20)
#define SHOEBILL_PLATFORM_CAP_NATIVE_WATCH     (UINT64_C(1) << 21)
#define SHOEBILL_PLATFORM_CAP_CLIPBOARD        (UINT64_C(1) << 22)
#define SHOEBILL_PLATFORM_CAP_DIALOG           (UINT64_C(1) << 23)
#define SHOEBILL_PLATFORM_CAP_NOTIFICATION     (UINT64_C(1) << 24)
#define SHOEBILL_PLATFORM_CAP_DESKTOP          (UINT64_C(1) << 25)
#define SHOEBILL_PLATFORM_CAP_OPEN_URL         (UINT64_C(1) << 26)
#define SHOEBILL_PLATFORM_CAP_OPEN_FILE        (UINT64_C(1) << 27)
#define SHOEBILL_PLATFORM_CAP_HIDPI            (UINT64_C(1) << 28)
#define SHOEBILL_PLATFORM_CAP_DARK_MODE        (UINT64_C(1) << 29)
#define SHOEBILL_PLATFORM_CAP_POWER            (UINT64_C(1) << 30)
#define SHOEBILL_PLATFORM_CAP_BATTERY          (UINT64_C(1) << 31)
#define SHOEBILL_PLATFORM_CAP_CPU_AFFINITY     (UINT64_C(1) << 32)
#define SHOEBILL_PLATFORM_CAP_PRIORITY         (UINT64_C(1) << 33)
#define SHOEBILL_PLATFORM_CAP_SYMLINK          (UINT64_C(1) << 34)
#define SHOEBILL_PLATFORM_CAP_HARDLINK         (UINT64_C(1) << 35)
#define SHOEBILL_PLATFORM_CAP_FILE_LOCK        (UINT64_C(1) << 36)
#define SHOEBILL_PLATFORM_CAP_ATOMIC_RENAME    (UINT64_C(1) << 37)
#define SHOEBILL_PLATFORM_CAP_MONOTONIC_CLOCK  (UINT64_C(1) << 38)
#define SHOEBILL_PLATFORM_CAP_HIGH_RES_TIMER    (UINT64_C(1) << 39)
#define SHOEBILL_PLATFORM_CAP_SECURE_RANDOM    (UINT64_C(1) << 40)
#define SHOEBILL_PLATFORM_CAP_SYSTEM_INFO      (UINT64_C(1) << 41)
#define SHOEBILL_PLATFORM_CAP_PROCESS_INFO     (UINT64_C(1) << 42)
#define SHOEBILL_PLATFORM_CAP_MEMORY_INFO      (UINT64_C(1) << 43)
#define SHOEBILL_PLATFORM_CAP_STORAGE_INFO     (UINT64_C(1) << 44)
#define SHOEBILL_PLATFORM_CAP_NETWORK_INFO     (UINT64_C(1) << 45)
#define SHOEBILL_PLATFORM_CAP_ENVIRONMENT      (UINT64_C(1) << 46)
#define SHOEBILL_PLATFORM_CAP_USER_INFO        (UINT64_C(1) << 47)
#define SHOEBILL_PLATFORM_CAP_ACCESSIBILITY    (UINT64_C(1) << 48)
#define SHOEBILL_PLATFORM_CAP_SANDBOX          (UINT64_C(1) << 49)
#define SHOEBILL_PLATFORM_CAP_CODE_SIGNING     (UINT64_C(1) << 50)
#define SHOEBILL_PLATFORM_CAP_VIRTUALIZATION   (UINT64_C(1) << 51)
#define SHOEBILL_PLATFORM_CAP_CRASH_REPORT     (UINT64_C(1) << 52)
#define SHOEBILL_PLATFORM_CAP_PROCESS_GROUP    (UINT64_C(1) << 53)
#define SHOEBILL_PLATFORM_CAP_AUTOSTART        (UINT64_C(1) << 54)
#define SHOEBILL_PLATFORM_CAP_FILE_ASSOCIATION (UINT64_C(1) << 55)

/* ============================================================
 * CPU features
 * ============================================================ */

#define SHOEBILL_CPU_FEATURE_SSE       (UINT64_C(1) << 0)
#define SHOEBILL_CPU_FEATURE_SSE2      (UINT64_C(1) << 1)
#define SHOEBILL_CPU_FEATURE_SSE3      (UINT64_C(1) << 2)
#define SHOEBILL_CPU_FEATURE_SSSE3     (UINT64_C(1) << 3)
#define SHOEBILL_CPU_FEATURE_SSE41     (UINT64_C(1) << 4)
#define SHOEBILL_CPU_FEATURE_SSE42     (UINT64_C(1) << 5)
#define SHOEBILL_CPU_FEATURE_AVX       (UINT64_C(1) << 6)
#define SHOEBILL_CPU_FEATURE_AVX2      (UINT64_C(1) << 7)
#define SHOEBILL_CPU_FEATURE_AVX512F   (UINT64_C(1) << 8)
#define SHOEBILL_CPU_FEATURE_FMA       (UINT64_C(1) << 9)
#define SHOEBILL_CPU_FEATURE_AES       (UINT64_C(1) << 10)
#define SHOEBILL_CPU_FEATURE_SHA       (UINT64_C(1) << 11)
#define SHOEBILL_CPU_FEATURE_BMI1      (UINT64_C(1) << 12)
#define SHOEBILL_CPU_FEATURE_BMI2      (UINT64_C(1) << 13)
#define SHOEBILL_CPU_FEATURE_POPCNT    (UINT64_C(1) << 14)
#define SHOEBILL_CPU_FEATURE_NEON      (UINT64_C(1) << 15)
#define SHOEBILL_CPU_FEATURE_SVE       (UINT64_C(1) << 16)
#define SHOEBILL_CPU_FEATURE_SVE2      (UINT64_C(1) << 17)
#define SHOEBILL_CPU_FEATURE_CRC32     (UINT64_C(1) << 18)
#define SHOEBILL_CPU_FEATURE_ATOMICS   (UINT64_C(1) << 19)
#define SHOEBILL_CPU_FEATURE_RDRAND    (UINT64_C(1) << 20)
#define SHOEBILL_CPU_FEATURE_RDSEED    (UINT64_C(1) << 21)

/* ============================================================
 * Standard directory identifiers
 *
 * Canonical platform identifiers.
 * OS-specific backends must translate their local identifiers.
 * ============================================================ */

enum {
    SHOEBILL_DIRECTORY_HOME = 0,
    SHOEBILL_DIRECTORY_CONFIG = 1,
    SHOEBILL_DIRECTORY_DATA = 2,
    SHOEBILL_DIRECTORY_CACHE = 3,
    SHOEBILL_DIRECTORY_STATE = 4,
    SHOEBILL_DIRECTORY_RUNTIME = 5,
    SHOEBILL_DIRECTORY_DESKTOP = 6,
    SHOEBILL_DIRECTORY_DOCUMENTS = 7,
    SHOEBILL_DIRECTORY_DOWNLOADS = 8,
    SHOEBILL_DIRECTORY_MUSIC = 9,
    SHOEBILL_DIRECTORY_PICTURES = 10,
    SHOEBILL_DIRECTORY_VIDEOS = 11,
    SHOEBILL_DIRECTORY_PUBLIC = 12,
    SHOEBILL_DIRECTORY_TEMPLATES = 13,
    SHOEBILL_DIRECTORY_TEMPORARY = 14,
    SHOEBILL_DIRECTORY_APPLICATIONS = 15,
    SHOEBILL_DIRECTORY_ICONS = 16,
    SHOEBILL_DIRECTORY_LOGS = 17,
    SHOEBILL_DIRECTORY_EXTENSIONS = 18,
    SHOEBILL_DIRECTORY_AUTOSTART = 19,
    SHOEBILL_DIRECTORY_RESOURCES = 20,
    SHOEBILL_DIRECTORY_EXECUTABLE = 21,
    SHOEBILL_DIRECTORY_WORKING = 22,
    SHOEBILL_DIRECTORY_RECOVERY = 23,
    SHOEBILL_DIRECTORY_BACKUP = 24,
    SHOEBILL_DIRECTORY_FONTS = 25,
    SHOEBILL_DIRECTORY_TRASH = 26
};

/* ============================================================
 * File types
 * ============================================================ */

enum {
    SHOEBILL_FILE_UNKNOWN = 0,
    SHOEBILL_FILE_REGULAR = 1,
    SHOEBILL_FILE_DIRECTORY = 2,
    SHOEBILL_FILE_SYMLINK = 3,
    SHOEBILL_FILE_SOCKET = 4,
    SHOEBILL_FILE_FIFO = 5,
    SHOEBILL_FILE_CHARACTER_DEVICE = 6,
    SHOEBILL_FILE_BLOCK_DEVICE = 7
};

/* ============================================================
 * File permissions
 * ============================================================ */

#define SHOEBILL_PERMISSION_OWNER_READ     UINT32_C(0400)
#define SHOEBILL_PERMISSION_OWNER_WRITE    UINT32_C(0200)
#define SHOEBILL_PERMISSION_OWNER_EXECUTE  UINT32_C(0100)

#define SHOEBILL_PERMISSION_GROUP_READ     UINT32_C(0040)
#define SHOEBILL_PERMISSION_GROUP_WRITE    UINT32_C(0020)
#define SHOEBILL_PERMISSION_GROUP_EXECUTE  UINT32_C(0010)

#define SHOEBILL_PERMISSION_OTHER_READ     UINT32_C(0004)
#define SHOEBILL_PERMISSION_OTHER_WRITE    UINT32_C(0002)
#define SHOEBILL_PERMISSION_OTHER_EXECUTE  UINT32_C(0001)

#define SHOEBILL_PERMISSION_PRIVATE_FILE   UINT32_C(0600)
#define SHOEBILL_PERMISSION_PRIVATE_DIR    UINT32_C(0700)
#define SHOEBILL_PERMISSION_DEFAULT_FILE   UINT32_C(0644)
#define SHOEBILL_PERMISSION_DEFAULT_DIR    UINT32_C(0755)

/* ============================================================
 * File open flags
 * ============================================================ */

#define SHOEBILL_OPEN_READ          (UINT32_C(1) << 0)
#define SHOEBILL_OPEN_WRITE         (UINT32_C(1) << 1)
#define SHOEBILL_OPEN_CREATE        (UINT32_C(1) << 2)
#define SHOEBILL_OPEN_TRUNCATE      (UINT32_C(1) << 3)
#define SHOEBILL_OPEN_APPEND        (UINT32_C(1) << 4)
#define SHOEBILL_OPEN_EXCLUSIVE     (UINT32_C(1) << 5)
#define SHOEBILL_OPEN_NONBLOCKING   (UINT32_C(1) << 6)
#define SHOEBILL_OPEN_SYNCHRONOUS   (UINT32_C(1) << 7)
#define SHOEBILL_OPEN_NOFOLLOW      (UINT32_C(1) << 8)
#define SHOEBILL_OPEN_CLOEXEC       (UINT32_C(1) << 9)
#define SHOEBILL_OPEN_DIRECTORY     (UINT32_C(1) << 10)

/* ============================================================
 * Seek origins
 * ============================================================ */

enum {
    SHOEBILL_PLATFORM_SEEK_START = 0,
    SHOEBILL_PLATFORM_SEEK_CURRENT = 1,
    SHOEBILL_PLATFORM_SEEK_END = 2
};

/* ============================================================
 * Memory protection
 * ============================================================ */

#define SHOEBILL_MEMORY_NONE       UINT32_C(0)
#define SHOEBILL_MEMORY_READ       UINT32_C(1)
#define SHOEBILL_MEMORY_WRITE      UINT32_C(2)
#define SHOEBILL_MEMORY_EXECUTE    UINT32_C(4)

#define SHOEBILL_MEMORY_PRIVATE    UINT32_C(1)
#define SHOEBILL_MEMORY_SHARED     UINT32_C(2)
#define SHOEBILL_MEMORY_ANONYMOUS  UINT32_C(4)

/* ============================================================
 * Process states
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_CREATED = 0,
    SHOEBILL_PROCESS_RUNNING = 1,
    SHOEBILL_PROCESS_EXITED = 2,
    SHOEBILL_PROCESS_SIGNALED = 3,
    SHOEBILL_PROCESS_FAILED = 4,
    SHOEBILL_PROCESS_STOPPED = 5,
    SHOEBILL_PROCESS_UNKNOWN = 6
};

/* ============================================================
 * Process flags
 * ============================================================ */

#define SHOEBILL_PROCESS_CAPTURE_STDOUT  UINT32_C(1)
#define SHOEBILL_PROCESS_CAPTURE_STDERR  UINT32_C(2)
#define SHOEBILL_PROCESS_REDIRECT_STDIN  UINT32_C(4)
#define SHOEBILL_PROCESS_MERGE_STDERR    UINT32_C(8)
#define SHOEBILL_PROCESS_NEW_GROUP       UINT32_C(16)
#define SHOEBILL_PROCESS_NO_WINDOW       UINT32_C(32)
#define SHOEBILL_PROCESS_DETACHED        UINT32_C(64)
#define SHOEBILL_PROCESS_CLEAR_ENV       UINT32_C(128)

/* ============================================================
 * Process streams
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_STDIN = 0,
    SHOEBILL_PROCESS_STDOUT = 1,
    SHOEBILL_PROCESS_STDERR = 2
};

/* ============================================================
 * Portable signals
 *
 * These values are not native POSIX signal numbers.
 * ============================================================ */

enum {
    SHOEBILL_SIGNAL_INTERRUPT = 1,
    SHOEBILL_SIGNAL_TERMINATE = 2,
    SHOEBILL_SIGNAL_KILL = 3,
    SHOEBILL_SIGNAL_STOP = 4,
    SHOEBILL_SIGNAL_CONTINUE = 5,
    SHOEBILL_SIGNAL_HANGUP = 6,
    SHOEBILL_SIGNAL_QUIT = 7,
    SHOEBILL_SIGNAL_USER1 = 8,
    SHOEBILL_SIGNAL_USER2 = 9
};

/* ============================================================
 * Scheduling priorities
 * ============================================================ */

enum {
    SHOEBILL_PRIORITY_IDLE = 0,
    SHOEBILL_PRIORITY_LOW = 1,
    SHOEBILL_PRIORITY_BELOW_NORMAL = 2,
    SHOEBILL_PRIORITY_NORMAL = 3,
    SHOEBILL_PRIORITY_ABOVE_NORMAL = 4,
    SHOEBILL_PRIORITY_HIGH = 5,
    SHOEBILL_PRIORITY_REALTIME = 6
};

/* ============================================================
 * Display server
 * ============================================================ */

enum {
    SHOEBILL_DISPLAY_UNKNOWN = 0,
    SHOEBILL_DISPLAY_X11 = 1,
    SHOEBILL_DISPLAY_WAYLAND = 2,
    SHOEBILL_DISPLAY_HEADLESS = 3,
    SHOEBILL_DISPLAY_QUARTZ = 4,
    SHOEBILL_DISPLAY_WIN32 = 5
};

/* ============================================================
 * Appearance
 * ============================================================ */

enum {
    SHOEBILL_APPEARANCE_UNKNOWN = 0,
    SHOEBILL_APPEARANCE_LIGHT = 1,
    SHOEBILL_APPEARANCE_DARK = 2,
    SHOEBILL_APPEARANCE_SYSTEM = 3
};

/* ============================================================
 * Power sources
 * ============================================================ */

enum {
    SHOEBILL_POWER_UNKNOWN = 0,
    SHOEBILL_POWER_AC = 1,
    SHOEBILL_POWER_BATTERY = 2,
    SHOEBILL_POWER_UPS = 3
};

/* ============================================================
 * Notification urgency
 * ============================================================ */

enum {
    SHOEBILL_NOTIFICATION_LOW = 0,
    SHOEBILL_NOTIFICATION_NORMAL = 1,
    SHOEBILL_NOTIFICATION_CRITICAL = 2
};

/* ============================================================
 * Clock identifiers
 * ============================================================ */

enum {
    SHOEBILL_CLOCK_MONOTONIC = 1,
    SHOEBILL_CLOCK_REALTIME = 2,
    SHOEBILL_CLOCK_PROCESS = 3,
    SHOEBILL_CLOCK_THREAD = 4,
    SHOEBILL_CLOCK_MONOTONIC_RAW = 5,
    SHOEBILL_CLOCK_BOOTTIME = 6
};

/* ============================================================
 * Watcher events
 * ============================================================ */

enum {
    SHOEBILL_WATCH_NONE = 0,
    SHOEBILL_WATCH_CREATED = 1,
    SHOEBILL_WATCH_MODIFIED = 2,
    SHOEBILL_WATCH_DELETED = 3,
    SHOEBILL_WATCH_RENAMED = 4,
    SHOEBILL_WATCH_ATTRIBUTES = 5,
    SHOEBILL_WATCH_REPLACED = 6,
    SHOEBILL_WATCH_OVERFLOW = 7,
    SHOEBILL_WATCH_ERROR = 8,
    SHOEBILL_WATCH_ROOT_LOST = 9,
    SHOEBILL_WATCH_ROOT_RESTORED = 10,
    SHOEBILL_WATCH_RESCAN = 11,
    SHOEBILL_WATCH_MOUNTED = 12,
    SHOEBILL_WATCH_UNMOUNTED = 13
};

#define SHOEBILL_WATCH_MASK_CREATED     UINT32_C(1)
#define SHOEBILL_WATCH_MASK_MODIFIED    UINT32_C(2)
#define SHOEBILL_WATCH_MASK_DELETED     UINT32_C(4)
#define SHOEBILL_WATCH_MASK_RENAMED     UINT32_C(8)
#define SHOEBILL_WATCH_MASK_ATTRIBUTES  UINT32_C(16)
#define SHOEBILL_WATCH_MASK_REPLACED    UINT32_C(32)
#define SHOEBILL_WATCH_MASK_ROOT        UINT32_C(64)
#define SHOEBILL_WATCH_MASK_MOUNT       UINT32_C(128)
#define SHOEBILL_WATCH_MASK_ALL         UINT32_C(255)

#define SHOEBILL_WATCH_RECURSIVE        UINT32_C(1)
#define SHOEBILL_WATCH_INCLUDE_HIDDEN   UINT32_C(2)
#define SHOEBILL_WATCH_INCLUDE_DIRS     UINT32_C(4)
#define SHOEBILL_WATCH_IGNORE_GIT       UINT32_C(8)
#define SHOEBILL_WATCH_IGNORE_BUILD     UINT32_C(16)
#define SHOEBILL_WATCH_IGNORE_TEMP      UINT32_C(32)
#define SHOEBILL_WATCH_IGNORE_OWN       UINT32_C(64)
#define SHOEBILL_WATCH_NO_DEFER         UINT32_C(128)

/* ============================================================
 * System information
 * ============================================================ */

typedef struct ShoebillSystemInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t operating_system;
    int32_t architecture;
    int32_t native_architecture;
    int32_t endianness;

    uint32_t pointer_bits;

    uint32_t version_major;
    uint32_t version_minor;
    uint32_t version_patch;

    uint64_t capabilities;

    uint64_t page_size;
    uint64_t allocation_granularity;

    int64_t uptime_ns;

    ShoebillBool virtualized;
    ShoebillBool translated;
    ShoebillBool sandboxed;
    ShoebillBool privileged;
    ShoebillBool containerized;

    uint8_t reserved[3];

    char system_name[128];
    char system_version[128];
    char kernel_name[128];
    char kernel_version[256];
    char architecture_name[64];
    char hostname[256];
    char distribution[128];
    char distribution_version[128];

    uint64_t reserved_fields[8];

} ShoebillSystemInformation;

/* ============================================================
 * CPU information
 * ============================================================ */

typedef struct ShoebillCpuInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t architecture;

    uint32_t logical_processors;
    uint32_t physical_cores;
    uint32_t physical_packages;

    uint32_t performance_cores;
    uint32_t efficiency_cores;

    uint32_t cache_line_size;

    uint64_t frequency_hz;
    uint64_t maximum_frequency_hz;

    uint64_t l1_instruction_bytes;
    uint64_t l1_data_bytes;
    uint64_t l2_cache_bytes;
    uint64_t l3_cache_bytes;

    uint64_t features;

    char vendor[64];
    char model[256];

    uint64_t reserved[8];

} ShoebillCpuInformation;

/* ============================================================
 * CPU usage
 *
 * Cumulative nanoseconds, not instantaneous percentages.
 * ============================================================ */

typedef struct ShoebillCpuUsage {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t user_ns;
    uint64_t system_ns;
    uint64_t idle_ns;
    uint64_t nice_ns;
    uint64_t interrupt_ns;
    uint64_t io_wait_ns;
    uint64_t other_ns;

    int64_t timestamp_ns;

} ShoebillCpuUsage;

/* ============================================================
 * Memory information
 * ============================================================ */

typedef struct ShoebillMemoryInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t physical_total;
    uint64_t physical_available;
    uint64_t physical_free;
    uint64_t physical_used;

    uint64_t cached;
    uint64_t buffered;
    uint64_t shared;
    uint64_t wired;

    uint64_t swap_total;
    uint64_t swap_free;
    uint64_t swap_used;

    uint64_t virtual_total;
    uint64_t virtual_available;

    uint64_t page_size;

    uint64_t valid_fields;

    uint64_t reserved[8];

} ShoebillMemoryInformation;

/* ============================================================
 * Process memory information
 * ============================================================ */

typedef struct ShoebillProcessMemory {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t resident_bytes;
    uint64_t virtual_bytes;
    uint64_t peak_resident_bytes;
    uint64_t private_bytes;
    uint64_t shared_bytes;
    uint64_t committed_bytes;

    uint64_t minor_page_faults;
    uint64_t major_page_faults;

    uint64_t valid_fields;

} ShoebillProcessMemory;

/* ============================================================
 * Storage information
 * ============================================================ */

typedef struct ShoebillStorageInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;

    uint64_t total_inodes;
    uint64_t free_inodes;

    uint64_t block_size;
    uint64_t maximum_filename_length;

    ShoebillBool read_only;
    ShoebillBool removable;
    ShoebillBool network;
    ShoebillBool case_sensitive;

    uint8_t reserved[4];

    char filesystem[64];
    char device[SHOEBILL_PLATFORM_MAX_PATH];
    char mount_point[SHOEBILL_PLATFORM_MAX_PATH];

} ShoebillStorageInformation;

/* ============================================================
 * User information
 * ============================================================ */

typedef struct ShoebillUserInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t user_id;
    uint64_t group_id;
    uint64_t effective_user_id;
    uint64_t effective_group_id;

    ShoebillBool administrator;
    ShoebillBool elevated;

    uint8_t reserved[6];

    char username[SHOEBILL_PLATFORM_MAX_USERNAME];
    char real_name[256];
    char group_name[256];

    char home[SHOEBILL_PLATFORM_MAX_PATH];
    char shell[SHOEBILL_PLATFORM_MAX_PATH];

} ShoebillUserInformation;

/* ============================================================
 * Power information
 * ============================================================ */

typedef struct ShoebillPowerInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t source;
    int32_t battery_percentage;

    int64_t remaining_seconds;
    int64_t charging_seconds;

    ShoebillBool battery_present;
    ShoebillBool charging;
    ShoebillBool fully_charged;
    ShoebillBool low_power_mode;

    uint8_t reserved[4];

} ShoebillPowerInformation;

/* ============================================================
 * Desktop information
 * ============================================================ */

typedef struct ShoebillDesktopInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t display_server;
    int32_t appearance;

    uint32_t display_count;

    float scale;
    float dpi;

    ShoebillBool graphical;
    ShoebillBool remote;
    ShoebillBool clipboard_available;
    ShoebillBool notifications_available;
    ShoebillBool accessibility_enabled;
    ShoebillBool high_contrast;
    ShoebillBool reduced_motion;

    uint8_t reserved;

    char desktop_name[128];
    char session_name[128];
    char window_manager[128];
    char locale[128];
    char language[64];

} ShoebillDesktopInformation;

/* ============================================================
 * File metadata
 * ============================================================ */

typedef struct ShoebillFileInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t type;
    uint32_t permissions;

    uint64_t size;
    uint64_t allocated_size;

    uint64_t device;
    uint64_t inode;
    uint64_t link_count;

    uint64_t user_id;
    uint64_t group_id;

    int64_t created_ns;
    int64_t modified_ns;
    int64_t accessed_ns;
    int64_t changed_ns;

    uint64_t valid_fields;

    ShoebillBool readable;
    ShoebillBool writable;
    ShoebillBool executable;
    ShoebillBool hidden;
    ShoebillBool symbolic_link;

    uint8_t reserved[3];

} ShoebillFileInformation;

/* ============================================================
 * Directory entry
 * ============================================================ */

typedef struct ShoebillDirectoryEntry {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t type;
    uint32_t name_length;

    uint64_t inode;
    uint64_t size;

    int64_t modified_ns;

    char name[SHOEBILL_PLATFORM_MAX_FILENAME + 1];

} ShoebillDirectoryEntry;

/* ============================================================
 * Environment variable
 * ============================================================ */

typedef struct ShoebillEnvironmentEntry {
    ShoebillStringView name;
    ShoebillStringView value;
} ShoebillEnvironmentEntry;

/* ============================================================
 * Process options
 * ============================================================ */

typedef struct ShoebillProcessOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView executable;
    ShoebillStringView working_directory;

    const ShoebillStringView *arguments;
    uint32_t argument_count;

    const ShoebillEnvironmentEntry *environment;
    uint32_t environment_count;

    uint32_t flags;
    int32_t priority;

    int64_t timeout_ms;

    uint64_t maximum_stdout_bytes;
    uint64_t maximum_stderr_bytes;

    uint64_t reserved[8];

} ShoebillProcessOptions;

/* ============================================================
 * Process information
 * ============================================================ */

typedef struct ShoebillProcessInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;

    int64_t process_id;
    int64_t parent_process_id;
    int64_t process_group_id;

    int32_t state;
    int32_t exit_code;
    int32_t native_signal;
    int32_t priority;

    uint32_t thread_count;
    uint32_t reserved;

    int64_t started_ns;
    int64_t exited_ns;

    uint64_t user_cpu_ns;
    uint64_t system_cpu_ns;

    uint64_t resident_bytes;
    uint64_t virtual_bytes;

    uint64_t bytes_read;
    uint64_t bytes_written;

    char executable[SHOEBILL_PLATFORM_MAX_PATH];

} ShoebillProcessInformation;

/* ============================================================
 * Process result
 * ============================================================ */

typedef struct ShoebillProcessResult {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    int32_t exit_code;
    int32_t native_signal;
    int32_t native_error;

    int64_t duration_ns;

    uint64_t stdout_bytes;
    uint64_t stderr_bytes;

    ShoebillBool exited;
    ShoebillBool signaled;
    ShoebillBool timed_out;
    ShoebillBool cancelled;
    ShoebillBool stdout_truncated;
    ShoebillBool stderr_truncated;

    uint8_t reserved[2];

} ShoebillProcessResult;

/* ============================================================
 * Thread entry point
 * ============================================================ */

typedef int32_t (SHOEBILL_CALL *ShoebillThreadEntry)(
    void *userdata
);

/* ============================================================
 * Thread options
 * ============================================================ */

typedef struct ShoebillThreadOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillThreadEntry entry;
    void *userdata;

    ShoebillStringView name;

    uint64_t stack_size;

    int32_t priority;

    ShoebillBool detached;

    uint8_t reserved[3];

    uint64_t reserved_fields[4];

} ShoebillThreadOptions;

/* ============================================================
 * Thread information
 * ============================================================ */

typedef struct ShoebillThreadInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;
    int64_t thread_id;

    int32_t priority;
    int32_t exit_code;

    uint64_t user_cpu_ns;
    uint64_t system_cpu_ns;
    uint64_t stack_size;

    ShoebillBool running;
    ShoebillBool detached;
    ShoebillBool joinable;

    uint8_t reserved[5];

    char name[128];

} ShoebillThreadInformation;

/* ============================================================
 * Memory mapping
 * ============================================================ */

typedef struct ShoebillMemoryMapping {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;

    void *address;

    uint64_t length;
    uint64_t offset;

    uint32_t protection;
    uint32_t flags;

    uint64_t reserved[4];

} ShoebillMemoryMapping;

/* ============================================================
 * Watcher configuration
 * ============================================================ */

typedef struct ShoebillWatcherOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView path;

    uint32_t flags;
    uint32_t event_mask;

    uint32_t latency_ms;
    uint32_t reserved;

} ShoebillWatcherOptions;

/* ============================================================
 * Watcher event
 *
 * Canonical event structure. Native backends translate into
 * this structure rather than casting incompatible layouts.
 * ============================================================ */

typedef struct ShoebillPlatformWatchEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t watcher;

    int32_t type;
    int32_t file_type;
    int32_t native_error;
    uint32_t flags;

    uint64_t sequence;

    int64_t timestamp_ns;

    uint64_t size;
    uint64_t device;
    uint64_t inode;

    char path[SHOEBILL_PLATFORM_MAX_PATH];
    char old_path[SHOEBILL_PLATFORM_MAX_PATH];

} ShoebillPlatformWatchEvent;

/* ============================================================
 * Notification options
 * ============================================================ */

typedef struct ShoebillNotificationOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView title;
    ShoebillStringView message;
    ShoebillStringView icon;

    int32_t urgency;
    int32_t timeout_ms;

    uint64_t reserved[4];

} ShoebillNotificationOptions;

/* ============================================================
 * Platform error information
 * ============================================================ */

typedef struct ShoebillPlatformError {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    int32_t native_error;

    int64_t timestamp_ns;

    char subsystem[64];
    char operation[128];
    char message[1024];

} ShoebillPlatformError;

/* ============================================================
 * Platform statistics
 * ============================================================ */

typedef struct ShoebillPlatformStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t files_opened;
    uint64_t files_closed;
    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t directories_created;
    uint64_t directories_removed;

    uint64_t processes_started;
    uint64_t processes_exited;
    uint64_t processes_failed;

    uint64_t threads_created;
    uint64_t threads_joined;

    uint64_t libraries_loaded;
    uint64_t libraries_unloaded;

    uint64_t mappings_created;
    uint64_t mappings_destroyed;
    uint64_t mapped_bytes;

    uint64_t watchers_created;
    uint64_t watchers_removed;
    uint64_t watcher_events;
    uint64_t watcher_overflows;

    uint64_t notifications_sent;
    uint64_t clipboard_operations;

    uint64_t errors;

    int64_t initialized_ns;

    uint64_t reserved[16];

} ShoebillPlatformStatistics;

/* ============================================================
 * Existing native clock ABI
 * ============================================================ */

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_monotonic_ns(void);

/* ============================================================
 * Platform API
 *
 * All handles are opaque and owned by the backend.
 *
 * Unsupported optional operations must be NULL.
 * Capabilities must reflect actual runtime availability.
 * ============================================================ */

typedef struct ShoebillPlatformApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    /* Lifecycle */

    int32_t (SHOEBILL_CALL *initialize)(
        void *context
    );

    int32_t (SHOEBILL_CALL *shutdown)(
        void *context
    );

    bool (SHOEBILL_CALL *initialized)(
        void *context
    );

    uint64_t (SHOEBILL_CALL *capabilities)(
        void *context
    );

    /* System information */

    int32_t (SHOEBILL_CALL *system_information)(
        void *context,
        ShoebillSystemInformation *output
    );

    int32_t (SHOEBILL_CALL *cpu_information)(
        void *context,
        ShoebillCpuInformation *output
    );

    int32_t (SHOEBILL_CALL *cpu_usage)(
        void *context,
        ShoebillCpuUsage *output
    );

    int32_t (SHOEBILL_CALL *memory_information)(
        void *context,
        ShoebillMemoryInformation *output
    );

    int32_t (SHOEBILL_CALL *storage_information)(
        void *context,
        ShoebillStringView path,
        ShoebillStorageInformation *output
    );

    int32_t (SHOEBILL_CALL *user_information)(
        void *context,
        ShoebillUserInformation *output
    );

    int32_t (SHOEBILL_CALL *power_information)(
        void *context,
        ShoebillPowerInformation *output
    );

    int32_t (SHOEBILL_CALL *desktop_information)(
        void *context,
        ShoebillDesktopInformation *output
    );

    /* Directories */

    int32_t (SHOEBILL_CALL *directory)(
        void *context,
        int32_t kind,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *working_directory)(
        void *context,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *set_working_directory)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *executable_path)(
        void *context,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *find_executable)(
        void *context,
        ShoebillStringView name,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    /* Environment */

    int32_t (SHOEBILL_CALL *environment_get)(
        void *context,
        ShoebillStringView name,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *environment_set)(
        void *context,
        ShoebillStringView name,
        ShoebillStringView value,
        bool overwrite
    );

    int32_t (SHOEBILL_CALL *environment_remove)(
        void *context,
        ShoebillStringView name
    );

    bool (SHOEBILL_CALL *environment_exists)(
        void *context,
        ShoebillStringView name
    );

    /* Filesystem */

    int32_t (SHOEBILL_CALL *file_information)(
        void *context,
        ShoebillStringView path,
        bool follow_symlinks,
        ShoebillFileInformation *output
    );

    int32_t (SHOEBILL_CALL *file_open)(
        void *context,
        ShoebillStringView path,
        uint32_t flags,
        uint32_t permissions,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *file_close)(
        void *context,
        uint64_t file
    );

    int64_t (SHOEBILL_CALL *file_read)(
        void *context,
        uint64_t file,
        uint8_t *output,
        uint64_t length
    );

    int64_t (SHOEBILL_CALL *file_write)(
        void *context,
        uint64_t file,
        const uint8_t *data,
        uint64_t length
    );

    int64_t (SHOEBILL_CALL *file_read_at)(
        void *context,
        uint64_t file,
        uint64_t offset,
        uint8_t *output,
        uint64_t length
    );

    int64_t (SHOEBILL_CALL *file_write_at)(
        void *context,
        uint64_t file,
        uint64_t offset,
        const uint8_t *data,
        uint64_t length
    );

    int64_t (SHOEBILL_CALL *file_seek)(
        void *context,
        uint64_t file,
        int64_t offset,
        int32_t origin
    );

    int32_t (SHOEBILL_CALL *file_flush)(
        void *context,
        uint64_t file
    );

    int32_t (SHOEBILL_CALL *file_truncate)(
        void *context,
        uint64_t file,
        uint64_t length
    );

    int32_t (SHOEBILL_CALL *file_remove)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *file_rename)(
        void *context,
        ShoebillStringView source,
        ShoebillStringView destination,
        bool overwrite
    );

    int32_t (SHOEBILL_CALL *file_copy)(
        void *context,
        ShoebillStringView source,
        ShoebillStringView destination,
        bool overwrite
    );

    int32_t (SHOEBILL_CALL *file_atomic_write)(
        void *context,
        ShoebillStringView path,
        const uint8_t *data,
        uint64_t length,
        uint32_t permissions
    );

    int32_t (SHOEBILL_CALL *file_set_permissions)(
        void *context,
        ShoebillStringView path,
        uint32_t permissions
    );

    int32_t (SHOEBILL_CALL *file_lock)(
        void *context,
        uint64_t file,
        bool exclusive,
        bool blocking
    );

    int32_t (SHOEBILL_CALL *file_unlock)(
        void *context,
        uint64_t file
    );

    /* Directory iteration */

    int32_t (SHOEBILL_CALL *directory_create)(
        void *context,
        ShoebillStringView path,
        uint32_t permissions,
        bool recursive
    );

    int32_t (SHOEBILL_CALL *directory_remove)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *directory_open)(
        void *context,
        ShoebillStringView path,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *directory_next)(
        void *context,
        uint64_t directory,
        ShoebillDirectoryEntry *output
    );

    int32_t (SHOEBILL_CALL *directory_close)(
        void *context,
        uint64_t directory
    );

    /* Links and canonical paths */

    int32_t (SHOEBILL_CALL *symbolic_link_create)(
        void *context,
        ShoebillStringView target,
        ShoebillStringView link
    );

    int32_t (SHOEBILL_CALL *hard_link_create)(
        void *context,
        ShoebillStringView target,
        ShoebillStringView link
    );

    int32_t (SHOEBILL_CALL *symbolic_link_read)(
        void *context,
        ShoebillStringView path,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *canonical_path)(
        void *context,
        ShoebillStringView path,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    /* Process management */

    int32_t (SHOEBILL_CALL *process_spawn)(
        void *context,
        const ShoebillProcessOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *process_poll)(
        void *context,
        uint64_t process,
        ShoebillProcessResult *output
    );

    int32_t (SHOEBILL_CALL *process_wait)(
        void *context,
        uint64_t process,
        int64_t timeout_ms,
        ShoebillProcessResult *output
    );

    int32_t (SHOEBILL_CALL *process_signal)(
        void *context,
        uint64_t process,
        int32_t signal
    );

    int32_t (SHOEBILL_CALL *process_terminate)(
        void *context,
        uint64_t process
    );

    int32_t (SHOEBILL_CALL *process_destroy)(
        void *context,
        uint64_t process
    );

    int64_t (SHOEBILL_CALL *process_read)(
        void *context,
        uint64_t process,
        int32_t stream,
        uint8_t *output,
        uint64_t capacity
    );

    int64_t (SHOEBILL_CALL *process_write)(
        void *context,
        uint64_t process,
        const uint8_t *data,
        uint64_t length
    );

    int32_t (SHOEBILL_CALL *process_close_stdin)(
        void *context,
        uint64_t process
    );

    int32_t (SHOEBILL_CALL *process_information)(
        void *context,
        uint64_t process,
        ShoebillProcessInformation *output
    );

    int32_t (SHOEBILL_CALL *process_memory)(
        void *context,
        int64_t process_id,
        ShoebillProcessMemory *output
    );

    int64_t (SHOEBILL_CALL *current_process_id)(
        void *context
    );

    int64_t (SHOEBILL_CALL *parent_process_id)(
        void *context
    );

    /* Thread management */

    int32_t (SHOEBILL_CALL *thread_create)(
        void *context,
        const ShoebillThreadOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *thread_join)(
        void *context,
        uint64_t thread,
        int32_t *exit_code
    );

    int32_t (SHOEBILL_CALL *thread_detach)(
        void *context,
        uint64_t thread
    );

    int32_t (SHOEBILL_CALL *thread_information)(
        void *context,
        uint64_t thread,
        ShoebillThreadInformation *output
    );

    int32_t (SHOEBILL_CALL *thread_set_priority)(
        void *context,
        uint64_t thread,
        int32_t priority
    );

    int32_t (SHOEBILL_CALL *thread_set_name)(
        void *context,
        uint64_t thread,
        ShoebillStringView name
    );

    int64_t (SHOEBILL_CALL *current_thread_id)(
        void *context
    );

    void (SHOEBILL_CALL *thread_yield)(
        void *context
    );

    /* Mutex */

    int32_t (SHOEBILL_CALL *mutex_create)(
        void *context,
        bool recursive,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *mutex_destroy)(
        void *context,
        uint64_t mutex
    );

    int32_t (SHOEBILL_CALL *mutex_lock)(
        void *context,
        uint64_t mutex
    );

    int32_t (SHOEBILL_CALL *mutex_try_lock)(
        void *context,
        uint64_t mutex
    );

    int32_t (SHOEBILL_CALL *mutex_unlock)(
        void *context,
        uint64_t mutex
    );

    /* Semaphore */

    int32_t (SHOEBILL_CALL *semaphore_create)(
        void *context,
        uint32_t initial_value,
        uint32_t maximum_value,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *semaphore_destroy)(
        void *context,
        uint64_t semaphore
    );

    int32_t (SHOEBILL_CALL *semaphore_wait)(
        void *context,
        uint64_t semaphore,
        int64_t timeout_ms
    );

    int32_t (SHOEBILL_CALL *semaphore_post)(
        void *context,
        uint64_t semaphore,
        uint32_t count
    );

    /* Condition variables */

    int32_t (SHOEBILL_CALL *condition_create)(
        void *context,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *condition_destroy)(
        void *context,
        uint64_t condition
    );

    int32_t (SHOEBILL_CALL *condition_wait)(
        void *context,
        uint64_t condition,
        uint64_t mutex,
        int64_t timeout_ms
    );

    int32_t (SHOEBILL_CALL *condition_signal)(
        void *context,
        uint64_t condition
    );

    int32_t (SHOEBILL_CALL *condition_broadcast)(
        void *context,
        uint64_t condition
    );

    /* Virtual memory */

    int32_t (SHOEBILL_CALL *memory_map)(
        void *context,
        uint64_t file,
        uint64_t offset,
        uint64_t length,
        uint32_t protection,
        uint32_t flags,
        ShoebillMemoryMapping *output
    );

    int32_t (SHOEBILL_CALL *memory_unmap)(
        void *context,
        uint64_t mapping
    );

    int32_t (SHOEBILL_CALL *memory_protect)(
        void *context,
        uint64_t mapping,
        uint32_t protection
    );

    int32_t (SHOEBILL_CALL *memory_sync)(
        void *context,
        uint64_t mapping,
        bool synchronous
    );

    /* Dynamic libraries */

    int32_t (SHOEBILL_CALL *library_open)(
        void *context,
        ShoebillStringView path,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *library_close)(
        void *context,
        uint64_t library
    );

    int32_t (SHOEBILL_CALL *library_symbol)(
        void *context,
        uint64_t library,
        ShoebillStringView name,
        void **output
    );

    /* Clocks */

    int64_t (SHOEBILL_CALL *clock_ns)(
        void *context,
        int32_t clock
    );

    int64_t (SHOEBILL_CALL *clock_resolution_ns)(
        void *context,
        int32_t clock
    );

    int32_t (SHOEBILL_CALL *sleep_ns)(
        void *context,
        uint64_t duration
    );

    /* Randomness */

    int32_t (SHOEBILL_CALL *secure_random)(
        void *context,
        uint8_t *output,
        uint64_t length
    );

    /* File watchers */

    int32_t (SHOEBILL_CALL *watcher_create)(
        void *context,
        const ShoebillWatcherOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *watcher_destroy)(
        void *context,
        uint64_t watcher
    );

    int32_t (SHOEBILL_CALL *watcher_pause)(
        void *context,
        uint64_t watcher
    );

    int32_t (SHOEBILL_CALL *watcher_resume)(
        void *context,
        uint64_t watcher
    );

    int32_t (SHOEBILL_CALL *watcher_poll)(
        void *context
    );

    int32_t (SHOEBILL_CALL *watcher_next_event)(
        void *context,
        ShoebillPlatformWatchEvent *output
    );

    int32_t (SHOEBILL_CALL *watcher_rescan)(
        void *context,
        uint64_t watcher
    );

    /* Desktop integration */

    int32_t (SHOEBILL_CALL *desktop_open_file)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *desktop_open_directory)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *desktop_open_url)(
        void *context,
        ShoebillStringView url
    );

    int32_t (SHOEBILL_CALL *desktop_reveal_file)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *desktop_open_terminal)(
        void *context,
        ShoebillStringView path
    );

    int32_t (SHOEBILL_CALL *desktop_notify)(
        void *context,
        const ShoebillNotificationOptions *options
    );

    /* Clipboard */

    int32_t (SHOEBILL_CALL *clipboard_write)(
        void *context,
        ShoebillStringView text
    );

    int32_t (SHOEBILL_CALL *clipboard_read)(
        void *context,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *clipboard_clear)(
        void *context
    );

    bool (SHOEBILL_CALL *clipboard_has_text)(
        void *context
    );

    /* Statistics and errors */

    int32_t (SHOEBILL_CALL *statistics)(
        void *context,
        ShoebillPlatformStatistics *output
    );

    int32_t (SHOEBILL_CALL *reset_statistics)(
        void *context
    );

    int32_t (SHOEBILL_CALL *last_error)(
        void *context,
        ShoebillPlatformError *output
    );

    uint64_t reserved[32];

} ShoebillPlatformApi;

/* ============================================================
 * ABI availability
 * ============================================================ */

#define SHOEBILL_PLATFORM_API_HAS(api, field) \
    ((api) != NULL && \
     (api)->struct_size >= \
        offsetof(ShoebillPlatformApi, field) + \
        sizeof((api)->field) && \
     (api)->field != NULL)

/* ============================================================
 * Structure initialization
 *
 * Structures passed across the ABI must be initialized.
 * ============================================================ */

#define SHOEBILL_PLATFORM_STRUCT_INIT(object) \
    do { \
        memset(&(object), 0, sizeof(object)); \
        (object).struct_size = \
            (uint32_t)sizeof(object); \
        (object).abi_version = \
            SHOEBILL_PLATFORM_ABI_VERSION; \
    } while (0)

/* ============================================================
 * Status helpers
 * ============================================================ */

static inline bool
shoebill_platform_status_ok(int32_t status)
{
    return status == SHOEBILL_PLATFORM_OK;
}

static inline bool
shoebill_platform_status_failed(int32_t status)
{
    return status < 0;
}

static inline bool
shoebill_platform_status_retryable(int32_t status)
{
    return status == SHOEBILL_PLATFORM_INTERRUPTED ||
           status == SHOEBILL_PLATFORM_WOULD_BLOCK ||
           status == SHOEBILL_PLATFORM_BUSY ||
           status == SHOEBILL_PLATFORM_TIMEOUT;
}

static inline bool
shoebill_platform_handle_valid(uint64_t handle)
{
    return handle != SHOEBILL_PLATFORM_INVALID_HANDLE;
}

static inline bool
shoebill_platform_pid_valid(int64_t process_id)
{
    return process_id > 0;
}

static inline bool
shoebill_platform_has_capability(
    uint64_t capabilities,
    uint64_t required
)
{
    return (capabilities & required) == required;
}

/* ============================================================
 * Compile-time platform identification
 * ============================================================ */

static inline int32_t
shoebill_platform_compile_os(void)
{
#if defined(__ANDROID__)
    return SHOEBILL_OS_ANDROID;
#elif defined(SHOEBILL_PLATFORM_WINDOWS)
    return SHOEBILL_OS_WINDOWS;
#elif defined(SHOEBILL_PLATFORM_DARWIN)
    return SHOEBILL_OS_MACOS;
#elif defined(SHOEBILL_PLATFORM_LINUX)
    return SHOEBILL_OS_LINUX;
#elif defined(SHOEBILL_PLATFORM_FREEBSD)
    return SHOEBILL_OS_FREEBSD;
#elif defined(SHOEBILL_PLATFORM_OPENBSD)
    return SHOEBILL_OS_OPENBSD;
#elif defined(SHOEBILL_PLATFORM_NETBSD)
    return SHOEBILL_OS_NETBSD;
#elif defined(SHOEBILL_PLATFORM_DRAGONFLY)
    return SHOEBILL_OS_DRAGONFLY;
#elif defined(SHOEBILL_PLATFORM_SOLARIS)
    return SHOEBILL_OS_SOLARIS;
#else
    return SHOEBILL_OS_UNKNOWN;
#endif
}

static inline int32_t
shoebill_platform_compile_architecture(void)
{
#if defined(SHOEBILL_ARCH_X86_64)
    return SHOEBILL_CPU_X86_64;
#elif defined(SHOEBILL_ARCH_I386)
    return SHOEBILL_CPU_I386;
#elif defined(SHOEBILL_ARCH_AARCH64)
    return SHOEBILL_CPU_AARCH64;
#elif defined(SHOEBILL_ARCH_ARM)
    return SHOEBILL_CPU_ARM;
#elif defined(SHOEBILL_ARCH_RISCV64)
    return SHOEBILL_CPU_RISCV64;
#elif defined(SHOEBILL_ARCH_RISCV32)
    return SHOEBILL_CPU_RISCV32;
#elif defined(SHOEBILL_ARCH_PPC64)
    return SHOEBILL_CPU_PPC64;
#elif defined(SHOEBILL_ARCH_PPC)
    return SHOEBILL_CPU_PPC;
#elif defined(SHOEBILL_ARCH_MIPS64)
    return SHOEBILL_CPU_MIPS64;
#elif defined(SHOEBILL_ARCH_MIPS)
    return SHOEBILL_CPU_MIPS;
#elif defined(SHOEBILL_ARCH_SPARC64)
    return SHOEBILL_CPU_SPARC64;
#else
    return SHOEBILL_CPU_UNKNOWN;
#endif
}

static inline int32_t
shoebill_platform_endianness(void)
{
    const uint16_t value = UINT16_C(0x0102);

    const unsigned char *bytes =
        (const unsigned char *)&value;

    if (bytes[0] == 0x02) {
        return SHOEBILL_ENDIAN_LITTLE;
    }

    if (bytes[0] == 0x01) {
        return SHOEBILL_ENDIAN_BIG;
    }

    return SHOEBILL_ENDIAN_UNKNOWN;
}

static inline uint32_t
shoebill_platform_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

static inline bool
shoebill_platform_is_64bit(void)
{
    return shoebill_platform_pointer_bits() == 64;
}

static inline bool
shoebill_platform_is_32bit(void)
{
    return shoebill_platform_pointer_bits() == 32;
}

static inline bool
shoebill_platform_is_posix(void)
{
#if defined(SHOEBILL_PLATFORM_POSIX)
    return true;
#else
    return false;
#endif
}

static inline bool
shoebill_platform_is_windows(void)
{
#if defined(SHOEBILL_PLATFORM_WINDOWS)
    return true;
#else
    return false;
#endif
}

static inline bool
shoebill_platform_is_macos(void)
{
    return shoebill_platform_compile_os() ==
           SHOEBILL_OS_MACOS;
}

static inline bool
shoebill_platform_is_linux(void)
{
    return shoebill_platform_compile_os() ==
           SHOEBILL_OS_LINUX;
}

static inline bool
shoebill_platform_is_freebsd(void)
{
    return shoebill_platform_compile_os() ==
           SHOEBILL_OS_FREEBSD;
}

static inline bool
shoebill_platform_is_bsd(void)
{
    int32_t os = shoebill_platform_compile_os();

    return os == SHOEBILL_OS_FREEBSD ||
           os == SHOEBILL_OS_OPENBSD ||
           os == SHOEBILL_OS_NETBSD ||
           os == SHOEBILL_OS_DRAGONFLY;
}

/* ============================================================
 * Checked arithmetic
 * ============================================================ */

static inline bool
shoebill_platform_add_u64(
    uint64_t a,
    uint64_t b,
    uint64_t *output
)
{
    if (!output || a > UINT64_MAX - b) {
        return false;
    }

    *output = a + b;

    return true;
}

static inline bool
shoebill_platform_multiply_u64(
    uint64_t a,
    uint64_t b,
    uint64_t *output
)
{
    if (!output) {
        return false;
    }

    if (b != 0 && a > UINT64_MAX / b) {
        return false;
    }

    *output = a * b;

    return true;
}

static inline bool
shoebill_platform_add_i64(
    int64_t a,
    int64_t b,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if (b > 0 && a > INT64_MAX - b) {
        return false;
    }

    if (b < 0 && a < INT64_MIN - b) {
        return false;
    }

    *output = a + b;

    return true;
}

static inline bool
shoebill_platform_is_power_of_two(uint64_t value)
{
    return value != 0 &&
           (value & (value - 1)) == 0;
}

static inline bool
shoebill_platform_align_up(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_platform_is_power_of_two(alignment)) {
        return false;
    }

    uint64_t mask = alignment - 1;

    if (value > UINT64_MAX - mask) {
        return false;
    }

    *output = (value + mask) & ~mask;

    return true;
}

static inline bool
shoebill_platform_align_down(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_platform_is_power_of_two(alignment)) {
        return false;
    }

    *output = value & ~(alignment - 1);

    return true;
}

/* ============================================================
 * Memory units
 * ============================================================ */

#define SHOEBILL_KIBIBYTE UINT64_C(1024)
#define SHOEBILL_MEBIBYTE UINT64_C(1048576)
#define SHOEBILL_GIBIBYTE UINT64_C(1073741824)
#define SHOEBILL_TEBIBYTE UINT64_C(1099511627776)

static inline double
shoebill_platform_bytes_to_kib(uint64_t bytes)
{
    return (double)bytes / 1024.0;
}

static inline double
shoebill_platform_bytes_to_mib(uint64_t bytes)
{
    return (double)bytes / 1048576.0;
}

static inline double
shoebill_platform_bytes_to_gib(uint64_t bytes)
{
    return (double)bytes / 1073741824.0;
}

static inline double
shoebill_platform_percentage(
    uint64_t value,
    uint64_t total
)
{
    if (total == 0) {
        return 0.0;
    }

    return 100.0 *
           ((double)value / (double)total);
}

/* ============================================================
 * Memory information helpers
 * ============================================================ */

static inline double
shoebill_platform_memory_usage_percent(
    const ShoebillMemoryInformation *information
)
{
    if (!information ||
        information->physical_total == 0 ||
        information->physical_available >
            information->physical_total) {
        return 0.0;
    }

    uint64_t used =
        information->physical_total -
        information->physical_available;

    return shoebill_platform_percentage(
        used,
        information->physical_total
    );
}

static inline double
shoebill_platform_swap_usage_percent(
    const ShoebillMemoryInformation *information
)
{
    if (!information ||
        information->swap_free >
            information->swap_total) {
        return 0.0;
    }

    return shoebill_platform_percentage(
        information->swap_total -
            information->swap_free,
        information->swap_total
    );
}

static inline double
shoebill_platform_storage_usage_percent(
    const ShoebillStorageInformation *information
)
{
    if (!information ||
        information->free_bytes >
            information->total_bytes) {
        return 0.0;
    }

    return shoebill_platform_percentage(
        information->total_bytes -
            information->free_bytes,
        information->total_bytes
    );
}

/* ============================================================
 * CPU usage calculation
 * ============================================================ */

static inline bool
shoebill_platform_cpu_total(
    const ShoebillCpuUsage *usage,
    uint64_t *output
)
{
    if (!usage || !output) {
        return false;
    }

    uint64_t values[] = {
        usage->user_ns,
        usage->system_ns,
        usage->idle_ns,
        usage->nice_ns,
        usage->interrupt_ns,
        usage->io_wait_ns,
        usage->other_ns
    };

    uint64_t total = 0;

    for (size_t i = 0;
         i < sizeof(values) / sizeof(values[0]);
         ++i) {
        if (!shoebill_platform_add_u64(
                total,
                values[i],
                &total
            )) {
            return false;
        }
    }

    *output = total;

    return true;
}

static inline bool
shoebill_platform_cpu_usage_percent(
    const ShoebillCpuUsage *previous,
    const ShoebillCpuUsage *current,
    double *output
)
{
    if (!previous || !current || !output) {
        return false;
    }

    if (current->timestamp_ns <=
            previous->timestamp_ns ||
        current->user_ns < previous->user_ns ||
        current->system_ns < previous->system_ns ||
        current->idle_ns < previous->idle_ns ||
        current->nice_ns < previous->nice_ns ||
        current->interrupt_ns < previous->interrupt_ns ||
        current->io_wait_ns < previous->io_wait_ns ||
        current->other_ns < previous->other_ns) {
        return false;
    }

    uint64_t before;
    uint64_t after;

    if (!shoebill_platform_cpu_total(previous, &before) ||
        !shoebill_platform_cpu_total(current, &after) ||
        after <= before) {
        return false;
    }

    uint64_t total_delta = after - before;

    uint64_t idle_delta =
        current->idle_ns - previous->idle_ns;

    uint64_t wait_delta =
        current->io_wait_ns - previous->io_wait_ns;

    if (!shoebill_platform_add_u64(
            idle_delta,
            wait_delta,
            &idle_delta
        ) ||
        idle_delta > total_delta) {
        return false;
    }

    *output = shoebill_platform_percentage(
        total_delta - idle_delta,
        total_delta
    );

    return true;
}

/* ============================================================
 * String view validation
 * ============================================================ */

static inline bool
shoebill_platform_string_valid(
    ShoebillStringView value
)
{
    if (value.length > SIZE_MAX) {
        return false;
    }

    return value.length == 0 ||
           value.data != NULL;
}

static inline bool
shoebill_platform_string_contains_nul(
    ShoebillStringView value
)
{
    if (!shoebill_platform_string_valid(value)) {
        return true;
    }

    if (value.length == 0) {
        return false;
    }

    return memchr(
        value.data,
        '\0',
        (size_t)value.length
    ) != NULL;
}

static inline bool
shoebill_platform_path_valid(
    ShoebillStringView path
)
{
    return shoebill_platform_string_valid(path) &&
           path.length > 0 &&
           path.length < SHOEBILL_PLATFORM_MAX_PATH &&
           !shoebill_platform_string_contains_nul(path);
}

/* ============================================================
 * String copy
 *
 * Output length excludes the terminating NUL.
 * Capacity includes the terminating NUL.
 * NULL + zero capacity performs a size query.
 * ============================================================ */

static inline int32_t
shoebill_platform_copy_string(
    ShoebillStringView source,
    uint8_t *output,
    uint64_t capacity,
    uint64_t *length
)
{
    if (!length ||
        !shoebill_platform_string_valid(source) ||
        shoebill_platform_string_contains_nul(source)) {
        return SHOEBILL_PLATFORM_INVALID;
    }

    *length = source.length;

    if (!output && capacity == 0) {
        return SHOEBILL_PLATFORM_OK;
    }

    if (!output || capacity > SIZE_MAX) {
        return SHOEBILL_PLATFORM_INVALID;
    }

    if (capacity <= source.length) {
        if (capacity > 0) {
            output[0] = '\0';
        }

        return SHOEBILL_PLATFORM_BUFFER_SMALL;
    }

    if (source.length != 0) {
        memmove(
            output,
            source.data,
            (size_t)source.length
        );
    }

    output[source.length] = '\0';

    return SHOEBILL_PLATFORM_OK;
}

/* ============================================================
 * Path helpers
 * ============================================================ */

static inline bool
shoebill_platform_is_path_separator(char character)
{
#if defined(_WIN32)
    return character == '/' || character == '\\';
#else
    return character == '/';
#endif
}

static inline bool
shoebill_platform_is_ascii_letter(char character)
{
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z');
}

static inline bool
shoebill_platform_path_is_absolute(
    ShoebillStringView path
)
{
    if (!shoebill_platform_path_valid(path)) {
        return false;
    }

    const char *data = (const char *)path.data;

#if defined(_WIN32)

    if (path.length >= 3 &&
        shoebill_platform_is_ascii_letter(data[0]) &&
        data[1] == ':' &&
        shoebill_platform_is_path_separator(data[2])) {
        return true;
    }

    return path.length >= 2 &&
           shoebill_platform_is_path_separator(data[0]) &&
           shoebill_platform_is_path_separator(data[1]);

#else

    return data[0] == '/';

#endif
}

static inline bool
shoebill_platform_path_is_relative(
    ShoebillStringView path
)
{
    return shoebill_platform_path_valid(path) &&
           !shoebill_platform_path_is_absolute(path);
}

static inline uint64_t
shoebill_platform_path_filename_offset(
    ShoebillStringView path
)
{
    if (!shoebill_platform_path_valid(path)) {
        return 0;
    }

    const char *data = (const char *)path.data;

    for (uint64_t i = path.length; i > 0; --i) {
        if (shoebill_platform_is_path_separator(
                data[i - 1]
            )) {
            return i;
        }
    }

    return 0;
}

static inline uint64_t
shoebill_platform_path_extension_offset(
    ShoebillStringView path
)
{
    if (!shoebill_platform_path_valid(path)) {
        return 0;
    }

    const char *data = (const char *)path.data;

    uint64_t start =
        shoebill_platform_path_filename_offset(path);

    for (uint64_t i = path.length; i > start; --i) {
        if (data[i - 1] == '.') {
            uint64_t offset = i - 1;

            if (offset == start ||
                offset + 1 == path.length) {
                return path.length;
            }

            return offset;
        }
    }

    return path.length;
}

static inline bool
shoebill_platform_path_has_extension(
    ShoebillStringView path,
    ShoebillStringView extension
)
{
    if (!shoebill_platform_path_valid(path) ||
        !shoebill_platform_string_valid(extension) ||
        extension.length == 0 ||
        shoebill_platform_string_contains_nul(extension)) {
        return false;
    }

    uint64_t offset =
        shoebill_platform_path_extension_offset(path);

    if (offset == path.length) {
        return false;
    }

    const char *ext = (const char *)extension.data;

    if (ext[0] != '.') {
        ++offset;
    }

    uint64_t remaining = path.length - offset;

    if (remaining != extension.length) {
        return false;
    }

    return memcmp(
        (const uint8_t *)path.data + offset,
        extension.data,
        (size_t)remaining
    ) == 0;
}

/*
 * Lexical join only.
 *
 * Does not resolve symbolic links, "." or "..".
 * Does not provide a filesystem security boundary.
 * Input and output buffers must not overlap.
 */

static inline int32_t
shoebill_platform_path_join(
    ShoebillStringView left,
    ShoebillStringView right,
    uint8_t *output,
    uint64_t capacity,
    uint64_t *length
)
{
    if (!length ||
        !shoebill_platform_path_valid(left) ||
        !shoebill_platform_path_valid(right)) {
        return SHOEBILL_PLATFORM_INVALID;
    }

    if (shoebill_platform_path_is_absolute(right)) {
        return SHOEBILL_PLATFORM_INVALID;
    }

    const char *a = (const char *)left.data;
    const char *b = (const char *)right.data;

    if (shoebill_platform_is_path_separator(b[0])) {
        return SHOEBILL_PLATFORM_INVALID;
    }

#if defined(_WIN32)
    if (right.length >= 2 && b[1] == ':') {
        return SHOEBILL_PLATFORM_INVALID;
    }
#endif

    bool separator =
        !shoebill_platform_is_path_separator(
            a[left.length - 1]
        );

    uint64_t required;

    if (!shoebill_platform_add_u64(
            left.length,
            right.length,
            &required
        ) ||
        !shoebill_platform_add_u64(
            required,
            separator ? 1 : 0,
            &required
        ) ||
        required >= SHOEBILL_PLATFORM_MAX_PATH) {
        return SHOEBILL_PLATFORM_OVERFLOW;
    }

    *length = required;

    if (!output && capacity == 0) {
        return SHOEBILL_PLATFORM_OK;
    }

    if (!output || capacity > SIZE_MAX) {
        return SHOEBILL_PLATFORM_INVALID;
    }

    if (capacity <= required) {
        if (capacity != 0) {
            output[0] = '\0';
        }

        return SHOEBILL_PLATFORM_BUFFER_SMALL;
    }

    memcpy(output, a, (size_t)left.length);

    uint64_t position = left.length;

    if (separator) {
        output[position++] =
            (uint8_t)SHOEBILL_PATH_SEPARATOR;
    }

    memcpy(
        output + position,
        b,
        (size_t)right.length
    );

    output[required] = '\0';

    return SHOEBILL_PLATFORM_OK;
}

/* ============================================================
 * Environment validation
 * ============================================================ */

static inline bool
shoebill_platform_environment_name_valid(
    ShoebillStringView name
)
{
    if (!shoebill_platform_string_valid(name) ||
        name.length == 0 ||
        name.length > SHOEBILL_PLATFORM_MAX_ENVIRONMENT ||
        shoebill_platform_string_contains_nul(name)) {
        return false;
    }

    return memchr(
        name.data,
        '=',
        (size_t)name.length
    ) == NULL;
}

static inline bool
shoebill_platform_environment_value_valid(
    ShoebillStringView value
)
{
    return shoebill_platform_string_valid(value) &&
           value.length <= SHOEBILL_PLATFORM_MAX_ENVIRONMENT &&
           !shoebill_platform_string_contains_nul(value);
}

/* ============================================================
 * File helpers
 * ============================================================ */

static inline bool
shoebill_platform_file_is_regular(
    const ShoebillFileInformation *information
)
{
    return information &&
           information->type == SHOEBILL_FILE_REGULAR;
}

static inline bool
shoebill_platform_file_is_directory(
    const ShoebillFileInformation *information
)
{
    return information &&
           information->type == SHOEBILL_FILE_DIRECTORY;
}

static inline bool
shoebill_platform_file_is_symlink(
    const ShoebillFileInformation *information
)
{
    return information &&
           information->type == SHOEBILL_FILE_SYMLINK;
}

static inline bool
shoebill_platform_permissions_valid(
    uint32_t permissions
)
{
    return (permissions & ~UINT32_C(0777)) == 0;
}

static inline bool
shoebill_platform_file_flags_valid(uint32_t flags)
{
    const uint32_t allowed =
        SHOEBILL_OPEN_READ |
        SHOEBILL_OPEN_WRITE |
        SHOEBILL_OPEN_CREATE |
        SHOEBILL_OPEN_TRUNCATE |
        SHOEBILL_OPEN_APPEND |
        SHOEBILL_OPEN_EXCLUSIVE |
        SHOEBILL_OPEN_NONBLOCKING |
        SHOEBILL_OPEN_SYNCHRONOUS |
        SHOEBILL_OPEN_NOFOLLOW |
        SHOEBILL_OPEN_CLOEXEC |
        SHOEBILL_OPEN_DIRECTORY;

    if ((flags & ~allowed) != 0) {
        return false;
    }

    if (!(flags & (
            SHOEBILL_OPEN_READ |
            SHOEBILL_OPEN_WRITE
        ))) {
        return false;
    }

    if ((flags & (
            SHOEBILL_OPEN_TRUNCATE |
            SHOEBILL_OPEN_APPEND
        )) &&
        !(flags & SHOEBILL_OPEN_WRITE)) {
        return false;
    }

    if ((flags & SHOEBILL_OPEN_EXCLUSIVE) &&
        !(flags & SHOEBILL_OPEN_CREATE)) {
        return false;
    }

    return true;
}

/* ============================================================
 * Time conversions
 * ============================================================ */

#define SHOEBILL_NS_PER_US UINT64_C(1000)
#define SHOEBILL_NS_PER_MS UINT64_C(1000000)
#define SHOEBILL_NS_PER_SECOND UINT64_C(1000000000)
#define SHOEBILL_NS_PER_MINUTE UINT64_C(60000000000)
#define SHOEBILL_NS_PER_HOUR UINT64_C(3600000000000)

static inline double
shoebill_platform_ns_to_ms(uint64_t value)
{
    return (double)value / 1000000.0;
}

static inline double
shoebill_platform_ns_to_seconds(uint64_t value)
{
    return (double)value / 1000000000.0;
}

static inline bool
shoebill_platform_ms_to_ns(
    uint64_t value,
    uint64_t *output
)
{
    return shoebill_platform_multiply_u64(
        value,
        SHOEBILL_NS_PER_MS,
        output
    );
}

static inline bool
shoebill_platform_seconds_to_ns(
    uint64_t value,
    uint64_t *output
)
{
    return shoebill_platform_multiply_u64(
        value,
        SHOEBILL_NS_PER_SECOND,
        output
    );
}

static inline bool
shoebill_platform_deadline_ns(
    int64_t now,
    int64_t timeout_ms,
    int64_t *output
)
{
    if (!output || now < 0 || timeout_ms < 0) {
        return false;
    }

    if (timeout_ms > INT64_MAX / INT64_C(1000000)) {
        return false;
    }

    return shoebill_platform_add_i64(
        now,
        timeout_ms * INT64_C(1000000),
        output
    );
}

static inline bool
shoebill_platform_deadline_expired(
    int64_t now,
    int64_t deadline
)
{
    return now >= 0 &&
           deadline >= 0 &&
           now >= deadline;
}

/* ============================================================
 * Process helpers
 * ============================================================ */

static inline bool
shoebill_platform_process_running(int32_t state)
{
    return state == SHOEBILL_PROCESS_RUNNING;
}

static inline bool
shoebill_platform_process_finished(int32_t state)
{
    return state == SHOEBILL_PROCESS_EXITED ||
           state == SHOEBILL_PROCESS_SIGNALED ||
           state == SHOEBILL_PROCESS_FAILED;
}

static inline bool
shoebill_platform_process_success(
    const ShoebillProcessResult *result
)
{
    return result &&
           result->status == SHOEBILL_PLATFORM_OK &&
           result->exited &&
           !result->signaled &&
           !result->timed_out &&
           !result->cancelled &&
           result->exit_code == 0;
}

static inline bool
shoebill_platform_priority_valid(int32_t priority)
{
    return priority >= SHOEBILL_PRIORITY_IDLE &&
           priority <= SHOEBILL_PRIORITY_REALTIME;
}

static inline bool
shoebill_platform_signal_valid(int32_t signal)
{
    return signal >= SHOEBILL_SIGNAL_INTERRUPT &&
           signal <= SHOEBILL_SIGNAL_USER2;
}

/* ============================================================
 * Options initialization
 * ============================================================ */

static inline void
shoebill_platform_process_options_init(
    ShoebillProcessOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*options);

    options->flags =
        SHOEBILL_PROCESS_CAPTURE_STDOUT |
        SHOEBILL_PROCESS_CAPTURE_STDERR |
        SHOEBILL_PROCESS_REDIRECT_STDIN;

    options->priority = SHOEBILL_PRIORITY_NORMAL;

    options->timeout_ms = -1;

    options->maximum_stdout_bytes =
        UINT64_C(32) * SHOEBILL_MEBIBYTE;

    options->maximum_stderr_bytes =
        UINT64_C(32) * SHOEBILL_MEBIBYTE;
}

static inline void
shoebill_platform_thread_options_init(
    ShoebillThreadOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*options);

    options->priority =
        SHOEBILL_PRIORITY_NORMAL;
}

static inline void
shoebill_platform_watcher_options_init(
    ShoebillWatcherOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*options);

    options->flags =
        SHOEBILL_WATCH_RECURSIVE |
        SHOEBILL_WATCH_INCLUDE_DIRS |
        SHOEBILL_WATCH_IGNORE_GIT |
        SHOEBILL_WATCH_IGNORE_BUILD |
        SHOEBILL_WATCH_IGNORE_TEMP;

    options->event_mask =
        SHOEBILL_WATCH_MASK_ALL;

    options->latency_ms = 250;
}

static inline void
shoebill_platform_notification_options_init(
    ShoebillNotificationOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*options);

    options->urgency =
        SHOEBILL_NOTIFICATION_NORMAL;

    options->timeout_ms = 5000;
}

static inline void
shoebill_platform_system_information_init(
    ShoebillSystemInformation *information
)
{
    if (!information) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*information);

    information->operating_system =
        shoebill_platform_compile_os();

    information->architecture =
        shoebill_platform_compile_architecture();

    information->native_architecture =
        SHOEBILL_CPU_UNKNOWN;

    information->endianness =
        shoebill_platform_endianness();

    information->pointer_bits =
        shoebill_platform_pointer_bits();

    information->uptime_ns = -1;
}

static inline void
shoebill_platform_power_information_init(
    ShoebillPowerInformation *information
)
{
    if (!information) {
        return;
    }

    SHOEBILL_PLATFORM_STRUCT_INIT(*information);

    information->source =
        SHOEBILL_POWER_UNKNOWN;

    information->battery_percentage = -1;
    information->remaining_seconds = -1;
    information->charging_seconds = -1;
}

/* ============================================================
 * Options validation
 * ============================================================ */

static inline bool
shoebill_platform_process_options_valid(
    const ShoebillProcessOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_PLATFORM_ABI_VERSION) {
        return false;
    }

    if (!shoebill_platform_path_valid(
            options->executable
        )) {
        return false;
    }

    if (options->working_directory.length != 0 &&
        !shoebill_platform_path_valid(
            options->working_directory
        )) {
        return false;
    }

    if (options->argument_count >
            SHOEBILL_PLATFORM_MAX_ARGUMENTS ||
        options->environment_count >
            SHOEBILL_PLATFORM_MAX_ARGUMENTS) {
        return false;
    }

    if (options->argument_count != 0 &&
        !options->arguments) {
        return false;
    }

    if (options->environment_count != 0 &&
        !options->environment) {
        return false;
    }

    if (options->timeout_ms < -1 ||
        !shoebill_platform_priority_valid(
            options->priority
        )) {
        return false;
    }

    if ((options->flags &
         SHOEBILL_PROCESS_MERGE_STDERR) &&
        !(options->flags &
          SHOEBILL_PROCESS_CAPTURE_STDOUT)) {
        return false;
    }

    for (uint32_t i = 0;
         i < options->argument_count;
         ++i) {
        ShoebillStringView argument =
            options->arguments[i];

        if (!shoebill_platform_string_valid(argument) ||
            shoebill_platform_string_contains_nul(argument)) {
            return false;
        }
    }

    for (uint32_t i = 0;
         i < options->environment_count;
         ++i) {
        if (!shoebill_platform_environment_name_valid(
                options->environment[i].name
            ) ||
            !shoebill_platform_environment_value_valid(
                options->environment[i].value
            )) {
            return false;
        }
    }

    return true;
}

static inline bool
shoebill_platform_thread_options_valid(
    const ShoebillThreadOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_PLATFORM_ABI_VERSION ||
        !options->entry) {
        return false;
    }

    if (!shoebill_platform_priority_valid(
            options->priority
        )) {
        return false;
    }

    if (options->stack_size > SIZE_MAX) {
        return false;
    }

    return shoebill_platform_string_valid(
               options->name
           ) &&
           !shoebill_platform_string_contains_nul(
               options->name
           );
}

static inline bool
shoebill_platform_watcher_options_valid(
    const ShoebillWatcherOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_PLATFORM_ABI_VERSION) {
        return false;
    }

    if (!shoebill_platform_path_valid(options->path)) {
        return false;
    }

    if (options->event_mask == 0 ||
        (options->event_mask &
         ~SHOEBILL_WATCH_MASK_ALL) != 0) {
        return false;
    }

    return options->latency_ms >= 10 &&
           options->latency_ms <= 60000;
}

static inline bool
shoebill_platform_notification_options_valid(
    const ShoebillNotificationOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_PLATFORM_ABI_VERSION) {
        return false;
    }

    if (options->title.length == 0 ||
        !shoebill_platform_string_valid(options->title) ||
        !shoebill_platform_string_valid(options->message) ||
        !shoebill_platform_string_valid(options->icon)) {
        return false;
    }

    if (shoebill_platform_string_contains_nul(
            options->title
        ) ||
        shoebill_platform_string_contains_nul(
            options->message
        ) ||
        shoebill_platform_string_contains_nul(
            options->icon
        )) {
        return false;
    }

    return options->urgency >=
               SHOEBILL_NOTIFICATION_LOW &&
           options->urgency <=
               SHOEBILL_NOTIFICATION_CRITICAL &&
           options->timeout_ms >= -1;
}

/* ============================================================
 * Watcher helpers
 * ============================================================ */

static inline bool
shoebill_platform_watch_requires_rescan(
    int32_t type
)
{
    return type == SHOEBILL_WATCH_OVERFLOW ||
           type == SHOEBILL_WATCH_RESCAN ||
           type == SHOEBILL_WATCH_ROOT_RESTORED;
}

static inline bool
shoebill_platform_watch_changes_content(
    int32_t type
)
{
    return type == SHOEBILL_WATCH_CREATED ||
           type == SHOEBILL_WATCH_MODIFIED ||
           type == SHOEBILL_WATCH_REPLACED;
}

static inline bool
shoebill_platform_watch_changes_tree(
    int32_t type
)
{
    return type == SHOEBILL_WATCH_CREATED ||
           type == SHOEBILL_WATCH_DELETED ||
           type == SHOEBILL_WATCH_RENAMED ||
           type == SHOEBILL_WATCH_REPLACED ||
           type == SHOEBILL_WATCH_ROOT_LOST ||
           type == SHOEBILL_WATCH_ROOT_RESTORED ||
           type == SHOEBILL_WATCH_MOUNTED ||
           type == SHOEBILL_WATCH_UNMOUNTED;
}

/* ============================================================
 * Operating system names
 * ============================================================ */

static inline const char *
shoebill_platform_os_name(int32_t os)
{
    switch (os) {
        case SHOEBILL_OS_WINDOWS:
            return "Windows";

        case SHOEBILL_OS_MACOS:
            return "macOS";

        case SHOEBILL_OS_LINUX:
            return "Linux";

        case SHOEBILL_OS_FREEBSD:
            return "FreeBSD";

        case SHOEBILL_OS_OPENBSD:
            return "OpenBSD";

        case SHOEBILL_OS_NETBSD:
            return "NetBSD";

        case SHOEBILL_OS_DRAGONFLY:
            return "DragonFly BSD";

        case SHOEBILL_OS_SOLARIS:
            return "Solaris";

        case SHOEBILL_OS_ANDROID:
            return "Android";

        case SHOEBILL_OS_IOS:
            return "iOS";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Architecture names
 * ============================================================ */

static inline const char *
shoebill_platform_architecture_name(int32_t architecture)
{
    switch (architecture) {
        case SHOEBILL_CPU_X86_64:
            return "x86_64";

        case SHOEBILL_CPU_I386:
            return "i386";

        case SHOEBILL_CPU_AARCH64:
            return "aarch64";

        case SHOEBILL_CPU_ARM:
            return "arm";

        case SHOEBILL_CPU_RISCV64:
            return "riscv64";

        case SHOEBILL_CPU_RISCV32:
            return "riscv32";

        case SHOEBILL_CPU_PPC64:
            return "powerpc64";

        case SHOEBILL_CPU_PPC:
            return "powerpc";

        case SHOEBILL_CPU_MIPS64:
            return "mips64";

        case SHOEBILL_CPU_MIPS:
            return "mips";

        case SHOEBILL_CPU_SPARC64:
            return "sparc64";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_platform_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_PLATFORM_OK:
            return "OK";

        case SHOEBILL_PLATFORM_EOF:
            return "EOF";

        case SHOEBILL_PLATFORM_ERROR:
            return "ERROR";

        case SHOEBILL_PLATFORM_INVALID:
            return "INVALID";

        case SHOEBILL_PLATFORM_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_PLATFORM_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_PLATFORM_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_PLATFORM_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_PLATFORM_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_PLATFORM_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_PLATFORM_BUSY:
            return "BUSY";

        case SHOEBILL_PLATFORM_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SHOEBILL_PLATFORM_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_PLATFORM_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_PLATFORM_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_PLATFORM_ALREADY_EXISTS:
            return "ALREADY_EXISTS";

        case SHOEBILL_PLATFORM_NOT_DIRECTORY:
            return "NOT_DIRECTORY";

        case SHOEBILL_PLATFORM_IS_DIRECTORY:
            return "IS_DIRECTORY";

        case SHOEBILL_PLATFORM_READ_ONLY:
            return "READ_ONLY";

        case SHOEBILL_PLATFORM_NO_SPACE:
            return "NO_SPACE";

        case SHOEBILL_PLATFORM_CLOSED:
            return "CLOSED";

        case SHOEBILL_PLATFORM_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_PLATFORM_WRONG_THREAD:
            return "WRONG_THREAD";

        case SHOEBILL_PLATFORM_LIMIT:
            return "LIMIT";

        case SHOEBILL_PLATFORM_INVALID_HANDLE_ERROR:
            return "INVALID_HANDLE";

        case SHOEBILL_PLATFORM_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Directory names
 * ============================================================ */

static inline const char *
shoebill_platform_directory_name(int32_t directory)
{
    switch (directory) {
        case SHOEBILL_DIRECTORY_HOME:
            return "home";

        case SHOEBILL_DIRECTORY_CONFIG:
            return "config";

        case SHOEBILL_DIRECTORY_DATA:
            return "data";

        case SHOEBILL_DIRECTORY_CACHE:
            return "cache";

        case SHOEBILL_DIRECTORY_STATE:
            return "state";

        case SHOEBILL_DIRECTORY_RUNTIME:
            return "runtime";

        case SHOEBILL_DIRECTORY_DESKTOP:
            return "desktop";

        case SHOEBILL_DIRECTORY_DOCUMENTS:
            return "documents";

        case SHOEBILL_DIRECTORY_DOWNLOADS:
            return "downloads";

        case SHOEBILL_DIRECTORY_MUSIC:
            return "music";

        case SHOEBILL_DIRECTORY_PICTURES:
            return "pictures";

        case SHOEBILL_DIRECTORY_VIDEOS:
            return "videos";

        case SHOEBILL_DIRECTORY_PUBLIC:
            return "public";

        case SHOEBILL_DIRECTORY_TEMPLATES:
            return "templates";

        case SHOEBILL_DIRECTORY_TEMPORARY:
            return "temporary";

        case SHOEBILL_DIRECTORY_APPLICATIONS:
            return "applications";

        case SHOEBILL_DIRECTORY_ICONS:
            return "icons";

        case SHOEBILL_DIRECTORY_LOGS:
            return "logs";

        case SHOEBILL_DIRECTORY_EXTENSIONS:
            return "extensions";

        case SHOEBILL_DIRECTORY_AUTOSTART:
            return "autostart";

        case SHOEBILL_DIRECTORY_RESOURCES:
            return "resources";

        case SHOEBILL_DIRECTORY_EXECUTABLE:
            return "executable";

        case SHOEBILL_DIRECTORY_WORKING:
            return "working";

        case SHOEBILL_DIRECTORY_RECOVERY:
            return "recovery";

        case SHOEBILL_DIRECTORY_BACKUP:
            return "backup";

        case SHOEBILL_DIRECTORY_FONTS:
            return "fonts";

        case SHOEBILL_DIRECTORY_TRASH:
            return "trash";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Process state names
 * ============================================================ */

static inline const char *
shoebill_platform_process_state_name(int32_t state)
{
    switch (state) {
        case SHOEBILL_PROCESS_CREATED:
            return "created";

        case SHOEBILL_PROCESS_RUNNING:
            return "running";

        case SHOEBILL_PROCESS_EXITED:
            return "exited";

        case SHOEBILL_PROCESS_SIGNALED:
            return "signaled";

        case SHOEBILL_PROCESS_FAILED:
            return "failed";

        case SHOEBILL_PROCESS_STOPPED:
            return "stopped";

        default:
            return "unknown";
    }
}

/* ============================================================
 * File type names
 * ============================================================ */

static inline const char *
shoebill_platform_file_type_name(int32_t type)
{
    switch (type) {
        case SHOEBILL_FILE_REGULAR:
            return "regular";

        case SHOEBILL_FILE_DIRECTORY:
            return "directory";

        case SHOEBILL_FILE_SYMLINK:
            return "symlink";

        case SHOEBILL_FILE_SOCKET:
            return "socket";

        case SHOEBILL_FILE_FIFO:
            return "fifo";

        case SHOEBILL_FILE_CHARACTER_DEVICE:
            return "character_device";

        case SHOEBILL_FILE_BLOCK_DEVICE:
            return "block_device";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Display server names
 * ============================================================ */

static inline const char *
shoebill_platform_display_name(int32_t display)
{
    switch (display) {
        case SHOEBILL_DISPLAY_X11:
            return "X11";

        case SHOEBILL_DISPLAY_WAYLAND:
            return "Wayland";

        case SHOEBILL_DISPLAY_HEADLESS:
            return "Headless";

        case SHOEBILL_DISPLAY_QUARTZ:
            return "Quartz";

        case SHOEBILL_DISPLAY_WIN32:
            return "Win32";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Watcher event names
 * ============================================================ */

static inline const char *
shoebill_platform_watch_event_name(int32_t event)
{
    switch (event) {
        case SHOEBILL_WATCH_NONE:
            return "none";

        case SHOEBILL_WATCH_CREATED:
            return "created";

        case SHOEBILL_WATCH_MODIFIED:
            return "modified";

        case SHOEBILL_WATCH_DELETED:
            return "deleted";

        case SHOEBILL_WATCH_RENAMED:
            return "renamed";

        case SHOEBILL_WATCH_ATTRIBUTES:
            return "attributes";

        case SHOEBILL_WATCH_REPLACED:
            return "replaced";

        case SHOEBILL_WATCH_OVERFLOW:
            return "overflow";

        case SHOEBILL_WATCH_ERROR:
            return "error";

        case SHOEBILL_WATCH_ROOT_LOST:
            return "root_lost";

        case SHOEBILL_WATCH_ROOT_RESTORED:
            return "root_restored";

        case SHOEBILL_WATCH_RESCAN:
            return "rescan";

        case SHOEBILL_WATCH_MOUNTED:
            return "mounted";

        case SHOEBILL_WATCH_UNMOUNTED:
            return "unmounted";

        default:
            return "unknown";
    }
}

/* ============================================================
 * API validation
 * ============================================================ */

static inline bool
shoebill_platform_api_valid(
    const ShoebillPlatformApi *api
)
{
    if (!api ||
        api->struct_size <
            offsetof(ShoebillPlatformApi, context) ||
        api->abi_version !=
            SHOEBILL_PLATFORM_ABI_VERSION) {
        return false;
    }

    return SHOEBILL_PLATFORM_API_HAS(
               api, initialize
           ) &&
           SHOEBILL_PLATFORM_API_HAS(
               api, shutdown
           ) &&
           SHOEBILL_PLATFORM_API_HAS(
               api, capabilities
           ) &&
           SHOEBILL_PLATFORM_API_HAS(
               api, system_information
           );
}

/* ============================================================
 * Platform backend factory
 *
 * Implemented by the selected native backend.
 * These are interface declarations, not implementations.
 * ============================================================ */

SHOEBILL_API const ShoebillPlatformApi * SHOEBILL_CALL
shoebill_platform_get_api(uint32_t requested_abi);

SHOEBILL_API const ShoebillPlatformApi * SHOEBILL_CALL
shoebill_darwin_platform_get_api(uint32_t requested_abi);

SHOEBILL_API const ShoebillPlatformApi * SHOEBILL_CALL
shoebill_linux_platform_get_api(uint32_t requested_abi);

SHOEBILL_API const ShoebillPlatformApi * SHOEBILL_CALL
shoebill_freebsd_platform_get_api(uint32_t requested_abi);

SHOEBILL_API const ShoebillPlatformApi * SHOEBILL_CALL
shoebill_windows_platform_get_api(uint32_t requested_abi);

/* ============================================================
 * Header self-tests
 *
 * Return the number of failed assertions.
 * No native backend initialization is required.
 * ============================================================ */

static inline uint32_t
shoebill_platform_header_self_test(void)
{
    uint32_t failures = 0;

#define SB_PLATFORM_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    SB_PLATFORM_TEST(
        shoebill_platform_status_ok(0)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_status_failed(-1)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_status_retryable(
            SHOEBILL_PLATFORM_WOULD_BLOCK
        )
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_handle_valid(0)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_handle_valid(1)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_pid_valid(1)
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_pid_valid(-1)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_pointer_bits() == 32 ||
        shoebill_platform_pointer_bits() == 64
    );

    SB_PLATFORM_TEST(
        shoebill_platform_endianness() ==
            SHOEBILL_ENDIAN_LITTLE ||
        shoebill_platform_endianness() ==
            SHOEBILL_ENDIAN_BIG
    );

    uint64_t value = 0;

    SB_PLATFORM_TEST(
        shoebill_platform_add_u64(10, 20, &value)
    );

    SB_PLATFORM_TEST(value == 30);

    SB_PLATFORM_TEST(
        !shoebill_platform_add_u64(
            UINT64_MAX, 1, &value
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_multiply_u64(
            1024, 1024, &value
        )
    );

    SB_PLATFORM_TEST(value == 1048576);

    SB_PLATFORM_TEST(
        !shoebill_platform_multiply_u64(
            UINT64_MAX, 2, &value
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_is_power_of_two(4096)
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_is_power_of_two(4095)
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_is_power_of_two(0)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_align_up(
            4097, 4096, &value
        )
    );

    SB_PLATFORM_TEST(value == 8192);

    SB_PLATFORM_TEST(
        shoebill_platform_align_down(
            4097, 4096, &value
        )
    );

    SB_PLATFORM_TEST(value == 4096);

    SB_PLATFORM_TEST(
        !shoebill_platform_align_up(
            UINT64_MAX, 4096, &value
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_ms_to_ns(1000, &value)
    );

    SB_PLATFORM_TEST(
        value == UINT64_C(1000000000)
    );

    int64_t deadline = 0;

    SB_PLATFORM_TEST(
        shoebill_platform_deadline_ns(
            1000000, 1000, &deadline
        )
    );

    SB_PLATFORM_TEST(
        deadline == INT64_C(1001000000)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_deadline_expired(
            deadline, deadline
        )
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_deadline_expired(
            deadline - 1, deadline
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_bytes_to_mib(
            SHOEBILL_MEBIBYTE
        ) == 1.0
    );

    SB_PLATFORM_TEST(
        shoebill_platform_percentage(25, 100) ==
            25.0
    );

    ShoebillMemoryInformation memory;

    SHOEBILL_PLATFORM_STRUCT_INIT(memory);

    memory.physical_total = 100;
    memory.physical_available = 25;

    SB_PLATFORM_TEST(
        shoebill_platform_memory_usage_percent(
            &memory
        ) == 75.0
    );

    ShoebillCpuUsage previous;
    ShoebillCpuUsage current;

    SHOEBILL_PLATFORM_STRUCT_INIT(previous);
    SHOEBILL_PLATFORM_STRUCT_INIT(current);

    previous.user_ns = 100;
    previous.idle_ns = 100;
    previous.timestamp_ns = 100;

    current.user_ns = 150;
    current.idle_ns = 150;
    current.timestamp_ns = 200;

    double usage = 0.0;

    SB_PLATFORM_TEST(
        shoebill_platform_cpu_usage_percent(
            &previous,
            &current,
            &usage
        )
    );

    SB_PLATFORM_TEST(usage == 50.0);

    SB_PLATFORM_TEST(
        shoebill_platform_file_flags_valid(
            SHOEBILL_OPEN_READ
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_file_flags_valid(
            SHOEBILL_OPEN_WRITE |
            SHOEBILL_OPEN_CREATE |
            SHOEBILL_OPEN_TRUNCATE
        )
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_file_flags_valid(
            SHOEBILL_OPEN_READ |
            SHOEBILL_OPEN_TRUNCATE
        )
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_file_flags_valid(
            SHOEBILL_OPEN_EXCLUSIVE |
            SHOEBILL_OPEN_READ
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_permissions_valid(0755)
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_permissions_valid(010000)
    );

    SB_PLATFORM_TEST(
        shoebill_platform_process_running(
            SHOEBILL_PROCESS_RUNNING
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_process_finished(
            SHOEBILL_PROCESS_EXITED
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_watch_requires_rescan(
            SHOEBILL_WATCH_OVERFLOW
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_watch_changes_content(
            SHOEBILL_WATCH_MODIFIED
        )
    );

    SB_PLATFORM_TEST(
        shoebill_platform_watch_changes_tree(
            SHOEBILL_WATCH_RENAMED
        )
    );

    ShoebillProcessOptions process_options;

    shoebill_platform_process_options_init(
        &process_options
    );

    SB_PLATFORM_TEST(
        process_options.timeout_ms == -1
    );

    SB_PLATFORM_TEST(
        process_options.priority ==
            SHOEBILL_PRIORITY_NORMAL
    );

    ShoebillWatcherOptions watcher_options;

    shoebill_platform_watcher_options_init(
        &watcher_options
    );

    SB_PLATFORM_TEST(
        watcher_options.latency_ms == 250
    );

    ShoebillSystemInformation system;

    shoebill_platform_system_information_init(
        &system
    );

    SB_PLATFORM_TEST(
        system.abi_version ==
            SHOEBILL_PLATFORM_ABI_VERSION
    );

    SB_PLATFORM_TEST(
        system.pointer_bits ==
            shoebill_platform_pointer_bits()
    );

    ShoebillPowerInformation power;

    shoebill_platform_power_information_init(
        &power
    );

    SB_PLATFORM_TEST(
        power.battery_percentage == -1
    );

    SB_PLATFORM_TEST(
        power.remaining_seconds == -1
    );

    SB_PLATFORM_TEST(
        !shoebill_platform_api_valid(NULL)
    );

#undef SB_PLATFORM_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    CHAR_BIT == 8,
    "Shoebill requires eight-bit bytes"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillPlatformStatus) == 4,
    "Invalid platform status ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillNativeHandle) == 8,
    "Invalid native handle ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillProcessId) == 8,
    "Invalid process identifier ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillPlatformCapabilities) == 8,
    "Invalid platform capability ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillPlatformApi, struct_size) == 0,
    "Invalid platform API layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillPlatformApi, abi_version) == 4,
    "Invalid platform ABI version layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillSystemInformation, abi_version) == 4,
    "Invalid system information ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillProcessOptions, abi_version) == 4,
    "Invalid process options ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillPlatformWatchEvent, abi_version) == 4,
    "Invalid watcher event ABI"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_PLATFORM_H */
