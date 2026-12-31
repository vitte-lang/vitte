// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native common types
 *
 * File: native/include/shoebill_types.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_TYPES_H
#define SHOEBILL_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <float.h>
#include <string.h>
#include <stdlib.h>

/* ============================================================
 * Language compatibility
 * ============================================================ */

#if defined(__cplusplus)
    #define SHOEBILL_TYPES_EXTERN_BEGIN extern "C" {
    #define SHOEBILL_TYPES_EXTERN_END }
    #define SHOEBILL_TYPES_ASSERT(c, m) static_assert(c, m)
#else
    #define SHOEBILL_TYPES_EXTERN_BEGIN
    #define SHOEBILL_TYPES_EXTERN_END
    #define SHOEBILL_TYPES_ASSERT(c, m) _Static_assert(c, m)
#endif

SHOEBILL_TYPES_EXTERN_BEGIN

/* ============================================================
 * Version
 * ============================================================ */

#define SHOEBILL_TYPES_VERSION_MAJOR 1
#define SHOEBILL_TYPES_VERSION_MINOR 0
#define SHOEBILL_TYPES_VERSION_PATCH 0

#define SHOEBILL_TYPES_VERSION "1.0.0"
#define SHOEBILL_TYPES_ABI_VERSION UINT32_C(1)

/* ============================================================
 * Global limits
 * ============================================================ */

#define SHOEBILL_MAX_PATH 4096
#define SHOEBILL_MAX_NAME 256
#define SHOEBILL_MAX_TITLE 1024
#define SHOEBILL_MAX_MESSAGE 4096
#define SHOEBILL_MAX_EXTENSION 64
#define SHOEBILL_MAX_LANGUAGE 64
#define SHOEBILL_MAX_URI 8192
#define SHOEBILL_MAX_ARGUMENTS 256
#define SHOEBILL_MAX_ENVIRONMENT 4096

#define SHOEBILL_INVALID_ID UINT64_C(0)
#define SHOEBILL_INVALID_INDEX UINT64_MAX
#define SHOEBILL_INVALID_OFFSET UINT64_MAX
#define SHOEBILL_INVALID_HANDLE UINT64_C(0)
#define SHOEBILL_INVALID_TIMESTAMP INT64_C(-1)
#define SHOEBILL_INVALID_PROCESS INT64_C(-1)

#define SHOEBILL_KIB UINT64_C(1024)
#define SHOEBILL_MIB UINT64_C(1048576)
#define SHOEBILL_GIB UINT64_C(1073741824)
#define SHOEBILL_TIB UINT64_C(1099511627776)

#define SHOEBILL_NS_PER_US INT64_C(1000)
#define SHOEBILL_NS_PER_MS INT64_C(1000000)
#define SHOEBILL_NS_PER_SECOND INT64_C(1000000000)
#define SHOEBILL_NS_PER_MINUTE INT64_C(60000000000)
#define SHOEBILL_NS_PER_HOUR INT64_C(3600000000000)

/* ============================================================
 * Primitive types
 * ============================================================ */

typedef int8_t ShoebillI8;
typedef int16_t ShoebillI16;
typedef int32_t ShoebillI32;
typedef int64_t ShoebillI64;

typedef uint8_t ShoebillU8;
typedef uint16_t ShoebillU16;
typedef uint32_t ShoebillU32;
typedef uint64_t ShoebillU64;

typedef float ShoebillF32;
typedef double ShoebillF64;

typedef uint8_t ShoebillBool;
typedef uint8_t ShoebillByte;

typedef size_t ShoebillSize;
typedef ptrdiff_t ShoebillDifference;

typedef uintptr_t ShoebillAddress;
typedef intptr_t ShoebillSignedAddress;

typedef uint32_t ShoebillCodepoint;

#define SHOEBILL_FALSE UINT8_C(0)
#define SHOEBILL_TRUE UINT8_C(1)

/* ============================================================
 * Common ABI identifiers
 * ============================================================ */

typedef uint64_t ShoebillId;
typedef uint64_t ShoebillHandle;
typedef uint64_t ShoebillIndex;
typedef uint64_t ShoebillOffset;
typedef uint64_t ShoebillLength;
typedef uint64_t ShoebillCapacity;
typedef uint64_t ShoebillGeneration;
typedef uint64_t ShoebillRevision;
typedef uint64_t ShoebillSequence;
typedef uint64_t ShoebillHash;
typedef uint64_t ShoebillFlags;
typedef uint64_t ShoebillCapabilities;

typedef int64_t ShoebillTimestamp;
typedef int64_t ShoebillDuration;
typedef int64_t ShoebillProcessId;
typedef int64_t ShoebillThreadId;

typedef int32_t ShoebillStatus;
typedef int32_t ShoebillErrorCode;
typedef int32_t ShoebillNativeError;

/* ============================================================
 * Application identifiers
 * ============================================================ */

typedef ShoebillId ShoebillApplicationId;
typedef ShoebillId ShoebillWindowId;
typedef ShoebillId ShoebillWidgetId;
typedef ShoebillId ShoebillPanelId;
typedef ShoebillId ShoebillTabId;
typedef ShoebillId ShoebillViewId;

typedef ShoebillId ShoebillDocumentId;
typedef ShoebillId ShoebillBufferId;
typedef ShoebillId ShoebillEditorId;
typedef ShoebillId ShoebillWorkspaceId;
typedef ShoebillId ShoebillProjectId;
typedef ShoebillId ShoebillFileId;
typedef ShoebillId ShoebillDirectoryId;

typedef ShoebillId ShoebillTaskId;
typedef ShoebillId ShoebillJobId;
typedef ShoebillId ShoebillCommandId;
typedef ShoebillId ShoebillRequestId;
typedef ShoebillId ShoebillEventId;

typedef ShoebillId ShoebillSymbolId;
typedef ShoebillId ShoebillDiagnosticId;
typedef ShoebillId ShoebillBreakpointId;
typedef ShoebillId ShoebillExtensionId;
typedef ShoebillId ShoebillLanguageId;
typedef ShoebillId ShoebillThemeId;

typedef ShoebillId ShoebillFontId;
typedef ShoebillId ShoebillTextureId;
typedef ShoebillId ShoebillSurfaceId;
typedef ShoebillId ShoebillRendererId;

typedef ShoebillId ShoebillWatcherId;
typedef ShoebillId ShoebillSocketId;
typedef ShoebillId ShoebillTimerId;

/* Native terminal session IDs use signed 32-bit values. */

typedef int32_t ShoebillNativeSessionId;

/* ============================================================
 * Common status codes
 *
 * Subsystems may define independent status namespaces.
 * ============================================================ */

enum {
    SHOEBILL_STATUS_OK = 0,
    SHOEBILL_STATUS_EOF = 1,
    SHOEBILL_STATUS_PENDING = 2,
    SHOEBILL_STATUS_PARTIAL = 3,

    SHOEBILL_STATUS_ERROR = -1,
    SHOEBILL_STATUS_INVALID = -2,
    SHOEBILL_STATUS_NO_MEMORY = -3,
    SHOEBILL_STATUS_NOT_FOUND = -4,
    SHOEBILL_STATUS_PERMISSION = -5,
    SHOEBILL_STATUS_UNSUPPORTED = -6,
    SHOEBILL_STATUS_BUSY = -7,
    SHOEBILL_STATUS_TIMEOUT = -8,
    SHOEBILL_STATUS_OVERFLOW = -9,
    SHOEBILL_STATUS_BUFFER_SMALL = -10,
    SHOEBILL_STATUS_INTERRUPTED = -11,
    SHOEBILL_STATUS_WOULD_BLOCK = -12,
    SHOEBILL_STATUS_CLOSED = -13,
    SHOEBILL_STATUS_CANCELLED = -14,
    SHOEBILL_STATUS_ALREADY_EXISTS = -15,
    SHOEBILL_STATUS_NOT_INITIALIZED = -16,
    SHOEBILL_STATUS_INVALID_STATE = -17,
    SHOEBILL_STATUS_INVALID_ENCODING = -18,
    SHOEBILL_STATUS_IO_ERROR = -19,
    SHOEBILL_STATUS_PROTOCOL_ERROR = -20,
    SHOEBILL_STATUS_LIMIT = -21,
    SHOEBILL_STATUS_READ_ONLY = -22,
    SHOEBILL_STATUS_CORRUPTED = -23,
    SHOEBILL_STATUS_VERSION_MISMATCH = -24,
    SHOEBILL_STATUS_NOT_READY = -25,
    SHOEBILL_STATUS_CONFLICT = -26
};

/* ============================================================
 * Operating systems
 * ============================================================ */

typedef int32_t ShoebillOperatingSystem;

enum {
    SHOEBILL_OS_UNKNOWN = 0,
    SHOEBILL_OS_LINUX = 1,
    SHOEBILL_OS_MACOS = 2,
    SHOEBILL_OS_WINDOWS = 3,
    SHOEBILL_OS_FREEBSD = 4,
    SHOEBILL_OS_OPENBSD = 5,
    SHOEBILL_OS_NETBSD = 6,
    SHOEBILL_OS_DRAGONFLY = 7,
    SHOEBILL_OS_SOLARIS = 8,
    SHOEBILL_OS_ILLUMOS = 9,
    SHOEBILL_OS_ANDROID = 10,
    SHOEBILL_OS_IOS = 11,
    SHOEBILL_OS_HAIKU = 12
};

/* ============================================================
 * CPU architectures
 * ============================================================ */

typedef int32_t ShoebillArchitecture;

enum {
    SHOEBILL_ARCH_UNKNOWN = 0,
    SHOEBILL_ARCH_X86_64 = 1,
    SHOEBILL_ARCH_I386 = 2,
    SHOEBILL_ARCH_AARCH64 = 3,
    SHOEBILL_ARCH_ARM = 4,
    SHOEBILL_ARCH_RISCV64 = 5,
    SHOEBILL_ARCH_POWERPC64 = 6,
    SHOEBILL_ARCH_POWERPC = 7,
    SHOEBILL_ARCH_RISCV32 = 8,
    SHOEBILL_ARCH_MIPS = 9,
    SHOEBILL_ARCH_MIPS64 = 10,
    SHOEBILL_ARCH_SPARC = 11,
    SHOEBILL_ARCH_SPARC64 = 12,
    SHOEBILL_ARCH_S390X = 13,
    SHOEBILL_ARCH_LOONGARCH64 = 14,
    SHOEBILL_ARCH_WASM32 = 15,
    SHOEBILL_ARCH_WASM64 = 16
};

typedef int32_t ShoebillEndianness;

enum {
    SHOEBILL_ENDIAN_UNKNOWN = -1,
    SHOEBILL_ENDIAN_LITTLE = 0,
    SHOEBILL_ENDIAN_BIG = 1
};

/* ============================================================
 * Build configuration
 * ============================================================ */

enum {
    SHOEBILL_BUILD_UNKNOWN = 0,
    SHOEBILL_BUILD_DEBUG = 1,
    SHOEBILL_BUILD_RELEASE = 2,
    SHOEBILL_BUILD_RELWITHDEBINFO = 3,
    SHOEBILL_BUILD_MINSIZE = 4,
    SHOEBILL_BUILD_SANITIZED = 5
};

/* ============================================================
 * Object lifecycle
 * ============================================================ */

enum {
    SHOEBILL_STATE_UNKNOWN = 0,
    SHOEBILL_STATE_CREATED = 1,
    SHOEBILL_STATE_INITIALIZED = 2,
    SHOEBILL_STATE_READY = 3,
    SHOEBILL_STATE_RUNNING = 4,
    SHOEBILL_STATE_PAUSED = 5,
    SHOEBILL_STATE_STOPPING = 6,
    SHOEBILL_STATE_STOPPED = 7,
    SHOEBILL_STATE_COMPLETED = 8,
    SHOEBILL_STATE_FAILED = 9,
    SHOEBILL_STATE_CANCELLED = 10,
    SHOEBILL_STATE_DESTROYED = 11
};

/* ============================================================
 * Ownership
 * ============================================================ */

enum {
    SHOEBILL_OWNERSHIP_BORROWED = 0,
    SHOEBILL_OWNERSHIP_OWNED = 1,
    SHOEBILL_OWNERSHIP_SHARED = 2,
    SHOEBILL_OWNERSHIP_STATIC = 3
};

/* ============================================================
 * Text encodings
 * ============================================================ */

typedef int32_t ShoebillEncoding;

enum {
    SHOEBILL_ENCODING_UNKNOWN = 0,
    SHOEBILL_ENCODING_ASCII = 1,
    SHOEBILL_ENCODING_UTF8 = 2,
    SHOEBILL_ENCODING_UTF8_BOM = 3,
    SHOEBILL_ENCODING_UTF16_LE = 4,
    SHOEBILL_ENCODING_UTF16_BE = 5,
    SHOEBILL_ENCODING_UTF32_LE = 6,
    SHOEBILL_ENCODING_UTF32_BE = 7,
    SHOEBILL_ENCODING_LATIN1 = 8,
    SHOEBILL_ENCODING_WINDOWS_1252 = 9,
    SHOEBILL_ENCODING_BINARY = 10
};

/* ============================================================
 * Line endings
 * ============================================================ */

typedef int32_t ShoebillLineEnding;

enum {
    SHOEBILL_LINE_ENDING_UNKNOWN = 0,
    SHOEBILL_LINE_ENDING_LF = 1,
    SHOEBILL_LINE_ENDING_CRLF = 2,
    SHOEBILL_LINE_ENDING_CR = 3,
    SHOEBILL_LINE_ENDING_MIXED = 4
};

/* ============================================================
 * Position encoding
 * ============================================================ */

