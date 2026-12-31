// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Application Binary Interface
 *
 * File: native/include/shoebill_abi.h
 * Standard: C17 / C++17
 * ABI version: 1.0.0
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_ABI_H
#define SHOEBILL_ABI_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <float.h>
#include <string.h>

/* ============================================================
 * ABI version
 * ============================================================ */

#define SHOEBILL_ABI_MAJOR 1
#define SHOEBILL_ABI_MINOR 0
#define SHOEBILL_ABI_PATCH 0

#define SHOEBILL_ABI_VERSION \
    ((SHOEBILL_ABI_MAJOR << 24) | \
     (SHOEBILL_ABI_MINOR << 16) | \
      SHOEBILL_ABI_PATCH)

#define SHOEBILL_ABI_VERSION_STRING "1.0.0"

#define SHOEBILL_ABI_MAGIC UINT32_C(0x53424944)

#define SHOEBILL_ABI_MAKE_VERSION(major, minor, patch) \
    ((((uint32_t)(major) & UINT32_C(0xFF)) << 24) | \
     (((uint32_t)(minor) & UINT32_C(0xFF)) << 16) | \
      ((uint32_t)(patch) & UINT32_C(0xFFFF)))

#define SHOEBILL_ABI_GET_MAJOR(version) \
    (((uint32_t)(version) >> 24) & UINT32_C(0xFF))

#define SHOEBILL_ABI_GET_MINOR(version) \
    (((uint32_t)(version) >> 16) & UINT32_C(0xFF))

#define SHOEBILL_ABI_GET_PATCH(version) \
    ((uint32_t)(version) & UINT32_C(0xFFFF))

/* ============================================================
 * Language compatibility
 * ============================================================ */

#ifdef __cplusplus

#define SHOEBILL_EXTERN_C_BEGIN extern "C" {
#define SHOEBILL_EXTERN_C_END }

#define SHOEBILL_STATIC_ASSERT(condition, message) \
    static_assert(condition, message)

#define SHOEBILL_ALIGNOF(type) alignof(type)
#define SHOEBILL_ALIGNAS(value) alignas(value)
#define SHOEBILL_THREAD_LOCAL thread_local

#else

#define SHOEBILL_EXTERN_C_BEGIN
#define SHOEBILL_EXTERN_C_END

#define SHOEBILL_STATIC_ASSERT(condition, message) \
    _Static_assert(condition, message)

#define SHOEBILL_ALIGNOF(type) _Alignof(type)
#define SHOEBILL_ALIGNAS(value) _Alignas(value)
#define SHOEBILL_THREAD_LOCAL _Thread_local

#endif

/* ============================================================
 * Compiler identification
 * ============================================================ */

#define SHOEBILL_COMPILER_UNKNOWN 0
#define SHOEBILL_COMPILER_CLANG 1
#define SHOEBILL_COMPILER_GCC 2
#define SHOEBILL_COMPILER_MSVC 3

#if defined(__clang__)

#define SHOEBILL_COMPILER SHOEBILL_COMPILER_CLANG
#define SHOEBILL_COMPILER_NAME "Clang"

#elif defined(_MSC_VER)

#define SHOEBILL_COMPILER SHOEBILL_COMPILER_MSVC
#define SHOEBILL_COMPILER_NAME "MSVC"

#elif defined(__GNUC__)

#define SHOEBILL_COMPILER SHOEBILL_COMPILER_GCC
#define SHOEBILL_COMPILER_NAME "GCC"

#else

#define SHOEBILL_COMPILER SHOEBILL_COMPILER_UNKNOWN
#define SHOEBILL_COMPILER_NAME "Unknown"

#endif

/* ============================================================
 * Symbol visibility
 * ============================================================ */

#if defined(_WIN32)

    #if defined(SHOEBILL_STATIC)

        #define SHOEBILL_API

    #elif defined(SHOEBILL_BUILD_SHARED)

        #define SHOEBILL_API __declspec(dllexport)

    #elif defined(SHOEBILL_USE_SHARED)

        #define SHOEBILL_API __declspec(dllimport)

    #else

        #define SHOEBILL_API

    #endif

    #define SHOEBILL_LOCAL
    #define SHOEBILL_CALL __cdecl

#elif defined(__GNUC__) || defined(__clang__)

    #define SHOEBILL_API \
        __attribute__((visibility("default")))

    #define SHOEBILL_LOCAL \
        __attribute__((visibility("hidden")))

    #define SHOEBILL_CALL

#else

    #define SHOEBILL_API
    #define SHOEBILL_LOCAL
    #define SHOEBILL_CALL

#endif

/* ============================================================
 * Compiler attributes
 * ============================================================ */

#if defined(__GNUC__) || defined(__clang__)

#define SHOEBILL_NORETURN \
    __attribute__((noreturn))

#define SHOEBILL_NODISCARD \
    __attribute__((warn_unused_result))

#define SHOEBILL_UNUSED \
    __attribute__((unused))

#define SHOEBILL_DEPRECATED(message) \
    __attribute__((deprecated(message)))

#define SHOEBILL_FORCE_INLINE \
    static inline __attribute__((always_inline))

#define SHOEBILL_NOINLINE \
    __attribute__((noinline))

#define SHOEBILL_LIKELY(value) \
    __builtin_expect(!!(value), 1)

#define SHOEBILL_UNLIKELY(value) \
    __builtin_expect(!!(value), 0)

#define SHOEBILL_PRINTF_FORMAT(format, arguments) \
    __attribute__((format(printf, format, arguments)))

#elif defined(_MSC_VER)

#define SHOEBILL_NORETURN __declspec(noreturn)
#define SHOEBILL_NODISCARD
#define SHOEBILL_UNUSED
#define SHOEBILL_DEPRECATED(message) \
    __declspec(deprecated(message))

#define SHOEBILL_FORCE_INLINE static __forceinline
#define SHOEBILL_NOINLINE __declspec(noinline)

#define SHOEBILL_LIKELY(value) (!!(value))
#define SHOEBILL_UNLIKELY(value) (!!(value))

#define SHOEBILL_PRINTF_FORMAT(format, arguments)

#else

#define SHOEBILL_NORETURN
#define SHOEBILL_NODISCARD
#define SHOEBILL_UNUSED
#define SHOEBILL_DEPRECATED(message)
#define SHOEBILL_FORCE_INLINE static inline
#define SHOEBILL_NOINLINE

#define SHOEBILL_LIKELY(value) (!!(value))
#define SHOEBILL_UNLIKELY(value) (!!(value))

#define SHOEBILL_PRINTF_FORMAT(format, arguments)

#endif

/* ============================================================
 * Operating system identifiers
 * ============================================================ */

#define SHOEBILL_OS_UNKNOWN 0
#define SHOEBILL_OS_LINUX 1
#define SHOEBILL_OS_DARWIN 2
#define SHOEBILL_OS_WINDOWS 3
#define SHOEBILL_OS_FREEBSD 4
#define SHOEBILL_OS_OPENBSD 5
#define SHOEBILL_OS_NETBSD 6
#define SHOEBILL_OS_DRAGONFLY 7
#define SHOEBILL_OS_SOLARIS 8
#define SHOEBILL_OS_ILLUMOS 9
#define SHOEBILL_OS_HAIKU 10
#define SHOEBILL_OS_ANDROID 11

#if defined(__ANDROID__)

#define SHOEBILL_OS SHOEBILL_OS_ANDROID
#define SHOEBILL_OS_NAME "Android"
#define SHOEBILL_POSIX 1

#elif defined(__linux__)

#define SHOEBILL_OS SHOEBILL_OS_LINUX
#define SHOEBILL_OS_NAME "Linux"
#define SHOEBILL_POSIX 1

#elif defined(__APPLE__) && defined(__MACH__)

#define SHOEBILL_OS SHOEBILL_OS_DARWIN
#define SHOEBILL_OS_NAME "Darwin"
#define SHOEBILL_POSIX 1

#elif defined(_WIN32)

#define SHOEBILL_OS SHOEBILL_OS_WINDOWS
#define SHOEBILL_OS_NAME "Windows"
#define SHOEBILL_POSIX 0

#elif defined(__FreeBSD__)

#define SHOEBILL_OS SHOEBILL_OS_FREEBSD
#define SHOEBILL_OS_NAME "FreeBSD"
#define SHOEBILL_POSIX 1

#elif defined(__OpenBSD__)

#define SHOEBILL_OS SHOEBILL_OS_OPENBSD
#define SHOEBILL_OS_NAME "OpenBSD"
#define SHOEBILL_POSIX 1

#elif defined(__NetBSD__)

#define SHOEBILL_OS SHOEBILL_OS_NETBSD
#define SHOEBILL_OS_NAME "NetBSD"
#define SHOEBILL_POSIX 1

#elif defined(__DragonFly__)

#define SHOEBILL_OS SHOEBILL_OS_DRAGONFLY
#define SHOEBILL_OS_NAME "DragonFly BSD"
#define SHOEBILL_POSIX 1

#elif defined(__sun)

#define SHOEBILL_OS SHOEBILL_OS_SOLARIS
#define SHOEBILL_OS_NAME "Solaris"
#define SHOEBILL_POSIX 1

#elif defined(__HAIKU__)

#define SHOEBILL_OS SHOEBILL_OS_HAIKU
#define SHOEBILL_OS_NAME "Haiku"
#define SHOEBILL_POSIX 1

#else

#define SHOEBILL_OS SHOEBILL_OS_UNKNOWN
#define SHOEBILL_OS_NAME "Unknown"
#define SHOEBILL_POSIX 0

#endif

/* ============================================================
 * Architecture identifiers
 * ============================================================ */

#define SHOEBILL_ARCH_UNKNOWN 0
#define SHOEBILL_ARCH_X86 1
#define SHOEBILL_ARCH_X86_64 2
#define SHOEBILL_ARCH_ARM 3
#define SHOEBILL_ARCH_ARM64 4
#define SHOEBILL_ARCH_RISCV32 5
#define SHOEBILL_ARCH_RISCV64 6
#define SHOEBILL_ARCH_PPC32 7
#define SHOEBILL_ARCH_PPC64 8
#define SHOEBILL_ARCH_MIPS32 9
#define SHOEBILL_ARCH_MIPS64 10
#define SHOEBILL_ARCH_SPARC32 11
#define SHOEBILL_ARCH_SPARC64 12
#define SHOEBILL_ARCH_LOONGARCH64 13
#define SHOEBILL_ARCH_WASM32 14
#define SHOEBILL_ARCH_WASM64 15

#if defined(__x86_64__) || defined(_M_X64)

#define SHOEBILL_ARCH SHOEBILL_ARCH_X86_64
#define SHOEBILL_ARCH_NAME "x86_64"

#elif defined(__i386__) || defined(_M_IX86)

#define SHOEBILL_ARCH SHOEBILL_ARCH_X86
#define SHOEBILL_ARCH_NAME "i386"

#elif defined(__aarch64__) || defined(_M_ARM64)

#define SHOEBILL_ARCH SHOEBILL_ARCH_ARM64
#define SHOEBILL_ARCH_NAME "arm64"

#elif defined(__arm__) || defined(_M_ARM)

#define SHOEBILL_ARCH SHOEBILL_ARCH_ARM
#define SHOEBILL_ARCH_NAME "arm"

#elif defined(__riscv) && __riscv_xlen == 64

#define SHOEBILL_ARCH SHOEBILL_ARCH_RISCV64
#define SHOEBILL_ARCH_NAME "riscv64"

#elif defined(__riscv) && __riscv_xlen == 32

#define SHOEBILL_ARCH SHOEBILL_ARCH_RISCV32
#define SHOEBILL_ARCH_NAME "riscv32"

#elif defined(__powerpc64__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_PPC64
#define SHOEBILL_ARCH_NAME "powerpc64"

#elif defined(__powerpc__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_PPC32
#define SHOEBILL_ARCH_NAME "powerpc"

#elif defined(__mips64)

#define SHOEBILL_ARCH SHOEBILL_ARCH_MIPS64
#define SHOEBILL_ARCH_NAME "mips64"

#elif defined(__mips__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_MIPS32
#define SHOEBILL_ARCH_NAME "mips"

#elif defined(__sparc__) && defined(__arch64__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_SPARC64
#define SHOEBILL_ARCH_NAME "sparc64"

#elif defined(__sparc__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_SPARC32
#define SHOEBILL_ARCH_NAME "sparc"

#elif defined(__loongarch64)

#define SHOEBILL_ARCH SHOEBILL_ARCH_LOONGARCH64
#define SHOEBILL_ARCH_NAME "loongarch64"

