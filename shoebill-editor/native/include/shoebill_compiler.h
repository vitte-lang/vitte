// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native compiler integration interface
 *
 * File: native/include/shoebill_compiler.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_COMPILER_H
#define SHOEBILL_COMPILER_H

#include "shoebill_abi.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

SHOEBILL_EXTERN_C_BEGIN

/* ============================================================
 * Version
 * ============================================================ */

#define SHOEBILL_COMPILER_ABI_VERSION UINT32_C(1)

#define SHOEBILL_COMPILER_INTERFACE_MAJOR 1
#define SHOEBILL_COMPILER_INTERFACE_MINOR 0
#define SHOEBILL_COMPILER_INTERFACE_PATCH 0

#define SHOEBILL_COMPILER_INTERFACE_VERSION "1.0.0"

/* ============================================================
 * Compiler configuration
 * ============================================================ */

#define SHOEBILL_COMPILER_DEFAULT_EXECUTABLE "vitte"
#define SHOEBILL_COMPILER_LEGACY_EXECUTABLE "vittec"

#define SHOEBILL_COMPILER_ENVIRONMENT "VITTE_COMPILER"

#define SHOEBILL_COMPILER_DEFAULT_TIMEOUT_MS \
    INT64_C(120000)

#define SHOEBILL_COMPILER_TERMINATION_GRACE_MS \
    INT64_C(2000)

#define SHOEBILL_COMPILER_DRAIN_TIMEOUT_MS \
    INT64_C(2000)

#define SHOEBILL_COMPILER_MAX_ARGUMENTS 256
#define SHOEBILL_COMPILER_MAX_PATH 4096
#define SHOEBILL_COMPILER_MAX_ERROR 1024

#define SHOEBILL_COMPILER_MAX_OUTPUT \
    UINT64_C(33554432)

#define SHOEBILL_COMPILER_SOURCE_EXTENSION ".vit"
#define SHOEBILL_COMPILER_LIBRARY_EXTENSION ".vitl"

#define SHOEBILL_COMPILER_LLVM_CONFIG_EXECUTABLE "llvm-config"
#define SHOEBILL_COMPILER_CLANG_EXECUTABLE "clang"
#define SHOEBILL_COMPILER_GCC_EXECUTABLE "gcc"
#define SHOEBILL_COMPILER_CC_EXECUTABLE "cc"

/* ============================================================
 * Compiler types
 * ============================================================ */

typedef int32_t ShoebillCompilerStatus;
typedef int32_t ShoebillCompilerState;
typedef int32_t ShoebillCompilerOperation;
typedef int32_t ShoebillCompilerStream;

typedef uint64_t ShoebillCompilerFlags;
typedef uint64_t ShoebillCompilerCapabilities;

typedef uint64_t ShoebillCompilerJobId;
typedef uint64_t ShoebillCompilerTargetId;

#define SHOEBILL_COMPILER_INVALID_JOB UINT64_C(0)
#define SHOEBILL_COMPILER_INVALID_TARGET UINT64_C(0)

/* ============================================================
 * Legacy bridge status codes
 *
 * These values correspond to compiler_bridge.c.
 * They are distinct from the normalized Shoebill ABI statuses.
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_STATUS_OK = 0,
    SHOEBILL_COMPILER_STATUS_ERROR = -1,
    SHOEBILL_COMPILER_STATUS_INVALID = -2,
    SHOEBILL_COMPILER_STATUS_NO_MEMORY = -3,
    SHOEBILL_COMPILER_STATUS_NOT_FOUND = -4,
    SHOEBILL_COMPILER_STATUS_BUSY = -5,
    SHOEBILL_COMPILER_STATUS_OVERFLOW = -6,
    SHOEBILL_COMPILER_STATUS_NOT_READY = -7,
    SHOEBILL_COMPILER_STATUS_TIMEOUT = -8,
    SHOEBILL_COMPILER_STATUS_CANCELLED = -9,
    SHOEBILL_COMPILER_STATUS_UNSUPPORTED = -10
};

/* ============================================================
 * Compiler lifecycle states
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_STATE_IDLE = 0,
    SHOEBILL_COMPILER_STATE_STARTING = 1,
    SHOEBILL_COMPILER_STATE_RUNNING = 2,
    SHOEBILL_COMPILER_STATE_COMPLETED = 3,
    SHOEBILL_COMPILER_STATE_FAILED = 4,
    SHOEBILL_COMPILER_STATE_STOPPING = 5,
    SHOEBILL_COMPILER_STATE_TERMINATED = 6,
    SHOEBILL_COMPILER_STATE_TIMED_OUT = 7
};

/*
 * Operation identifiers are defined in shoebill_abi.h:
 *
 * SHOEBILL_COMPILER_OPERATION_NONE
 * SHOEBILL_COMPILER_OPERATION_CHECK
 * SHOEBILL_COMPILER_OPERATION_BUILD
 * SHOEBILL_COMPILER_OPERATION_RUN
 * SHOEBILL_COMPILER_OPERATION_VERSION
 * SHOEBILL_COMPILER_OPERATION_HELP
 * SHOEBILL_COMPILER_OPERATION_CUSTOM
 */

/* ============================================================
 * Output streams
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_STREAM_STDOUT = 1,
    SHOEBILL_COMPILER_STREAM_STDERR = 2
};

/* ============================================================
 * Backend identifiers
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_BACKEND_UNKNOWN = 0,
    SHOEBILL_COMPILER_BACKEND_LLVM = 1,
    SHOEBILL_COMPILER_BACKEND_NATIVE = 2,
    SHOEBILL_COMPILER_BACKEND_C = 3,
    SHOEBILL_COMPILER_BACKEND_INTERPRETER = 4
};

/* ============================================================
 * Optimization levels
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_OPTIMIZATION_NONE = 0,
    SHOEBILL_COMPILER_OPTIMIZATION_BASIC = 1,
    SHOEBILL_COMPILER_OPTIMIZATION_STANDARD = 2,
    SHOEBILL_COMPILER_OPTIMIZATION_AGGRESSIVE = 3,
    SHOEBILL_COMPILER_OPTIMIZATION_SIZE = 4,
    SHOEBILL_COMPILER_OPTIMIZATION_MINIMUM_SIZE = 5
};

/* ============================================================
 * Build profiles
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_PROFILE_DEBUG = 0,
    SHOEBILL_COMPILER_PROFILE_RELEASE = 1,
    SHOEBILL_COMPILER_PROFILE_RELEASE_DEBUG = 2,
    SHOEBILL_COMPILER_PROFILE_RELEASE_SIZE = 3,
    SHOEBILL_COMPILER_PROFILE_TEST = 4,
    SHOEBILL_COMPILER_PROFILE_BENCHMARK = 5,
    SHOEBILL_COMPILER_PROFILE_CUSTOM = 6
};

/* ============================================================
 * Artifact types
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_ARTIFACT_UNKNOWN = 0,
    SHOEBILL_COMPILER_ARTIFACT_EXECUTABLE = 1,
    SHOEBILL_COMPILER_ARTIFACT_OBJECT = 2,
    SHOEBILL_COMPILER_ARTIFACT_STATIC_LIBRARY = 3,
    SHOEBILL_COMPILER_ARTIFACT_SHARED_LIBRARY = 4,
    SHOEBILL_COMPILER_ARTIFACT_ASSEMBLY = 5,
    SHOEBILL_COMPILER_ARTIFACT_LLVM_IR = 6,
    SHOEBILL_COMPILER_ARTIFACT_DEBUG_SYMBOLS = 7,
    SHOEBILL_COMPILER_ARTIFACT_DEPENDENCIES = 8,
    SHOEBILL_COMPILER_ARTIFACT_DIAGNOSTICS = 9
};

/* ============================================================
 * Compiler phases
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_PHASE_NONE = 0,
    SHOEBILL_COMPILER_PHASE_DISCOVERY = 1,
    SHOEBILL_COMPILER_PHASE_INITIALIZATION = 2,
    SHOEBILL_COMPILER_PHASE_LOADING = 3,
    SHOEBILL_COMPILER_PHASE_LEXING = 4,
    SHOEBILL_COMPILER_PHASE_PARSING = 5,
    SHOEBILL_COMPILER_PHASE_IMPORT_RESOLUTION = 6,
    SHOEBILL_COMPILER_PHASE_NAME_RESOLUTION = 7,
    SHOEBILL_COMPILER_PHASE_TYPE_CHECKING = 8,
    SHOEBILL_COMPILER_PHASE_SEMANTIC_ANALYSIS = 9,
    SHOEBILL_COMPILER_PHASE_LOWERING = 10,
    SHOEBILL_COMPILER_PHASE_IR_GENERATION = 11,
    SHOEBILL_COMPILER_PHASE_IR_VALIDATION = 12,
    SHOEBILL_COMPILER_PHASE_OPTIMIZATION = 13,
    SHOEBILL_COMPILER_PHASE_LLVM = 14,
    SHOEBILL_COMPILER_PHASE_ASSEMBLY = 15,
    SHOEBILL_COMPILER_PHASE_LINKING = 16,
    SHOEBILL_COMPILER_PHASE_PACKAGING = 17,
    SHOEBILL_COMPILER_PHASE_EXECUTION = 18,
    SHOEBILL_COMPILER_PHASE_COMPLETED = 19,
    SHOEBILL_COMPILER_PHASE_FAILED = 20
};

/* ============================================================
 * Toolchain identifiers
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_TOOL_UNKNOWN = 0,
    SHOEBILL_COMPILER_TOOL_VITTE = 1,
    SHOEBILL_COMPILER_TOOL_LLVM = 2,
    SHOEBILL_COMPILER_TOOL_CC = 3,
    SHOEBILL_COMPILER_TOOL_CLANG = 4,
    SHOEBILL_COMPILER_TOOL_GCC = 5,
    SHOEBILL_COMPILER_TOOL_ASSEMBLER = 6,
    SHOEBILL_COMPILER_TOOL_LINKER = 7,
    SHOEBILL_COMPILER_TOOL_ARCHIVER = 8,
    SHOEBILL_COMPILER_TOOL_RANLIB = 9,
    SHOEBILL_COMPILER_TOOL_STRIP = 10,
    SHOEBILL_COMPILER_TOOL_OBJCOPY = 11,
    SHOEBILL_COMPILER_TOOL_OBJDUMP = 12,
    SHOEBILL_COMPILER_TOOL_NM = 13,
    SHOEBILL_COMPILER_TOOL_LLDB = 14,
    SHOEBILL_COMPILER_TOOL_GDB = 15,
    SHOEBILL_COMPILER_TOOL_DSYMUTIL = 16,
    SHOEBILL_COMPILER_TOOL_LIPO = 17,
    SHOEBILL_COMPILER_TOOL_CODESIGN = 18,
    SHOEBILL_COMPILER_TOOL_MAKE = 19
};

/* ============================================================
 * Compiler capability flags
 *
 * Capabilities must be discovered or explicitly provided.
 * A defined flag does not imply compiler support.
 * ============================================================ */