enum {
    SHOEBILL_POSITION_BYTES = 0,
    SHOEBILL_POSITION_UTF8 = 1,
    SHOEBILL_POSITION_UTF16 = 2,
    SHOEBILL_POSITION_UTF32 = 3,
    SHOEBILL_POSITION_GRAPHEME = 4,
    SHOEBILL_POSITION_DISPLAY = 5
};

/* ============================================================
 * Byte order marks
 * ============================================================ */

#define SHOEBILL_UTF8_BOM "\xEF\xBB\xBF"
#define SHOEBILL_UTF16_LE_BOM "\xFF\xFE"
#define SHOEBILL_UTF16_BE_BOM "\xFE\xFF"
#define SHOEBILL_UTF32_LE_BOM "\xFF\xFE\x00\x00"
#define SHOEBILL_UTF32_BE_BOM "\x00\x00\xFE\xFF"

#define SHOEBILL_UTF8_BOM_LENGTH 3
#define SHOEBILL_UTF16_BOM_LENGTH 2
#define SHOEBILL_UTF32_BOM_LENGTH 4

/* ============================================================
 * String and byte views
 *
 * These views do not own their underlying memory.
 * Lengths are expressed in bytes.
 * ============================================================ */

#ifndef SHOEBILL_STRING_VIEW_DEFINED
#define SHOEBILL_STRING_VIEW_DEFINED

typedef struct ShoebillStringView {
    const uint8_t *data;
    uint64_t length;
} ShoebillStringView;

#endif

#ifndef SHOEBILL_BYTE_VIEW_DEFINED
#define SHOEBILL_BYTE_VIEW_DEFINED

typedef struct ShoebillByteView {
    const uint8_t *data;
    uint64_t length;
} ShoebillByteView;

#endif

typedef struct ShoebillMutableByteView {
    uint8_t *data;
    uint64_t length;
} ShoebillMutableByteView;

typedef struct ShoebillMutableStringView {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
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

typedef struct ShoebillArrayView {
    const void *data;
    uint64_t count;
    uint64_t stride;
} ShoebillArrayView;

/* ============================================================
 * Allocator interface
 * ============================================================ */

typedef void *(*ShoebillAllocateFn)(
    void *context,
    size_t size
);

typedef void *(*ShoebillReallocateFn)(
    void *context,
    void *pointer,
    size_t size
);

typedef void (*ShoebillDeallocateFn)(
    void *context,
    void *pointer
);

typedef struct ShoebillAllocator {
    void *context;

    ShoebillAllocateFn allocate;
    ShoebillReallocateFn reallocate;
    ShoebillDeallocateFn deallocate;

} ShoebillAllocator;

/* ============================================================
 * Owned memory
 * ============================================================ */

typedef struct ShoebillOwnedMemory {
    void *data;
    uint64_t size;
    ShoebillAllocator allocator;
} ShoebillOwnedMemory;

typedef struct ShoebillByteBuffer {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
    ShoebillAllocator allocator;
} ShoebillByteBuffer;

typedef struct ShoebillOwnedString {
    uint8_t *data;
    uint64_t length;
    uint64_t capacity;
    ShoebillAllocator allocator;
} ShoebillOwnedString;

/* ============================================================
 * Generic results
 * ============================================================ */

typedef struct ShoebillResult {
    int32_t status;
    int32_t native_error;
} ShoebillResult;

typedef struct ShoebillResultI64 {
    int32_t status;
    int32_t native_error;
    int64_t value;
} ShoebillResultI64;

typedef struct ShoebillResultU64 {
    int32_t status;
    int32_t native_error;
    uint64_t value;
} ShoebillResultU64;

typedef struct ShoebillResultPointer {
    int32_t status;
    int32_t native_error;
    void *value;
} ShoebillResultPointer;

typedef struct ShoebillResultHandle {
    int32_t status;
    int32_t native_error;
    uint64_t handle;
} ShoebillResultHandle;

typedef struct ShoebillResultString {
    int32_t status;
    int32_t native_error;
    ShoebillStringView value;
} ShoebillResultString;

/* ============================================================
 * Optional values
 * ============================================================ */

typedef struct ShoebillOptionalI64 {
    int64_t value;
    uint8_t present;
    uint8_t reserved[7];
} ShoebillOptionalI64;

typedef struct ShoebillOptionalU64 {
    uint64_t value;
    uint8_t present;
    uint8_t reserved[7];
} ShoebillOptionalU64;

typedef struct ShoebillOptionalPointer {
    void *value;
    uint8_t present;
} ShoebillOptionalPointer;

/* ============================================================
 * Version information
 * ============================================================ */

typedef struct ShoebillVersion {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t revision;
} ShoebillVersion;

typedef struct ShoebillVersionRange {
    ShoebillVersion minimum;
    ShoebillVersion maximum;

    uint8_t include_minimum;
    uint8_t include_maximum;
    uint8_t has_maximum;

    uint8_t reserved[5];

} ShoebillVersionRange;

/* ============================================================
 * UUID
 * ============================================================ */

typedef struct ShoebillUuid {
    uint8_t bytes[16];
} ShoebillUuid;

/* ============================================================
 * Geometry
 * ============================================================ */

typedef struct ShoebillPointI32 {
    int32_t x;
    int32_t y;
} ShoebillPointI32;

typedef struct ShoebillPointF32 {
    float x;
    float y;
} ShoebillPointF32;

typedef struct ShoebillPointF64 {
    double x;
    double y;
} ShoebillPointF64;

typedef struct ShoebillSizeI32 {
    int32_t width;
    int32_t height;
} ShoebillSizeI32;

typedef struct ShoebillSizeU32 {
    uint32_t width;
    uint32_t height;
} ShoebillSizeU32;

typedef struct ShoebillSizeF32 {
    float width;
    float height;
} ShoebillSizeF32;

typedef struct ShoebillRectI32 {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} ShoebillRectI32;

typedef struct ShoebillRectF32 {
    float x;
    float y;
    float width;
    float height;
} ShoebillRectF32;

typedef struct ShoebillRectF64 {
    double x;
    double y;
    double width;
    double height;
} ShoebillRectF64;

typedef struct ShoebillInsets {
    int32_t top;
    int32_t right;
    int32_t bottom;
    int32_t left;
} ShoebillInsets;

typedef struct ShoebillVector2 {
    float x;
    float y;
} ShoebillVector2;

typedef struct ShoebillVector3 {
    float x;
    float y;
    float z;
} ShoebillVector3;

typedef struct ShoebillTransform2D {
    float m11;
    float m12;
    float m21;
    float m22;
    float tx;
    float ty;
} ShoebillTransform2D;

/* ============================================================
 * Colors
 *
 * Packed representation: 0xRRGGBBAA.
 * ============================================================ */

typedef uint32_t ShoebillRgba;

typedef struct ShoebillColorRGBA8 {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;
} ShoebillColorRGBA8;

typedef struct ShoebillColorRGBAF {
    float red;
    float green;
    float blue;
    float alpha;
} ShoebillColorRGBAF;

typedef struct ShoebillColorHSL {
    float hue;
    float saturation;
    float lightness;
    float alpha;
} ShoebillColorHSL;

#define SHOEBILL_RGBA_TRANSPARENT UINT32_C(0x00000000)
#define SHOEBILL_RGBA_BLACK       UINT32_C(0x000000FF)
#define SHOEBILL_RGBA_WHITE       UINT32_C(0xFFFFFFFF)
#define SHOEBILL_RGBA_RED         UINT32_C(0xFF0000FF)
#define SHOEBILL_RGBA_GREEN       UINT32_C(0x00FF00FF)
#define SHOEBILL_RGBA_BLUE        UINT32_C(0x0000FFFF)
#define SHOEBILL_RGBA_YELLOW      UINT32_C(0xFFFF00FF)
#define SHOEBILL_RGBA_CYAN        UINT32_C(0x00FFFFFF)
#define SHOEBILL_RGBA_MAGENTA     UINT32_C(0xFF00FFFF)

/* ============================================================
 * Numeric ranges
 *
 * Half-open intervals: [start, end).
 * ============================================================ */

typedef struct ShoebillRangeU64 {
    uint64_t start;
    uint64_t end;
} ShoebillRangeU64;

typedef struct ShoebillRangeI64 {
    int64_t start;
    int64_t end;
} ShoebillRangeI64;

typedef struct ShoebillRangeF64 {
    double start;
    double end;
} ShoebillRangeF64;

/* ============================================================
 * Text positions
 *
 * Lines and columns are zero-based.
 * Byte offsets refer to the current document revision.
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

typedef struct ShoebillTextLocation {
    uint64_t document_id;
    uint64_t revision;
    ShoebillTextRange range;
} ShoebillTextLocation;

typedef struct ShoebillSourceLocation {
    ShoebillStringView path;
    ShoebillTextRange range;
} ShoebillSourceLocation;

/* ============================================================
 * Text edits
 * ============================================================ */

enum {
    SHOEBILL_EDIT_INSERT = 1,
    SHOEBILL_EDIT_DELETE = 2,
    SHOEBILL_EDIT_REPLACE = 3
};

typedef struct ShoebillTextEdit {
    uint64_t document_id;
    uint64_t revision;

    ShoebillRangeU64 range;
    ShoebillStringView replacement;

    uint32_t kind;
    uint32_t flags;

} ShoebillTextEdit;

/* ============================================================
 * Cursor and selection
 * ============================================================ */

enum {
    SHOEBILL_CURSOR_INSERT = 0,
    SHOEBILL_CURSOR_OVERWRITE = 1,
    SHOEBILL_CURSOR_BLOCK = 2
};

typedef struct ShoebillCursor {
    ShoebillTextPosition position;
    ShoebillTextPosition anchor;

    uint64_t preferred_column;

    uint32_t mode;
    uint32_t flags;

} ShoebillCursor;

typedef struct ShoebillSelection {
    ShoebillTextPosition anchor;
    ShoebillTextPosition active;

    uint8_t enabled;
    uint8_t rectangular;
    uint8_t primary;

    uint8_t reserved[5];

} ShoebillSelection;

/* ============================================================
 * File types
 * ============================================================ */

typedef int32_t ShoebillFileType;

enum {
    SHOEBILL_FILE_UNKNOWN = 0,
    SHOEBILL_FILE_REGULAR = 1,
    SHOEBILL_FILE_DIRECTORY = 2,
    SHOEBILL_FILE_SYMLINK = 3,
    SHOEBILL_FILE_SOCKET = 4,
    SHOEBILL_FILE_FIFO = 5,
    SHOEBILL_FILE_BLOCK_DEVICE = 6,
    SHOEBILL_FILE_CHARACTER_DEVICE = 7
};

/* ============================================================
 * File permissions
 * ============================================================ */

#define SHOEBILL_PERMISSION_OWNER_READ    UINT32_C(0400)
#define SHOEBILL_PERMISSION_OWNER_WRITE   UINT32_C(0200)
#define SHOEBILL_PERMISSION_OWNER_EXECUTE UINT32_C(0100)

#define SHOEBILL_PERMISSION_GROUP_READ    UINT32_C(0040)
#define SHOEBILL_PERMISSION_GROUP_WRITE   UINT32_C(0020)
#define SHOEBILL_PERMISSION_GROUP_EXECUTE UINT32_C(0010)

#define SHOEBILL_PERMISSION_OTHER_READ    UINT32_C(0004)
#define SHOEBILL_PERMISSION_OTHER_WRITE   UINT32_C(0002)
#define SHOEBILL_PERMISSION_OTHER_EXECUTE UINT32_C(0001)

/* ============================================================
 * File attributes
 * ============================================================ */

#define SHOEBILL_FILE_ATTR_HIDDEN     (UINT64_C(1) << 0)
#define SHOEBILL_FILE_ATTR_READ_ONLY  (UINT64_C(1) << 1)
#define SHOEBILL_FILE_ATTR_EXECUTABLE (UINT64_C(1) << 2)
#define SHOEBILL_FILE_ATTR_SYSTEM     (UINT64_C(1) << 3)
#define SHOEBILL_FILE_ATTR_ARCHIVE    (UINT64_C(1) << 4)
#define SHOEBILL_FILE_ATTR_TEMPORARY  (UINT64_C(1) << 5)
#define SHOEBILL_FILE_ATTR_COMPRESSED (UINT64_C(1) << 6)
#define SHOEBILL_FILE_ATTR_ENCRYPTED  (UINT64_C(1) << 7)
#define SHOEBILL_FILE_ATTR_SPARSE     (UINT64_C(1) << 8)

/* ============================================================
 * File metadata
 * ============================================================ */

typedef struct ShoebillFileMetadata {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t type;
    uint32_t permissions;

    uint64_t size;
    uint64_t allocated_size;

    uint64_t device;
    uint64_t inode;
    uint64_t link_count;

    uint64_t owner_id;
    uint64_t group_id;

    uint64_t attributes;

    int64_t created_ns;
    int64_t modified_ns;
    int64_t accessed_ns;
    int64_t changed_ns;

    uint8_t exists;
    uint8_t readable;
    uint8_t writable;
    uint8_t executable;

    uint8_t reserved[4];

} ShoebillFileMetadata;

/* ============================================================
 * Directory entries
 * ============================================================ */

typedef struct ShoebillDirectoryEntry {
    ShoebillStringView name;
    ShoebillStringView path;

    uint64_t size;
    uint64_t attributes;

    int64_t modified_ns;

    int32_t type;
    uint32_t permissions;

} ShoebillDirectoryEntry;

/* ============================================================
 * Document flags
 * ============================================================ */

#define SHOEBILL_DOCUMENT_DIRTY       (UINT64_C(1) << 0)
#define SHOEBILL_DOCUMENT_READ_ONLY   (UINT64_C(1) << 1)
#define SHOEBILL_DOCUMENT_UNTITLED    (UINT64_C(1) << 2)
#define SHOEBILL_DOCUMENT_EXTERNAL    (UINT64_C(1) << 3)
#define SHOEBILL_DOCUMENT_BINARY      (UINT64_C(1) << 4)
#define SHOEBILL_DOCUMENT_LOADING     (UINT64_C(1) << 5)
#define SHOEBILL_DOCUMENT_SAVING      (UINT64_C(1) << 6)
#define SHOEBILL_DOCUMENT_CONFLICT    (UINT64_C(1) << 7)
#define SHOEBILL_DOCUMENT_RECOVERED   (UINT64_C(1) << 8)
#define SHOEBILL_DOCUMENT_LARGE       (UINT64_C(1) << 9)
#define SHOEBILL_DOCUMENT_GENERATED   (UINT64_C(1) << 10)
#define SHOEBILL_DOCUMENT_PINNED      (UINT64_C(1) << 11)

/* ============================================================
 * Document information
 * ============================================================ */

typedef struct ShoebillDocumentInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t document_id;
    uint64_t buffer_id;
    uint64_t project_id;

    uint64_t revision;
    uint64_t saved_revision;

    uint64_t byte_count;
    uint64_t line_count;

    uint64_t flags;

    int32_t encoding;
    int32_t line_ending;

    int64_t created_ns;
    int64_t modified_ns;
    int64_t saved_ns;

    ShoebillStringView name;
    ShoebillStringView path;
    ShoebillStringView language;

} ShoebillDocumentInformation;