#elif defined(__wasm64__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_WASM64
#define SHOEBILL_ARCH_NAME "wasm64"

#elif defined(__wasm32__)

#define SHOEBILL_ARCH SHOEBILL_ARCH_WASM32
#define SHOEBILL_ARCH_NAME "wasm32"

#else

#define SHOEBILL_ARCH SHOEBILL_ARCH_UNKNOWN
#define SHOEBILL_ARCH_NAME "unknown"

#endif

/* ============================================================
 * Pointer architecture
 * ============================================================ */

#if UINTPTR_MAX == UINT64_MAX

#define SHOEBILL_POINTER_BITS 64
#define SHOEBILL_POINTER_BYTES 8

#elif UINTPTR_MAX == UINT32_MAX

#define SHOEBILL_POINTER_BITS 32
#define SHOEBILL_POINTER_BYTES 4

#else

#error "Unsupported Shoebill pointer architecture"

#endif

/* ============================================================
 * Endianness
 * ============================================================ */

#define SHOEBILL_ENDIAN_UNKNOWN 0
#define SHOEBILL_ENDIAN_LITTLE 1
#define SHOEBILL_ENDIAN_BIG 2

#if defined(__BYTE_ORDER__) && \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__

#define SHOEBILL_ENDIAN SHOEBILL_ENDIAN_LITTLE

#elif defined(__BYTE_ORDER__) && \
      __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__

#define SHOEBILL_ENDIAN SHOEBILL_ENDIAN_BIG

#elif defined(_WIN32)

#define SHOEBILL_ENDIAN SHOEBILL_ENDIAN_LITTLE

#else

#define SHOEBILL_ENDIAN SHOEBILL_ENDIAN_UNKNOWN

#endif

/* ============================================================
 * Binary formats
 * ============================================================ */

#define SHOEBILL_BINARY_UNKNOWN 0
#define SHOEBILL_BINARY_ELF 1
#define SHOEBILL_BINARY_MACHO 2
#define SHOEBILL_BINARY_PE 3
#define SHOEBILL_BINARY_WASM 4

#if defined(__APPLE__) && defined(__MACH__)

#define SHOEBILL_BINARY_FORMAT SHOEBILL_BINARY_MACHO

#elif defined(_WIN32)

#define SHOEBILL_BINARY_FORMAT SHOEBILL_BINARY_PE

#elif defined(__wasm__)

#define SHOEBILL_BINARY_FORMAT SHOEBILL_BINARY_WASM

#elif defined(__ELF__)

#define SHOEBILL_BINARY_FORMAT SHOEBILL_BINARY_ELF

#else

#define SHOEBILL_BINARY_FORMAT SHOEBILL_BINARY_UNKNOWN

#endif

/* ============================================================
 * Debug information formats
 * ============================================================ */

#define SHOEBILL_DEBUG_UNKNOWN 0
#define SHOEBILL_DEBUG_DWARF 1
#define SHOEBILL_DEBUG_PDB 2
#define SHOEBILL_DEBUG_STABS 3
#define SHOEBILL_DEBUG_CODEVIEW 4

/* ============================================================
 * Primitive ABI types
 * ============================================================ */

SHOEBILL_EXTERN_C_BEGIN

typedef int8_t   ShoebillI8;
typedef int16_t  ShoebillI16;
typedef int32_t  ShoebillI32;
typedef int64_t  ShoebillI64;

typedef uint8_t  ShoebillU8;
typedef uint16_t ShoebillU16;
typedef uint32_t ShoebillU32;
typedef uint64_t ShoebillU64;

typedef float  ShoebillF32;
typedef double ShoebillF64;

typedef uint8_t ShoebillBool;
typedef uint8_t ShoebillByte;
typedef uint32_t ShoebillChar;

typedef uintptr_t ShoebillUIntPtr;
typedef intptr_t ShoebillIntPtr;

typedef uint64_t ShoebillSize;
typedef int64_t ShoebillSignedSize;

typedef int64_t ShoebillOffset;
typedef int64_t ShoebillTimestamp;
typedef int64_t ShoebillDuration;

typedef int32_t ShoebillStatus;
typedef int32_t ShoebillDescriptor;
typedef int32_t ShoebillProcessId;

typedef uint64_t ShoebillId;
typedef uint64_t ShoebillHandle;
typedef uint64_t ShoebillGeneration;
typedef uint64_t ShoebillSequence;

typedef void *ShoebillPointer;
typedef const void *ShoebillConstPointer;

#define SHOEBILL_FALSE UINT8_C(0)
#define SHOEBILL_TRUE UINT8_C(1)

#define SHOEBILL_INVALID_ID UINT64_C(0)
#define SHOEBILL_INVALID_HANDLE UINT64_C(0)
#define SHOEBILL_INVALID_DESCRIPTOR INT32_C(-1)
#define SHOEBILL_INVALID_TIMESTAMP INT64_C(-1)

#define SHOEBILL_TIMEOUT_INFINITE INT64_C(-1)
#define SHOEBILL_TIMEOUT_IMMEDIATE INT64_C(0)

/* ============================================================
 * ABI validation
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    CHAR_BIT == 8,
    "Shoebill requires eight-bit bytes"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillI8) == 1,
    "Invalid i8 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillI16) == 2,
    "Invalid i16 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillI32) == 4,
    "Invalid i32 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillI64) == 8,
    "Invalid i64 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillU8) == 1,
    "Invalid u8 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillU16) == 2,
    "Invalid u16 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillU32) == 4,
    "Invalid u32 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillU64) == 8,
    "Invalid u64 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillF32) == 4,
    "Invalid f32 ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillF64) == 8,
    "Invalid f64 ABI"
);

SHOEBILL_STATIC_ASSERT(
    FLT_RADIX == 2 &&
    FLT_MANT_DIG == 24 &&
    FLT_MAX_EXP == 128,
    "Shoebill requires binary32 floating point"
);

SHOEBILL_STATIC_ASSERT(
    DBL_MANT_DIG == 53 &&
    DBL_MAX_EXP == 1024,
    "Shoebill requires binary64 floating point"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillBool) == 1,
    "Invalid boolean ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillChar) == 4,
    "Invalid Unicode scalar ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillSize) == 8,
    "Invalid size ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillHandle) == 8,
    "Invalid handle ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(void *) == SHOEBILL_POINTER_BYTES,
    "Invalid pointer ABI"
);

/* ============================================================
 * Common status codes
 *
 * These are normalized ABI statuses.
 * Backend-specific statuses must be translated explicitly.
 * ============================================================ */

enum {
    SHOEBILL_STATUS_OK = 0,

    SHOEBILL_STATUS_EOF = 1,
    SHOEBILL_STATUS_PENDING = 2,
    SHOEBILL_STATUS_PARTIAL = 3,
    SHOEBILL_STATUS_UNCHANGED = 4,
    SHOEBILL_STATUS_CANCELLED = 5,

    SHOEBILL_STATUS_ERROR = -1,
    SHOEBILL_STATUS_INVALID_ARGUMENT = -2,
    SHOEBILL_STATUS_NO_MEMORY = -3,
    SHOEBILL_STATUS_NOT_FOUND = -4,
    SHOEBILL_STATUS_PERMISSION_DENIED = -5,
    SHOEBILL_STATUS_UNSUPPORTED = -6,
    SHOEBILL_STATUS_NOT_INITIALIZED = -7,
    SHOEBILL_STATUS_ALREADY_INITIALIZED = -8,
    SHOEBILL_STATUS_BUSY = -9,
    SHOEBILL_STATUS_TIMEOUT = -10,
    SHOEBILL_STATUS_WOULD_BLOCK = -11,
    SHOEBILL_STATUS_INTERRUPTED = -12,
    SHOEBILL_STATUS_OVERFLOW = -13,
    SHOEBILL_STATUS_UNDERFLOW = -14,
    SHOEBILL_STATUS_BUFFER_TOO_SMALL = -15,
    SHOEBILL_STATUS_INVALID_STATE = -16,
    SHOEBILL_STATUS_INVALID_HANDLE = -17,
    SHOEBILL_STATUS_INVALID_ENCODING = -18,
    SHOEBILL_STATUS_INVALID_FORMAT = -19,
    SHOEBILL_STATUS_INVALID_PATH = -20,
    SHOEBILL_STATUS_IO_ERROR = -21,
    SHOEBILL_STATUS_PROTOCOL_ERROR = -22,
    SHOEBILL_STATUS_CONNECTION_ERROR = -23,
    SHOEBILL_STATUS_CONNECTION_CLOSED = -24,
    SHOEBILL_STATUS_LIMIT_REACHED = -25,
    SHOEBILL_STATUS_ABI_MISMATCH = -26,
    SHOEBILL_STATUS_VERSION_MISMATCH = -27,
    SHOEBILL_STATUS_WRONG_THREAD = -28,
    SHOEBILL_STATUS_NOT_IMPLEMENTED = -29,
    SHOEBILL_STATUS_ALREADY_EXISTS = -30,
    SHOEBILL_STATUS_READ_ONLY = -31,
    SHOEBILL_STATUS_BROKEN_PIPE = -32,
    SHOEBILL_STATUS_RESOURCE_EXHAUSTED = -33,
    SHOEBILL_STATUS_INTERNAL_ERROR = -34,
    SHOEBILL_STATUS_CHECKSUM_ERROR = -35,
    SHOEBILL_STATUS_TRUNCATED = -36,
    SHOEBILL_STATUS_STALE_HANDLE = -37,
    SHOEBILL_STATUS_CANCELLED_ERROR = -38
};

/* ============================================================
 * Error domains
 * ============================================================ */

enum {
    SHOEBILL_ERROR_DOMAIN_NONE = 0,
    SHOEBILL_ERROR_DOMAIN_ABI = 1,
    SHOEBILL_ERROR_DOMAIN_SYSTEM = 2,
    SHOEBILL_ERROR_DOMAIN_MEMORY = 3,
    SHOEBILL_ERROR_DOMAIN_FILESYSTEM = 4,
    SHOEBILL_ERROR_DOMAIN_PROCESS = 5,
    SHOEBILL_ERROR_DOMAIN_TERMINAL = 6,
    SHOEBILL_ERROR_DOMAIN_COMPILER = 7,
    SHOEBILL_ERROR_DOMAIN_DEBUGGER = 8,
    SHOEBILL_ERROR_DOMAIN_GRAPHICS = 9,
    SHOEBILL_ERROR_DOMAIN_FONT = 10,
    SHOEBILL_ERROR_DOMAIN_CLIPBOARD = 11,
    SHOEBILL_ERROR_DOMAIN_DIALOG = 12,
    SHOEBILL_ERROR_DOMAIN_NETWORK = 13,
    SHOEBILL_ERROR_DOMAIN_WATCHER = 14,
    SHOEBILL_ERROR_DOMAIN_THREAD = 15,
    SHOEBILL_ERROR_DOMAIN_TIME = 16,
    SHOEBILL_ERROR_DOMAIN_PLATFORM = 17,
    SHOEBILL_ERROR_DOMAIN_EXTENSION = 18,
    SHOEBILL_ERROR_DOMAIN_RUNTIME = 19,
    SHOEBILL_ERROR_DOMAIN_LSP = 20,
    SHOEBILL_ERROR_DOMAIN_GIT = 21,
    SHOEBILL_ERROR_DOMAIN_LAUNCHER = 22
};

/* ============================================================
 * Native error domains
 * ============================================================ */

enum {
    SHOEBILL_NATIVE_ERROR_NONE = 0,
    SHOEBILL_NATIVE_ERROR_ERRNO = 1,
    SHOEBILL_NATIVE_ERROR_WIN32 = 2,
    SHOEBILL_NATIVE_ERROR_WINSOCK = 3,
    SHOEBILL_NATIVE_ERROR_MACH = 4,
    SHOEBILL_NATIVE_ERROR_SDL = 5,
    SHOEBILL_NATIVE_ERROR_DAP = 6,
    SHOEBILL_NATIVE_ERROR_JSONRPC = 7,
    SHOEBILL_NATIVE_ERROR_EXIT_CODE = 8,
    SHOEBILL_NATIVE_ERROR_SIGNAL = 9
};

/* ============================================================
 * Component identifiers
 * ============================================================ */