#define SHOEBILL_COMPILER_CAP_NONE UINT64_C(0)

#define SHOEBILL_COMPILER_CAP_CHECK \
    (UINT64_C(1) << 0)

#define SHOEBILL_COMPILER_CAP_BUILD \
    (UINT64_C(1) << 1)

#define SHOEBILL_COMPILER_CAP_RUN \
    (UINT64_C(1) << 2)

#define SHOEBILL_COMPILER_CAP_VERSION \
    (UINT64_C(1) << 3)

#define SHOEBILL_COMPILER_CAP_HELP \
    (UINT64_C(1) << 4)

#define SHOEBILL_COMPILER_CAP_CUSTOM_COMMAND \
    (UINT64_C(1) << 5)

#define SHOEBILL_COMPILER_CAP_ASYNC \
    (UINT64_C(1) << 6)

#define SHOEBILL_COMPILER_CAP_CANCEL \
    (UINT64_C(1) << 7)

#define SHOEBILL_COMPILER_CAP_TIMEOUT \
    (UINT64_C(1) << 8)

#define SHOEBILL_COMPILER_CAP_STDOUT \
    (UINT64_C(1) << 9)

#define SHOEBILL_COMPILER_CAP_STDERR \
    (UINT64_C(1) << 10)

#define SHOEBILL_COMPILER_CAP_LLVM \
    (UINT64_C(1) << 11)

#define SHOEBILL_COMPILER_CAP_EMIT_IR \
    (UINT64_C(1) << 12)

#define SHOEBILL_COMPILER_CAP_EMIT_ASSEMBLY \
    (UINT64_C(1) << 13)

#define SHOEBILL_COMPILER_CAP_EMIT_OBJECT \
    (UINT64_C(1) << 14)

#define SHOEBILL_COMPILER_CAP_STATIC_LIBRARY \
    (UINT64_C(1) << 15)

#define SHOEBILL_COMPILER_CAP_SHARED_LIBRARY \
    (UINT64_C(1) << 16)

#define SHOEBILL_COMPILER_CAP_DEBUG_INFORMATION \
    (UINT64_C(1) << 17)

#define SHOEBILL_COMPILER_CAP_DWARF \
    (UINT64_C(1) << 18)

#define SHOEBILL_COMPILER_CAP_OPTIMIZATION \
    (UINT64_C(1) << 19)

#define SHOEBILL_COMPILER_CAP_CROSS_COMPILATION \
    (UINT64_C(1) << 20)

#define SHOEBILL_COMPILER_CAP_INCREMENTAL \
    (UINT64_C(1) << 21)

#define SHOEBILL_COMPILER_CAP_PARALLEL \
    (UINT64_C(1) << 22)

#define SHOEBILL_COMPILER_CAP_JSON_DIAGNOSTICS \
    (UINT64_C(1) << 23)

#define SHOEBILL_COMPILER_CAP_DEPENDENCY_GRAPH \
    (UINT64_C(1) << 24)

#define SHOEBILL_COMPILER_CAP_IMPORT_PATHS \
    (UINT64_C(1) << 25)

#define SHOEBILL_COMPILER_CAP_LIBRARY_PATHS \
    (UINT64_C(1) << 26)

#define SHOEBILL_COMPILER_CAP_CUSTOM_ENVIRONMENT \
    (UINT64_C(1) << 27)

#define SHOEBILL_COMPILER_CAP_WORKING_DIRECTORY \
    (UINT64_C(1) << 28)

#define SHOEBILL_COMPILER_CAP_UNIVERSAL_BINARY \
    (UINT64_C(1) << 29)

#define SHOEBILL_COMPILER_CAP_SANITIZERS \
    (UINT64_C(1) << 30)

#define SHOEBILL_COMPILER_CAP_PROFILING \
    (UINT64_C(1) << 31)

#define SHOEBILL_COMPILER_CAP_LTO \
    (UINT64_C(1) << 32)

#define SHOEBILL_COMPILER_CAP_RESPONSE_FILES \
    (UINT64_C(1) << 33)

#define SHOEBILL_COMPILER_CAP_STRUCTURED_PROGRESS \
    (UINT64_C(1) << 34)

/* ============================================================
 * Build flags
 *
 * Declarative options for the future build orchestration layer.
 * ============================================================ */

#define SHOEBILL_COMPILER_FLAG_NONE UINT64_C(0)

#define SHOEBILL_COMPILER_FLAG_DEBUG \
    (UINT64_C(1) << 0)

#define SHOEBILL_COMPILER_FLAG_VERBOSE \
    (UINT64_C(1) << 1)

#define SHOEBILL_COMPILER_FLAG_WARNINGS \
    (UINT64_C(1) << 2)

#define SHOEBILL_COMPILER_FLAG_WARNINGS_AS_ERRORS \
    (UINT64_C(1) << 3)

#define SHOEBILL_COMPILER_FLAG_STRIP \
    (UINT64_C(1) << 4)

#define SHOEBILL_COMPILER_FLAG_POSITION_INDEPENDENT \
    (UINT64_C(1) << 5)

#define SHOEBILL_COMPILER_FLAG_STATIC_LINK \
    (UINT64_C(1) << 6)

#define SHOEBILL_COMPILER_FLAG_SHARED \
    (UINT64_C(1) << 7)

#define SHOEBILL_COMPILER_FLAG_KEEP_TEMPORARY \
    (UINT64_C(1) << 8)

#define SHOEBILL_COMPILER_FLAG_EMIT_IR \
    (UINT64_C(1) << 9)

#define SHOEBILL_COMPILER_FLAG_EMIT_ASSEMBLY \
    (UINT64_C(1) << 10)

#define SHOEBILL_COMPILER_FLAG_EMIT_OBJECT \
    (UINT64_C(1) << 11)

#define SHOEBILL_COMPILER_FLAG_NO_LINK \
    (UINT64_C(1) << 12)

#define SHOEBILL_COMPILER_FLAG_INCREMENTAL \
    (UINT64_C(1) << 13)

#define SHOEBILL_COMPILER_FLAG_FORCE_REBUILD \
    (UINT64_C(1) << 14)

#define SHOEBILL_COMPILER_FLAG_COLOR_DIAGNOSTICS \
    (UINT64_C(1) << 15)

#define SHOEBILL_COMPILER_FLAG_JSON_DIAGNOSTICS \
    (UINT64_C(1) << 16)

#define SHOEBILL_COMPILER_FLAG_REPRODUCIBLE \
    (UINT64_C(1) << 17)

#define SHOEBILL_COMPILER_FLAG_LTO \
    (UINT64_C(1) << 18)

#define SHOEBILL_COMPILER_FLAG_ADDRESS_SANITIZER \
    (UINT64_C(1) << 19)

#define SHOEBILL_COMPILER_FLAG_UNDEFINED_SANITIZER \
    (UINT64_C(1) << 20)

#define SHOEBILL_COMPILER_FLAG_THREAD_SANITIZER \
    (UINT64_C(1) << 21)

#define SHOEBILL_COMPILER_FLAG_PROFILE \
    (UINT64_C(1) << 22)

/* ============================================================
 * Diagnostic categories
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_DIAGNOSTIC_UNKNOWN = 0,
    SHOEBILL_COMPILER_DIAGNOSTIC_LEXICAL = 1,
    SHOEBILL_COMPILER_DIAGNOSTIC_SYNTAX = 2,
    SHOEBILL_COMPILER_DIAGNOSTIC_SEMANTIC = 3,
    SHOEBILL_COMPILER_DIAGNOSTIC_TYPE = 4,
    SHOEBILL_COMPILER_DIAGNOSTIC_IMPORT = 5,
    SHOEBILL_COMPILER_DIAGNOSTIC_SYMBOL = 6,
    SHOEBILL_COMPILER_DIAGNOSTIC_MEMORY = 7,
    SHOEBILL_COMPILER_DIAGNOSTIC_BACKEND = 8,
    SHOEBILL_COMPILER_DIAGNOSTIC_ASSEMBLER = 9,
    SHOEBILL_COMPILER_DIAGNOSTIC_LINKER = 10,
    SHOEBILL_COMPILER_DIAGNOSTIC_RUNTIME = 11,
    SHOEBILL_COMPILER_DIAGNOSTIC_CONFIGURATION = 12,
    SHOEBILL_COMPILER_DIAGNOSTIC_INTERNAL = 13,
    SHOEBILL_COMPILER_DIAGNOSTIC_DEPRECATION = 14,
    SHOEBILL_COMPILER_DIAGNOSTIC_PORTABILITY = 15
};

/* ============================================================
 * Target ABI identifiers
 * ============================================================ */

enum {
    SHOEBILL_COMPILER_TARGET_ABI_UNKNOWN = 0,
    SHOEBILL_COMPILER_TARGET_ABI_SYSV = 1,
    SHOEBILL_COMPILER_TARGET_ABI_DARWIN = 2,
    SHOEBILL_COMPILER_TARGET_ABI_WIN64 = 3,
    SHOEBILL_COMPILER_TARGET_ABI_AAPCS = 4,
    SHOEBILL_COMPILER_TARGET_ABI_AAPCS64 = 5,
    SHOEBILL_COMPILER_TARGET_ABI_RISCV = 6,
    SHOEBILL_COMPILER_TARGET_ABI_WASM = 7
};