/* ============================================================
 * Diagnostic severity
 *
 * Values follow the LSP severity convention.
 * ============================================================ */

typedef int32_t ShoebillDiagnosticSeverity;

enum {
    SHOEBILL_DIAGNOSTIC_UNKNOWN = 0,
    SHOEBILL_DIAGNOSTIC_ERROR = 1,
    SHOEBILL_DIAGNOSTIC_WARNING = 2,
    SHOEBILL_DIAGNOSTIC_INFORMATION = 3,
    SHOEBILL_DIAGNOSTIC_HINT = 4
};

#define SHOEBILL_DIAGNOSTIC_UNNECESSARY UINT32_C(1)
#define SHOEBILL_DIAGNOSTIC_DEPRECATED  UINT32_C(2)
#define SHOEBILL_DIAGNOSTIC_FIXABLE     UINT32_C(4)

/* ============================================================
 * Diagnostic information
 * ============================================================ */

typedef struct ShoebillDiagnostic {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t diagnostic_id;
    uint64_t document_id;
    uint64_t revision;

    int32_t severity;
    uint32_t flags;

    ShoebillTextRange range;

    ShoebillStringView source;
    ShoebillStringView code;
    ShoebillStringView message;
    ShoebillStringView documentation_uri;

} ShoebillDiagnostic;

/* ============================================================
 * Symbol kinds
 *
 * Compatible with LSP SymbolKind identifiers.
 * ============================================================ */

enum {
    SHOEBILL_SYMBOL_UNKNOWN = 0,
    SHOEBILL_SYMBOL_FILE = 1,
    SHOEBILL_SYMBOL_MODULE = 2,
    SHOEBILL_SYMBOL_NAMESPACE = 3,
    SHOEBILL_SYMBOL_PACKAGE = 4,
    SHOEBILL_SYMBOL_CLASS = 5,
    SHOEBILL_SYMBOL_METHOD = 6,
    SHOEBILL_SYMBOL_PROPERTY = 7,
    SHOEBILL_SYMBOL_FIELD = 8,
    SHOEBILL_SYMBOL_CONSTRUCTOR = 9,
    SHOEBILL_SYMBOL_ENUM = 10,
    SHOEBILL_SYMBOL_INTERFACE = 11,
    SHOEBILL_SYMBOL_FUNCTION = 12,
    SHOEBILL_SYMBOL_VARIABLE = 13,
    SHOEBILL_SYMBOL_CONSTANT = 14,
    SHOEBILL_SYMBOL_STRING = 15,
    SHOEBILL_SYMBOL_NUMBER = 16,
    SHOEBILL_SYMBOL_BOOLEAN = 17,
    SHOEBILL_SYMBOL_ARRAY = 18,
    SHOEBILL_SYMBOL_OBJECT = 19,
    SHOEBILL_SYMBOL_KEY = 20,
    SHOEBILL_SYMBOL_NULL = 21,
    SHOEBILL_SYMBOL_ENUM_MEMBER = 22,
    SHOEBILL_SYMBOL_STRUCT = 23,
    SHOEBILL_SYMBOL_EVENT = 24,
    SHOEBILL_SYMBOL_OPERATOR = 25,
    SHOEBILL_SYMBOL_TYPE_PARAMETER = 26
};

typedef struct ShoebillSymbol {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t symbol_id;
    uint64_t parent_id;
    uint64_t document_id;
    uint64_t revision;

    int32_t kind;
    uint32_t flags;

    ShoebillStringView name;
    ShoebillStringView detail;
    ShoebillStringView qualified_name;

    ShoebillTextRange range;
    ShoebillTextRange selection_range;

} ShoebillSymbol;

/* ============================================================
 * Task priorities
 * ============================================================ */

enum {
    SHOEBILL_PRIORITY_IDLE = 0,
    SHOEBILL_PRIORITY_LOW = 1,
    SHOEBILL_PRIORITY_NORMAL = 2,
    SHOEBILL_PRIORITY_HIGH = 3,
    SHOEBILL_PRIORITY_CRITICAL = 4
};

/* ============================================================
 * Task information
 * ============================================================ */

typedef struct ShoebillTaskInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t task_id;
    uint64_t parent_id;

    int32_t state;
    int32_t priority;
    int32_t status;

    uint32_t flags;

    uint64_t completed;
    uint64_t total;

    int64_t created_ns;
    int64_t started_ns;
    int64_t finished_ns;

    ShoebillStringView name;
    ShoebillStringView description;

} ShoebillTaskInformation;

/* ============================================================
 * Log levels
 * ============================================================ */

enum {
    SHOEBILL_LOG_TRACE = 0,
    SHOEBILL_LOG_DEBUG = 1,
    SHOEBILL_LOG_INFO = 2,
    SHOEBILL_LOG_WARNING = 3,
    SHOEBILL_LOG_ERROR = 4,
    SHOEBILL_LOG_FATAL = 5,
    SHOEBILL_LOG_OFF = 6
};

typedef struct ShoebillLogRecord {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t sequence;

    int64_t timestamp_ns;
    int64_t thread_id;

    int32_t level;
    int32_t error_code;

    ShoebillStringView subsystem;
    ShoebillStringView message;
    ShoebillStringView source_file;

    uint32_t source_line;
    uint32_t reserved;

} ShoebillLogRecord;

/* ============================================================
 * Generic error information
 * ============================================================ */

typedef struct ShoebillErrorInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    int32_t native_error;

    uint64_t object_id;

    int64_t timestamp_ns;

    char subsystem[128];
    char operation[128];
    char message[SHOEBILL_MAX_MESSAGE];

} ShoebillErrorInformation;

/* ============================================================
 * Input modifiers
 * ============================================================ */

#define SHOEBILL_MOD_NONE    UINT32_C(0)
#define SHOEBILL_MOD_SHIFT   UINT32_C(1)
#define SHOEBILL_MOD_CONTROL UINT32_C(2)
#define SHOEBILL_MOD_ALT     UINT32_C(4)
#define SHOEBILL_MOD_SUPER   UINT32_C(8)
#define SHOEBILL_MOD_CAPS    UINT32_C(16)
#define SHOEBILL_MOD_NUM     UINT32_C(32)
#define SHOEBILL_MOD_SCROLL  UINT32_C(64)
#define SHOEBILL_MOD_ALTGR   UINT32_C(128)

/* ============================================================
 * Mouse buttons
 * ============================================================ */

enum {
    SHOEBILL_MOUSE_UNKNOWN = 0,
    SHOEBILL_MOUSE_LEFT = 1,
    SHOEBILL_MOUSE_MIDDLE = 2,
    SHOEBILL_MOUSE_RIGHT = 3,
    SHOEBILL_MOUSE_BACK = 4,
    SHOEBILL_MOUSE_FORWARD = 5
};

/* ============================================================
 * Keyboard event
 * ============================================================ */

typedef struct ShoebillKeyboardEvent {
    uint32_t keycode;
    uint32_t scancode;
    uint32_t codepoint;
    uint32_t modifiers;

    uint8_t pressed;
    uint8_t repeated;

    uint8_t reserved[6];

} ShoebillKeyboardEvent;

/* ============================================================
 * Pointer event
 * ============================================================ */

typedef struct ShoebillPointerEvent {
    float x;
    float y;

    float delta_x;
    float delta_y;

    float wheel_x;
    float wheel_y;

    uint32_t button;
    uint32_t buttons;
    uint32_t modifiers;
    uint32_t clicks;

} ShoebillPointerEvent;

/* ============================================================
 * Display information
 * ============================================================ */

typedef struct ShoebillDisplayInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t display_id;

    ShoebillRectI32 bounds;
    ShoebillRectI32 usable_bounds;

    uint32_t pixel_width;
    uint32_t pixel_height;

    float scale;
    float dpi_x;
    float dpi_y;
    float refresh_rate;

    uint8_t primary;
    uint8_t hdr;

    uint8_t reserved[6];

    char name[SHOEBILL_MAX_NAME];

} ShoebillDisplayInformation;

/* ============================================================
 * Window information
 * ============================================================ */

#define SHOEBILL_WINDOW_VISIBLE    (UINT64_C(1) << 0)
#define SHOEBILL_WINDOW_FOCUSED    (UINT64_C(1) << 1)
#define SHOEBILL_WINDOW_MINIMIZED  (UINT64_C(1) << 2)
#define SHOEBILL_WINDOW_MAXIMIZED  (UINT64_C(1) << 3)
#define SHOEBILL_WINDOW_FULLSCREEN (UINT64_C(1) << 4)
#define SHOEBILL_WINDOW_RESIZABLE  (UINT64_C(1) << 5)
#define SHOEBILL_WINDOW_BORDERLESS (UINT64_C(1) << 6)
#define SHOEBILL_WINDOW_HIGH_DPI   (UINT64_C(1) << 7)
#define SHOEBILL_WINDOW_TOPMOST    (UINT64_C(1) << 8)

typedef struct ShoebillWindowInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t window_id;
    uint64_t display_id;

    ShoebillRectI32 bounds;
    ShoebillSizeU32 pixel_size;

    uint64_t flags;

    float scale;
    float opacity;

    char title[SHOEBILL_MAX_TITLE];

} ShoebillWindowInformation;

/* ============================================================
 * Generic application events
 *
 * Separate namespace from the historical SDL bridge events.
 * ============================================================ */

typedef int32_t ShoebillEventType;

enum {
    SHOEBILL_EVENT_NONE = 0,

    SHOEBILL_EVENT_APPLICATION_START = 100,
    SHOEBILL_EVENT_APPLICATION_QUIT = 101,
    SHOEBILL_EVENT_APPLICATION_SUSPEND = 102,
    SHOEBILL_EVENT_APPLICATION_RESUME = 103,

    SHOEBILL_EVENT_WINDOW_CREATED = 200,
    SHOEBILL_EVENT_WINDOW_CLOSED = 201,
    SHOEBILL_EVENT_WINDOW_RESIZED = 202,
    SHOEBILL_EVENT_WINDOW_MOVED = 203,
    SHOEBILL_EVENT_WINDOW_FOCUSED = 204,
    SHOEBILL_EVENT_WINDOW_UNFOCUSED = 205,
    SHOEBILL_EVENT_WINDOW_MINIMIZED = 206,
    SHOEBILL_EVENT_WINDOW_MAXIMIZED = 207,
    SHOEBILL_EVENT_WINDOW_RESTORED = 208,

    SHOEBILL_EVENT_KEY_DOWN = 300,
    SHOEBILL_EVENT_KEY_UP = 301,
    SHOEBILL_EVENT_TEXT_INPUT = 302,
    SHOEBILL_EVENT_TEXT_EDITING = 303,

    SHOEBILL_EVENT_MOUSE_DOWN = 400,
    SHOEBILL_EVENT_MOUSE_UP = 401,
    SHOEBILL_EVENT_MOUSE_MOVE = 402,
    SHOEBILL_EVENT_MOUSE_WHEEL = 403,
    SHOEBILL_EVENT_MOUSE_ENTER = 404,
    SHOEBILL_EVENT_MOUSE_LEAVE = 405,

    SHOEBILL_EVENT_DOCUMENT_OPENED = 500,
    SHOEBILL_EVENT_DOCUMENT_CLOSED = 501,
    SHOEBILL_EVENT_DOCUMENT_CHANGED = 502,
    SHOEBILL_EVENT_DOCUMENT_SAVED = 503,
    SHOEBILL_EVENT_DOCUMENT_RELOADED = 504,
    SHOEBILL_EVENT_DOCUMENT_CONFLICT = 505,

    SHOEBILL_EVENT_FILE_CREATED = 600,
    SHOEBILL_EVENT_FILE_MODIFIED = 601,
    SHOEBILL_EVENT_FILE_DELETED = 602,
    SHOEBILL_EVENT_FILE_RENAMED = 603,

    SHOEBILL_EVENT_TASK_STARTED = 700,
    SHOEBILL_EVENT_TASK_PROGRESS = 701,
    SHOEBILL_EVENT_TASK_COMPLETED = 702,
    SHOEBILL_EVENT_TASK_FAILED = 703,
    SHOEBILL_EVENT_TASK_CANCELLED = 704,