enum {
    SHOEBILL_COMPONENT_UNKNOWN = 0,
    SHOEBILL_COMPONENT_CORE = 1,
    SHOEBILL_COMPONENT_PLATFORM = 2,
    SHOEBILL_COMPONENT_MEMORY = 3,
    SHOEBILL_COMPONENT_FILESYSTEM = 4,
    SHOEBILL_COMPONENT_PROCESS = 5,
    SHOEBILL_COMPONENT_THREAD = 6,
    SHOEBILL_COMPONENT_SOCKET = 7,
    SHOEBILL_COMPONENT_TIME = 8,
    SHOEBILL_COMPONENT_WATCHER = 9,
    SHOEBILL_COMPONENT_GRAPHICS = 10,
    SHOEBILL_COMPONENT_FONT = 11,
    SHOEBILL_COMPONENT_TERMINAL = 12,
    SHOEBILL_COMPONENT_COMPILER = 13,
    SHOEBILL_COMPONENT_DEBUGGER = 14,
    SHOEBILL_COMPONENT_CLIPBOARD = 15,
    SHOEBILL_COMPONENT_DIALOG = 16,
    SHOEBILL_COMPONENT_DESKTOP = 17,
    SHOEBILL_COMPONENT_LAUNCHER = 18,
    SHOEBILL_COMPONENT_EXTENSION = 19,
    SHOEBILL_COMPONENT_LSP = 20,
    SHOEBILL_COMPONENT_GIT = 21
};

/* ============================================================
 * Backend identifiers
 * ============================================================ */

enum {
    SHOEBILL_BACKEND_UNKNOWN = 0,
    SHOEBILL_BACKEND_GENERIC = 1,
    SHOEBILL_BACKEND_POSIX = 2,
    SHOEBILL_BACKEND_LINUX = 3,
    SHOEBILL_BACKEND_DARWIN = 4,
    SHOEBILL_BACKEND_WINDOWS = 5,
    SHOEBILL_BACKEND_FREEBSD = 6,
    SHOEBILL_BACKEND_SDL3 = 7,
    SHOEBILL_BACKEND_SDL3_TTF = 8,
    SHOEBILL_BACKEND_KQUEUE = 9,
    SHOEBILL_BACKEND_INOTIFY = 10,
    SHOEBILL_BACKEND_FSEVENTS = 11,
    SHOEBILL_BACKEND_READ_DIRECTORY_CHANGES = 12,
    SHOEBILL_BACKEND_POLLING = 13,
    SHOEBILL_BACKEND_LLDB_DAP = 14,
    SHOEBILL_BACKEND_GDB_DAP = 15,
    SHOEBILL_BACKEND_PTY = 16,
    SHOEBILL_BACKEND_CONPTY = 17,
    SHOEBILL_BACKEND_WINSOCK = 18,
    SHOEBILL_BACKEND_APPKIT = 19,
    SHOEBILL_BACKEND_WIN32 = 20,
    SHOEBILL_BACKEND_X11 = 21,
    SHOEBILL_BACKEND_WAYLAND = 22,
    SHOEBILL_BACKEND_SOFTWARE = 23,
    SHOEBILL_BACKEND_METAL = 24,
    SHOEBILL_BACKEND_VULKAN = 25,
    SHOEBILL_BACKEND_OPENGL = 26,
    SHOEBILL_BACKEND_DIRECT3D = 27,
    SHOEBILL_BACKEND_LLVM = 28
};

/* ============================================================
 * Capability flags
 * ============================================================ */

typedef uint64_t ShoebillCapabilities;

#define SHOEBILL_CAP_NONE UINT64_C(0)

#define SHOEBILL_CAP_MEMORY \
    (UINT64_C(1) << 0)

#define SHOEBILL_CAP_FILESYSTEM \
    (UINT64_C(1) << 1)

#define SHOEBILL_CAP_PROCESS \
    (UINT64_C(1) << 2)

#define SHOEBILL_CAP_THREADS \
    (UINT64_C(1) << 3)

#define SHOEBILL_CAP_ATOMICS \
    (UINT64_C(1) << 4)

#define SHOEBILL_CAP_MUTEX \
    (UINT64_C(1) << 5)

#define SHOEBILL_CAP_CONDITION_VARIABLE \
    (UINT64_C(1) << 6)

#define SHOEBILL_CAP_SOCKET \
    (UINT64_C(1) << 7)

#define SHOEBILL_CAP_TCP \
    (UINT64_C(1) << 8)

#define SHOEBILL_CAP_UDP \
    (UINT64_C(1) << 9)

#define SHOEBILL_CAP_IPV6 \
    (UINT64_C(1) << 10)

#define SHOEBILL_CAP_UNIX_SOCKET \
    (UINT64_C(1) << 11)

#define SHOEBILL_CAP_MONOTONIC_CLOCK \
    (UINT64_C(1) << 12)

#define SHOEBILL_CAP_HIGH_RESOLUTION_CLOCK \
    (UINT64_C(1) << 13)

#define SHOEBILL_CAP_FILESYSTEM_WATCHER \
    (UINT64_C(1) << 14)

#define SHOEBILL_CAP_NATIVE_WATCHER \
    (UINT64_C(1) << 15)

#define SHOEBILL_CAP_RECURSIVE_WATCHER \
    (UINT64_C(1) << 16)

#define SHOEBILL_CAP_GRAPHICS \
    (UINT64_C(1) << 17)

#define SHOEBILL_CAP_SOFTWARE_RENDERING \
    (UINT64_C(1) << 18)

#define SHOEBILL_CAP_GPU_RENDERING \
    (UINT64_C(1) << 19)

#define SHOEBILL_CAP_HIDPI \
    (UINT64_C(1) << 20)

#define SHOEBILL_CAP_MULTIPLE_DISPLAYS \
    (UINT64_C(1) << 21)

#define SHOEBILL_CAP_FONT_RENDERING \
    (UINT64_C(1) << 22)

#define SHOEBILL_CAP_UNICODE \
    (UINT64_C(1) << 23)

#define SHOEBILL_CAP_TERMINAL \
    (UINT64_C(1) << 24)

#define SHOEBILL_CAP_PTY \
    (UINT64_C(1) << 25)

#define SHOEBILL_CAP_CONPTY \
    (UINT64_C(1) << 26)

#define SHOEBILL_CAP_COMPILER \
    (UINT64_C(1) << 27)

#define SHOEBILL_CAP_LLVM \
    (UINT64_C(1) << 28)

#define SHOEBILL_CAP_DEBUGGER \
    (UINT64_C(1) << 29)

#define SHOEBILL_CAP_DAP \
    (UINT64_C(1) << 30)

#define SHOEBILL_CAP_DWARF \
    (UINT64_C(1) << 31)

#define SHOEBILL_CAP_CLIPBOARD \
    (UINT64_C(1) << 32)

#define SHOEBILL_CAP_PRIMARY_SELECTION \
    (UINT64_C(1) << 33)

#define SHOEBILL_CAP_NATIVE_DIALOG \
    (UINT64_C(1) << 34)

#define SHOEBILL_CAP_DARK_MODE \
    (UINT64_C(1) << 35)

#define SHOEBILL_CAP_DESKTOP_INTEGRATION \
    (UINT64_C(1) << 36)

#define SHOEBILL_CAP_ACCESSIBILITY \
    (UINT64_C(1) << 37)

#define SHOEBILL_CAP_NOTIFICATIONS \
    (UINT64_C(1) << 38)

#define SHOEBILL_CAP_DYNAMIC_LIBRARY \
    (UINT64_C(1) << 39)

#define SHOEBILL_CAP_EXTENSIONS \
    (UINT64_C(1) << 40)

#define SHOEBILL_CAP_LSP \
    (UINT64_C(1) << 41)

#define SHOEBILL_CAP_GIT \
    (UINT64_C(1) << 42)

#define SHOEBILL_CAP_MEMORY_MAPPING \
    (UINT64_C(1) << 43)

#define SHOEBILL_CAP_SHARED_MEMORY \
    (UINT64_C(1) << 44)

#define SHOEBILL_CAP_FILE_LOCKING \
    (UINT64_C(1) << 45)

#define SHOEBILL_CAP_ATOMIC_RENAME \
    (UINT64_C(1) << 46)

#define SHOEBILL_CAP_ASYNC_IO \
    (UINT64_C(1) << 47)

#define SHOEBILL_CAP_HEADLESS \
    (UINT64_C(1) << 48)

#define SHOEBILL_CAP_PORTABLE_MODE \
    (UINT64_C(1) << 49)

#define SHOEBILL_CAP_SAFE_MODE \
    (UINT64_C(1) << 50)

#define SHOEBILL_CAP_KNOWN_MASK \
    ((UINT64_C(1) << 51) - UINT64_C(1))

/* ============================================================
 * ABI limits
 * ============================================================ */

#define SHOEBILL_ABI_MAX_PATH 4096
#define SHOEBILL_ABI_MAX_NAME 256
#define SHOEBILL_ABI_MAX_VERSION 64
#define SHOEBILL_ABI_MAX_ERROR_MESSAGE 1024
#define SHOEBILL_ABI_MAX_ARGUMENTS 4096

#define SHOEBILL_ABI_MAX_MESSAGE_SIZE \
    UINT64_C(16777216)

#define SHOEBILL_ABI_MAX_BUFFER_SIZE \
    UINT64_C(1073741824)

/* ============================================================
 * Memory ownership
 * ============================================================ */

enum {
    SHOEBILL_OWNERSHIP_NONE = 0,
    SHOEBILL_OWNERSHIP_BORROWED = 1,
    SHOEBILL_OWNERSHIP_OWNED = 2,
    SHOEBILL_OWNERSHIP_SHARED = 3,
    SHOEBILL_OWNERSHIP_STATIC = 4,
    SHOEBILL_OWNERSHIP_TRANSFERRED = 5
};

/* ============================================================
 * Memory flags
 * ============================================================ */

#define SHOEBILL_MEMORY_READABLE UINT32_C(1)
#define SHOEBILL_MEMORY_WRITABLE UINT32_C(2)
#define SHOEBILL_MEMORY_EXECUTABLE UINT32_C(4)
#define SHOEBILL_MEMORY_ZEROED UINT32_C(8)
#define SHOEBILL_MEMORY_ALIGNED UINT32_C(16)
#define SHOEBILL_MEMORY_MAPPED UINT32_C(32)
#define SHOEBILL_MEMORY_SHARED UINT32_C(64)
#define SHOEBILL_MEMORY_SECURE UINT32_C(128)

/* ============================================================
 * Text encodings
 * ============================================================ */

enum {
    SHOEBILL_ENCODING_UNKNOWN = 0,
    SHOEBILL_ENCODING_ASCII = 1,
    SHOEBILL_ENCODING_UTF8 = 2,
    SHOEBILL_ENCODING_UTF16_LE = 3,
    SHOEBILL_ENCODING_UTF16_BE = 4,
    SHOEBILL_ENCODING_UTF32_LE = 5,
    SHOEBILL_ENCODING_UTF32_BE = 6,
    SHOEBILL_ENCODING_LATIN1 = 7,
    SHOEBILL_ENCODING_WINDOWS1252 = 8,
    SHOEBILL_ENCODING_BINARY = 9
};

enum {
    SHOEBILL_LINE_ENDING_UNKNOWN = 0,
    SHOEBILL_LINE_ENDING_LF = 1,
    SHOEBILL_LINE_ENDING_CRLF = 2,
    SHOEBILL_LINE_ENDING_CR = 3,
    SHOEBILL_LINE_ENDING_MIXED = 4
};

/* ============================================================
 * Byte views
 *
 * Length is expressed in bytes.
 * A null pointer is valid only for an empty view.
 * ============================================================ */

typedef struct ShoebillByteView {
    const uint8_t *data;
    uint64_t length;
} ShoebillByteView;

typedef struct ShoebillMutableByteView {
    uint8_t *data;
    uint64_t length;
} ShoebillMutableByteView;

/* ============================================================
 * String views
 *
 * UTF-8 by convention.
 * NUL termination is not required.
 * Not an alias for the Vitte runtime String representation.
 * ============================================================ */

typedef struct ShoebillStringView {
    const char *data;
    uint64_t length;
} ShoebillStringView;

typedef struct ShoebillMutableStringView {
    char *data;
    uint64_t length;
} ShoebillMutableStringView;

/* ============================================================
 * Generic slices
 * ============================================================ */

typedef struct ShoebillSlice {
    const void *data;
    uint64_t length;
    uint64_t element_size;
} ShoebillSlice;

typedef struct ShoebillMutableSlice {
    void *data;
    uint64_t length;
    uint64_t element_size;
} ShoebillMutableSlice;

/* ============================================================
 * Buffer structures
 * ============================================================ */

typedef struct ShoebillBuffer {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
    uint32_t ownership;
    uint32_t flags;
} ShoebillBuffer;

typedef struct ShoebillStringBuffer {
    char *data;
    uint64_t length;
    uint64_t capacity;
    uint32_t encoding;
    uint32_t ownership;
} ShoebillStringBuffer;