/* ============================================================
 * Compiler version
 * ============================================================ */

typedef struct ShoebillCompilerVersion {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t major;
    uint32_t minor;
    uint32_t patch;
    uint32_t revision;

    uint32_t release_year;
    uint32_t release_month;
    uint32_t release_day;

    ShoebillBool prerelease;
    ShoebillBool development;
    uint8_t reserved[2];

    char name[64];
    char version[128];
    char commit[128];
    char build_date[64];
    char backend[64];
} ShoebillCompilerVersion;

/* ============================================================
 * Compilation target
 * ============================================================ */

typedef struct ShoebillCompilerTarget {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t operating_system;
    uint32_t architecture;
    uint32_t target_abi;
    uint32_t binary_format;

    uint32_t pointer_bits;
    uint32_t endianness;

    ShoebillBool native_target;
    ShoebillBool cross_target;
    ShoebillBool supported;
    ShoebillBool available;

    char triple[128];
    char cpu[128];
    char features[512];

    char sysroot[SHOEBILL_COMPILER_MAX_PATH];

    uint64_t reserved[8];
} ShoebillCompilerTarget;

/* ============================================================
 * Toolchain information
 * ============================================================ */

typedef struct ShoebillCompilerToolInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t tool;
    uint32_t flags;

    ShoebillBool available;
    ShoebillBool executable;
    ShoebillBool version_known;
    ShoebillBool required;

    char name[128];
    char version[128];
    char path[SHOEBILL_COMPILER_MAX_PATH];

    uint64_t reserved[4];
} ShoebillCompilerToolInformation;

typedef struct ShoebillCompilerToolchain {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillBool compiler_available;
    ShoebillBool llvm_available;
    ShoebillBool cc_available;
    ShoebillBool clang_available;

    ShoebillBool gcc_available;
    ShoebillBool assembler_available;
    ShoebillBool linker_available;
    ShoebillBool archiver_available;

    ShoebillBool debugger_available;
    ShoebillBool complete;

    uint8_t reserved[6];

    char compiler[SHOEBILL_COMPILER_MAX_PATH];
    char llvm[SHOEBILL_COMPILER_MAX_PATH];
    char cc[SHOEBILL_COMPILER_MAX_PATH];
    char assembler[SHOEBILL_COMPILER_MAX_PATH];
    char linker[SHOEBILL_COMPILER_MAX_PATH];
    char archiver[SHOEBILL_COMPILER_MAX_PATH];
    char debugger[SHOEBILL_COMPILER_MAX_PATH];

    uint64_t capabilities;
} ShoebillCompilerToolchain;

/* ============================================================
 * Build configuration
 *
 * String views are borrowed.
 * This structure is a contract for the orchestration layer.
 * ============================================================ */

typedef struct ShoebillCompilerBuildOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t profile;
    uint32_t optimization;
    uint32_t artifact_type;
    uint32_t backend;

    uint64_t flags;

    int64_t timeout_ms;

    uint32_t jobs;
    uint32_t reserved;

    ShoebillStringView source;
    ShoebillStringView output;
    ShoebillStringView working_directory;
    ShoebillStringView target_triple;
    ShoebillStringView sysroot;

    const ShoebillStringView *arguments;
    uint64_t argument_count;

    const ShoebillStringView *import_paths;
    uint64_t import_path_count;

    const ShoebillStringView *library_paths;
    uint64_t library_path_count;

    const ShoebillStringView *libraries;
    uint64_t library_count;

    const ShoebillStringView *linker_arguments;
    uint64_t linker_argument_count;

    uint64_t reserved_fields[8];
} ShoebillCompilerBuildOptions;

/* ============================================================
 * Environment configuration
 * ============================================================ */

typedef struct ShoebillCompilerEnvironmentEntry {
    ShoebillStringView name;
    ShoebillStringView value;

    ShoebillBool remove;

    uint8_t reserved[7];
} ShoebillCompilerEnvironmentEntry;

typedef struct ShoebillCompilerEnvironment {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillBool inherit_parent;

    uint8_t reserved[7];

    const ShoebillCompilerEnvironmentEntry *entries;

    uint64_t entry_count;
} ShoebillCompilerEnvironment;

/* ============================================================
 * Compiler diagnostic
 * ============================================================ */

typedef struct ShoebillCompilerDiagnostic {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t severity;
    uint32_t category;
    uint32_t phase;
    uint32_t flags;

    uint64_t identifier;
    uint64_t document_generation;

    ShoebillTextRange range;

    ShoebillStringView path;
    ShoebillStringView code;
    ShoebillStringView message;
    ShoebillStringView suggestion;
    ShoebillStringView source;

    uint64_t reserved[8];
} ShoebillCompilerDiagnostic;

/* ============================================================
 * Diagnostic summary
 * ============================================================ */

typedef struct ShoebillCompilerDiagnosticSummary {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t total;
    uint64_t errors;
    uint64_t warnings;
    uint64_t information;
    uint64_t hints;

    uint64_t lexical_errors;
    uint64_t syntax_errors;
    uint64_t semantic_errors;
    uint64_t type_errors;
    uint64_t import_errors;
    uint64_t linker_errors;

    ShoebillBool fatal;
    ShoebillBool truncated;

    uint8_t reserved[6];
} ShoebillCompilerDiagnosticSummary;

/* ============================================================
 * Build progress
 * ============================================================ */

typedef struct ShoebillCompilerProgress {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t operation;
    uint32_t phase;

    uint64_t completed;
    uint64_t total;

    int64_t elapsed_ns;
    int64_t estimated_remaining_ns;

    ShoebillBool determinate;
    ShoebillBool cancellable;

    uint8_t reserved[6];

    ShoebillStringView current_file;
    ShoebillStringView message;
} ShoebillCompilerProgress;

/* ============================================================
 * Output information
 * ============================================================ */

typedef struct ShoebillCompilerOutputInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t stream;
    uint32_t encoding;

    uint64_t length;
    uint64_t available;
    uint64_t discarded;
    uint64_t line_count;

    ShoebillBool truncated;
    ShoebillBool eof;

    uint8_t reserved[6];
} ShoebillCompilerOutputInformation;

/* ============================================================
 * Build artifact
 * ============================================================ */

typedef struct ShoebillCompilerArtifact {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t type;
    uint32_t architecture;
    uint32_t binary_format;
    uint32_t flags;

    uint64_t size;

    int64_t created_ns;
    int64_t modified_ns;

    ShoebillBool exists;
    ShoebillBool executable;
    ShoebillBool debug_information;
    ShoebillBool temporary;

    char path[SHOEBILL_COMPILER_MAX_PATH];

    uint64_t reserved[4];
} ShoebillCompilerArtifact;

/* ============================================================
 * Compilation timing
 * ============================================================ */

typedef struct ShoebillCompilerTiming {
    uint32_t struct_size;
    uint32_t abi_version;

    int64_t discovery_ns;
    int64_t loading_ns;
    int64_t lexing_ns;
    int64_t parsing_ns;
    int64_t resolution_ns;
    int64_t type_checking_ns;
    int64_t semantic_ns;
    int64_t lowering_ns;
    int64_t ir_generation_ns;
    int64_t optimization_ns;
    int64_t llvm_ns;
    int64_t assembly_ns;
    int64_t linking_ns;
    int64_t execution_ns;

    int64_t total_ns;

    uint64_t reserved[8];
} ShoebillCompilerTiming;

/* ============================================================
 * Extended build statistics
 * ============================================================ */

typedef struct ShoebillCompilerBuildStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t invocations;
    uint64_t successful_invocations;
    uint64_t failed_invocations;

    uint64_t checks;
    uint64_t builds;
    uint64_t runs;

    uint64_t cancelled;
    uint64_t timed_out;

    uint64_t stdout_bytes;
    uint64_t stderr_bytes;
    uint64_t discarded_bytes;

    uint64_t compiled_files;
    uint64_t compiled_lines;

    int64_t total_duration_ns;
    int64_t minimum_duration_ns;
    int64_t maximum_duration_ns;

    uint64_t reserved[8];
} ShoebillCompilerBuildStatistics;

/* ============================================================
 * Extended compilation result
 * ============================================================ */

typedef struct ShoebillCompilerBuildResult {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t job_id;

    int32_t status;
    int32_t state;
    int32_t operation;
    int32_t exit_code;
    int32_t exit_signal;

    uint32_t flags;

    int64_t started_ns;
    int64_t completed_ns;
    int64_t duration_ns;

    uint64_t stdout_length;
    uint64_t stderr_length;

    ShoebillBool succeeded;
    ShoebillBool cancelled;
    ShoebillBool timed_out;
    ShoebillBool output_truncated;

    ShoebillCompilerDiagnosticSummary diagnostics;

    ShoebillCompilerTiming timing;

    uint64_t artifact_count;

    uint64_t reserved[8];
} ShoebillCompilerBuildResult;

/* ============================================================
 * Callback contracts
 *
 * Callbacks are reserved for the orchestration layer.
 * ============================================================ */

typedef void (SHOEBILL_CALL *ShoebillCompilerOutputCallback)(
    void *context,
    int32_t stream,
    const uint8_t *data,
    uint64_t length
);

typedef void (SHOEBILL_CALL *ShoebillCompilerDiagnosticCallback)(
    void *context,
    const ShoebillCompilerDiagnostic *diagnostic
);

typedef void (SHOEBILL_CALL *ShoebillCompilerProgressCallback)(
    void *context,
    const ShoebillCompilerProgress *progress
);

typedef void (SHOEBILL_CALL *ShoebillCompilerStateCallback)(
    void *context,
    int32_t previous_state,
    int32_t current_state
);

typedef void (SHOEBILL_CALL *ShoebillCompilerCompletionCallback)(
    void *context,
    const ShoebillCompilerBuildResult *result
);

typedef struct ShoebillCompilerCallbacks {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillCompilerOutputCallback output;
    ShoebillCompilerDiagnosticCallback diagnostic;
    ShoebillCompilerProgressCallback progress;
    ShoebillCompilerStateCallback state;
    ShoebillCompilerCompletionCallback completion;

    void *reserved[8];
} ShoebillCompilerCallbacks;