    SHOEBILL_EVENT_PROCESS_STARTED = 800,
    SHOEBILL_EVENT_PROCESS_OUTPUT = 801,
    SHOEBILL_EVENT_PROCESS_EXITED = 802,

    SHOEBILL_EVENT_TERMINAL_OUTPUT = 900,
    SHOEBILL_EVENT_TERMINAL_EXITED = 901,
    SHOEBILL_EVENT_TERMINAL_RESIZED = 902,

    SHOEBILL_EVENT_COMPILER_STARTED = 1000,
    SHOEBILL_EVENT_COMPILER_OUTPUT = 1001,
    SHOEBILL_EVENT_COMPILER_DIAGNOSTIC = 1002,
    SHOEBILL_EVENT_COMPILER_FINISHED = 1003,

    SHOEBILL_EVENT_DEBUGGER_STARTED = 1100,
    SHOEBILL_EVENT_DEBUGGER_STOPPED = 1101,
    SHOEBILL_EVENT_DEBUGGER_CONTINUED = 1102,
    SHOEBILL_EVENT_DEBUGGER_EXITED = 1103,

    SHOEBILL_EVENT_CLIPBOARD_CHANGED = 1200,
    SHOEBILL_EVENT_THEME_CHANGED = 1201,
    SHOEBILL_EVENT_SETTINGS_CHANGED = 1202,
    SHOEBILL_EVENT_DISPLAY_CHANGED = 1203,

    SHOEBILL_EVENT_EXTENSION_LOADED = 1300,
    SHOEBILL_EVENT_EXTENSION_UNLOADED = 1301,
    SHOEBILL_EVENT_EXTENSION_FAILED = 1302,

    SHOEBILL_EVENT_TIMER = 1400,
    SHOEBILL_EVENT_NOTIFICATION = 1401,
    SHOEBILL_EVENT_ERROR = 1402,

    SHOEBILL_EVENT_USER = 10000
};

/* ============================================================
 * Event payload
 * ============================================================ */

typedef union ShoebillEventPayload {
    ShoebillKeyboardEvent keyboard;
    ShoebillPointerEvent pointer;

    ShoebillRectI32 rectangle;
    ShoebillSizeU32 size;

    ShoebillStringView text;
    ShoebillByteView bytes;

    int64_t signed_values[8];
    uint64_t unsigned_values[8];

    uint8_t raw[64];

} ShoebillEventPayload;

/* ============================================================
 * Application event
 *
 * Borrowed payloads must remain valid during dispatch.
 * ============================================================ */

typedef struct ShoebillEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t event_id;
    uint64_t sequence;

    int64_t timestamp_ns;

    int32_t type;
    uint32_t flags;

    uint64_t source_id;
    uint64_t target_id;

    ShoebillEventPayload payload;

} ShoebillEvent;

#define SHOEBILL_EVENT_FLAG_HANDLED   UINT32_C(1)
#define SHOEBILL_EVENT_FLAG_CANCELLED UINT32_C(2)
#define SHOEBILL_EVENT_FLAG_SYNTHETIC UINT32_C(4)
#define SHOEBILL_EVENT_FLAG_BUBBLES   UINT32_C(8)

/* ============================================================
 * Callbacks
 * ============================================================ */

typedef void (*ShoebillCallback)(
    void *context
);

typedef void (*ShoebillEventCallback)(
    void *context,
    const ShoebillEvent *event
);

typedef void (*ShoebillLogCallback)(
    void *context,
    const ShoebillLogRecord *record
);

typedef void (*ShoebillProgressCallback)(
    void *context,
    uint64_t completed,
    uint64_t total
);

typedef bool (*ShoebillCancellationCallback)(
    void *context
);

typedef int32_t (*ShoebillTaskCallback)(
    void *context
);

typedef int32_t (*ShoebillCompareCallback)(
    const void *left,
    const void *right,
    void *context
);

/* ============================================================
 * Platform information
 * ============================================================ */

typedef struct ShoebillSystemInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t operating_system;
    int32_t architecture;
    int32_t endianness;
    int32_t build_type;

    uint32_t pointer_bits;
    uint32_t logical_cpus;
    uint32_t physical_cpus;
    uint32_t page_size;

    uint64_t physical_memory;
    uint64_t available_memory;

    uint64_t capabilities;

    uint8_t translated;
    uint8_t virtualized;

    uint8_t reserved[6];

    char system_name[128];
    char system_version[128];
    char kernel_version[128];
    char machine[128];
    char hostname[256];

} ShoebillSystemInformation;

/* ============================================================
 * Memory statistics
 * ============================================================ */

typedef struct ShoebillMemoryStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t allocated_bytes;
    uint64_t released_bytes;
    uint64_t active_bytes;
    uint64_t peak_bytes;

    uint64_t allocation_count;
    uint64_t reallocation_count;
    uint64_t deallocation_count;
    uint64_t failed_allocations;

} ShoebillMemoryStatistics;

/* ============================================================
 * Performance statistics
 * ============================================================ */

typedef struct ShoebillPerformanceStatistics {
    uint64_t sample_count;

    int64_t minimum_ns;
    int64_t maximum_ns;
    int64_t total_ns;

    double mean_ns;
    double variance_ns;
    double standard_deviation_ns;

    double percentile_50_ns;
    double percentile_95_ns;
    double percentile_99_ns;

} ShoebillPerformanceStatistics;

/* ============================================================
 * Generic ABI initialization
 * ============================================================ */

#define SHOEBILL_TYPES_INIT(object) \
    do { \
        memset(&(object), 0, sizeof(object)); \
        (object).struct_size = (uint32_t)sizeof(object); \
        (object).abi_version = SHOEBILL_TYPES_ABI_VERSION; \
    } while (0)

/* ============================================================
 * Boolean helpers
 * ============================================================ */

static inline ShoebillBool
shoebill_types_bool(bool value)
{
    return value ? SHOEBILL_TRUE : SHOEBILL_FALSE;
}

static inline bool
shoebill_types_to_bool(ShoebillBool value)
{
    return value != SHOEBILL_FALSE;
}

static inline bool
shoebill_types_bool_valid(ShoebillBool value)
{
    return value == SHOEBILL_FALSE ||
           value == SHOEBILL_TRUE;
}

/* ============================================================
 * Status helpers
 * ============================================================ */

static inline bool
shoebill_types_status_ok(int32_t status)
{
    return status == SHOEBILL_STATUS_OK;
}

static inline bool
shoebill_types_status_failed(int32_t status)
{
    return status < 0;
}

static inline bool
shoebill_types_status_retryable(int32_t status)
{
    return status == SHOEBILL_STATUS_BUSY ||
           status == SHOEBILL_STATUS_TIMEOUT ||
           status == SHOEBILL_STATUS_INTERRUPTED ||
           status == SHOEBILL_STATUS_WOULD_BLOCK ||
           status == SHOEBILL_STATUS_NOT_READY;
}

static inline ShoebillResult
shoebill_types_result(
    int32_t status,
    int32_t native_error
)
{
    ShoebillResult result;

    result.status = status;
    result.native_error = native_error;

    return result;
}

/* ============================================================
 * Identifier helpers
 * ============================================================ */

static inline bool
shoebill_types_id_valid(uint64_t id)
{
    return id != SHOEBILL_INVALID_ID;
}

static inline bool
shoebill_types_handle_valid(uint64_t handle)
{
    return handle != SHOEBILL_INVALID_HANDLE;
}

static inline bool
shoebill_types_offset_valid(uint64_t offset)
{
    return offset != SHOEBILL_INVALID_OFFSET;
}

/* ============================================================
 * Generational handles
 *
 * Low 32 bits: index.
 * High 32 bits: generation.
 * Generation zero is reserved.
 * ============================================================ */

static inline uint64_t
shoebill_types_handle_make(
    uint32_t index,
    uint32_t generation
)
{
    if (generation == 0) {
        return SHOEBILL_INVALID_HANDLE;
    }

    return ((uint64_t)generation << 32) |
           (uint64_t)index;
}

static inline uint32_t
shoebill_types_handle_index(uint64_t handle)
{
    return (uint32_t)handle;
}

static inline uint32_t
shoebill_types_handle_generation(uint64_t handle)
{
    return (uint32_t)(handle >> 32);
}

static inline bool
shoebill_types_handle_matches(
    uint64_t handle,
    uint32_t index,
    uint32_t generation
)
{
    return generation != 0 &&
           handle ==
               shoebill_types_handle_make(
                   index,
                   generation
               );
}

/* ============================================================
 * Bit flags
 * ============================================================ */

static inline bool
shoebill_types_flags_has(
    uint64_t flags,
    uint64_t required
)
{
    return (flags & required) == required;
}

static inline bool
shoebill_types_flags_any(
    uint64_t flags,
    uint64_t mask
)
{
    return (flags & mask) != 0;
}

static inline uint64_t
shoebill_types_flags_set(
    uint64_t flags,
    uint64_t mask
)
{
    return flags | mask;
}

static inline uint64_t
shoebill_types_flags_clear(
    uint64_t flags,
    uint64_t mask
)
{
    return flags & ~mask;
}

static inline uint64_t
shoebill_types_flags_toggle(
    uint64_t flags,
    uint64_t mask
)
{
    return flags ^ mask;
}

/* ============================================================
 * Minimum and maximum
 * ============================================================ */

static inline uint64_t
shoebill_types_min_u64(uint64_t a, uint64_t b)
{
    return a < b ? a : b;
}

static inline uint64_t
shoebill_types_max_u64(uint64_t a, uint64_t b)
{
    return a > b ? a : b;
}

static inline int64_t
shoebill_types_min_i64(int64_t a, int64_t b)
{
    return a < b ? a : b;
}

static inline int64_t
shoebill_types_max_i64(int64_t a, int64_t b)
{
    return a > b ? a : b;
}