/* ============================================================
 * Allocation interface
 * ============================================================ */

typedef void *(SHOEBILL_CALL *ShoebillAllocateFn)(
    void *context,
    uint64_t size,
    uint64_t alignment
);

typedef void *(SHOEBILL_CALL *ShoebillReallocateFn)(
    void *context,
    void *pointer,
    uint64_t old_size,
    uint64_t new_size,
    uint64_t alignment
);

typedef void (SHOEBILL_CALL *ShoebillDeallocateFn)(
    void *context,
    void *pointer,
    uint64_t size,
    uint64_t alignment
);

typedef struct ShoebillAllocator {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillAllocateFn allocate;
    ShoebillReallocateFn reallocate;
    ShoebillDeallocateFn deallocate;

    uint64_t reserved[4];
} ShoebillAllocator;

/* ============================================================
 * Owned memory
 *
 * Memory must be released by its originating allocator.
 * ============================================================ */

typedef struct ShoebillOwnedMemory {
    void *data;
    uint64_t size;
    uint64_t alignment;

    const ShoebillAllocator *allocator;

    uint32_t flags;
    uint32_t reserved;
} ShoebillOwnedMemory;

/* ============================================================
 * Error information
 * ============================================================ */

typedef struct ShoebillError {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    uint32_t domain;

    int64_t native_code;

    uint32_t native_domain;
    uint32_t component;

    int64_t timestamp_ns;

    char message[SHOEBILL_ABI_MAX_ERROR_MESSAGE];
} ShoebillError;

/* ============================================================
 * Operation results
 * ============================================================ */

typedef struct ShoebillResult {
    int32_t status;
    uint32_t flags;

    uint64_t value;
    uint64_t transferred;
} ShoebillResult;

typedef struct ShoebillPointerResult {
    int32_t status;
    uint32_t flags;

    void *pointer;
    uint64_t size;
} ShoebillPointerResult;

typedef struct ShoebillTransferResult {
    int32_t status;
    uint32_t flags;

    uint64_t requested;
    uint64_t transferred;
    uint64_t remaining;
} ShoebillTransferResult;

/* ============================================================
 * Resource handle representation
 *
 * High 32 bits: generation
 * Low 32 bits: slot + 1
 * Zero is always invalid.
 * ============================================================ */

typedef struct ShoebillHandleParts {
    uint32_t slot;
    uint32_t generation;
} ShoebillHandleParts;

/* ============================================================
 * ABI descriptor
 * ============================================================ */

typedef struct ShoebillAbiDescriptor {
    uint32_t struct_size;
    uint32_t magic;

    uint32_t abi_version;
    uint32_t minimum_abi_version;

    uint32_t operating_system;
    uint32_t architecture;
    uint32_t compiler;
    uint32_t binary_format;

    uint32_t pointer_bits;
    uint32_t endianness;
    uint32_t pointer_alignment;
    uint32_t maximum_alignment;

    uint32_t bool_size;
    uint32_t char_size;
    uint32_t size_size;
    uint32_t handle_size;

    uint64_t capabilities;

    char implementation[SHOEBILL_ABI_MAX_NAME];
    char version[SHOEBILL_ABI_MAX_VERSION];

    uint64_t reserved[8];
} ShoebillAbiDescriptor;

/* ============================================================
 * Component descriptor
 * ============================================================ */

typedef struct ShoebillComponentDescriptor {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t component;
    uint32_t backend;

    uint32_t version;
    uint32_t flags;

    uint64_t capabilities;

    char name[SHOEBILL_ABI_MAX_NAME];
    char backend_name[SHOEBILL_ABI_MAX_NAME];
    char version_string[SHOEBILL_ABI_MAX_VERSION];

    uint64_t reserved[8];
} ShoebillComponentDescriptor;

/* ============================================================
 * Component lifecycle
 * ============================================================ */

enum {
    SHOEBILL_COMPONENT_STATE_UNINITIALIZED = 0,
    SHOEBILL_COMPONENT_STATE_INITIALIZING = 1,
    SHOEBILL_COMPONENT_STATE_READY = 2,
    SHOEBILL_COMPONENT_STATE_RUNNING = 3,
    SHOEBILL_COMPONENT_STATE_PAUSED = 4,
    SHOEBILL_COMPONENT_STATE_STOPPING = 5,
    SHOEBILL_COMPONENT_STATE_STOPPED = 6,
    SHOEBILL_COMPONENT_STATE_FAILED = 7
};

/* ============================================================
 * Component flags
 * ============================================================ */

#define SHOEBILL_COMPONENT_FLAG_NONE UINT32_C(0)
#define SHOEBILL_COMPONENT_FLAG_REQUIRED UINT32_C(1)
#define SHOEBILL_COMPONENT_FLAG_OPTIONAL UINT32_C(2)
#define SHOEBILL_COMPONENT_FLAG_NATIVE UINT32_C(4)
#define SHOEBILL_COMPONENT_FLAG_THREAD_SAFE UINT32_C(8)
#define SHOEBILL_COMPONENT_FLAG_MAIN_THREAD UINT32_C(16)
#define SHOEBILL_COMPONENT_FLAG_ASYNCHRONOUS UINT32_C(32)
#define SHOEBILL_COMPONENT_FLAG_EXPERIMENTAL UINT32_C(64)

/* ============================================================
 * Callback interfaces
 * ============================================================ */

typedef void (SHOEBILL_CALL *ShoebillCallback)(
    void *context
);

typedef int32_t (SHOEBILL_CALL *ShoebillStatusCallback)(
    void *context
);

typedef void (SHOEBILL_CALL *ShoebillCompletionCallback)(
    void *context,
    int32_t status,
    uint64_t value
);

typedef void (SHOEBILL_CALL *ShoebillErrorCallback)(
    void *context,
    const ShoebillError *error
);

typedef void (SHOEBILL_CALL *ShoebillDataCallback)(
    void *context,
    const uint8_t *data,
    uint64_t length
);

typedef ShoebillBool (SHOEBILL_CALL *ShoebillCancelCallback)(
    void *context
);

typedef void (SHOEBILL_CALL *ShoebillProgressCallback)(
    void *context,
    uint64_t completed,
    uint64_t total
);

/* ============================================================
 * Logging
 * ============================================================ */

enum {
    SHOEBILL_LOG_TRACE = 0,
    SHOEBILL_LOG_DEBUG = 1,
    SHOEBILL_LOG_INFORMATION = 2,
    SHOEBILL_LOG_WARNING = 3,
    SHOEBILL_LOG_ERROR = 4,
    SHOEBILL_LOG_CRITICAL = 5,
    SHOEBILL_LOG_DISABLED = 6
};

typedef struct ShoebillLogRecord {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t level;
    uint32_t component;

    int64_t timestamp_ns;
    uint64_t thread_id;

    ShoebillStringView category;
    ShoebillStringView message;
    ShoebillStringView source_file;

    uint32_t source_line;
    uint32_t reserved;
} ShoebillLogRecord;

typedef void (SHOEBILL_CALL *ShoebillLogCallback)(
    void *context,
    const ShoebillLogRecord *record
);

/* ============================================================
 * Geometry
 * ============================================================ */

typedef struct ShoebillPoint {
    int32_t x;
    int32_t y;
} ShoebillPoint;

typedef struct ShoebillSize2D {
    int32_t width;
    int32_t height;
} ShoebillSize2D;

typedef struct ShoebillRectangle {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} ShoebillRectangle;

typedef struct ShoebillFloatPoint {
    float x;
    float y;
} ShoebillFloatPoint;

typedef struct ShoebillFloatRectangle {
    float x;
    float y;
    float width;
    float height;
} ShoebillFloatRectangle;

typedef struct ShoebillColor {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} ShoebillColor;

typedef struct ShoebillInsets {
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t left;
} ShoebillInsets;

/* ============================================================
 * Editor positions
 *
 * Lines and columns are zero-based.
 * Byte offsets refer to the underlying UTF-8 document.
 * ============================================================ */

typedef struct ShoebillTextPosition {
    uint64_t line;
    uint64_t column;
    uint64_t byte_offset;
} ShoebillTextPosition;

typedef struct ShoebillTextRange {
    ShoebillTextPosition start;
    ShoebillTextPosition end;
} ShoebillTextRange;

typedef struct ShoebillByteRange {
    uint64_t offset;
    uint64_t length;
} ShoebillByteRange;

typedef struct ShoebillTextEdit {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillByteRange range;
    ShoebillStringView replacement;

    uint64_t document_generation;
    uint32_t flags;
    uint32_t reserved;
} ShoebillTextEdit;

/* ============================================================
 * Diagnostic structures
 * ============================================================ */

enum {
    SHOEBILL_DIAGNOSTIC_UNKNOWN = 0,
    SHOEBILL_DIAGNOSTIC_ERROR = 1,
    SHOEBILL_DIAGNOSTIC_WARNING = 2,
    SHOEBILL_DIAGNOSTIC_INFORMATION = 3,
    SHOEBILL_DIAGNOSTIC_HINT = 4
};

typedef struct ShoebillDiagnostic {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t severity;
    uint32_t flags;

    ShoebillTextRange range;

    ShoebillStringView path;
    ShoebillStringView code;
    ShoebillStringView source;
    ShoebillStringView message;

    uint64_t document_generation;
    uint64_t reserved[4];
} ShoebillDiagnostic;

/* ============================================================
 * Event categories
 * ============================================================ */

enum {
    SHOEBILL_EVENT_CATEGORY_NONE = 0,
    SHOEBILL_EVENT_CATEGORY_APPLICATION = 1,
    SHOEBILL_EVENT_CATEGORY_WINDOW = 2,
    SHOEBILL_EVENT_CATEGORY_KEYBOARD = 3,
    SHOEBILL_EVENT_CATEGORY_MOUSE = 4,
    SHOEBILL_EVENT_CATEGORY_TEXT = 5,
    SHOEBILL_EVENT_CATEGORY_DOCUMENT = 6,
    SHOEBILL_EVENT_CATEGORY_FILESYSTEM = 7,
    SHOEBILL_EVENT_CATEGORY_PROCESS = 8,
    SHOEBILL_EVENT_CATEGORY_TERMINAL = 9,
    SHOEBILL_EVENT_CATEGORY_COMPILER = 10,
    SHOEBILL_EVENT_CATEGORY_DEBUGGER = 11,
    SHOEBILL_EVENT_CATEGORY_CLIPBOARD = 12,
    SHOEBILL_EVENT_CATEGORY_DIALOG = 13,
    SHOEBILL_EVENT_CATEGORY_NETWORK = 14,
    SHOEBILL_EVENT_CATEGORY_TIMER = 15,
    SHOEBILL_EVENT_CATEGORY_EXTENSION = 16,
    SHOEBILL_EVENT_CATEGORY_PLATFORM = 17,
    SHOEBILL_EVENT_CATEGORY_USER = 18
};

/* ============================================================
 * Event flags
 * ============================================================ */

#define SHOEBILL_EVENT_FLAG_NONE UINT32_C(0)
#define SHOEBILL_EVENT_FLAG_SYNTHETIC UINT32_C(1)
#define SHOEBILL_EVENT_FLAG_REPEAT UINT32_C(2)
#define SHOEBILL_EVENT_FLAG_ASYNC UINT32_C(4)
#define SHOEBILL_EVENT_FLAG_CANCELLED UINT32_C(8)
#define SHOEBILL_EVENT_FLAG_COALESCED UINT32_C(16)
#define SHOEBILL_EVENT_FLAG_OVERFLOW UINT32_C(32)

/* ============================================================
 * Generic event header
 * ============================================================ */

typedef struct ShoebillEventHeader {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t category;
    uint32_t type;

    uint32_t flags;
    uint32_t source;

    uint64_t sequence;
    int64_t timestamp_ns;

    ShoebillHandle target;
} ShoebillEventHeader;

/* ============================================================
 * Generic event
 *
 * Payload is borrowed for the duration of dispatch.
 * ============================================================ */

typedef struct ShoebillEvent {
    ShoebillEventHeader header;

    const void *payload;
    uint64_t payload_size;

    uint64_t reserved[2];
} ShoebillEvent;

typedef void (SHOEBILL_CALL *ShoebillEventCallback)(
    void *context,
    const ShoebillEvent *event
);

/* ============================================================
 * Keyboard modifiers
 * ============================================================ */