/* ============================================================
 * Native bridge lifecycle
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_init(void);

SHOEBILL_API void SHOEBILL_CALL
shoebill_compiler_shutdown(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_reset(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_discover(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_is_initialized(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_is_available(void);

/* ============================================================
 * Compiler executable
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_set_executable(
    const char *path
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_set_executable_bytes(
    const uint8_t *path,
    uint64_t length
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_get_executable(
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Execution timeout
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_set_timeout(
    int64_t timeout_ms
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_get_timeout(void);

/* ============================================================
 * Compiler execution
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_execute(
    const char *const *arguments,
    uint32_t argument_count
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_check(
    const char *source
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_build(
    const char *source,
    const char *output
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_run(
    const char *source
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_version(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_help(void);

/* ============================================================
 * Length-delimited execution
 *
 * Suitable for Vitte FFI without depending on String layout.
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_check_bytes(
    const uint8_t *source,
    uint64_t source_length
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_build_bytes(
    const uint8_t *source,
    uint64_t source_length,
    const uint8_t *output,
    uint64_t output_length
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_run_bytes(
    const uint8_t *source,
    uint64_t source_length
);

/* ============================================================
 * Asynchronous process control
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_update(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_wait(
    int64_t timeout_ms
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_cancel(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_interrupt(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_kill(void);

/* ============================================================
 * Process state
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_state(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_operation(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_exit_code(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_exit_signal(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_pid(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_running(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_finished(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_succeeded(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_failed(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_cancelled(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_timed_out(void);

/* ============================================================
 * Output buffer management
 * ============================================================ */

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_output_length(
    int32_t stream
);

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_output_available(
    int32_t stream
);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_output_truncated(
    int32_t stream
);

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_output_discarded(
    int32_t stream
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_read_output(
    int32_t stream,
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_copy_output(
    int32_t stream,
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_rewind_output(
    int32_t stream
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_clear_output(
    int32_t stream
);

/* ============================================================
 * Standard output
 * ============================================================ */

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_stdout_length(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_read_stdout(
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_copy_stdout(
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Standard error
 * ============================================================ */

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_stderr_length(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_read_stderr(
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_copy_stderr(
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Line-based output
 * ============================================================ */

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_compiler_output_line_count(
    int32_t stream
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_output_line(
    int32_t stream,
    uint64_t index,
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Compilation timing
 * ============================================================ */

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_started_ns(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_completed_ns(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_duration_ns(void);

SHOEBILL_API double SHOEBILL_CALL
shoebill_compiler_duration_ms(void);

/* ============================================================
 * Toolchain discovery
 * ============================================================ */

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_llvm(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_cc(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_clang(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_gcc(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_assembler(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_has_linker(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_compiler_find_tool(
    const char *name,
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Source file identification
 * ============================================================ */

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_is_vitte_source(
    const char *path
);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_is_vitte_library(
    const char *path
);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_is_vitte_file(
    const char *path
);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_compiler_source_exists(
    const char *path
);

/* ============================================================
 * Native error reporting
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_last_status(void);

SHOEBILL_API const char *SHOEBILL_CALL
shoebill_compiler_last_error(void);

/* ============================================================
 * Native platform information
 * ============================================================ */

SHOEBILL_API const char *SHOEBILL_CALL
shoebill_compiler_platform(void);

SHOEBILL_API const char *SHOEBILL_CALL
shoebill_compiler_architecture(void);

SHOEBILL_API const char *SHOEBILL_CALL
shoebill_compiler_backend(void);

SHOEBILL_API uint32_t SHOEBILL_CALL
shoebill_compiler_abi_version(void);

/* ============================================================
 * Native self-tests
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_compiler_self_test(void);

SHOEBILL_API uint32_t SHOEBILL_CALL
shoebill_compiler_self_test_count(void);

/* ============================================================
 * Extended API function types
 *
 * These function pointers describe the orchestration contract.
 * They do not require unresolved external symbols.
 * ============================================================ */

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerSubmitFn)(
    void *context,
    const ShoebillCompilerBuildOptions *options,
    uint64_t *job_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerJobControlFn)(
    void *context,
    uint64_t job_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerJobWaitFn)(
    void *context,
    uint64_t job_id,
    int64_t timeout_ms
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerJobStateFn)(
    void *context,
    uint64_t job_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetResultFn)(
    void *context,
    uint64_t job_id,
    ShoebillCompilerBuildResult *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetProgressFn)(
    void *context,
    uint64_t job_id,
    ShoebillCompilerProgress *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetDiagnosticFn)(
    void *context,
    uint64_t job_id,
    uint64_t index,
    ShoebillCompilerDiagnostic *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetArtifactFn)(
    void *context,
    uint64_t job_id,
    uint64_t index,
    ShoebillCompilerArtifact *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetTargetFn)(
    void *context,
    uint64_t index,
    ShoebillCompilerTarget *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetToolchainFn)(
    void *context,
    ShoebillCompilerToolchain *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetVersionFn)(
    void *context,
    ShoebillCompilerVersion *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerSetCallbacksFn)(
    void *context,
    const ShoebillCompilerCallbacks *callbacks
);

typedef int32_t (SHOEBILL_CALL *ShoebillCompilerGetStatisticsFn)(
    void *context,
    ShoebillCompilerBuildStatistics *output
);

typedef uint64_t (SHOEBILL_CALL *ShoebillCompilerJobCountFn)(
    void *context,
    uint64_t job_id
);

typedef uint64_t (SHOEBILL_CALL *ShoebillCompilerCountFn)(
    void *context
);

typedef uint64_t (SHOEBILL_CALL *ShoebillCompilerCapabilitiesFn)(
    void *context
);

typedef int64_t (SHOEBILL_CALL *ShoebillCompilerJobOutputFn)(
    void *context,
    uint64_t job_id,
    int32_t stream,
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Extended compiler interface
 *
 * Optional functions must be checked before invocation.
 * ============================================================ */

typedef struct ShoebillCompilerApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillCompilerCapabilitiesFn capabilities;

    ShoebillCompilerSubmitFn submit;

    ShoebillCompilerJobControlFn cancel;
    ShoebillCompilerJobControlFn interrupt;
    ShoebillCompilerJobControlFn kill;
    ShoebillCompilerJobControlFn release;

    ShoebillCompilerJobWaitFn wait;
    ShoebillCompilerJobStateFn state;

    ShoebillCompilerGetResultFn result;
    ShoebillCompilerGetProgressFn progress;

    ShoebillCompilerJobOutputFn read_output;
    ShoebillCompilerJobOutputFn copy_output;

    ShoebillCompilerJobCountFn diagnostic_count;
    ShoebillCompilerGetDiagnosticFn diagnostic;

    ShoebillCompilerJobCountFn artifact_count;
    ShoebillCompilerGetArtifactFn artifact;

    ShoebillCompilerCountFn target_count;
    ShoebillCompilerGetTargetFn target;

    ShoebillCompilerGetToolchainFn toolchain;
    ShoebillCompilerGetVersionFn version;

    ShoebillCompilerSetCallbacksFn set_callbacks;
    ShoebillCompilerGetStatisticsFn statistics;

    void *reserved[16];
} ShoebillCompilerApi;

/* ============================================================
 * Status normalization
 * ============================================================ */

SHOEBILL_FORCE_INLINE int32_t
shoebill_compiler_normalize_status(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_COMPILER_STATUS_OK:
            return SHOEBILL_STATUS_OK;

        case SHOEBILL_COMPILER_STATUS_ERROR:
            return SHOEBILL_STATUS_ERROR;

        case SHOEBILL_COMPILER_STATUS_INVALID:
            return SHOEBILL_STATUS_INVALID_ARGUMENT;

        case SHOEBILL_COMPILER_STATUS_NO_MEMORY:
            return SHOEBILL_STATUS_NO_MEMORY;

        case SHOEBILL_COMPILER_STATUS_NOT_FOUND:
            return SHOEBILL_STATUS_NOT_FOUND;

        case SHOEBILL_COMPILER_STATUS_BUSY:
            return SHOEBILL_STATUS_BUSY;

        case SHOEBILL_COMPILER_STATUS_OVERFLOW:
            return SHOEBILL_STATUS_OVERFLOW;

        case SHOEBILL_COMPILER_STATUS_NOT_READY:
            return SHOEBILL_STATUS_NOT_INITIALIZED;

        case SHOEBILL_COMPILER_STATUS_TIMEOUT:
            return SHOEBILL_STATUS_TIMEOUT;

        case SHOEBILL_COMPILER_STATUS_CANCELLED:
            return SHOEBILL_STATUS_CANCELLED_ERROR;

        case SHOEBILL_COMPILER_STATUS_UNSUPPORTED:
            return SHOEBILL_STATUS_UNSUPPORTED;

        default:
            return SHOEBILL_STATUS_INTERNAL_ERROR;
    }
}

/* ============================================================
 * Status predicates
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_status_ok(int32_t status)
{
    return status == SHOEBILL_COMPILER_STATUS_OK;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_status_failed(int32_t status)
{
    return status < 0;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_status_retryable(int32_t status)
{
    return status == SHOEBILL_COMPILER_STATUS_BUSY ||
           status == SHOEBILL_COMPILER_STATUS_NOT_READY;
}

/* ============================================================
 * State predicates
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_state_valid(int32_t state)
{
    return state >= SHOEBILL_COMPILER_STATE_IDLE &&
           state <= SHOEBILL_COMPILER_STATE_TIMED_OUT;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_state_active(int32_t state)
{
    return state == SHOEBILL_COMPILER_STATE_STARTING ||
           state == SHOEBILL_COMPILER_STATE_RUNNING ||
           state == SHOEBILL_COMPILER_STATE_STOPPING;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_state_terminal(int32_t state)
{
    return state == SHOEBILL_COMPILER_STATE_COMPLETED ||
           state == SHOEBILL_COMPILER_STATE_FAILED ||
           state == SHOEBILL_COMPILER_STATE_TERMINATED ||
           state == SHOEBILL_COMPILER_STATE_TIMED_OUT;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_state_successful(int32_t state)
{
    return state == SHOEBILL_COMPILER_STATE_COMPLETED;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_state_unsuccessful(int32_t state)
{
    return state == SHOEBILL_COMPILER_STATE_FAILED ||
           state == SHOEBILL_COMPILER_STATE_TERMINATED ||
           state == SHOEBILL_COMPILER_STATE_TIMED_OUT;
}

/* ============================================================
 * Operation validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_operation_valid(
    int32_t operation
)
{
    return operation >= SHOEBILL_COMPILER_OPERATION_NONE &&
           operation <= SHOEBILL_COMPILER_OPERATION_CUSTOM;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_operation_requires_source(
    int32_t operation
)
{
    return operation == SHOEBILL_COMPILER_OPERATION_CHECK ||
           operation == SHOEBILL_COMPILER_OPERATION_BUILD ||
           operation == SHOEBILL_COMPILER_OPERATION_RUN;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_operation_produces_artifact(
    int32_t operation
)
{
    return operation == SHOEBILL_COMPILER_OPERATION_BUILD;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_stream_valid(
    int32_t stream
)
{
    return stream == SHOEBILL_COMPILER_STREAM_STDOUT ||
           stream == SHOEBILL_COMPILER_STREAM_STDERR;
}

/* ============================================================
 * Build configuration initialization
 * ============================================================ */

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_options_init(
    ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_ABI_INIT(options);

    options->profile =
        SHOEBILL_COMPILER_PROFILE_DEBUG;

    options->optimization =
        SHOEBILL_COMPILER_OPTIMIZATION_NONE;

    options->artifact_type =
        SHOEBILL_COMPILER_ARTIFACT_EXECUTABLE;

    options->backend =
        SHOEBILL_COMPILER_BACKEND_LLVM;

    options->flags =
        SHOEBILL_COMPILER_FLAG_DEBUG;

    options->timeout_ms =
        SHOEBILL_COMPILER_DEFAULT_TIMEOUT_MS;

    options->jobs = 1;
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_options_debug(
    ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return;
    }

    shoebill_compiler_build_options_init(options);

    options->profile =
        SHOEBILL_COMPILER_PROFILE_DEBUG;

    options->optimization =
        SHOEBILL_COMPILER_OPTIMIZATION_NONE;

    options->flags =
        SHOEBILL_COMPILER_FLAG_DEBUG |
        SHOEBILL_COMPILER_FLAG_WARNINGS;
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_options_release(
    ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return;
    }

    shoebill_compiler_build_options_init(options);

    options->profile =
        SHOEBILL_COMPILER_PROFILE_RELEASE;

    options->optimization =
        SHOEBILL_COMPILER_OPTIMIZATION_STANDARD;

    options->flags =
        SHOEBILL_COMPILER_FLAG_WARNINGS;
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_options_release_debug(
    ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return;
    }

    shoebill_compiler_build_options_release(options);

    options->profile =
        SHOEBILL_COMPILER_PROFILE_RELEASE_DEBUG;

    options->flags |=
        SHOEBILL_COMPILER_FLAG_DEBUG;
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_options_size(
    ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return;
    }

    shoebill_compiler_build_options_release(options);

    options->profile =
        SHOEBILL_COMPILER_PROFILE_RELEASE_SIZE;

    options->optimization =
        SHOEBILL_COMPILER_OPTIMIZATION_SIZE;
}

/* ============================================================
 * Build option helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_build_has_flag(
    const ShoebillCompilerBuildOptions *options,
    uint64_t flag
)
{
    return options != NULL &&
           (options->flags & flag) == flag;
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_enable_flag(
    ShoebillCompilerBuildOptions *options,
    uint64_t flag
)
{
    if (options) {
        options->flags |= flag;
    }
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_disable_flag(
    ShoebillCompilerBuildOptions *options,
    uint64_t flag
)
{
    if (options) {
        options->flags &= ~flag;
    }
}

/* ============================================================
 * String validation for native paths
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_path_valid(
    ShoebillStringView path
)
{
    if (!shoebill_abi_string_valid(path)) {
        return false;
    }

    if (path.length == 0 ||
        path.length >= SHOEBILL_COMPILER_MAX_PATH) {
        return false;
    }

    return memchr(
        path.data,
        '\0',
        (size_t)path.length
    ) == NULL;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_optional_path_valid(
    ShoebillStringView path
)
{
    if (path.length == 0) {
        return true;
    }

    return shoebill_compiler_path_valid(path);
}

/* ============================================================
 * Argument validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_argument_valid(
    ShoebillStringView argument
)
{
    if (!shoebill_abi_string_valid(argument)) {
        return false;
    }

    if (argument.length == 0) {
        return true;
    }

    return memchr(
        argument.data,
        '\0',
        (size_t)argument.length
    ) == NULL;
}

static inline bool
shoebill_compiler_arguments_valid(
    const ShoebillStringView *arguments,
    uint64_t count
)
{
    if (count > SHOEBILL_COMPILER_MAX_ARGUMENTS) {
        return false;
    }

    if (count != 0 && !arguments) {
        return false;
    }

    for (uint64_t index = 0; index < count; ++index) {
        if (!shoebill_compiler_argument_valid(
                arguments[index]
            )) {
            return false;
        }
    }

    return true;
}

static inline bool
shoebill_compiler_paths_valid(
    const ShoebillStringView *paths,
    uint64_t count
)
{
    if (count > SHOEBILL_COMPILER_MAX_ARGUMENTS) {
        return false;
    }

    if (count != 0 && !paths) {
        return false;
    }

    for (uint64_t index = 0; index < count; ++index) {
        if (!shoebill_compiler_path_valid(paths[index])) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Build configuration validation
 *
 * Validates representation, not actual compiler capabilities.
 * ============================================================ */

static inline int32_t
shoebill_compiler_build_options_validate(
    const ShoebillCompilerBuildOptions *options
)
{
    if (!options) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_abi_struct_compatible(
            options->struct_size,
            options->abi_version,
            (uint32_t)SHOEBILL_ABI_FIELD_END(
                ShoebillCompilerBuildOptions,
                linker_argument_count
            ),
            SHOEBILL_ABI_VERSION
        )) {
        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    if (options->profile >
        SHOEBILL_COMPILER_PROFILE_CUSTOM) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (options->optimization >
        SHOEBILL_COMPILER_OPTIMIZATION_MINIMUM_SIZE) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (options->backend >
        SHOEBILL_COMPILER_BACKEND_INTERPRETER) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (options->artifact_type >
        SHOEBILL_COMPILER_ARTIFACT_DIAGNOSTICS) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (options->timeout_ms < -1 ||
        options->jobs == 0) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_compiler_path_valid(options->source)) {
        return SHOEBILL_STATUS_INVALID_PATH;
    }

    if (!shoebill_compiler_optional_path_valid(
            options->output
        ) ||
        !shoebill_compiler_optional_path_valid(
            options->working_directory
        ) ||
        !shoebill_compiler_optional_path_valid(
            options->sysroot
        )) {
        return SHOEBILL_STATUS_INVALID_PATH;
    }

    if (!shoebill_compiler_argument_valid(
            options->target_triple
        )) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_compiler_arguments_valid(
            options->arguments,
            options->argument_count
        ) ||
        !shoebill_compiler_arguments_valid(
            options->libraries,
            options->library_count
        ) ||
        !shoebill_compiler_arguments_valid(
            options->linker_arguments,
            options->linker_argument_count
        )) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_compiler_paths_valid(
            options->import_paths,
            options->import_path_count
        ) ||
        !shoebill_compiler_paths_valid(
            options->library_paths,
            options->library_path_count
        )) {
        return SHOEBILL_STATUS_INVALID_PATH;
    }

    uint64_t total_arguments = 0;

    total_arguments += options->argument_count;
    total_arguments += options->import_path_count;
    total_arguments += options->library_path_count;
    total_arguments += options->library_count;
    total_arguments += options->linker_argument_count;

    if (total_arguments >
        SHOEBILL_COMPILER_MAX_ARGUMENTS) {
        return SHOEBILL_STATUS_LIMIT_REACHED;
    }

    if ((options->flags &
         SHOEBILL_COMPILER_FLAG_STATIC_LINK) &&
        (options->flags &
         SHOEBILL_COMPILER_FLAG_SHARED)) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if ((options->flags &
         SHOEBILL_COMPILER_FLAG_ADDRESS_SANITIZER) &&
        (options->flags &
         SHOEBILL_COMPILER_FLAG_THREAD_SANITIZER)) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Environment validation
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_environment_name_valid(
    ShoebillStringView name
)
{
    if (!shoebill_abi_string_valid(name) ||
        name.length == 0) {
        return false;
    }

    return memchr(
               name.data,
               '=',
               (size_t)name.length
           ) == NULL &&
           memchr(
               name.data,
               '\0',
               (size_t)name.length
           ) == NULL;
}

static inline bool
shoebill_compiler_environment_entry_valid(
    const ShoebillCompilerEnvironmentEntry *entry
)
{
    if (!entry ||
        !shoebill_abi_bool_valid(entry->remove) ||
        !shoebill_compiler_environment_name_valid(
            entry->name
        )) {
        return false;
    }

    return entry->remove ||
           shoebill_compiler_argument_valid(
               entry->value
           );
}

static inline int32_t
shoebill_compiler_environment_validate(
    const ShoebillCompilerEnvironment *environment
)
{
    if (!environment) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_abi_struct_compatible(
            environment->struct_size,
            environment->abi_version,
            (uint32_t)sizeof(*environment),
            SHOEBILL_ABI_VERSION
        )) {
        return SHOEBILL_STATUS_ABI_MISMATCH;
    }

    if (!shoebill_abi_bool_valid(
            environment->inherit_parent
        )) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (environment->entry_count >
        SHOEBILL_COMPILER_MAX_ARGUMENTS) {
        return SHOEBILL_STATUS_LIMIT_REACHED;
    }

    if (environment->entry_count != 0 &&
        !environment->entries) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    for (uint64_t index = 0;
         index < environment->entry_count;
         ++index) {

        if (!shoebill_compiler_environment_entry_valid(
                &environment->entries[index]
            )) {
            return SHOEBILL_STATUS_INVALID_ARGUMENT;
        }
    }

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Native target initialization
 * ============================================================ */

static inline void
shoebill_compiler_target_native(
    ShoebillCompilerTarget *target
)
{
    if (!target) {
        return;
    }

    SHOEBILL_ABI_INIT(target);

    target->operating_system = SHOEBILL_OS;
    target->architecture = SHOEBILL_ARCH;
    target->binary_format = SHOEBILL_BINARY_FORMAT;

    target->pointer_bits = SHOEBILL_POINTER_BITS;

    target->endianness =
        shoebill_abi_runtime_endianness();

    target->native_target = SHOEBILL_TRUE;
    target->cross_target = SHOEBILL_FALSE;

    /*
     * Compiler support and availability require probing.
     */

    target->supported = SHOEBILL_FALSE;
    target->available = SHOEBILL_FALSE;

#if SHOEBILL_OS == SHOEBILL_OS_DARWIN

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_DARWIN;

#elif SHOEBILL_OS == SHOEBILL_OS_WINDOWS && \
      SHOEBILL_ARCH == SHOEBILL_ARCH_X86_64

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_WIN64;

#elif SHOEBILL_ARCH == SHOEBILL_ARCH_ARM64

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_AAPCS64;

#elif SHOEBILL_ARCH == SHOEBILL_ARCH_ARM

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_AAPCS;

#elif SHOEBILL_ARCH == SHOEBILL_ARCH_RISCV32 || \
      SHOEBILL_ARCH == SHOEBILL_ARCH_RISCV64

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_RISCV;

#elif SHOEBILL_ARCH == SHOEBILL_ARCH_WASM32 || \
      SHOEBILL_ARCH == SHOEBILL_ARCH_WASM64

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_WASM;

#elif SHOEBILL_POSIX

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_SYSV;

#else

    target->target_abi =
        SHOEBILL_COMPILER_TARGET_ABI_UNKNOWN;

#endif
}

/* ============================================================
 * Target comparison
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_target_matches_host(
    const ShoebillCompilerTarget *target
)
{
    return target != NULL &&
           target->operating_system == SHOEBILL_OS &&
           target->architecture == SHOEBILL_ARCH &&
           target->pointer_bits == SHOEBILL_POINTER_BITS &&
           target->endianness ==
               shoebill_abi_runtime_endianness();
}

/* ============================================================
 * Diagnostic helpers
 * ============================================================ */

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_diagnostic_is_error(
    const ShoebillCompilerDiagnostic *diagnostic
)
{
    return diagnostic != NULL &&
           diagnostic->severity ==
               SHOEBILL_DIAGNOSTIC_ERROR;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_diagnostic_is_warning(
    const ShoebillCompilerDiagnostic *diagnostic
)
{
    return diagnostic != NULL &&
           diagnostic->severity ==
               SHOEBILL_DIAGNOSTIC_WARNING;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_diagnostic_is_hint(
    const ShoebillCompilerDiagnostic *diagnostic
)
{
    return diagnostic != NULL &&
           diagnostic->severity ==
               SHOEBILL_DIAGNOSTIC_HINT;
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_diagnostic_range_valid(
    const ShoebillCompilerDiagnostic *diagnostic
)
{
    if (!diagnostic) {
        return false;
    }

    const ShoebillTextPosition *start =
        &diagnostic->range.start;

    const ShoebillTextPosition *end =
        &diagnostic->range.end;

    if (end->byte_offset < start->byte_offset ||
        end->line < start->line) {
        return false;
    }

    if (end->line == start->line &&
        end->column < start->column) {
        return false;
    }

    return true;
}

/* ============================================================
 * Diagnostic summary initialization
 * ============================================================ */

SHOEBILL_FORCE_INLINE void
shoebill_compiler_diagnostic_summary_init(
    ShoebillCompilerDiagnosticSummary *summary
)
{
    if (summary) {
        SHOEBILL_ABI_INIT(summary);
    }
}

SHOEBILL_FORCE_INLINE void
shoebill_compiler_counter_increment(
    uint64_t *counter
)
{
    if (counter && *counter != UINT64_MAX) {
        ++(*counter);
    }
}

static inline void
shoebill_compiler_diagnostic_summary_add(
    ShoebillCompilerDiagnosticSummary *summary,
    const ShoebillCompilerDiagnostic *diagnostic
)
{
    if (!summary || !diagnostic) {
        return;
    }

    shoebill_compiler_counter_increment(
        &summary->total
    );

    switch (diagnostic->severity) {
        case SHOEBILL_DIAGNOSTIC_ERROR:
            shoebill_compiler_counter_increment(
                &summary->errors
            );
            break;

        case SHOEBILL_DIAGNOSTIC_WARNING:
            shoebill_compiler_counter_increment(
                &summary->warnings
            );
            break;

        case SHOEBILL_DIAGNOSTIC_INFORMATION:
            shoebill_compiler_counter_increment(
                &summary->information
            );
            break;

        case SHOEBILL_DIAGNOSTIC_HINT:
            shoebill_compiler_counter_increment(
                &summary->hints
            );
            break;

        default:
            break;
    }

    if (!shoebill_compiler_diagnostic_is_error(
            diagnostic
        )) {
        return;
    }

    switch (diagnostic->category) {
        case SHOEBILL_COMPILER_DIAGNOSTIC_LEXICAL:
            shoebill_compiler_counter_increment(
                &summary->lexical_errors
            );
            break;

        case SHOEBILL_COMPILER_DIAGNOSTIC_SYNTAX:
            shoebill_compiler_counter_increment(
                &summary->syntax_errors
            );
            break;

        case SHOEBILL_COMPILER_DIAGNOSTIC_SEMANTIC:
            shoebill_compiler_counter_increment(
                &summary->semantic_errors
            );
            break;

        case SHOEBILL_COMPILER_DIAGNOSTIC_TYPE:
            shoebill_compiler_counter_increment(
                &summary->type_errors
            );
            break;

        case SHOEBILL_COMPILER_DIAGNOSTIC_IMPORT:
            shoebill_compiler_counter_increment(
                &summary->import_errors
            );
            break;

        case SHOEBILL_COMPILER_DIAGNOSTIC_LINKER:
            shoebill_compiler_counter_increment(
                &summary->linker_errors
            );
            break;

        default:
            break;
    }
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_diagnostic_summary_has_errors(
    const ShoebillCompilerDiagnosticSummary *summary
)
{
    return summary != NULL &&
           (summary->errors != 0 || summary->fatal);
}

/* ============================================================
 * Progress calculation
 *
 * Returns -1.0 for indeterminate progress.
 * ============================================================ */

SHOEBILL_FORCE_INLINE double
shoebill_compiler_progress_fraction(
    const ShoebillCompilerProgress *progress
)
{
    if (!progress ||
        !progress->determinate ||
        progress->total == 0) {
        return -1.0;
    }

    if (progress->completed >= progress->total) {
        return 1.0;
    }

    return (double)progress->completed /
           (double)progress->total;
}

SHOEBILL_FORCE_INLINE double
shoebill_compiler_progress_percentage(
    const ShoebillCompilerProgress *progress
)
{
    double fraction =
        shoebill_compiler_progress_fraction(progress);

    return fraction < 0.0
        ? -1.0
        : fraction * 100.0;
}

/* ============================================================
 * Build result initialization
 * ============================================================ */

SHOEBILL_FORCE_INLINE void
shoebill_compiler_build_result_init(
    ShoebillCompilerBuildResult *result
)
{
    if (!result) {
        return;
    }

    SHOEBILL_ABI_INIT(result);

    result->job_id =
        SHOEBILL_COMPILER_INVALID_JOB;

    result->status =
        SHOEBILL_STATUS_PENDING;

    result->state =
        SHOEBILL_COMPILER_STATE_IDLE;

    result->exit_code = -1;

    result->started_ns = -1;
    result->completed_ns = -1;
    result->duration_ns = -1;

    SHOEBILL_ABI_INIT(&result->diagnostics);
    SHOEBILL_ABI_INIT(&result->timing);
}

SHOEBILL_FORCE_INLINE bool
shoebill_compiler_build_result_successful(
    const ShoebillCompilerBuildResult *result
)
{
    return result != NULL &&
           result->status == SHOEBILL_STATUS_OK &&
           result->state ==
               SHOEBILL_COMPILER_STATE_COMPLETED &&
           result->exit_code == 0 &&
           result->succeeded &&
           !result->cancelled &&
           !result->timed_out;
}

/* ============================================================
 * Native bridge snapshot
 *
 * Must be called from the thread owning the compiler bridge.
 * ============================================================ */

static inline int32_t
shoebill_compiler_snapshot(
    ShoebillCompilerInformation *output
)
{
    if (!output) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    SHOEBILL_ABI_INIT(output);

    if (!shoebill_compiler_is_initialized()) {
        return SHOEBILL_STATUS_NOT_INITIALIZED;
    }

    output->operation =
        (uint32_t)shoebill_compiler_operation();

    output->state =
        (uint32_t)shoebill_compiler_state();

    output->exit_code =
        shoebill_compiler_exit_code();

    output->exit_signal =
        shoebill_compiler_exit_signal();

    output->pid =
        shoebill_compiler_pid();

    output->started_ns =
        shoebill_compiler_started_ns();

    output->completed_ns =
        shoebill_compiler_completed_ns();

    output->stdout_length =
        shoebill_compiler_stdout_length();

    output->stderr_length =
        shoebill_compiler_stderr_length();

    output->running =
        shoebill_abi_bool(
            shoebill_compiler_running()
        );

    output->succeeded =
        shoebill_abi_bool(
            shoebill_compiler_succeeded()
        );

    output->cancelled =
        shoebill_abi_bool(
            shoebill_compiler_cancelled()
        );

    output->timed_out =
        shoebill_abi_bool(
            shoebill_compiler_timed_out()
        );

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Output snapshot
 * ============================================================ */

static inline int32_t
shoebill_compiler_output_snapshot(
    int32_t stream,
    ShoebillCompilerOutputInformation *output
)
{
    if (!output ||
        !shoebill_compiler_stream_valid(stream)) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    if (!shoebill_compiler_is_initialized()) {
        return SHOEBILL_STATUS_NOT_INITIALIZED;
    }

    SHOEBILL_ABI_INIT(output);

    output->stream = (uint32_t)stream;

    /*
     * Compiler output is not necessarily valid UTF-8.
     */

    output->encoding =
        SHOEBILL_ENCODING_UNKNOWN;

    output->length =
        shoebill_compiler_output_length(stream);

    output->available =
        shoebill_compiler_output_available(stream);

    output->discarded =
        shoebill_compiler_output_discarded(stream);

    output->line_count =
        shoebill_compiler_output_line_count(stream);

    output->truncated =
        shoebill_abi_bool(
            shoebill_compiler_output_truncated(stream)
        );

    output->eof =
        shoebill_abi_bool(
            shoebill_compiler_finished() &&
            output->available == 0
        );

    return SHOEBILL_STATUS_OK;
}

/* ============================================================
 * Error normalization
 * ============================================================ */

static inline int32_t
shoebill_compiler_error_snapshot(
    ShoebillError *output
)
{
    if (!output) {
        return SHOEBILL_STATUS_INVALID_ARGUMENT;
    }

    int32_t native_status =
        shoebill_compiler_last_status();

    int32_t normalized_status =
        shoebill_compiler_normalize_status(
            native_status
        );

    shoebill_abi_error_set(
        output,
        normalized_status,
        SHOEBILL_ERROR_DOMAIN_COMPILER,
        SHOEBILL_COMPONENT_COMPILER,
        SHOEBILL_NATIVE_ERROR_NONE,
        native_status,
        shoebill_compiler_last_error()
    );

    return normalized_status;
}

/* ============================================================
 * Native capability discovery
 * ============================================================ */

static inline uint64_t
shoebill_compiler_native_capabilities(void)
{
    if (!shoebill_compiler_is_initialized() ||
        !shoebill_compiler_is_available()) {
        return SHOEBILL_COMPILER_CAP_NONE;
    }

    uint64_t capabilities =
        SHOEBILL_COMPILER_CAP_CHECK |
        SHOEBILL_COMPILER_CAP_BUILD |
        SHOEBILL_COMPILER_CAP_RUN |
        SHOEBILL_COMPILER_CAP_VERSION |
        SHOEBILL_COMPILER_CAP_HELP |
        SHOEBILL_COMPILER_CAP_CUSTOM_COMMAND |
        SHOEBILL_COMPILER_CAP_ASYNC |
        SHOEBILL_COMPILER_CAP_CANCEL |
        SHOEBILL_COMPILER_CAP_TIMEOUT |
        SHOEBILL_COMPILER_CAP_STDOUT |
        SHOEBILL_COMPILER_CAP_STDERR;

    if (shoebill_compiler_has_llvm()) {
        capabilities |= SHOEBILL_COMPILER_CAP_LLVM;
    }

    return capabilities;
}

/* ============================================================
 * Extended API validation
 * ============================================================ */

static inline bool
shoebill_compiler_api_valid(
    const ShoebillCompilerApi *api
)
{
    if (!api) {
        return false;
    }

    if (!shoebill_abi_struct_compatible(
            api->struct_size,
            api->abi_version,
            (uint32_t)SHOEBILL_ABI_FIELD_END(
                ShoebillCompilerApi,
                result
            ),
            SHOEBILL_ABI_VERSION
        )) {
        return false;
    }

    return api->submit != NULL &&
           api->state != NULL &&
           api->result != NULL;
}

#define SHOEBILL_COMPILER_API_HAS(api, field) \
    (SHOEBILL_ABI_HAS_FIELD(                  \
         (api),                             \
         ShoebillCompilerApi,               \
         field                              \
     ) && (api)->field != NULL)

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_compiler_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_COMPILER_STATUS_OK:
            return "OK";

        case SHOEBILL_COMPILER_STATUS_ERROR:
            return "ERROR";

        case SHOEBILL_COMPILER_STATUS_INVALID:
            return "INVALID";

        case SHOEBILL_COMPILER_STATUS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_COMPILER_STATUS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_COMPILER_STATUS_BUSY:
            return "BUSY";

        case SHOEBILL_COMPILER_STATUS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_COMPILER_STATUS_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_COMPILER_STATUS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_COMPILER_STATUS_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_COMPILER_STATUS_UNSUPPORTED:
            return "UNSUPPORTED";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * State names
 * ============================================================ */

static inline const char *
shoebill_compiler_state_name(int32_t state)
{
    switch (state) {
        case SHOEBILL_COMPILER_STATE_IDLE:
            return "idle";

        case SHOEBILL_COMPILER_STATE_STARTING:
            return "starting";

        case SHOEBILL_COMPILER_STATE_RUNNING:
            return "running";

        case SHOEBILL_COMPILER_STATE_COMPLETED:
            return "completed";

        case SHOEBILL_COMPILER_STATE_FAILED:
            return "failed";

        case SHOEBILL_COMPILER_STATE_STOPPING:
            return "stopping";

        case SHOEBILL_COMPILER_STATE_TERMINATED:
            return "terminated";

        case SHOEBILL_COMPILER_STATE_TIMED_OUT:
            return "timed_out";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Operation names
 * ============================================================ */

static inline const char *
shoebill_compiler_operation_name(
    int32_t operation
)
{
    switch (operation) {
        case SHOEBILL_COMPILER_OPERATION_NONE:
            return "none";

        case SHOEBILL_COMPILER_OPERATION_CHECK:
            return "check";

        case SHOEBILL_COMPILER_OPERATION_BUILD:
            return "build";

        case SHOEBILL_COMPILER_OPERATION_RUN:
            return "run";

        case SHOEBILL_COMPILER_OPERATION_VERSION:
            return "version";

        case SHOEBILL_COMPILER_OPERATION_HELP:
            return "help";

        case SHOEBILL_COMPILER_OPERATION_CUSTOM:
            return "custom";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Phase names
 * ============================================================ */

static inline const char *
shoebill_compiler_phase_name(uint32_t phase)
{
    switch (phase) {
        case SHOEBILL_COMPILER_PHASE_NONE:
            return "none";

        case SHOEBILL_COMPILER_PHASE_DISCOVERY:
            return "discovery";

        case SHOEBILL_COMPILER_PHASE_INITIALIZATION:
            return "initialization";

        case SHOEBILL_COMPILER_PHASE_LOADING:
            return "loading";

        case SHOEBILL_COMPILER_PHASE_LEXING:
            return "lexing";

        case SHOEBILL_COMPILER_PHASE_PARSING:
            return "parsing";

        case SHOEBILL_COMPILER_PHASE_IMPORT_RESOLUTION:
            return "import_resolution";

        case SHOEBILL_COMPILER_PHASE_NAME_RESOLUTION:
            return "name_resolution";

        case SHOEBILL_COMPILER_PHASE_TYPE_CHECKING:
            return "type_checking";

        case SHOEBILL_COMPILER_PHASE_SEMANTIC_ANALYSIS:
            return "semantic_analysis";

        case SHOEBILL_COMPILER_PHASE_LOWERING:
            return "lowering";

        case SHOEBILL_COMPILER_PHASE_IR_GENERATION:
            return "ir_generation";

        case SHOEBILL_COMPILER_PHASE_IR_VALIDATION:
            return "ir_validation";

        case SHOEBILL_COMPILER_PHASE_OPTIMIZATION:
            return "optimization";

        case SHOEBILL_COMPILER_PHASE_LLVM:
            return "llvm";

        case SHOEBILL_COMPILER_PHASE_ASSEMBLY:
            return "assembly";

        case SHOEBILL_COMPILER_PHASE_LINKING:
            return "linking";

        case SHOEBILL_COMPILER_PHASE_PACKAGING:
            return "packaging";

        case SHOEBILL_COMPILER_PHASE_EXECUTION:
            return "execution";

        case SHOEBILL_COMPILER_PHASE_COMPLETED:
            return "completed";

        case SHOEBILL_COMPILER_PHASE_FAILED:
            return "failed";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Profile names
 * ============================================================ */

static inline const char *
shoebill_compiler_profile_name(uint32_t profile)
{
    switch (profile) {
        case SHOEBILL_COMPILER_PROFILE_DEBUG:
            return "debug";

        case SHOEBILL_COMPILER_PROFILE_RELEASE:
            return "release";

        case SHOEBILL_COMPILER_PROFILE_RELEASE_DEBUG:
            return "release-debug";

        case SHOEBILL_COMPILER_PROFILE_RELEASE_SIZE:
            return "release-size";

        case SHOEBILL_COMPILER_PROFILE_TEST:
            return "test";

        case SHOEBILL_COMPILER_PROFILE_BENCHMARK:
            return "benchmark";

        case SHOEBILL_COMPILER_PROFILE_CUSTOM:
            return "custom";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Optimization names
 * ============================================================ */

static inline const char *
shoebill_compiler_optimization_name(
    uint32_t optimization
)
{
    switch (optimization) {
        case SHOEBILL_COMPILER_OPTIMIZATION_NONE:
            return "O0";

        case SHOEBILL_COMPILER_OPTIMIZATION_BASIC:
            return "O1";

        case SHOEBILL_COMPILER_OPTIMIZATION_STANDARD:
            return "O2";

        case SHOEBILL_COMPILER_OPTIMIZATION_AGGRESSIVE:
            return "O3";

        case SHOEBILL_COMPILER_OPTIMIZATION_SIZE:
            return "Os";

        case SHOEBILL_COMPILER_OPTIMIZATION_MINIMUM_SIZE:
            return "Oz";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Artifact names
 * ============================================================ */

static inline const char *
shoebill_compiler_artifact_name(uint32_t type)
{
    switch (type) {
        case SHOEBILL_COMPILER_ARTIFACT_EXECUTABLE:
            return "executable";

        case SHOEBILL_COMPILER_ARTIFACT_OBJECT:
            return "object";

        case SHOEBILL_COMPILER_ARTIFACT_STATIC_LIBRARY:
            return "static-library";

        case SHOEBILL_COMPILER_ARTIFACT_SHARED_LIBRARY:
            return "shared-library";

        case SHOEBILL_COMPILER_ARTIFACT_ASSEMBLY:
            return "assembly";

        case SHOEBILL_COMPILER_ARTIFACT_LLVM_IR:
            return "llvm-ir";

        case SHOEBILL_COMPILER_ARTIFACT_DEBUG_SYMBOLS:
            return "debug-symbols";

        case SHOEBILL_COMPILER_ARTIFACT_DEPENDENCIES:
            return "dependencies";

        case SHOEBILL_COMPILER_ARTIFACT_DIAGNOSTICS:
            return "diagnostics";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Diagnostic category names
 * ============================================================ */

static inline const char *
shoebill_compiler_diagnostic_category_name(
    uint32_t category
)
{
    switch (category) {
        case SHOEBILL_COMPILER_DIAGNOSTIC_LEXICAL:
            return "lexical";

        case SHOEBILL_COMPILER_DIAGNOSTIC_SYNTAX:
            return "syntax";

        case SHOEBILL_COMPILER_DIAGNOSTIC_SEMANTIC:
            return "semantic";

        case SHOEBILL_COMPILER_DIAGNOSTIC_TYPE:
            return "type";

        case SHOEBILL_COMPILER_DIAGNOSTIC_IMPORT:
            return "import";

        case SHOEBILL_COMPILER_DIAGNOSTIC_SYMBOL:
            return "symbol";

        case SHOEBILL_COMPILER_DIAGNOSTIC_MEMORY:
            return "memory";

        case SHOEBILL_COMPILER_DIAGNOSTIC_BACKEND:
            return "backend";

        case SHOEBILL_COMPILER_DIAGNOSTIC_ASSEMBLER:
            return "assembler";

        case SHOEBILL_COMPILER_DIAGNOSTIC_LINKER:
            return "linker";

        case SHOEBILL_COMPILER_DIAGNOSTIC_RUNTIME:
            return "runtime";

        case SHOEBILL_COMPILER_DIAGNOSTIC_CONFIGURATION:
            return "configuration";

        case SHOEBILL_COMPILER_DIAGNOSTIC_INTERNAL:
            return "internal";

        case SHOEBILL_COMPILER_DIAGNOSTIC_DEPRECATION:
            return "deprecation";

        case SHOEBILL_COMPILER_DIAGNOSTIC_PORTABILITY:
            return "portability";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Tool names
 * ============================================================ */

static inline const char *
shoebill_compiler_tool_name(uint32_t tool)
{
    switch (tool) {
        case SHOEBILL_COMPILER_TOOL_VITTE:
            return "vitte";

        case SHOEBILL_COMPILER_TOOL_LLVM:
            return "llvm";

        case SHOEBILL_COMPILER_TOOL_CC:
            return "cc";

        case SHOEBILL_COMPILER_TOOL_CLANG:
            return "clang";

        case SHOEBILL_COMPILER_TOOL_GCC:
            return "gcc";

        case SHOEBILL_COMPILER_TOOL_ASSEMBLER:
            return "as";

        case SHOEBILL_COMPILER_TOOL_LINKER:
            return "ld";

        case SHOEBILL_COMPILER_TOOL_ARCHIVER:
            return "ar";

        case SHOEBILL_COMPILER_TOOL_RANLIB:
            return "ranlib";

        case SHOEBILL_COMPILER_TOOL_STRIP:
            return "strip";

        case SHOEBILL_COMPILER_TOOL_OBJCOPY:
            return "objcopy";

        case SHOEBILL_COMPILER_TOOL_OBJDUMP:
            return "objdump";

        case SHOEBILL_COMPILER_TOOL_NM:
            return "nm";

        case SHOEBILL_COMPILER_TOOL_LLDB:
            return "lldb";

        case SHOEBILL_COMPILER_TOOL_GDB:
            return "gdb";

        case SHOEBILL_COMPILER_TOOL_DSYMUTIL:
            return "dsymutil";

        case SHOEBILL_COMPILER_TOOL_LIPO:
            return "lipo";

        case SHOEBILL_COMPILER_TOOL_CODESIGN:
            return "codesign";

        case SHOEBILL_COMPILER_TOOL_MAKE:
            return "make";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Header self-tests
 *
 * No external compiler process is required.
 * Returns the number of failed assertions.
 * ============================================================ */

static inline uint32_t
shoebill_compiler_header_self_test(void)
{
    uint32_t failures = 0;

#define SHOEBILL_COMPILER_TEST(condition) \
    do {                                 \
        if (!(condition)) {              \
            ++failures;                  \
        }                                \
    } while (0)

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_status_ok(0)
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_status_failed(-1)
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_normalize_status(
            SHOEBILL_COMPILER_STATUS_TIMEOUT
        ) == SHOEBILL_STATUS_TIMEOUT
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_normalize_status(
            SHOEBILL_COMPILER_STATUS_BUSY
        ) == SHOEBILL_STATUS_BUSY
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_state_active(
            SHOEBILL_COMPILER_STATE_RUNNING
        )
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_state_terminal(
            SHOEBILL_COMPILER_STATE_COMPLETED
        )
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_state_terminal(
            SHOEBILL_COMPILER_STATE_IDLE
        )
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_operation_requires_source(
            SHOEBILL_COMPILER_OPERATION_BUILD
        )
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_operation_requires_source(
            SHOEBILL_COMPILER_OPERATION_VERSION
        )
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_stream_valid(
            SHOEBILL_COMPILER_STREAM_STDOUT
        )
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_stream_valid(99)
    );

    ShoebillCompilerBuildOptions options;

    shoebill_compiler_build_options_debug(
        &options
    );

    SHOEBILL_COMPILER_TEST(
        options.profile ==
            SHOEBILL_COMPILER_PROFILE_DEBUG
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_build_has_flag(
            &options,
            SHOEBILL_COMPILER_FLAG_DEBUG
        )
    );

    options.source =
        shoebill_abi_cstring("main.vit");

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_build_options_validate(
            &options
        ) == SHOEBILL_STATUS_OK
    );

    options.jobs = 0;

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_build_options_validate(
            &options
        ) == SHOEBILL_STATUS_INVALID_ARGUMENT
    );

    shoebill_compiler_build_options_release(
        &options
    );

    SHOEBILL_COMPILER_TEST(
        options.optimization ==
            SHOEBILL_COMPILER_OPTIMIZATION_STANDARD
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_build_has_flag(
            &options,
            SHOEBILL_COMPILER_FLAG_DEBUG
        )
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_path_valid(
            shoebill_abi_cstring("examples/main.vit")
        )
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_path_valid(
            shoebill_abi_cstring("")
        )
    );

    const char invalid_path[] = {
        'a', '\0', 'b'
    };

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_path_valid(
            shoebill_abi_string(
                invalid_path,
                sizeof(invalid_path)
            )
        )
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_environment_name_valid(
            shoebill_abi_cstring("VITTE_COMPILER")
        )
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_environment_name_valid(
            shoebill_abi_cstring("A=B")
        )
    );

    ShoebillCompilerTarget target;

    shoebill_compiler_target_native(&target);

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_target_matches_host(
            &target
        )
    );

    ShoebillCompilerProgress progress;

    SHOEBILL_ABI_INIT(&progress);

    progress.completed = 50;
    progress.total = 100;
    progress.determinate = SHOEBILL_TRUE;

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_progress_percentage(
            &progress
        ) == 50.0
    );

    progress.determinate = SHOEBILL_FALSE;

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_progress_percentage(
            &progress
        ) == -1.0
    );

    ShoebillCompilerDiagnostic diagnostic;

    SHOEBILL_ABI_INIT(&diagnostic);

    diagnostic.severity =
        SHOEBILL_DIAGNOSTIC_ERROR;

    diagnostic.category =
        SHOEBILL_COMPILER_DIAGNOSTIC_TYPE;

    ShoebillCompilerDiagnosticSummary summary;

    shoebill_compiler_diagnostic_summary_init(
        &summary
    );

    shoebill_compiler_diagnostic_summary_add(
        &summary,
        &diagnostic
    );

    SHOEBILL_COMPILER_TEST(
        summary.total == 1
    );

    SHOEBILL_COMPILER_TEST(
        summary.errors == 1
    );

    SHOEBILL_COMPILER_TEST(
        summary.type_errors == 1
    );

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_diagnostic_summary_has_errors(
            &summary
        )
    );

    ShoebillCompilerBuildResult result;

    shoebill_compiler_build_result_init(
        &result
    );

    SHOEBILL_COMPILER_TEST(
        !shoebill_compiler_build_result_successful(
            &result
        )
    );

    result.status = SHOEBILL_STATUS_OK;

    result.state =
        SHOEBILL_COMPILER_STATE_COMPLETED;

    result.exit_code = 0;
    result.succeeded = SHOEBILL_TRUE;

    SHOEBILL_COMPILER_TEST(
        shoebill_compiler_build_result_successful(
            &result
        )
    );

    SHOEBILL_COMPILER_TEST(
        strcmp(
            shoebill_compiler_tool_name(
                SHOEBILL_COMPILER_TOOL_LLVM
            ),
            "llvm"
        ) == 0
    );

    SHOEBILL_COMPILER_TEST(
        strcmp(
            shoebill_compiler_phase_name(
                SHOEBILL_COMPILER_PHASE_LINKING
            ),
            "linking"
        ) == 0
    );

#undef SHOEBILL_COMPILER_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillCompilerStatus) == 4,
    "Invalid compiler status ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillCompilerState) == 4,
    "Invalid compiler state ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillCompilerFlags) == 8,
    "Invalid compiler flags ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillCompilerJobId) == 8,
    "Invalid compiler job identifier ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(
        ShoebillCompilerBuildOptions,
        struct_size
    ) == 0,
    "Invalid compiler build options header"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(
        ShoebillCompilerBuildResult,
        abi_version
    ) == 4,
    "Invalid compiler build result header"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(
        ShoebillCompilerDiagnostic,
        abi_version
    ) == 4,
    "Invalid compiler diagnostic header"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(
        ShoebillCompilerApi,
        abi_version
    ) == 4,
    "Invalid compiler API header"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_COMPILER_H */