static inline int32_t
shoebill_types_min_i32(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static inline int32_t
shoebill_types_max_i32(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

/* ============================================================
 * Checked arithmetic
 * ============================================================ */

static inline bool
shoebill_types_add_u64(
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
shoebill_types_sub_u64(
    uint64_t a,
    uint64_t b,
    uint64_t *output
)
{
    if (!output || b > a) {
        return false;
    }

    *output = a - b;

    return true;
}

static inline bool
shoebill_types_mul_u64(
    uint64_t a,
    uint64_t b,
    uint64_t *output
)
{
    if (!output ||
        (b != 0 && a > UINT64_MAX / b)) {
        return false;
    }

    *output = a * b;

    return true;
}

static inline bool
shoebill_types_add_i64(
    int64_t a,
    int64_t b,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if ((b > 0 && a > INT64_MAX - b) ||
        (b < 0 && a < INT64_MIN - b)) {
        return false;
    }

    *output = a + b;

    return true;
}

static inline bool
shoebill_types_sub_i64(
    int64_t a,
    int64_t b,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if ((b > 0 && a < INT64_MIN + b) ||
        (b < 0 && a > INT64_MAX + b)) {
        return false;
    }

    *output = a - b;

    return true;
}

static inline bool
shoebill_types_mul_i64(
    int64_t a,
    int64_t b,
    int64_t *output
)
{
    if (!output) {
        return false;
    }

    if (a == 0 || b == 0) {
        *output = 0;
        return true;
    }

    if (a > 0) {
        if (b > 0 && a > INT64_MAX / b) {
            return false;
        }

        if (b < 0 && b < INT64_MIN / a) {
            return false;
        }
    } else {
        if (b > 0 && a < INT64_MIN / b) {
            return false;
        }

        if (b < 0 && a < INT64_MAX / b) {
            return false;
        }
    }

    *output = a * b;

    return true;
}

/* ============================================================
 * Saturating arithmetic
 * ============================================================ */

static inline uint64_t
shoebill_types_saturating_add_u64(
    uint64_t a,
    uint64_t b
)
{
    return a > UINT64_MAX - b ?
        UINT64_MAX : a + b;
}

static inline uint64_t
shoebill_types_saturating_sub_u64(
    uint64_t a,
    uint64_t b
)
{
    return b > a ? 0 : a - b;
}

/* ============================================================
 * Safe conversions
 * ============================================================ */

static inline bool
shoebill_types_u64_to_size(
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

static inline bool
shoebill_types_u64_to_u32(
    uint64_t value,
    uint32_t *output
)
{
    if (!output || value > UINT32_MAX) {
        return false;
    }

    *output = (uint32_t)value;

    return true;
}

static inline bool
shoebill_types_i64_to_i32(
    int64_t value,
    int32_t *output
)
{
    if (!output ||
        value < INT32_MIN ||
        value > INT32_MAX) {
        return false;
    }

    *output = (int32_t)value;

    return true;
}

static inline bool
shoebill_types_i64_to_u64(
    int64_t value,
    uint64_t *output
)
{
    if (!output || value < 0) {
        return false;
    }

    *output = (uint64_t)value;

    return true;
}

/* ============================================================
 * Alignment
 * ============================================================ */

static inline bool
shoebill_types_power_of_two(uint64_t value)
{
    return value != 0 &&
           (value & (value - 1)) == 0;
}

static inline bool
shoebill_types_align_up(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_types_power_of_two(alignment)) {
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
shoebill_types_align_down(
    uint64_t value,
    uint64_t alignment,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_types_power_of_two(alignment)) {
        return false;
    }

    *output = value & ~(alignment - 1);

    return true;
}

/* ============================================================
 * String views
 * ============================================================ */

static inline ShoebillStringView
shoebill_types_string_empty(void)
{
    ShoebillStringView view;

    view.data = NULL;
    view.length = 0;

    return view;
}

static inline ShoebillStringView
shoebill_types_string_view(
    const void *data,
    uint64_t length
)
{
    ShoebillStringView view;

    view.data = (const uint8_t *)data;
    view.length = length;

    return view;
}

static inline ShoebillStringView
shoebill_types_string_from_cstr(
    const char *text
)
{
    if (!text) {
        return shoebill_types_string_empty();
    }

    return shoebill_types_string_view(
        text,
        (uint64_t)strlen(text)
    );
}

static inline bool
shoebill_types_string_valid(
    ShoebillStringView view
)
{
    return view.length <= SIZE_MAX &&
           (view.length == 0 || view.data != NULL);
}

static inline bool
shoebill_types_string_equal(
    ShoebillStringView a,
    ShoebillStringView b
)
{
    if (!shoebill_types_string_valid(a) ||
        !shoebill_types_string_valid(b) ||
        a.length != b.length) {
        return false;
    }

    return a.length == 0 ||
           memcmp(
               a.data,
               b.data,
               (size_t)a.length
           ) == 0;
}

static inline bool
shoebill_types_string_contains_nul(
    ShoebillStringView view
)
{
    if (!shoebill_types_string_valid(view)) {
        return true;
    }

    return view.length != 0 &&
           memchr(
               view.data,
               0,
               (size_t)view.length
           ) != NULL;
}

static inline bool
shoebill_types_string_starts_with(
    ShoebillStringView text,
    ShoebillStringView prefix
)
{
    if (!shoebill_types_string_valid(text) ||
        !shoebill_types_string_valid(prefix) ||
        prefix.length > text.length) {
        return false;
    }

    return prefix.length == 0 ||
           memcmp(
               text.data,
               prefix.data,
               (size_t)prefix.length
           ) == 0;
}

static inline bool
shoebill_types_string_ends_with(
    ShoebillStringView text,
    ShoebillStringView suffix
)
{
    if (!shoebill_types_string_valid(text) ||
        !shoebill_types_string_valid(suffix) ||
        suffix.length > text.length) {
        return false;
    }

    return suffix.length == 0 ||
           memcmp(
               text.data + text.length - suffix.length,
               suffix.data,
               (size_t)suffix.length
           ) == 0;
}

static inline bool
shoebill_types_string_slice(
    ShoebillStringView text,
    uint64_t start,
    uint64_t end,
    ShoebillStringView *output
)
{
    if (!output ||
        !shoebill_types_string_valid(text) ||
        start > end ||
        end > text.length) {
        return false;
    }

    output->data = text.data ?
        text.data + start : NULL;

    output->length = end - start;

    return true;
}

/* ============================================================
 * C string copy
 *
 * Capacity includes the terminating NUL.
 * Length excludes the terminating NUL.
 * ============================================================ */

static inline int32_t
shoebill_types_string_copy(
    ShoebillStringView source,
    char *destination,
    uint64_t capacity,
    uint64_t *length
)
{
    if (!length ||
        !shoebill_types_string_valid(source) ||
        shoebill_types_string_contains_nul(source)) {
        return SHOEBILL_STATUS_INVALID;
    }

    *length = source.length;

    if (!destination && capacity == 0) {
        return SHOEBILL_STATUS_OK;
    }

    if (!destination || capacity > SIZE_MAX) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (capacity <= source.length) {
        return SHOEBILL_STATUS_BUFFER_SMALL;
    }

    if (source.length != 0) {
        memmove(
            destination,
            source.data,
            (size_t)source.length
        );
    }

    destination[source.length] = '\0';

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * ASCII helpers
 * ============================================================ */

static inline bool
shoebill_types_ascii_digit(uint8_t value)
{
    return value >= '0' && value <= '9';
}

static inline bool
shoebill_types_ascii_alpha(uint8_t value)
{
    return (value >= 'a' && value <= 'z') ||
           (value >= 'A' && value <= 'Z');
}

static inline bool
shoebill_types_ascii_alphanumeric(uint8_t value)
{
    return shoebill_types_ascii_alpha(value) ||
           shoebill_types_ascii_digit(value);
}

static inline bool
shoebill_types_ascii_space(uint8_t value)
{
    return value == ' ' ||
           value == '\t' ||
           value == '\n' ||
           value == '\r' ||
           value == '\v' ||
           value == '\f';
}

static inline bool
shoebill_types_ascii_identifier_start(uint8_t value)
{
    return shoebill_types_ascii_alpha(value) ||
           value == '_';
}

static inline bool
shoebill_types_ascii_identifier_continue(uint8_t value)
{
    return shoebill_types_ascii_alphanumeric(value) ||
           value == '_';
}

static inline uint8_t
shoebill_types_ascii_lower(uint8_t value)
{
    if (value >= 'A' && value <= 'Z') {
        return (uint8_t)(value + ('a' - 'A'));
    }

    return value;
}

static inline uint8_t
shoebill_types_ascii_upper(uint8_t value)
{
    if (value >= 'a' && value <= 'z') {
        return (uint8_t)(value - ('a' - 'A'));
    }

    return value;
}

static inline bool
shoebill_types_string_equal_ascii_case(
    ShoebillStringView a,
    ShoebillStringView b
)
{
    if (!shoebill_types_string_valid(a) ||
        !shoebill_types_string_valid(b) ||
        a.length != b.length) {
        return false;
    }

    for (uint64_t i = 0; i < a.length; ++i) {
        if (shoebill_types_ascii_lower(a.data[i]) !=
            shoebill_types_ascii_lower(b.data[i])) {
            return false;
        }
    }

    return true;
}

static inline ShoebillStringView
shoebill_types_string_trim_ascii(
    ShoebillStringView text
)
{
    if (!shoebill_types_string_valid(text)) {
        return shoebill_types_string_empty();
    }

    uint64_t start = 0;
    uint64_t end = text.length;

    while (start < end &&
           shoebill_types_ascii_space(
               text.data[start]
           )) {
        ++start;
    }

    while (end > start &&
           shoebill_types_ascii_space(
               text.data[end - 1]
           )) {
        --end;
    }

    ShoebillStringView result;

    result.data = text.data ?
        text.data + start : NULL;

    result.length = end - start;

    return result;
}

/* ============================================================
 * Unicode scalar validation
 * ============================================================ */

static inline bool
shoebill_types_unicode_valid(uint32_t value)
{
    return value <= UINT32_C(0x10FFFF) &&
           !(value >= UINT32_C(0xD800) &&
             value <= UINT32_C(0xDFFF));
}

static inline uint32_t
shoebill_types_utf8_scalar_length(uint32_t value)
{
    if (!shoebill_types_unicode_valid(value)) {
        return 0;
    }

    if (value <= 0x7F) {
        return 1;
    }

    if (value <= 0x7FF) {
        return 2;
    }

    if (value <= 0xFFFF) {
        return 3;
    }

    return 4;
}

/* ============================================================
 * UTF-8 decoding
 *
 * Positive: bytes consumed.
 * Zero: incomplete sequence.
 * Negative: invalid sequence.
 * ============================================================ */

static inline int32_t
shoebill_types_utf8_decode(
    const uint8_t *data,
    uint64_t length,
    uint32_t *output
)
{
    if (!output || (!data && length != 0)) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    uint8_t first = data[0];

    uint32_t value;
    uint32_t count;
    uint32_t minimum;

    if (first <= 0x7F) {
        *output = first;
        return 1;
    }

    if (first >= 0xC2 && first <= 0xDF) {
        count = 2;
        minimum = 0x80;
        value = first & 0x1F;
    } else if (first >= 0xE0 && first <= 0xEF) {
        count = 3;
        minimum = 0x800;
        value = first & 0x0F;
    } else if (first >= 0xF0 && first <= 0xF4) {
        count = 4;
        minimum = 0x10000;
        value = first & 0x07;
    } else {
        return SHOEBILL_STATUS_INVALID_ENCODING;
    }

    for (uint32_t i = 1; i < count; ++i) {
        if (i >= length) {
            return 0;
        }

        uint8_t byte = data[i];

        if ((byte & 0xC0) != 0x80) {
            return SHOEBILL_STATUS_INVALID_ENCODING;
        }

        if (i == 1) {
            if ((first == 0xE0 && byte < 0xA0) ||
                (first == 0xED && byte > 0x9F) ||
                (first == 0xF0 && byte < 0x90) ||
                (first == 0xF4 && byte > 0x8F)) {
                return SHOEBILL_STATUS_INVALID_ENCODING;
            }
        }

        value = (value << 6) | (byte & 0x3F);
    }

    if (value < minimum ||
        !shoebill_types_unicode_valid(value)) {
        return SHOEBILL_STATUS_INVALID_ENCODING;
    }

    *output = value;

    return (int32_t)count;
}

/* ============================================================
 * UTF-8 encoding
 * ============================================================ */

static inline uint32_t
shoebill_types_utf8_encode(
    uint32_t value,
    uint8_t output[4]
)
{
    if (!output) {
        return 0;
    }

    uint32_t length =
        shoebill_types_utf8_scalar_length(value);

    switch (length) {
        case 1:
            output[0] = (uint8_t)value;
            break;

        case 2:
            output[0] =
                (uint8_t)(0xC0 | (value >> 6));

            output[1] =
                (uint8_t)(0x80 | (value & 0x3F));
            break;

        case 3:
            output[0] =
                (uint8_t)(0xE0 | (value >> 12));

            output[1] =
                (uint8_t)(0x80 |
                    ((value >> 6) & 0x3F));

            output[2] =
                (uint8_t)(0x80 | (value & 0x3F));
            break;

        case 4:
            output[0] =
                (uint8_t)(0xF0 | (value >> 18));

            output[1] =
                (uint8_t)(0x80 |
                    ((value >> 12) & 0x3F));

            output[2] =
                (uint8_t)(0x80 |
                    ((value >> 6) & 0x3F));

            output[3] =
                (uint8_t)(0x80 | (value & 0x3F));
            break;

        default:
            return 0;
    }

    return length;
}

static inline bool
shoebill_types_utf8_valid(
    ShoebillStringView text
)
{
    if (!shoebill_types_string_valid(text)) {
        return false;
    }

    uint64_t offset = 0;

    while (offset < text.length) {
        uint32_t value;

        int32_t consumed =
            shoebill_types_utf8_decode(
                text.data + offset,
                text.length - offset,
                &value
            );

        if (consumed <= 0) {
            return false;
        }

        offset += (uint64_t)consumed;
    }

    return true;
}

static inline bool
shoebill_types_utf8_count(
    ShoebillStringView text,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_types_string_valid(text)) {
        return false;
    }

    uint64_t offset = 0;
    uint64_t count = 0;

    while (offset < text.length) {
        uint32_t value;

        int32_t consumed =
            shoebill_types_utf8_decode(
                text.data + offset,
                text.length - offset,
                &value
            );

        if (consumed <= 0) {
            return false;
        }

        offset += (uint64_t)consumed;
        ++count;
    }

    *output = count;

    return true;
}

/* ============================================================
 * UTF-16 length
 *
 * Useful for LSP position conversion.
 * ============================================================ */

static inline bool
shoebill_types_utf16_length(
    ShoebillStringView text,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_types_string_valid(text)) {
        return false;
    }

    uint64_t offset = 0;
    uint64_t count = 0;

    while (offset < text.length) {
        uint32_t value;

        int32_t consumed =
            shoebill_types_utf8_decode(
                text.data + offset,
                text.length - offset,
                &value
            );

        if (consumed <= 0) {
            return false;
        }

        count += value > 0xFFFF ? 2 : 1;
        offset += (uint64_t)consumed;
    }

    *output = count;

    return true;
}

/* ============================================================
 * BOM detection
 * ============================================================ */

static inline int32_t
shoebill_types_detect_bom(
    ShoebillByteView bytes,
    uint32_t *bom_length
)
{
    if (bom_length) {
        *bom_length = 0;
    }

    if ((!bytes.data && bytes.length != 0) ||
        bytes.length > SIZE_MAX) {
        return SHOEBILL_ENCODING_UNKNOWN;
    }

    if (bytes.length >= 4) {
        if (memcmp(
                bytes.data,
                SHOEBILL_UTF32_LE_BOM,
                4
            ) == 0) {
            if (bom_length) {
                *bom_length = 4;
            }

            return SHOEBILL_ENCODING_UTF32_LE;
        }

        if (memcmp(
                bytes.data,
                SHOEBILL_UTF32_BE_BOM,
                4
            ) == 0) {
            if (bom_length) {
                *bom_length = 4;
            }

            return SHOEBILL_ENCODING_UTF32_BE;
        }
    }

    if (bytes.length >= 3 &&
        memcmp(
            bytes.data,
            SHOEBILL_UTF8_BOM,
            3
        ) == 0) {
        if (bom_length) {
            *bom_length = 3;
        }

        return SHOEBILL_ENCODING_UTF8_BOM;
    }

    if (bytes.length >= 2) {
        if (memcmp(
                bytes.data,
                SHOEBILL_UTF16_LE_BOM,
                2
            ) == 0) {
            if (bom_length) {
                *bom_length = 2;
            }

            return SHOEBILL_ENCODING_UTF16_LE;
        }

        if (memcmp(
                bytes.data,
                SHOEBILL_UTF16_BE_BOM,
                2
            ) == 0) {
            if (bom_length) {
                *bom_length = 2;
            }

            return SHOEBILL_ENCODING_UTF16_BE;
        }
    }

    return SHOEBILL_ENCODING_UNKNOWN;
}

/* ============================================================
 * Line-ending detection
 * ============================================================ */

static inline int32_t
shoebill_types_detect_line_ending(
    ShoebillStringView text
)
{
    if (!shoebill_types_string_valid(text)) {
        return SHOEBILL_LINE_ENDING_UNKNOWN;
    }

    bool lf = false;
    bool crlf = false;
    bool cr = false;

    for (uint64_t i = 0; i < text.length; ++i) {
        if (text.data[i] == '\r') {
            if (i + 1 < text.length &&
                text.data[i + 1] == '\n') {
                crlf = true;
                ++i;
            } else {
                cr = true;
            }
        } else if (text.data[i] == '\n') {
            lf = true;
        }
    }

    unsigned kinds =
        (unsigned)lf +
        (unsigned)crlf +
        (unsigned)cr;

    if (kinds > 1) {
        return SHOEBILL_LINE_ENDING_MIXED;
    }

    if (lf) {
        return SHOEBILL_LINE_ENDING_LF;
    }

    if (crlf) {
        return SHOEBILL_LINE_ENDING_CRLF;
    }

    if (cr) {
        return SHOEBILL_LINE_ENDING_CR;
    }

    return SHOEBILL_LINE_ENDING_UNKNOWN;
}

/* ============================================================
 * Slice validation
 * ============================================================ */

static inline bool
shoebill_types_slice_valid(ShoebillSlice slice)
{
    uint64_t bytes;

    return slice.element_size != 0 &&
           (slice.length == 0 || slice.data != NULL) &&
           shoebill_types_mul_u64(
               slice.length,
               slice.element_size,
               &bytes
           ) &&
           bytes <= SIZE_MAX;
}

static inline const void *
shoebill_types_slice_at(
    ShoebillSlice slice,
    uint64_t index
)
{
    if (!shoebill_types_slice_valid(slice) ||
        index >= slice.length) {
        return NULL;
    }

    return (const uint8_t *)slice.data +
           index * slice.element_size;
}

static inline void *
shoebill_types_mutable_slice_at(
    ShoebillMutableSlice slice,
    uint64_t index
)
{
    ShoebillSlice view;

    view.data = slice.data;
    view.length = slice.length;
    view.element_size = slice.element_size;

    if (!shoebill_types_slice_valid(view) ||
        index >= slice.length) {
        return NULL;
    }

    return (uint8_t *)slice.data +
           index * slice.element_size;
}

/* ============================================================
 * Default allocator
 * ============================================================ */

static inline void *
shoebill_types_default_allocate(
    void *context,
    size_t size
)
{
    (void)context;

    return malloc(size);
}

static inline void *
shoebill_types_default_reallocate(
    void *context,
    void *pointer,
    size_t size
)
{
    (void)context;

    return realloc(pointer, size);
}

static inline void
shoebill_types_default_deallocate(
    void *context,
    void *pointer
)
{
    (void)context;

    free(pointer);
}

static inline ShoebillAllocator
shoebill_types_allocator_default(void)
{
    ShoebillAllocator allocator;

    allocator.context = NULL;

    allocator.allocate =
        shoebill_types_default_allocate;

    allocator.reallocate =
        shoebill_types_default_reallocate;

    allocator.deallocate =
        shoebill_types_default_deallocate;

    return allocator;
}

static inline bool
shoebill_types_allocator_valid(
    ShoebillAllocator allocator
)
{
    return allocator.allocate != NULL &&
           allocator.reallocate != NULL &&
           allocator.deallocate != NULL;
}

/* ============================================================
 * Byte buffer lifecycle
 * ============================================================ */

static inline bool
shoebill_types_buffer_init(
    ShoebillByteBuffer *buffer,
    ShoebillAllocator allocator
)
{
    if (!buffer ||
        !shoebill_types_allocator_valid(allocator)) {
        return false;
    }

    memset(buffer, 0, sizeof(*buffer));

    buffer->allocator = allocator;

    return true;
}

static inline bool
shoebill_types_buffer_valid(
    const ShoebillByteBuffer *buffer
)
{
    return buffer &&
           shoebill_types_allocator_valid(
               buffer->allocator
           ) &&
           buffer->length <= buffer->capacity &&
           buffer->capacity <= SIZE_MAX &&
           ((buffer->capacity == 0 &&
             buffer->data == NULL) ||
            (buffer->capacity != 0 &&
             buffer->data != NULL));
}

static inline void
shoebill_types_buffer_destroy(
    ShoebillByteBuffer *buffer
)
{
    if (!buffer) {
        return;
    }

    if (buffer->data &&
        buffer->allocator.deallocate) {
        buffer->allocator.deallocate(
            buffer->allocator.context,
            buffer->data
        );
    }

    memset(buffer, 0, sizeof(*buffer));
}

static inline void
shoebill_types_buffer_clear(
    ShoebillByteBuffer *buffer
)
{
    if (shoebill_types_buffer_valid(buffer)) {
        buffer->length = 0;
    }
}

/* ============================================================
 * Byte buffer reserve
 * ============================================================ */

static inline int32_t
shoebill_types_buffer_reserve(
    ShoebillByteBuffer *buffer,
    uint64_t required
)
{
    if (!shoebill_types_buffer_valid(buffer)) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (required > SIZE_MAX) {
        return SHOEBILL_STATUS_OVERFLOW;
    }

    if (required <= buffer->capacity) {
        return SHOEBILL_STATUS_OK;
    }

    uint64_t capacity =
        buffer->capacity != 0 ?
        buffer->capacity : 64;

    while (capacity < required) {
        uint64_t growth = capacity / 2 + 1;

        if (capacity > SIZE_MAX - growth) {
            capacity = required;
            break;
        }

        capacity += growth;
    }

    void *memory;

    if (buffer->data) {
        memory = buffer->allocator.reallocate(
            buffer->allocator.context,
            buffer->data,
            (size_t)capacity
        );
    } else {
        memory = buffer->allocator.allocate(
            buffer->allocator.context,
            (size_t)capacity
        );
    }

    if (!memory) {
        return SHOEBILL_STATUS_NO_MEMORY;
    }

    buffer->data = (uint8_t *)memory;
    buffer->capacity = capacity;

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Byte buffer resize
 * ============================================================ */

static inline int32_t
shoebill_types_buffer_resize(
    ShoebillByteBuffer *buffer,
    uint64_t length,
    uint8_t fill
)
{
    if (!shoebill_types_buffer_valid(buffer)) {
        return SHOEBILL_STATUS_INVALID;
    }

    int32_t status =
        shoebill_types_buffer_reserve(
            buffer,
            length
        );

    if (status != SHOEBILL_STATUS_OK) {
        return status;
    }

    if (length > buffer->length) {
        memset(
            buffer->data + buffer->length,
            fill,
            (size_t)(length - buffer->length)
        );
    }

    buffer->length = length;

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Byte buffer append
 *
 * Source must not alias the buffer allocation.
 * Use append_range for internal data.
 * ============================================================ */

static inline int32_t
shoebill_types_buffer_append(
    ShoebillByteBuffer *buffer,
    const void *source,
    uint64_t length
)
{
    if (!shoebill_types_buffer_valid(buffer) ||
        (!source && length != 0)) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (length == 0) {
        return SHOEBILL_STATUS_OK;
    }

    uint64_t required;

    if (!shoebill_types_add_u64(
            buffer->length,
            length,
            &required
        )) {
        return SHOEBILL_STATUS_OVERFLOW;
    }

    int32_t status =
        shoebill_types_buffer_reserve(
            buffer,
            required
        );

    if (status != SHOEBILL_STATUS_OK) {
        return status;
    }

    memcpy(
        buffer->data + buffer->length,
        source,
        (size_t)length
    );

    buffer->length = required;

    return SHOEBILL_STATUS_OK;
}

static inline int32_t
shoebill_types_buffer_append_range(
    ShoebillByteBuffer *buffer,
    uint64_t start,
    uint64_t length
)
{
    if (!shoebill_types_buffer_valid(buffer) ||
        start > buffer->length ||
        length > buffer->length - start) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (length == 0) {
        return SHOEBILL_STATUS_OK;
    }

    uint64_t required;

    if (!shoebill_types_add_u64(
            buffer->length,
            length,
            &required
        )) {
        return SHOEBILL_STATUS_OVERFLOW;
    }

    int32_t status =
        shoebill_types_buffer_reserve(
            buffer,
            required
        );

    if (status != SHOEBILL_STATUS_OK) {
        return status;
    }

    memmove(
        buffer->data + buffer->length,
        buffer->data + start,
        (size_t)length
    );

    buffer->length = required;

    return SHOEBILL_STATUS_OK;
}

static inline int32_t
shoebill_types_buffer_push(
    ShoebillByteBuffer *buffer,
    uint8_t value
)
{
    return shoebill_types_buffer_append(
        buffer,
        &value,
        1
    );
}

/* ============================================================
 * Byte buffer remove
 * ============================================================ */

static inline int32_t
shoebill_types_buffer_remove(
    ShoebillByteBuffer *buffer,
    uint64_t start,
    uint64_t length
)
{
    if (!shoebill_types_buffer_valid(buffer) ||
        start > buffer->length ||
        length > buffer->length - start) {
        return SHOEBILL_STATUS_INVALID;
    }

    if (length == 0) {
        return SHOEBILL_STATUS_OK;
    }

    uint64_t remaining =
        buffer->length - start - length;

    if (remaining != 0) {
        memmove(
            buffer->data + start,
            buffer->data + start + length,
            (size_t)remaining
        );
    }

    buffer->length -= length;

    return SHOEBILL_STATUS_OK;
}

static inline ShoebillByteView
shoebill_types_buffer_view(
    const ShoebillByteBuffer *buffer
)
{
    ShoebillByteView view;

    view.data = NULL;
    view.length = 0;

    if (shoebill_types_buffer_valid(buffer)) {
        view.data = buffer->data;
        view.length = buffer->length;
    }

    return view;
}

/* ============================================================
 * Range helpers
 * ============================================================ */

static inline bool
shoebill_types_range_valid(ShoebillRangeU64 range)
{
    return range.start <= range.end;
}

static inline uint64_t
shoebill_types_range_length(ShoebillRangeU64 range)
{
    return shoebill_types_range_valid(range) ?
        range.end - range.start : 0;
}

static inline bool
shoebill_types_range_contains(
    ShoebillRangeU64 range,
    uint64_t value
)
{
    return shoebill_types_range_valid(range) &&
           value >= range.start &&
           value < range.end;
}

static inline bool
shoebill_types_range_overlaps(
    ShoebillRangeU64 a,
    ShoebillRangeU64 b
)
{
    return a.start < a.end &&
           b.start < b.end &&
           a.start < b.end &&
           b.start < a.end;
}

static inline ShoebillRangeU64
shoebill_types_range_intersection(
    ShoebillRangeU64 a,
    ShoebillRangeU64 b
)
{
    ShoebillRangeU64 result;

    result.start =
        shoebill_types_max_u64(a.start, b.start);

    result.end =
        shoebill_types_min_u64(a.end, b.end);

    if (result.end < result.start) {
        result.end = result.start;
    }

    return result;
}

/* ============================================================
 * Text position helpers
 * ============================================================ */

static inline int32_t
shoebill_types_position_compare(
    ShoebillTextPosition a,
    ShoebillTextPosition b
)
{
    if (a.line != b.line) {
        return a.line < b.line ? -1 : 1;
    }

    if (a.column != b.column) {
        return a.column < b.column ? -1 : 1;
    }

    return 0;
}

static inline bool
shoebill_types_text_range_valid(
    ShoebillTextRange range
)
{
    return shoebill_types_position_compare(
               range.start,
               range.end
           ) <= 0 &&
           range.start.byte_offset <=
               range.end.byte_offset;
}

static inline ShoebillTextRange
shoebill_types_text_range_normalize(
    ShoebillTextRange range
)
{
    if (shoebill_types_position_compare(
            range.start,
            range.end
        ) > 0) {
        ShoebillTextPosition temporary =
            range.start;

        range.start = range.end;
        range.end = temporary;
    }

    return range;
}

/* ============================================================
 * Geometry helpers
 * ============================================================ */

static inline bool
shoebill_types_rect_valid(ShoebillRectI32 rect)
{
    return rect.width >= 0 &&
           rect.height >= 0;
}

static inline bool
shoebill_types_rect_empty(ShoebillRectI32 rect)
{
    return rect.width <= 0 ||
           rect.height <= 0;
}

static inline bool
shoebill_types_rect_contains(
    ShoebillRectI32 rect,
    int32_t x,
    int32_t y
)
{
    if (shoebill_types_rect_empty(rect)) {
        return false;
    }

    int64_t right =
        (int64_t)rect.x + rect.width;

    int64_t bottom =
        (int64_t)rect.y + rect.height;

    return x >= rect.x &&
           y >= rect.y &&
           (int64_t)x < right &&
           (int64_t)y < bottom;
}

static inline bool
shoebill_types_rect_intersects(
    ShoebillRectI32 a,
    ShoebillRectI32 b
)
{
    if (shoebill_types_rect_empty(a) ||
        shoebill_types_rect_empty(b)) {
        return false;
    }

    return (int64_t)a.x <
               (int64_t)b.x + b.width &&
           (int64_t)b.x <
               (int64_t)a.x + a.width &&
           (int64_t)a.y <
               (int64_t)b.y + b.height &&
           (int64_t)b.y <
               (int64_t)a.y + a.height;
}

static inline ShoebillRectI32
shoebill_types_rect_intersection(
    ShoebillRectI32 a,
    ShoebillRectI32 b
)
{
    ShoebillRectI32 result;

    memset(&result, 0, sizeof(result));

    if (!shoebill_types_rect_intersects(a, b)) {
        return result;
    }

    int64_t left =
        shoebill_types_max_i64(a.x, b.x);

    int64_t top =
        shoebill_types_max_i64(a.y, b.y);

    int64_t right =
        shoebill_types_min_i64(
            (int64_t)a.x + a.width,
            (int64_t)b.x + b.width
        );

    int64_t bottom =
        shoebill_types_min_i64(
            (int64_t)a.y + a.height,
            (int64_t)b.y + b.height
        );

    result.x = (int32_t)left;
    result.y = (int32_t)top;
    result.width = (int32_t)(right - left);
    result.height = (int32_t)(bottom - top);

    return result;
}

/* ============================================================
 * Color helpers
 * ============================================================ */

static inline uint32_t
shoebill_types_rgba(
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t alpha
)
{
    return ((uint32_t)red << 24) |
           ((uint32_t)green << 16) |
           ((uint32_t)blue << 8) |
           (uint32_t)alpha;
}

static inline ShoebillColorRGBA8
shoebill_types_rgba_unpack(uint32_t value)
{
    ShoebillColorRGBA8 color;

    color.red = (uint8_t)(value >> 24);
    color.green = (uint8_t)(value >> 16);
    color.blue = (uint8_t)(value >> 8);
    color.alpha = (uint8_t)value;

    return color;
}

static inline uint32_t
shoebill_types_rgba_pack(ShoebillColorRGBA8 color)
{
    return shoebill_types_rgba(
        color.red,
        color.green,
        color.blue,
        color.alpha
    );
}

static inline uint8_t
shoebill_types_color_lerp_channel(
    uint8_t a,
    uint8_t b,
    uint8_t factor
)
{
    uint32_t result =
        (uint32_t)a * (255u - factor) +
        (uint32_t)b * factor;

    return (uint8_t)((result + 127u) / 255u);
}

static inline uint32_t
shoebill_types_color_lerp(
    uint32_t a,
    uint32_t b,
    uint8_t factor
)
{
    ShoebillColorRGBA8 left =
        shoebill_types_rgba_unpack(a);

    ShoebillColorRGBA8 right =
        shoebill_types_rgba_unpack(b);

    return shoebill_types_rgba(
        shoebill_types_color_lerp_channel(
            left.red, right.red, factor
        ),
        shoebill_types_color_lerp_channel(
            left.green, right.green, factor
        ),
        shoebill_types_color_lerp_channel(
            left.blue, right.blue, factor
        ),
        shoebill_types_color_lerp_channel(
            left.alpha, right.alpha, factor
        )
    );
}

/* ============================================================
 * Version helpers
 * ============================================================ */

static inline ShoebillVersion
shoebill_types_version(
    uint32_t major,
    uint32_t minor,
    uint32_t patch,
    uint32_t revision
)
{
    ShoebillVersion version;

    version.major = major;
    version.minor = minor;
    version.patch = patch;
    version.revision = revision;

    return version;
}

static inline int32_t
shoebill_types_version_compare(
    ShoebillVersion a,
    ShoebillVersion b
)
{
    if (a.major != b.major) {
        return a.major < b.major ? -1 : 1;
    }

    if (a.minor != b.minor) {
        return a.minor < b.minor ? -1 : 1;
    }

    if (a.patch != b.patch) {
        return a.patch < b.patch ? -1 : 1;
    }

    if (a.revision != b.revision) {
        return a.revision < b.revision ? -1 : 1;
    }

    return 0;
}

static inline bool
shoebill_types_version_in_range(
    ShoebillVersion version,
    ShoebillVersionRange range
)
{
    int32_t minimum =
        shoebill_types_version_compare(
            version,
            range.minimum
        );

    if (minimum < 0 ||
        (minimum == 0 && !range.include_minimum)) {
        return false;
    }

    if (range.has_maximum) {
        int32_t maximum =
            shoebill_types_version_compare(
                version,
                range.maximum
            );

        if (maximum > 0 ||
            (maximum == 0 && !range.include_maximum)) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * UUID helpers
 * ============================================================ */

static inline bool
shoebill_types_uuid_equal(
    const ShoebillUuid *a,
    const ShoebillUuid *b
)
{
    return a &&
           b &&
           memcmp(a->bytes, b->bytes, 16) == 0;
}

static inline bool
shoebill_types_uuid_nil(
    const ShoebillUuid *uuid
)
{
    if (!uuid) {
        return false;
    }

    for (size_t i = 0; i < 16; ++i) {
        if (uuid->bytes[i] != 0) {
            return false;
        }
    }

    return true;
}

static inline uint32_t
shoebill_types_uuid_version(
    const ShoebillUuid *uuid
)
{
    return uuid ?
        (uint32_t)(uuid->bytes[6] >> 4) : 0;
}

static inline int32_t
shoebill_types_hex_value(uint8_t value)
{
    if (value >= '0' && value <= '9') {
        return value - '0';
    }

    if (value >= 'a' && value <= 'f') {
        return value - 'a' + 10;
    }

    if (value >= 'A' && value <= 'F') {
        return value - 'A' + 10;
    }

    return -1;
}

static inline bool
shoebill_types_uuid_parse(
    ShoebillStringView text,
    ShoebillUuid *output
)
{
    if (!output ||
        !shoebill_types_string_valid(text) ||
        text.length != 36) {
        return false;
    }

    ShoebillUuid result;

    uint32_t byte_index = 0;
    int32_t high = -1;

    for (uint32_t i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 ||
            i == 18 || i == 23) {
            if (text.data[i] != '-') {
                return false;
            }

            continue;
        }

        int32_t value =
            shoebill_types_hex_value(text.data[i]);

        if (value < 0) {
            return false;
        }

        if (high < 0) {
            high = value;
        } else {
            if (byte_index >= 16) {
                return false;
            }

            result.bytes[byte_index++] =
                (uint8_t)((high << 4) | value);

            high = -1;
        }
    }

    if (byte_index != 16 || high != -1) {
        return false;
    }

    *output = result;

    return true;
}

static inline bool
shoebill_types_uuid_format(
    const ShoebillUuid *uuid,
    char *output,
    size_t capacity
)
{
    static const char digits[] =
        "0123456789abcdef";

    if (!uuid || !output || capacity < 37) {
        return false;
    }

    size_t position = 0;

    for (size_t i = 0; i < 16; ++i) {
        if (i == 4 || i == 6 ||
            i == 8 || i == 10) {
            output[position++] = '-';
        }

        output[position++] =
            digits[uuid->bytes[i] >> 4];

        output[position++] =
            digits[uuid->bytes[i] & 0x0F];
    }

    output[position] = '\0';

    return true;
}

/* ============================================================
 * Non-cryptographic hashing
 * ============================================================ */

static inline uint64_t
shoebill_types_hash_fnv1a(
    const void *data,
    uint64_t length
)
{
    if ((!data && length != 0) ||
        length > SIZE_MAX) {
        return 0;
    }

    const uint8_t *bytes =
        (const uint8_t *)data;

    uint64_t hash =
        UINT64_C(14695981039346656037);

    for (uint64_t i = 0; i < length; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }

    return hash;
}

static inline uint64_t
shoebill_types_hash_string(
    ShoebillStringView text
)
{
    return shoebill_types_hash_fnv1a(
        text.data,
        text.length
    );
}

static inline uint64_t
shoebill_types_hash_mix(uint64_t value)
{
    value ^= value >> 30;
    value *= UINT64_C(0xBF58476D1CE4E5B9);

    value ^= value >> 27;
    value *= UINT64_C(0x94D049BB133111EB);

    value ^= value >> 31;

    return value;
}

/* ============================================================
 * Endianness
 * ============================================================ */

static inline int32_t
shoebill_types_native_endianness(void)
{
    const uint16_t value = UINT16_C(0x0102);

    const unsigned char *bytes =
        (const unsigned char *)&value;

    return bytes[0] == 0x02 ?
        SHOEBILL_ENDIAN_LITTLE :
        SHOEBILL_ENDIAN_BIG;
}

static inline uint16_t
shoebill_types_swap_u16(uint16_t value)
{
    return (uint16_t)(
        (value >> 8) |
        (value << 8)
    );
}

static inline uint32_t
shoebill_types_swap_u32(uint32_t value)
{
    return ((value & UINT32_C(0x000000FF)) << 24) |
           ((value & UINT32_C(0x0000FF00)) << 8) |
           ((value & UINT32_C(0x00FF0000)) >> 8) |
           ((value & UINT32_C(0xFF000000)) >> 24);
}

static inline uint64_t
shoebill_types_swap_u64(uint64_t value)
{
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);

    return ((uint64_t)
                shoebill_types_swap_u32(low) << 32) |
           shoebill_types_swap_u32(high);
}

/* ============================================================
 * Compile-time platform detection
 * ============================================================ */

static inline int32_t
shoebill_types_native_os(void)
{
#if defined(_WIN32)
    return SHOEBILL_OS_WINDOWS;
#elif defined(__ANDROID__)
    return SHOEBILL_OS_ANDROID;
#elif defined(__APPLE__) && defined(__MACH__)
    return SHOEBILL_OS_MACOS;
#elif defined(__FreeBSD__)
    return SHOEBILL_OS_FREEBSD;
#elif defined(__OpenBSD__)
    return SHOEBILL_OS_OPENBSD;
#elif defined(__NetBSD__)
    return SHOEBILL_OS_NETBSD;
#elif defined(__DragonFly__)
    return SHOEBILL_OS_DRAGONFLY;
#elif defined(__linux__)
    return SHOEBILL_OS_LINUX;
#elif defined(__sun)
    return SHOEBILL_OS_SOLARIS;
#elif defined(__HAIKU__)
    return SHOEBILL_OS_HAIKU;
#else
    return SHOEBILL_OS_UNKNOWN;
#endif
}

static inline int32_t
shoebill_types_native_architecture(void)
{
#if defined(__x86_64__) || defined(_M_X64)
    return SHOEBILL_ARCH_X86_64;
#elif defined(__i386__) || defined(_M_IX86)
    return SHOEBILL_ARCH_I386;
#elif defined(__aarch64__) || defined(_M_ARM64)
    return SHOEBILL_ARCH_AARCH64;
#elif defined(__arm__) || defined(_M_ARM)
    return SHOEBILL_ARCH_ARM;
#elif defined(__riscv) && __riscv_xlen == 64
    return SHOEBILL_ARCH_RISCV64;
#elif defined(__riscv) && __riscv_xlen == 32
    return SHOEBILL_ARCH_RISCV32;
#elif defined(__powerpc64__)
    return SHOEBILL_ARCH_POWERPC64;
#elif defined(__powerpc__)
    return SHOEBILL_ARCH_POWERPC;
#elif defined(__mips64)
    return SHOEBILL_ARCH_MIPS64;
#elif defined(__mips__)
    return SHOEBILL_ARCH_MIPS;
#elif defined(__s390x__)
    return SHOEBILL_ARCH_S390X;
#elif defined(__loongarch64)
    return SHOEBILL_ARCH_LOONGARCH64;
#elif defined(__wasm64__)
    return SHOEBILL_ARCH_WASM64;
#elif defined(__wasm32__)
    return SHOEBILL_ARCH_WASM32;
#else
    return SHOEBILL_ARCH_UNKNOWN;
#endif
}

static inline uint32_t
shoebill_types_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

/* ============================================================
 * Platform names
 * ============================================================ */

static inline const char *
shoebill_types_os_name(int32_t os)
{
    switch (os) {
        case SHOEBILL_OS_LINUX:
            return "Linux";

        case SHOEBILL_OS_MACOS:
            return "macOS";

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

        case SHOEBILL_OS_ANDROID:
            return "Android";

        case SHOEBILL_OS_IOS:
            return "iOS";

        case SHOEBILL_OS_HAIKU:
            return "Haiku";

        default:
            return "Unknown";
    }
}

static inline const char *
shoebill_types_architecture_name(int32_t architecture)
{
    switch (architecture) {
        case SHOEBILL_ARCH_X86_64:
            return "x86_64";

        case SHOEBILL_ARCH_I386:
            return "i386";

        case SHOEBILL_ARCH_AARCH64:
            return "aarch64";

        case SHOEBILL_ARCH_ARM:
            return "arm";

        case SHOEBILL_ARCH_RISCV64:
            return "riscv64";

        case SHOEBILL_ARCH_RISCV32:
            return "riscv32";

        case SHOEBILL_ARCH_POWERPC64:
            return "powerpc64";

        case SHOEBILL_ARCH_POWERPC:
            return "powerpc";

        case SHOEBILL_ARCH_MIPS:
            return "mips";

        case SHOEBILL_ARCH_MIPS64:
            return "mips64";

        case SHOEBILL_ARCH_SPARC:
            return "sparc";

        case SHOEBILL_ARCH_SPARC64:
            return "sparc64";

        case SHOEBILL_ARCH_S390X:
            return "s390x";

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
 * Encoding names
 * ============================================================ */

static inline const char *
shoebill_types_encoding_name(int32_t encoding)
{
    switch (encoding) {
        case SHOEBILL_ENCODING_ASCII:
            return "ASCII";

        case SHOEBILL_ENCODING_UTF8:
            return "UTF-8";

        case SHOEBILL_ENCODING_UTF8_BOM:
            return "UTF-8 BOM";

        case SHOEBILL_ENCODING_UTF16_LE:
            return "UTF-16 LE";

        case SHOEBILL_ENCODING_UTF16_BE:
            return "UTF-16 BE";

        case SHOEBILL_ENCODING_UTF32_LE:
            return "UTF-32 LE";

        case SHOEBILL_ENCODING_UTF32_BE:
            return "UTF-32 BE";

        case SHOEBILL_ENCODING_LATIN1:
            return "ISO-8859-1";

        case SHOEBILL_ENCODING_WINDOWS_1252:
            return "Windows-1252";

        case SHOEBILL_ENCODING_BINARY:
            return "Binary";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_types_status_name(int32_t status)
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

        case SHOEBILL_STATUS_ERROR:
            return "ERROR";

        case SHOEBILL_STATUS_INVALID:
            return "INVALID";

        case SHOEBILL_STATUS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_STATUS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_STATUS_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_STATUS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_STATUS_BUSY:
            return "BUSY";

        case SHOEBILL_STATUS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_STATUS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_STATUS_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SHOEBILL_STATUS_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_STATUS_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_STATUS_CLOSED:
            return "CLOSED";

        case SHOEBILL_STATUS_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_STATUS_ALREADY_EXISTS:
            return "ALREADY_EXISTS";

        case SHOEBILL_STATUS_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_STATUS_INVALID_STATE:
            return "INVALID_STATE";

        case SHOEBILL_STATUS_INVALID_ENCODING:
            return "INVALID_ENCODING";

        case SHOEBILL_STATUS_IO_ERROR:
            return "IO_ERROR";

        case SHOEBILL_STATUS_PROTOCOL_ERROR:
            return "PROTOCOL_ERROR";

        case SHOEBILL_STATUS_LIMIT:
            return "LIMIT";

        case SHOEBILL_STATUS_READ_ONLY:
            return "READ_ONLY";

        case SHOEBILL_STATUS_CORRUPTED:
            return "CORRUPTED";

        case SHOEBILL_STATUS_VERSION_MISMATCH:
            return "VERSION_MISMATCH";

        case SHOEBILL_STATUS_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_STATUS_CONFLICT:
            return "CONFLICT";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Event helpers
 * ============================================================ */

static inline void
shoebill_types_event_init(
    ShoebillEvent *event,
    int32_t type
)
{
    if (!event) {
        return;
    }

    SHOEBILL_TYPES_INIT(*event);

    event->type = type;
    event->timestamp_ns = SHOEBILL_INVALID_TIMESTAMP;
}

static inline bool
shoebill_types_event_handled(
    const ShoebillEvent *event
)
{
    return event &&
           (event->flags &
            SHOEBILL_EVENT_FLAG_HANDLED) != 0;
}

static inline void
shoebill_types_event_mark_handled(
    ShoebillEvent *event
)
{
    if (event) {
        event->flags |=
            SHOEBILL_EVENT_FLAG_HANDLED;
    }
}

static inline void
shoebill_types_event_cancel(
    ShoebillEvent *event
)
{
    if (event) {
        event->flags |=
            SHOEBILL_EVENT_FLAG_CANCELLED;
    }
}

/* ============================================================
 * Task progress
 * ============================================================ */

static inline double
shoebill_types_task_progress(
    const ShoebillTaskInformation *task
)
{
    if (!task || task->total == 0) {
        return 0.0;
    }

    if (task->completed >= task->total) {
        return 1.0;
    }

    return (double)task->completed /
           (double)task->total;
}

/* ============================================================
 * Time conversions
 * ============================================================ */

static inline double
shoebill_types_ns_to_ms(int64_t value)
{
    return (double)value / 1000000.0;
}

static inline double
shoebill_types_ns_to_seconds(int64_t value)
{
    return (double)value / 1000000000.0;
}

static inline bool
shoebill_types_ms_to_ns(
    int64_t value,
    int64_t *output
)
{
    return shoebill_types_mul_i64(
        value,
        SHOEBILL_NS_PER_MS,
        output
    );
}

static inline bool
shoebill_types_seconds_to_ns(
    int64_t value,
    int64_t *output
)
{
    return shoebill_types_mul_i64(
        value,
        SHOEBILL_NS_PER_SECOND,
        output
    );
}

/* ============================================================
 * Header self-tests
 *
 * Return the number of failed assertions.
 * ============================================================ */

static inline uint32_t
shoebill_types_self_test(void)
{
    uint32_t failures = 0;

#define SB_TYPES_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    SB_TYPES_TEST(
        shoebill_types_bool(true) == 1
    );

    SB_TYPES_TEST(
        shoebill_types_bool_valid(0)
    );

    SB_TYPES_TEST(
        !shoebill_types_bool_valid(2)
    );

    SB_TYPES_TEST(
        shoebill_types_status_ok(0)
    );

    SB_TYPES_TEST(
        shoebill_types_status_failed(-1)
    );

    uint64_t value = 0;

    SB_TYPES_TEST(
        shoebill_types_add_u64(10, 20, &value)
    );

    SB_TYPES_TEST(value == 30);

    SB_TYPES_TEST(
        !shoebill_types_add_u64(
            UINT64_MAX, 1, &value
        )
    );

    SB_TYPES_TEST(
        !shoebill_types_mul_u64(
            UINT64_MAX, 2, &value
        )
    );

    int64_t signed_value = 0;

    SB_TYPES_TEST(
        shoebill_types_mul_i64(
            -10, -20, &signed_value
        )
    );

    SB_TYPES_TEST(signed_value == 200);

    SB_TYPES_TEST(
        !shoebill_types_mul_i64(
            INT64_MIN, -1, &signed_value
        )
    );

    SB_TYPES_TEST(
        !shoebill_types_add_i64(
            INT64_MAX, 1, &signed_value
        )
    );

    SB_TYPES_TEST(
        !shoebill_types_sub_i64(
            INT64_MIN, 1, &signed_value
        )
    );

    SB_TYPES_TEST(
        shoebill_types_align_up(65, 64, &value)
    );

    SB_TYPES_TEST(value == 128);

    SB_TYPES_TEST(
        !shoebill_types_align_up(65, 3, &value)
    );

    uint64_t handle =
        shoebill_types_handle_make(42, 7);

    SB_TYPES_TEST(
        shoebill_types_handle_index(handle) == 42
    );

    SB_TYPES_TEST(
        shoebill_types_handle_generation(handle) == 7
    );

    SB_TYPES_TEST(
        shoebill_types_handle_matches(handle, 42, 7)
    );

    ShoebillStringView text =
        shoebill_types_string_from_cstr("Shoebill");

    SB_TYPES_TEST(text.length == 8);

    SB_TYPES_TEST(
        shoebill_types_string_valid(text)
    );

    SB_TYPES_TEST(
        shoebill_types_string_starts_with(
            text,
            shoebill_types_string_from_cstr("Shoe")
        )
    );

    SB_TYPES_TEST(
        shoebill_types_string_ends_with(
            text,
            shoebill_types_string_from_cstr("bill")
        )
    );

    SB_TYPES_TEST(
        shoebill_types_string_equal_ascii_case(
            text,
            shoebill_types_string_from_cstr("SHOEBILL")
        )
    );

    ShoebillStringView trimmed =
        shoebill_types_string_trim_ascii(
            shoebill_types_string_from_cstr(
                "  Vitte  "
            )
        );

    SB_TYPES_TEST(trimmed.length == 5);

    SB_TYPES_TEST(
        shoebill_types_string_equal(
            trimmed,
            shoebill_types_string_from_cstr("Vitte")
        )
    );

    uint8_t utf8[4];

    SB_TYPES_TEST(
        shoebill_types_utf8_encode(
            0x1F600,
            utf8
        ) == 4
    );

    uint32_t codepoint = 0;

    SB_TYPES_TEST(
        shoebill_types_utf8_decode(
            utf8,
            4,
            &codepoint
        ) == 4
    );

    SB_TYPES_TEST(codepoint == 0x1F600);

    SB_TYPES_TEST(
        shoebill_types_utf16_length(
            shoebill_types_string_view(utf8, 4),
            &value
        )
    );

    SB_TYPES_TEST(value == 2);

    const uint8_t invalid_utf8[] = {
        0xC0, 0x80
    };

    SB_TYPES_TEST(
        !shoebill_types_utf8_valid(
            shoebill_types_string_view(
                invalid_utf8,
                sizeof(invalid_utf8)
            )
        )
    );

    SB_TYPES_TEST(
        shoebill_types_detect_line_ending(
            shoebill_types_string_from_cstr(
                "a\r\nb\r\n"
            )
        ) == SHOEBILL_LINE_ENDING_CRLF
    );

    SB_TYPES_TEST(
        shoebill_types_detect_line_ending(
            shoebill_types_string_from_cstr(
                "a\nb\r\n"
            )
        ) == SHOEBILL_LINE_ENDING_MIXED
    );

    ShoebillRangeU64 range;

    range.start = 10;
    range.end = 20;

    SB_TYPES_TEST(
        shoebill_types_range_length(range) == 10
    );

    SB_TYPES_TEST(
        shoebill_types_range_contains(range, 10)
    );

    SB_TYPES_TEST(
        !shoebill_types_range_contains(range, 20)
    );

    ShoebillRectI32 rect;

    rect.x = 0;
    rect.y = 0;
    rect.width = 100;
    rect.height = 100;

    SB_TYPES_TEST(
        shoebill_types_rect_contains(rect, 50, 50)
    );

    SB_TYPES_TEST(
        !shoebill_types_rect_contains(rect, 100, 50)
    );

    uint32_t rgba =
        shoebill_types_rgba(10, 20, 30, 255);

    ShoebillColorRGBA8 color =
        shoebill_types_rgba_unpack(rgba);

    SB_TYPES_TEST(color.red == 10);
    SB_TYPES_TEST(color.green == 20);
    SB_TYPES_TEST(color.blue == 30);
    SB_TYPES_TEST(color.alpha == 255);

    SB_TYPES_TEST(
        shoebill_types_version_compare(
            shoebill_types_version(1, 0, 0, 0),
            shoebill_types_version(1, 1, 0, 0)
        ) < 0
    );

    ShoebillUuid uuid;

    SB_TYPES_TEST(
        shoebill_types_uuid_parse(
            shoebill_types_string_from_cstr(
                "550e8400-e29b-41d4-a716-446655440000"
            ),
            &uuid
        )
    );

    char uuid_text[37];

    SB_TYPES_TEST(
        shoebill_types_uuid_format(
            &uuid,
            uuid_text,
            sizeof(uuid_text)
        )
    );

    SB_TYPES_TEST(
        strcmp(
            uuid_text,
            "550e8400-e29b-41d4-a716-446655440000"
        ) == 0
    );

    SB_TYPES_TEST(
        shoebill_types_uuid_version(&uuid) == 4
    );

    SB_TYPES_TEST(
        shoebill_types_swap_u32(
            UINT32_C(0x12345678)
        ) == UINT32_C(0x78563412)
    );

    SB_TYPES_TEST(
        shoebill_types_hash_string(
            shoebill_types_string_from_cstr("hello")
        ) == UINT64_C(0xA430D84680AABD0B)
    );

    ShoebillByteBuffer buffer;

    bool initialized =
        shoebill_types_buffer_init(
            &buffer,
            shoebill_types_allocator_default()
        );

    SB_TYPES_TEST(initialized);

    if (initialized) {
        SB_TYPES_TEST(
            shoebill_types_buffer_append(
                &buffer,
                "Vitte",
                5
            ) == SHOEBILL_STATUS_OK
        );

        if (buffer.length == 5) {
            SB_TYPES_TEST(
                shoebill_types_buffer_append_range(
                    &buffer,
                    0,
                    5
                ) == SHOEBILL_STATUS_OK
            );
        }

        SB_TYPES_TEST(buffer.length == 10);

        if (buffer.length == 10) {
            SB_TYPES_TEST(
                memcmp(
                    buffer.data,
                    "VitteVitte",
                    10
                ) == 0
            );

            SB_TYPES_TEST(
                shoebill_types_buffer_remove(
                    &buffer,
                    5,
                    5
                ) == SHOEBILL_STATUS_OK
            );

            SB_TYPES_TEST(buffer.length == 5);
        }

        shoebill_types_buffer_destroy(&buffer);
    }

    ShoebillEvent event;

    shoebill_types_event_init(
        &event,
        SHOEBILL_EVENT_DOCUMENT_CHANGED
    );

    SB_TYPES_TEST(
        event.type == SHOEBILL_EVENT_DOCUMENT_CHANGED
    );

    shoebill_types_event_mark_handled(&event);

    SB_TYPES_TEST(
        shoebill_types_event_handled(&event)
    );

    SB_TYPES_TEST(
        shoebill_types_ms_to_ns(1000, &signed_value)
    );

    SB_TYPES_TEST(
        signed_value == INT64_C(1000000000)
    );

#undef SB_TYPES_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
 * ============================================================ */

SHOEBILL_TYPES_ASSERT(
    CHAR_BIT == 8,
    "Shoebill requires eight-bit bytes"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillI8) == 1,
    "Invalid i8 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillI16) == 2,
    "Invalid i16 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillI32) == 4,
    "Invalid i32 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillI64) == 8,
    "Invalid i64 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillU64) == 8,
    "Invalid u64 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillF32) == 4 &&
    FLT_RADIX == 2 &&
    FLT_MANT_DIG == 24,
    "Unsupported f32 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillF64) == 8 &&
    DBL_MANT_DIG == 53,
    "Unsupported f64 representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillBool) == 1,
    "Invalid ABI boolean representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillId) == 8,
    "Invalid identifier ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillHandle) == 8,
    "Invalid handle ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillVersion) == 16,
    "Invalid version ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillUuid) == 16,
    "Invalid UUID ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillColorRGBA8) == 4,
    "Invalid color ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillRectI32) == 16,
    "Invalid rectangle ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillTextPosition) == 24,
    "Invalid text position ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillTextRange) == 48,
    "Invalid text range ABI"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(ShoebillEventPayload) == 64,
    "Invalid event payload ABI"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(ShoebillEvent, struct_size) == 0,
    "Invalid event ABI layout"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(ShoebillEvent, abi_version) == 4,
    "Invalid event ABI version"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(ShoebillDiagnostic, abi_version) == 4,
    "Invalid diagnostic ABI version"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(ShoebillDocumentInformation, abi_version) == 4,
    "Invalid document ABI version"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(ShoebillSystemInformation, abi_version) == 4,
    "Invalid system ABI version"
);

SHOEBILL_TYPES_EXTERN_END

#endif /* SHOEBILL_TYPES_H */