#define SHOEBILL_MOD_NONE UINT32_C(0)
#define SHOEBILL_MOD_SHIFT UINT32_C(1)
#define SHOEBILL_MOD_CONTROL UINT32_C(2)
#define SHOEBILL_MOD_ALT UINT32_C(4)
#define SHOEBILL_MOD_SUPER UINT32_C(8)
#define SHOEBILL_MOD_CAPS_LOCK UINT32_C(16)
#define SHOEBILL_MOD_NUM_LOCK UINT32_C(32)
#define SHOEBILL_MOD_ALT_GR UINT32_C(64)

/* ============================================================
 * Keyboard events
 * ============================================================ */

typedef struct ShoebillKeyboardEvent {
    uint32_t keycode;
    uint32_t scancode;
    uint32_t modifiers;

    ShoebillBool pressed;
    ShoebillBool repeated;

    uint8_t reserved[2];
} ShoebillKeyboardEvent;

/* ============================================================
 * Mouse events
 * ============================================================ */

enum {
    SHOEBILL_MOUSE_BUTTON_NONE = 0,
    SHOEBILL_MOUSE_BUTTON_LEFT = 1,
    SHOEBILL_MOUSE_BUTTON_MIDDLE = 2,
    SHOEBILL_MOUSE_BUTTON_RIGHT = 3,
    SHOEBILL_MOUSE_BUTTON_X1 = 4,
    SHOEBILL_MOUSE_BUTTON_X2 = 5
};

typedef struct ShoebillMouseEvent {
    float x;
    float y;

    float delta_x;
    float delta_y;

    float wheel_x;
    float wheel_y;

    uint32_t button;
    uint32_t buttons;
    uint32_t modifiers;

    ShoebillBool pressed;
    uint8_t clicks;
    uint8_t reserved[2];
} ShoebillMouseEvent;

/* ============================================================
 * Window information
 * ============================================================ */

typedef struct ShoebillWindowInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillHandle handle;

    int32_t x;
    int32_t y;

    int32_t width;
    int32_t height;

    int32_t pixel_width;
    int32_t pixel_height;

    float scale_x;
    float scale_y;

    ShoebillBool focused;
    ShoebillBool visible;
    ShoebillBool minimized;
    ShoebillBool maximized;
    ShoebillBool fullscreen;

    uint8_t reserved[3];
} ShoebillWindowInformation;

/* ============================================================
 * Filesystem types
 * ============================================================ */

enum {
    SHOEBILL_FILE_UNKNOWN = 0,
    SHOEBILL_FILE_REGULAR = 1,
    SHOEBILL_FILE_DIRECTORY = 2,
    SHOEBILL_FILE_SYMLINK = 3,
    SHOEBILL_FILE_OTHER = 4,
    SHOEBILL_FILE_SOCKET = 5,
    SHOEBILL_FILE_FIFO = 6,
    SHOEBILL_FILE_CHARACTER_DEVICE = 7,
    SHOEBILL_FILE_BLOCK_DEVICE = 8
};

/* ============================================================
 * Filesystem event types
 * ============================================================ */

enum {
    SHOEBILL_WATCH_EVENT_NONE = 0,
    SHOEBILL_WATCH_EVENT_CREATED = 1,
    SHOEBILL_WATCH_EVENT_MODIFIED = 2,
    SHOEBILL_WATCH_EVENT_DELETED = 3,
    SHOEBILL_WATCH_EVENT_RENAMED = 4,
    SHOEBILL_WATCH_EVENT_ATTRIBUTES = 5,
    SHOEBILL_WATCH_EVENT_REPLACED = 6,
    SHOEBILL_WATCH_EVENT_OVERFLOW = 7,
    SHOEBILL_WATCH_EVENT_ERROR = 8,
    SHOEBILL_WATCH_EVENT_ROOT_LOST = 9,
    SHOEBILL_WATCH_EVENT_ROOT_RESTORED = 10,
    SHOEBILL_WATCH_EVENT_DIRECTORY_CHANGED = 11,
    SHOEBILL_WATCH_EVENT_REVOKED = 12
};

typedef struct ShoebillFilesystemEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t watch_id;
    int32_t event_type;

    int32_t file_type;
    int32_t native_error;

    uint64_t sequence;
    int64_t timestamp_ns;
    uint64_t size;

    uint32_t native_flags;
    uint32_t reserved;

    char path[SHOEBILL_ABI_MAX_PATH];
    char old_path[SHOEBILL_ABI_MAX_PATH];
} ShoebillFilesystemEvent;

/* ============================================================
 * Filesystem metadata
 * ============================================================ */

typedef struct ShoebillFileInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t device;
    uint64_t inode;
    uint64_t size;
    uint64_t allocated_size;

    uint32_t type;
    uint32_t permissions;

    uint32_t uid;
    uint32_t gid;

    int64_t created_ns;
    int64_t modified_ns;
    int64_t accessed_ns;
    int64_t changed_ns;

    uint64_t link_count;

    uint64_t reserved[4];
} ShoebillFileInformation;

/* ============================================================
 * Process structures
 * ============================================================ */

enum {
    SHOEBILL_PROCESS_STATE_CREATED = 0,
    SHOEBILL_PROCESS_STATE_RUNNING = 1,
    SHOEBILL_PROCESS_STATE_EXITED = 2,
    SHOEBILL_PROCESS_STATE_SIGNALED = 3,
    SHOEBILL_PROCESS_STATE_FAILED = 4
};

enum {
    SHOEBILL_PROCESS_STREAM_STDIN = 0,
    SHOEBILL_PROCESS_STREAM_STDOUT = 1,
    SHOEBILL_PROCESS_STREAM_STDERR = 2
};

typedef struct ShoebillProcessInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillHandle handle;

    int64_t pid;
    int64_t parent_pid;

    int32_t state;
    int32_t exit_code;
    int32_t termination_signal;

    uint32_t flags;

    int64_t started_ns;
    int64_t completed_ns;
    int64_t elapsed_ns;

    uint64_t bytes_read;
    uint64_t bytes_written;
} ShoebillProcessInformation;

/* ============================================================
 * Terminal structures
 * ============================================================ */

typedef struct ShoebillTerminalDimensions {
    uint32_t rows;
    uint32_t columns;
    uint32_t pixel_width;
    uint32_t pixel_height;
} ShoebillTerminalDimensions;

typedef struct ShoebillTerminalInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillHandle handle;

    int64_t pid;
    int32_t state;
    int32_t exit_code;

    ShoebillTerminalDimensions dimensions;

    uint64_t bytes_read;
    uint64_t bytes_written;

    int64_t started_ns;
    int64_t elapsed_ns;

    ShoebillBool running;
    ShoebillBool echo_enabled;
    ShoebillBool canonical_mode;
    ShoebillBool eof;

    uint32_t reserved;
} ShoebillTerminalInformation;

/* ============================================================
 * Compiler operations
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_OPERATION_NONE = 0,
    SHOEBILL_COMPILER_OPERATION_CHECK = 1,
    SHOEBILL_COMPILER_OPERATION_BUILD = 2,
    SHOEBILL_COMPILER_OPERATION_RUN = 3,
    SHOEBILL_COMPILER_OPERATION_VERSION = 4,
    SHOEBILL_COMPILER_OPERATION_HELP = 5,
    SHOEBILL_COMPILER_OPERATION_CUSTOM = 6
};

typedef struct ShoebillCompilerInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t operation;
    uint32_t state;

    int32_t exit_code;
    int32_t exit_signal;

    int64_t pid;
    int64_t started_ns;
    int64_t completed_ns;

    uint64_t stdout_length;
    uint64_t stderr_length;

    ShoebillBool running;
    ShoebillBool succeeded;
    ShoebillBool cancelled;
    ShoebillBool timed_out;

    uint32_t reserved;
} ShoebillCompilerInformation;

/* ============================================================
 * Debugger structures
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_ADAPTER_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_ADAPTER_LLDB = 1,
    SHOEBILL_DEBUGGER_ADAPTER_GDB = 2,
    SHOEBILL_DEBUGGER_ADAPTER_CUSTOM = 3
};

typedef struct ShoebillDebuggerInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillHandle handle;

    uint32_t adapter;
    uint32_t state;

    int64_t pid;

    int32_t exit_code;
    int32_t exit_signal;

    uint64_t pending_messages;
    uint64_t pending_input;
    uint64_t pending_output;

    int64_t started_ns;
    int64_t elapsed_ns;

    ShoebillBool running;
    ShoebillBool attached;
    ShoebillBool paused;
    ShoebillBool protocol_failed;

    uint32_t reserved;
} ShoebillDebuggerInformation;

/* ============================================================
 * Display structures
 * ============================================================ */

typedef struct ShoebillDisplayInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t display_id;

    int32_t x;
    int32_t y;

    uint32_t width;
    uint32_t height;

    uint32_t pixel_width;
    uint32_t pixel_height;

    float scale_x;
    float scale_y;

    float refresh_rate;
    float dpi_x;
    float dpi_y;

    ShoebillBool primary;
    ShoebillBool builtin;
    ShoebillBool active;
    ShoebillBool mirrored;
} ShoebillDisplayInformation;

/* ============================================================
 * Appearance
 * ============================================================ */

enum {
    SHOEBILL_APPEARANCE_UNKNOWN = 0,
    SHOEBILL_APPEARANCE_LIGHT = 1,
    SHOEBILL_APPEARANCE_DARK = 2,
    SHOEBILL_APPEARANCE_AUTOMATIC = 3
};

/* ============================================================
 * Power information
 * ============================================================ */

enum {
    SHOEBILL_POWER_UNKNOWN = 0,
    SHOEBILL_POWER_AC = 1,
    SHOEBILL_POWER_BATTERY = 2,
    SHOEBILL_POWER_UPS = 3
};

typedef struct ShoebillPowerInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t source;
    int32_t percentage;
    int32_t minutes_remaining;

    ShoebillBool battery_present;
    ShoebillBool charging;
    ShoebillBool charged;
    ShoebillBool external_power;
} ShoebillPowerInformation;

/* ============================================================
 * System information
 * ============================================================ */

typedef struct ShoebillSystemInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t operating_system;
    uint32_t architecture;

    uint32_t pointer_bits;
    uint32_t endianness;

    uint32_t logical_cpu_count;
    uint32_t physical_cpu_count;

    uint64_t physical_memory;
    uint64_t available_memory;

    uint64_t page_size;

    int64_t uptime_ns;

    char hostname[SHOEBILL_ABI_MAX_NAME];
    char kernel[SHOEBILL_ABI_MAX_NAME];
    char release[SHOEBILL_ABI_MAX_VERSION];

    uint64_t reserved[8];
} ShoebillSystemInformation;

/* ============================================================
 * Time units
 * ============================================================ */

#define SHOEBILL_NS_PER_US INT64_C(1000)
#define SHOEBILL_NS_PER_MS INT64_C(1000000)
#define SHOEBILL_NS_PER_SECOND INT64_C(1000000000)
#define SHOEBILL_NS_PER_MINUTE INT64_C(60000000000)
#define SHOEBILL_NS_PER_HOUR INT64_C(3600000000000)
#define SHOEBILL_NS_PER_DAY INT64_C(86400000000000)

typedef struct ShoebillTimeSpec {
    int64_t seconds;
    int32_t nanoseconds;
    uint32_t reserved;
} ShoebillTimeSpec;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct ShoebillStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t operations;
    uint64_t successful_operations;
    uint64_t failed_operations;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t allocated_bytes;
    uint64_t peak_allocated_bytes;

    int64_t total_duration_ns;
    int64_t minimum_duration_ns;
    int64_t maximum_duration_ns;

    uint64_t reserved[8];
} ShoebillStatistics;

/* ============================================================
 * Component function table
 *
 * Function pointers are valid only within the current process.
 * ============================================================ */

typedef int32_t (SHOEBILL_CALL *ShoebillInitializeFn)(
    void *context
);

typedef void (SHOEBILL_CALL *ShoebillShutdownFn)(
    void *context
);

typedef int32_t (SHOEBILL_CALL *ShoebillUpdateFn)(
    void *context,
    int64_t timeout_ns
);

typedef int32_t (SHOEBILL_CALL *ShoebillGetStateFn)(
    void *context
);

typedef int32_t (SHOEBILL_CALL *ShoebillGetErrorFn)(
    void *context,
    ShoebillError *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillGetStatisticsFn)(
    void *context,
    ShoebillStatistics *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillSelfTestFn)(
    void *context
);

typedef struct ShoebillComponentApi {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillComponentDescriptor descriptor;

    void *context;

    ShoebillInitializeFn initialize;
    ShoebillShutdownFn shutdown;
    ShoebillUpdateFn update;

    ShoebillGetStateFn get_state;
    ShoebillGetErrorFn get_error;
    ShoebillGetStatisticsFn get_statistics;

    ShoebillSelfTestFn self_test;

    void *reserved[8];
} ShoebillComponentApi;

/* ============================================================
 * Extension permissions
 * ============================================================ */

#define SHOEBILL_PERMISSION_NONE UINT64_C(0)

#define SHOEBILL_PERMISSION_DOCUMENT_READ \
    (UINT64_C(1) << 0)

#define SHOEBILL_PERMISSION_DOCUMENT_WRITE \
    (UINT64_C(1) << 1)

#define SHOEBILL_PERMISSION_WORKSPACE_READ \
    (UINT64_C(1) << 2)

#define SHOEBILL_PERMISSION_WORKSPACE_WRITE \
    (UINT64_C(1) << 3)

#define SHOEBILL_PERMISSION_FILESYSTEM_READ \
    (UINT64_C(1) << 4)

#define SHOEBILL_PERMISSION_FILESYSTEM_WRITE \
    (UINT64_C(1) << 5)

#define SHOEBILL_PERMISSION_PROCESS \
    (UINT64_C(1) << 6)

#define SHOEBILL_PERMISSION_NETWORK \
    (UINT64_C(1) << 7)

#define SHOEBILL_PERMISSION_TERMINAL \
    (UINT64_C(1) << 8)

#define SHOEBILL_PERMISSION_CLIPBOARD_READ \
    (UINT64_C(1) << 9)

#define SHOEBILL_PERMISSION_CLIPBOARD_WRITE \
    (UINT64_C(1) << 10)

#define SHOEBILL_PERMISSION_SETTINGS_READ \
    (UINT64_C(1) << 11)

#define SHOEBILL_PERMISSION_SETTINGS_WRITE \
    (UINT64_C(1) << 12)

#define SHOEBILL_PERMISSION_UI \
    (UINT64_C(1) << 13)

#define SHOEBILL_PERMISSION_COMMANDS \
    (UINT64_C(1) << 14)

#define SHOEBILL_PERMISSION_DEBUGGER \
    (UINT64_C(1) << 15)

#define SHOEBILL_PERMISSION_COMPILER \
    (UINT64_C(1) << 16)

/* ============================================================
 * Extension metadata
 * ============================================================ */

typedef struct ShoebillExtensionDescriptor {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t minimum_host_version;
    uint32_t extension_version;

    uint64_t required_permissions;
    uint64_t optional_permissions;

    uint64_t required_capabilities;

    ShoebillStringView identifier;
    ShoebillStringView name;
    ShoebillStringView version;
    ShoebillStringView description;
    ShoebillStringView author;

    uint64_t reserved[8];
} ShoebillExtensionDescriptor;

/* ============================================================
 * Extension host interface
 * ============================================================ */

typedef struct ShoebillExtensionHostApi {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t granted_permissions;
    uint64_t capabilities;

    void *context;

    const ShoebillAllocator *allocator;

    ShoebillLogCallback log;
    ShoebillEventCallback emit_event;

    uint64_t reserved[8];
} ShoebillExtensionHostApi;

typedef int32_t (SHOEBILL_CALL *ShoebillExtensionInitializeFn)(
    const ShoebillExtensionHostApi *host,
    void **extension_context
);

typedef void (SHOEBILL_CALL *ShoebillExtensionShutdownFn)(
    void *extension_context
);

typedef int32_t (SHOEBILL_CALL *ShoebillExtensionUpdateFn)(
    void *extension_context
);

typedef struct ShoebillExtensionApi {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillExtensionDescriptor descriptor;

    ShoebillExtensionInitializeFn initialize;
    ShoebillExtensionShutdownFn shutdown;
    ShoebillExtensionUpdateFn update;

    ShoebillEventCallback on_event;

    void *reserved[8];
} ShoebillExtensionApi;

#define SHOEBILL_EXTENSION_ENTRY_SYMBOL \
    "shoebill_extension_get_api"

typedef int32_t (SHOEBILL_CALL *ShoebillExtensionEntryFn)(
    uint32_t host_abi_version,
    const ShoebillExtensionApi **output
);

/* ============================================================
 * Boolean helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE ShoebillBool
shoebill_abi_bool(bool value)
{
    return value ? SHOEBILL_TRUE : SHOEBILL_FALSE;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_to_bool(ShoebillBool value)
{
    return value != SHOEBILL_FALSE;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_bool_valid(ShoebillBool value)
{
    return value == SHOEBILL_FALSE ||
           value == SHOEBILL_TRUE;
}

/* ============================================================
 * Status helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_status_ok(int32_t status)
{
    return status == SHOEBILL_STATUS_OK;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_status_failed(int32_t status)
{
    return status < 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_status_nonerror(int32_t status)
{
    return status >= 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_status_retryable(int32_t status)
{
    return status == SHOEBILL_STATUS_INTERRUPTED ||
           status == SHOEBILL_STATUS_WOULD_BLOCK ||
           status == SHOEBILL_STATUS_BUSY;
}

/* ============================================================
 * Capability helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_has_capability(
    uint64_t available,
    uint64_t required
)
{
    return (available & required) == required;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_has_any_capability(
    uint64_t available,
    uint64_t requested
)
{
    return (available & requested) != 0;
}

SHOEBILL_FORCE_INLINE uint64_t
shoebill_abi_add_capability(
    uint64_t available,
    uint64_t capability
)
{
    return available | capability;
}

SHOEBILL_FORCE_INLINE uint64_t
shoebill_abi_remove_capability(
    uint64_t available,
    uint64_t capability
)
{
    return available & ~capability;
}

/* ============================================================
 * Safe arithmetic
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_add_u64(
    uint64_t left,
    uint64_t right,
    uint64_t *output
)
{
    if (!output || left > UINT64_MAX - right) {
        return false;
    }

    *output = left + right;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_sub_u64(
    uint64_t left,
    uint64_t right,
    uint64_t *output
)
{
    if (!output || right > left) {
        return false;
    }

    *output = left - right;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_mul_u64(
    uint64_t left,
    uint64_t right,
    uint64_t *output
)
{
    if (!output) {
        return false;
    }

    if (right != 0 && left > UINT64_MAX / right) {
        return false;
    }

    *output = left * right;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_add_i64(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if (right > 0 && left > INT64_MAX - right) {
        return false;
    }

    if (right < 0 && left < INT64_MIN - right) {
        return false;
    }

    *output = left + right;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_sub_i64(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if (right > 0 && left < INT64_MIN + right) {
        return false;
    }

    if (right < 0 && left > INT64_MAX + right) {
        return false;
    }

    *output = left - right;

    return true;
}

/* ============================================================
 * Size conversions
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_size_to_native(
    uint64_t value,
    size_t *output
)
{
    if (!output || value > SIZE_MAX) {
        return false;
    }

    *output = (size_t)value;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_size_to_i32(
    uint64_t value,
    int32_t *output
)
{
    if (!output || value > INT32_MAX) {
        return false;
    }

    *output = (int32_t)value;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_size_to_i64(
    uint64_t value,
    int64_t *output
)
{
    if (!output || value > INT64_MAX) {
        return false;
    }

    *output = (int64_t)value;

    return true;
}

/* ============================================================
 * Alignment helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_is_power_of_two(uint64_t value)
{
    return value != 0 &&
           (value & (value - 1)) == 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_alignment_valid(uint64_t alignment)
{
    return alignment <= SIZE_MAX &&
           shoebill_abi_is_power_of_two(alignment);
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_align_up(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_abi_alignment_valid(alignment)) {
        return false;
    }

    uint64_t mask = alignment - 1;

    if (value > UINT64_MAX - mask) {
        return false;
    }

    *output = (value + mask) & ~mask;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_align_down(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_abi_alignment_valid(alignment)) {
        return false;
    }

    *output = value & ~(alignment - 1);

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_pointer_aligned(
    const void *pointer,
    uint64_t alignment
)
{
    if (!pointer ||
        !shoebill_abi_alignment_valid(alignment)) {
        return false;
    }

    return ((uintptr_t)pointer &
            (uintptr_t)(alignment - 1)) == 0;
}

/* ============================================================
 * Handle helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE ShoebillHandle
shoebill_abi_make_handle(
    uint32_t slot,
    uint32_t generation
)
{
    if (generation == 0 || slot == UINT32_MAX) {
        return SHOEBILL_INVALID_HANDLE;
    }

    return ((uint64_t)generation << 32) |
           ((uint64_t)slot + 1);
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_handle_valid(ShoebillHandle handle)
{
    return (uint32_t)handle != 0 &&
           (uint32_t)(handle >> 32) != 0;
}

SHOEBILL_FORCE_INLINE uint32_t
shoebill_abi_handle_slot(ShoebillHandle handle)
{
    if (!shoebill_abi_handle_valid(handle)) {
        return UINT32_MAX;
    }

    return (uint32_t)handle - 1;
}

SHOEBILL_FORCE_INLINE uint32_t
shoebill_abi_handle_generation(
    ShoebillHandle handle
)
{
    return (uint32_t)(handle >> 32);
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_decode_handle(
    ShoebillHandle handle,
    ShoebillHandleParts *output
)
{
    if (!output ||
        !shoebill_abi_handle_valid(handle)) {
        return false;
    }

    output->slot =
        shoebill_abi_handle_slot(handle);

    output->generation =
        shoebill_abi_handle_generation(handle);

    return true;
}

/* ============================================================
 * View constructors
 * ============================================================ */

SHOEBILL_FORCE_INLINE ShoebillByteView
shoebill_abi_bytes(
    const void *data,
    uint64_t length
)
{
    ShoebillByteView result;

    result.data = (const uint8_t *)data;
    result.length = length;

    return result;
}

SHOEBILL_FORCE_INLINE ShoebillMutableByteView
shoebill_abi_mutable_bytes(
    void *data,
    uint64_t length
)
{
    ShoebillMutableByteView result;

    result.data = (uint8_t *)data;
    result.length = length;

    return result;
}

SHOEBILL_FORCE_INLINE ShoebillStringView
shoebill_abi_string(
    const char *data,
    uint64_t length
)
{
    ShoebillStringView result;

    result.data = data;
    result.length = length;

    return result;
}

SHOEBILL_FORCE_INLINE ShoebillStringView
shoebill_abi_cstring(const char *data)
{
    return shoebill_abi_string(
        data,
        data ? (uint64_t)strlen(data) : 0
    );
}

/* ============================================================
 * View validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_bytes_valid(ShoebillByteView view)
{
    return view.length <= SIZE_MAX &&
           (view.length == 0 || view.data != NULL);
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_string_valid(ShoebillStringView view)
{
    return view.length <= SIZE_MAX &&
           (view.length == 0 || view.data != NULL);
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_slice_valid(ShoebillSlice slice)
{
    uint64_t bytes;

    if (slice.element_size == 0) {
        return false;
    }

    if (slice.length != 0 && !slice.data) {
        return false;
    }

    return shoebill_abi_mul_u64(
               slice.length,
               slice.element_size,
               &bytes
           ) &&
           bytes <= SIZE_MAX;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_buffer_valid(
    const ShoebillBuffer *buffer
)
{
    if (!buffer) {
        return false;
    }

    return buffer->length <= buffer->capacity &&
           buffer->capacity <= SIZE_MAX &&
           (buffer->capacity == 0 ||
            buffer->data != NULL);
}

/* ============================================================
 * Byte view operations
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_subview(
    ShoebillByteView source,
    uint64_t offset,
    uint64_t length,
    ShoebillByteView *output
)
{
    if (!output ||
        !shoebill_abi_bytes_valid(source) ||
        offset > source.length ||
        length > source.length - offset) {
        return false;
    }

    output->data = source.data
        ? source.data + (size_t)offset
        : NULL;

    output->length = length;

    return true;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_bytes_equal(
    ShoebillByteView left,
    ShoebillByteView right
)
{
    if (!shoebill_abi_bytes_valid(left) ||
        !shoebill_abi_bytes_valid(right) ||
        left.length != right.length) {
        return false;
    }

    if (left.length == 0) {
        return true;
    }

    return memcmp(
        left.data,
        right.data,
        (size_t)left.length
    ) == 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_string_equal(
    ShoebillStringView left,
    ShoebillStringView right
)
{
    return shoebill_abi_bytes_equal(
        shoebill_abi_bytes(left.data, left.length),
        shoebill_abi_bytes(right.data, right.length)
    );
}

/* ============================================================
 * Safe string copying
 *
 * Returns length excluding the terminating NUL.
 * NULL output and zero capacity query the required length.
 * ============================================================ */

SHOEBILL_FORCE_INLINE int64_t
shoebill_abi_copy_string(
    ShoebillStringView source,
    char *output,
    uint64_t capacity
)
{
    if (!shoebill_abi_string_valid(source)) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (source.length > INT64_MAX ||
        capacity > SIZE_MAX) {
        return SHOEBILL_STATUS_OVERFLOW;
    }

    if (!output && capacity == 0) {
        return (int64_t)source.length;
    }

    if (!output) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (capacity <= source.length) {
        return SHOEBILL_STATUS_BUFFER_TOO_SMALL;
    }

    if (source.length != 0) {
        memmove(
            output,
            source.data,
            (size_t)source.length
        );
    }

    output[source.length] = '\0';

    return (int64_t)source.length;
}

/* ============================================================
 * Unicode validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_unicode_scalar_valid(uint32_t value)
{
    return value <= UINT32_C(0x10FFFF) &&
           !(value >= UINT32_C(0xD800) &&
             value <= UINT32_C(0xDFFF));
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_utf8_valid(ShoebillByteView view)
{
    if (!shoebill_abi_bytes_valid(view)) {
        return false;
    }

    uint64_t position = 0;

    while (position < view.length) {
        uint8_t first = view.data[position++];

        if (first <= 0x7F) {
            continue;
        }

        uint32_t value;
        uint32_t remaining;
        uint32_t minimum;

        if (first >= 0xC2 && first <= 0xDF) {
            value = first & 0x1F;
            remaining = 1;
            minimum = 0x80;

        } else if (first >= 0xE0 && first <= 0xEF) {
            value = first & 0x0F;
            remaining = 2;
            minimum = 0x800;

        } else if (first >= 0xF0 && first <= 0xF4) {
            value = first & 0x07;
            remaining = 3;
            minimum = 0x10000;

        } else {
            return false;
        }

        if (remaining > view.length - position) {
            return false;
        }

        while (remaining != 0) {
            uint8_t next = view.data[position++];

            if ((next & 0xC0) != 0x80) {
                return false;
            }

            value = (value << 6) | (next & 0x3F);

            --remaining;
        }

        if (value < minimum ||
            !shoebill_abi_unicode_scalar_valid(value)) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Endianness utilities
 * ============================================================ */

SHOEBILL_FORCE_INLINE uint32_t
shoebill_abi_runtime_endianness(void)
{
    const uint16_t value = UINT16_C(0x0102);

    const uint8_t *bytes =
        (const uint8_t *)&value;

    if (bytes[0] == 0x02) {
        return SHOEBILL_ENDIAN_LITTLE;
    }

    if (bytes[0] == 0x01) {
        return SHOEBILL_ENDIAN_BIG;
    }

    return SHOEBILL_ENDIAN_UNKNOWN;
}

SHOEBILL_FORCE_INLINE uint16_t
shoebill_abi_bswap16(uint16_t value)
{
    return (uint16_t)(
        (value >> 8) |
        (value << 8)
    );
}

SHOEBILL_FORCE_INLINE uint32_t
shoebill_abi_bswap32(uint32_t value)
{
    return ((value & UINT32_C(0x000000FF)) << 24) |
           ((value & UINT32_C(0x0000FF00)) << 8) |
           ((value & UINT32_C(0x00FF0000)) >> 8) |
           ((value & UINT32_C(0xFF000000)) >> 24);
}

SHOEBILL_FORCE_INLINE uint64_t
shoebill_abi_bswap64(uint64_t value)
{
    return ((uint64_t)shoebill_abi_bswap32(
                (uint32_t)value
            ) << 32) |
           shoebill_abi_bswap32(
               (uint32_t)(value >> 32)
           );
}

/* ============================================================
 * Geometry helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE ShoebillColor
shoebill_abi_rgba(
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t alpha
)
{
    ShoebillColor result;

    result.red = red;
    result.green = green;
    result.blue = blue;
    result.alpha = alpha;

    return result;
}

SHOEBILL_FORCE_INLINE uint32_t
shoebill_abi_pack_rgba(ShoebillColor color)
{
    return ((uint32_t)color.red << 24) |
           ((uint32_t)color.green << 16) |
           ((uint32_t)color.blue << 8) |
           (uint32_t)color.alpha;
}

SHOEBILL_FORCE_INLINE ShoebillColor
shoebill_abi_unpack_rgba(uint32_t value)
{
    return shoebill_abi_rgba(
        (uint8_t)(value >> 24),
        (uint8_t)(value >> 16),
        (uint8_t)(value >> 8),
        (uint8_t)value
    );
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_rectangle_valid(
    ShoebillRectangle rectangle
)
{
    return rectangle.width >= 0 &&
           rectangle.height >= 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_rectangle_contains(
    ShoebillRectangle rectangle,
    ShoebillPoint point
)
{
    if (!shoebill_abi_rectangle_valid(rectangle)) {
        return false;
    }

    int64_t right =
        (int64_t)rectangle.x + rectangle.width;

    int64_t bottom =
        (int64_t)rectangle.y + rectangle.height;

    return point.x >= rectangle.x &&
           point.y >= rectangle.y &&
           (int64_t)point.x < right &&
           (int64_t)point.y < bottom;
}

/* ============================================================
 * Range validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_range_valid(
    ShoebillByteRange range,
    uint64_t total_length
)
{
    return range.offset <= total_length &&
           range.length <= total_length - range.offset;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_range_end(
    ShoebillByteRange range,
    uint64_t *output
)
{
    return shoebill_abi_add_u64(
        range.offset,
        range.length,
        output
    );
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_range_contains(
    ShoebillByteRange range,
    uint64_t position
)
{
    return position >= range.offset &&
           position - range.offset < range.length;
}

/* ============================================================
 * Version compatibility
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_version_compatible(
    uint32_t provided,
    uint32_t required
)
{
    if (SHOEBILL_ABI_GET_MAJOR(provided) !=
        SHOEBILL_ABI_GET_MAJOR(required)) {
        return false;
    }

    return provided >= required;
}

SHOEBILL_FORCE_INLINE bool
shoebill_abi_struct_compatible(
    uint32_t provided_size,
    uint32_t provided_version,
    uint32_t minimum_size,
    uint32_t required_version
)
{
    return provided_size >= minimum_size &&
           shoebill_abi_version_compatible(
               provided_version,
               required_version
           );
}

/* ============================================================
 * Structure initialization
 *
 * Only use with ABI structures whose first fields are:
 *   uint32_t struct_size;
 *   uint32_t abi_version;
 * ============================================================ */

#define SHOEBILL_ABI_INIT(pointer)                         \
    do {                                                  \
        memset((pointer), 0, sizeof(*(pointer)));         \
        (pointer)->struct_size =                          \
            (uint32_t)sizeof(*(pointer));                 \
        (pointer)->abi_version = SHOEBILL_ABI_VERSION;    \
    } while (0)

#define SHOEBILL_ABI_FIELD_END(type, field) \
    (offsetof(type, field) + sizeof(((type *)0)->field))

#define SHOEBILL_ABI_HAS_FIELD(pointer, type, field) \
    ((pointer) != NULL && \
     (pointer)->struct_size >= \
         SHOEBILL_ABI_FIELD_END(type, field))

/* ============================================================
 * ABI descriptor construction
 * ============================================================ */

SHOEBILL_FORCE_INLINE void
shoebill_abi_descriptor_init(
    ShoebillAbiDescriptor *output,
    uint64_t capabilities
)
{
    if (!output) {
        return;
    }

    memset(output, 0, sizeof(*output));

    output->struct_size =
        (uint32_t)sizeof(*output);

    output->magic = SHOEBILL_ABI_MAGIC;

    output->abi_version = SHOEBILL_ABI_VERSION;

    output->minimum_abi_version =
        SHOEBILL_ABI_MAKE_VERSION(1, 0, 0);

    output->operating_system = SHOEBILL_OS;
    output->architecture = SHOEBILL_ARCH;
    output->compiler = SHOEBILL_COMPILER;

    output->binary_format =
        SHOEBILL_BINARY_FORMAT;

    output->pointer_bits =
        SHOEBILL_POINTER_BITS;

    output->endianness =
        shoebill_abi_runtime_endianness();

    output->pointer_alignment =
        (uint32_t)SHOEBILL_ALIGNOF(void *);

    output->maximum_alignment =
        (uint32_t)SHOEBILL_ALIGNOF(max_align_t);

    output->bool_size = sizeof(ShoebillBool);
    output->char_size = sizeof(ShoebillChar);
    output->size_size = sizeof(ShoebillSize);
    output->handle_size = sizeof(ShoebillHandle);

    output->capabilities = capabilities;

    memcpy(
        output->implementation,
        "Shoebill IDE",
        sizeof("Shoebill IDE")
    );

    memcpy(
        output->version,
        SHOEBILL_ABI_VERSION_STRING,
        sizeof(SHOEBILL_ABI_VERSION_STRING)
    );
}

/* ============================================================
 * ABI descriptor validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE int32_t
shoebill_abi_validate_descriptor(
    const ShoebillAbiDescriptor *descriptor
)
{
    if (!descriptor) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (descriptor->struct_size <
        SHOEBILL_ABI_FIELD_END(
            ShoebillAbiDescriptor,
            capabilities
        )) {
        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    if (descriptor->magic != SHOEBILL_ABI_MAGIC) {
        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    if (!shoebill_abi_version_compatible(
            descriptor->abi_version,
            SHOEBILL_ABI_VERSION
        )) {
        return SHOEBILL_STATUS_VERSION_MISMATCH;
    }

    if (descriptor->minimum_abi_version >
        SHOEBILL_ABI_VERSION) {
        return SHOEBILL_STATUS_VERSION_MISMATCH;
    }

    if (descriptor->operating_system != SHOEBILL_OS ||
        descriptor->architecture != SHOEBILL_ARCH ||
        descriptor->pointer_bits != SHOEBILL_POINTER_BITS ||
        descriptor->endianness !=
            shoebill_abi_runtime_endianness()) {

        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    if (descriptor->pointer_alignment !=
            SHOEBILL_ALIGNOF(void *) ||
        descriptor->bool_size != sizeof(ShoebillBool) ||
        descriptor->char_size != sizeof(ShoebillChar) ||
        descriptor->size_size != sizeof(ShoebillSize) ||
        descriptor->handle_size != sizeof(ShoebillHandle)) {

        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Allocator validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_abi_allocator_valid(
    const ShoebillAllocator *allocator
)
{
    if (!allocator) {
        return false;
    }

    if (!shoebill_abi_struct_compatible(
            allocator->struct_size,
            allocator->abi_version,
            (uint32_t)SHOEBILL_ABI_FIELD_END(
                ShoebillAllocator,
                deallocate
            ),
            SHOEBILL_ABI_VERSION
        )) {
        return false;
    }

    return allocator->allocate != NULL &&
           allocator->deallocate != NULL;
}

/* ============================================================
 * Owned memory release
 * ============================================================ */

SHOEBILL_FORCE_INLINE int32_t
shoebill_abi_release_memory(
    ShoebillOwnedMemory *memory
)
{
    if (!memory) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!memory->data) {
        memset(memory, 0, sizeof(*memory));

        return SHOEBILL_STATUS_OK;
    }

    if (!shoebill_abi_allocator_valid(
            memory->allocator
        )) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    memory->allocator->deallocate(
        memory->allocator->context,
        memory->data,
        memory->size,
        memory->alignment
    );

    memset(memory, 0, sizeof(*memory));

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Error initialization
 * ============================================================ */

SHOEBILL_FORCE_INLINE void
shoebill_abi_error_clear(ShoebillError *error)
{
    if (!error) {
        return;
    }

    SHOEBILL_ABI_INIT(error);

    error->status = SHOEBILL_STATUS_OK;
    error->timestamp_ns = SHOEBILL_INVALID_TIMESTAMP;
}

SHOEBILL_FORCE_INLINE void
shoebill_abi_error_set(
    ShoebillError *error,
    int32_t status,
    uint32_t domain,
    uint32_t component,
    uint32_t native_domain,
    int64_t native_code,
    const char *message
)
{
    if (!error) {
        return;
    }

    shoebill_abi_error_clear(error);

    error->status = status;
    error->domain = domain;
    error->component = component;
    error->native_domain = native_domain;
    error->native_code = native_code;

    if (message) {
        size_t length = strlen(message);

        if (length >= sizeof(error->message)) {
            length = sizeof(error->message) - 1;
        }

        memcpy(error->message, message, length);

        error->message[length] = '\0';
    }
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_abi_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_STATUS_OK:
            return "OK";

        case SHOEBILL_STATUS_EOF:
            return "EOF";

        case SHOEBILL_STATUS_PENDING:
            return "PENDING";

        case SHOEBILL_STATUS_PARTIAL:
            return "PARTIAL";

        case SHOEBILL_STATUS_UNCHANGED:
            return "UNCHANGED";

        case SHOEBILL_STATUS_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_STATUS_ERROR:
            return "ERROR";

        case SHOEBILL_STATUS_INVALID_ARGUMENT:
            return "INVALID_ARGUMENT";

        case SHOEBILL_STATUS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_STATUS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_STATUS_PERMISSION_DENIED:
            return "PERMISSION_DENIED";

        case SHOEBILL_STATUS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_STATUS_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_STATUS_ALREADY_INITIALIZED:
            return "ALREADY_INITIALIZED";

        case SHOEBILL_STATUS_BUSY:
            return "BUSY";

        case SHOEBILL_STATUS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_STATUS_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_STATUS_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_STATUS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_STATUS_UNDERFLOW:
            return "UNDERFLOW";

        case SHOEBILL_STATUS_BUFFER_TOO_SMALL:
            return "BUFFER_TOO_SMALL";

        case SHOEBILL_STATUS_INVALID_STATE:
            return "INVALID_STATE";

        case SHOEBILL_STATUS_INVALID_HANDLE:
            return "INVALID_HANDLE";

        case SHOEBILL_STATUS_INVALID_ENCODING:
            return "INVALID_ENCODING";

        case SHOEBILL_STATUS_INVALID_FORMAT:
            return "INVALID_FORMAT";

        case SHOEBILL_STATUS_INVALID_PATH:
            return "INVALID_PATH";

        case SHOEBILL_STATUS_IO_ERROR:
            return "IO_ERROR";

        case SHOEBILL_STATUS_PROTOCOL_ERROR:
            return "PROTOCOL_ERROR";

        case SHOEBILL_STATUS_CONNECTION_ERROR:
            return "CONNECTION_ERROR";

        case SHOEBILL_STATUS_CONNECTION_CLOSED:
            return "CONNECTION_CLOSED";

        case SHOEBILL_STATUS_LIMIT_REACHED:
            return "LIMIT_REACHED";

        case SHOEBILL_STATUS_ABI_MISMATCH:
            return "ABI_MISMATCH";

        case SHOEBILL_STATUS_VERSION_MISMATCH:
            return "VERSION_MISMATCH";

        case SHOEBILL_STATUS_WRONG_THREAD:
            return "WRONG_THREAD";

        case SHOEBILL_STATUS_NOT_IMPLEMENTED:
            return "NOT_IMPLEMENTED";

        case SHOEBILL_STATUS_ALREADY_EXISTS:
            return "ALREADY_EXISTS";

        case SHOEBILL_STATUS_READ_ONLY:
            return "READ_ONLY";

        case SHOEBILL_STATUS_BROKEN_PIPE:
            return "BROKEN_PIPE";

        case SHOEBILL_STATUS_RESOURCE_EXHAUSTED:
            return "RESOURCE_EXHAUSTED";

        case SHOEBILL_STATUS_INTERNAL_ERROR:
            return "INTERNAL_ERROR";

        case SHOEBILL_STATUS_CHECKSUM_ERROR:
            return "CHECKSUM_ERROR";

        case SHOEBILL_STATUS_TRUNCATED:
            return "TRUNCATED";

        case SHOEBILL_STATUS_STALE_HANDLE:
            return "STALE_HANDLE";

        case SHOEBILL_STATUS_CANCELLED_ERROR:
            return "CANCELLED_ERROR";

        default:
            return "UNKNOWN_STATUS";
    }
}

/* ============================================================
 * Platform names
 * ============================================================ */

static inline const char *
shoebill_abi_os_name(uint32_t operating_system)
{
    switch (operating_system) {
        case SHOEBILL_OS_LINUX:
            return "Linux";

        case SHOEBILL_OS_DARWIN:
            return "Darwin";

        case SHOEBILL_OS_WINDOWS:
            return "Windows";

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

        case SHOEBILL_OS_ILLUMOS:
            return "illumos";

        case SHOEBILL_OS_HAIKU:
            return "Haiku";

        case SHOEBILL_OS_ANDROID:
            return "Android";

        default:
            return "Unknown";
    }
}

static inline const char *
shoebill_abi_architecture_name(uint32_t architecture)
{
    switch (architecture) {
        case SHOEBILL_ARCH_X86:
            return "i386";

        case SHOEBILL_ARCH_X86_64:
            return "x86_64";

        case SHOEBILL_ARCH_ARM:
            return "arm";

        case SHOEBILL_ARCH_ARM64:
            return "arm64";

        case SHOEBILL_ARCH_RISCV32:
            return "riscv32";

        case SHOEBILL_ARCH_RISCV64:
            return "riscv64";

        case SHOEBILL_ARCH_PPC32:
            return "powerpc";

        case SHOEBILL_ARCH_PPC64:
            return "powerpc64";

        case SHOEBILL_ARCH_MIPS32:
            return "mips";

        case SHOEBILL_ARCH_MIPS64:
            return "mips64";

        case SHOEBILL_ARCH_SPARC32:
            return "sparc";

        case SHOEBILL_ARCH_SPARC64:
            return "sparc64";

        case SHOEBILL_ARCH_LOONGARCH64:
            return "loongarch64";

        case SHOEBILL_ARCH_WASM32:
            return "wasm32";

        case SHOEBILL_ARCH_WASM64:
            return "wasm64";

        default:
            return "unknown";
    }
}

/* ============================================================
 * ABI self-test
 *
 * Returns zero when all tests pass.
 * ============================================================ */

static inline uint32_t
shoebill_abi_self_test(void)
{
    uint32_t failures = 0;

    uint64_t unsigned_value = 0;
    int64_t signed_value = 0;

    if (!shoebill_abi_add_u64(
            20, 22, &unsigned_value
        ) || unsigned_value != 42) {
        ++failures;
    }

    if (shoebill_abi_add_u64(
            UINT64_MAX, 1, &unsigned_value
        )) {
        ++failures;
    }

    if (!shoebill_abi_sub_u64(
            50, 8, &unsigned_value
        ) || unsigned_value != 42) {
        ++failures;
    }

    if (shoebill_abi_sub_u64(
            0, 1, &unsigned_value
        )) {
        ++failures;
    }

    if (!shoebill_abi_mul_u64(
            6, 7, &unsigned_value
        ) || unsigned_value != 42) {
        ++failures;
    }

    if (shoebill_abi_mul_u64(
            UINT64_MAX, 2, &unsigned_value
        )) {
        ++failures;
    }

    if (!shoebill_abi_add_i64(
            -10, 52, &signed_value
        ) || signed_value != 42) {
        ++failures;
    }

    if (shoebill_abi_add_i64(
            INT64_MAX, 1, &signed_value
        )) {
        ++failures;
    }

    if (shoebill_abi_add_i64(
            INT64_MIN, -1, &signed_value
        )) {
        ++failures;
    }

    if (shoebill_abi_sub_i64(
            INT64_MIN, 1, &signed_value
        )) {
        ++failures;
    }

    if (!shoebill_abi_align_up(
            17, 16, &unsigned_value
        ) || unsigned_value != 32) {
        ++failures;
    }

    if (!shoebill_abi_align_down(
            31, 16, &unsigned_value
        ) || unsigned_value != 16) {
        ++failures;
    }

    if (shoebill_abi_alignment_valid(3)) {
        ++failures;
    }

    ShoebillHandle handle =
        shoebill_abi_make_handle(42, 7);

    if (!shoebill_abi_handle_valid(handle)) {
        ++failures;
    }

    if (shoebill_abi_handle_slot(handle) != 42) {
        ++failures;
    }

    if (shoebill_abi_handle_generation(handle) != 7) {
        ++failures;
    }

    if (shoebill_abi_handle_valid(0)) {
        ++failures;
    }

    if (shoebill_abi_make_handle(
            UINT32_MAX, 1
        ) != SHOEBILL_INVALID_HANDLE) {
        ++failures;
    }

    if (!shoebill_abi_string_equal(
            shoebill_abi_cstring("Vitte"),
            shoebill_abi_cstring("Vitte")
        )) {
        ++failures;
    }

    if (shoebill_abi_string_equal(
            shoebill_abi_cstring("Vitte"),
            shoebill_abi_cstring("Shoebill")
        )) {
        ++failures;
    }

    char output[16];

    if (shoebill_abi_copy_string(
            shoebill_abi_cstring("Shoebill"),
            output,
            sizeof(output)
        ) != 8 ||
        strcmp(output, "Shoebill") != 0) {

        ++failures;
    }

    if (shoebill_abi_copy_string(
            shoebill_abi_cstring("Shoebill"),
            output,
            2
        ) != SHOEBILL_STATUS_BUFFER_TOO_SMALL) {

        ++failures;
    }

    if (!shoebill_abi_unicode_scalar_valid(0x1F600)) {
        ++failures;
    }

    if (shoebill_abi_unicode_scalar_valid(0xD800)) {
        ++failures;
    }

    if (shoebill_abi_unicode_scalar_valid(0x110000)) {
        ++failures;
    }

    const uint8_t valid_utf8[] = {
        0xF0, 0x9F, 0x98, 0x80
    };

    if (!shoebill_abi_utf8_valid(
            shoebill_abi_bytes(
                valid_utf8,
                sizeof(valid_utf8)
            )
        )) {
        ++failures;
    }

    const uint8_t invalid_utf8[] = {
        0xED, 0xA0, 0x80
    };

    if (shoebill_abi_utf8_valid(
            shoebill_abi_bytes(
                invalid_utf8,
                sizeof(invalid_utf8)
            )
        )) {
        ++failures;
    }

    if (shoebill_abi_bswap16(0x1234) != 0x3412) {
        ++failures;
    }

    if (shoebill_abi_bswap32(
            UINT32_C(0x12345678)
        ) != UINT32_C(0x78563412)) {
        ++failures;
    }

    if (shoebill_abi_bswap64(
            UINT64_C(0x0102030405060708)
        ) != UINT64_C(0x0807060504030201)) {
        ++failures;
    }

    ShoebillColor color =
        shoebill_abi_rgba(255, 128, 64, 255);

    if (shoebill_abi_pack_rgba(color) !=
        UINT32_C(0xFF8040FF)) {
        ++failures;
    }

    if (!shoebill_abi_version_compatible(
            SHOEBILL_ABI_MAKE_VERSION(1, 2, 0),
            SHOEBILL_ABI_MAKE_VERSION(1, 0, 0)
        )) {
        ++failures;
    }

    if (shoebill_abi_version_compatible(
            SHOEBILL_ABI_MAKE_VERSION(2, 0, 0),
            SHOEBILL_ABI_MAKE_VERSION(1, 0, 0)
        )) {
        ++failures;
    }

    ShoebillAbiDescriptor descriptor;

    shoebill_abi_descriptor_init(
        &descriptor,
        SHOEBILL_CAP_MEMORY |
        SHOEBILL_CAP_FILESYSTEM
    );

    if (shoebill_abi_validate_descriptor(
            &descriptor
        ) != SHOEBILL_STATUS_OK) {
        ++failures;
    }

    descriptor.magic = 0;

    if (shoebill_abi_validate_descriptor(
            &descriptor
        ) != SHOEBILL_STATUS_ABI_MISMATCH) {
        ++failures;
    }

    ShoebillError error;

    shoebill_abi_error_set(
        &error,
        SHOEBILL_STATUS_INVALID_ARGUMENT,
        SHOEBILL_ERROR_DOMAIN_ABI,
        SHOEBILL_COMPONENT_CORE,
        SHOEBILL_NATIVE_ERROR_NONE,
        0,
        "Invalid argument"
    );

    if (error.status !=
            SHOEBILL_STATUS_INVALID_ARGUMENT ||
        strcmp(error.message, "Invalid argument") != 0) {
        ++failures;
    }

    return failures;
}

/* ============================================================
 * Fixed-layout validation
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillColor) == 4,
    "Invalid color ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillPoint) == 8,
    "Invalid point ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillRectangle) == 16,
    "Invalid rectangle ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillByteRange) == 16,
    "Invalid byte range ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTextPosition) == 24,
    "Invalid text position ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTextRange) == 48,
    "Invalid text range ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillHandleParts) == 8,
    "Invalid handle parts ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalDimensions) == 16,
    "Invalid terminal dimensions ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillAbiDescriptor, struct_size) == 0,
    "Invalid ABI descriptor header"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillError, abi_version) == 4,
    "Invalid error structure header"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_ABI_H */
