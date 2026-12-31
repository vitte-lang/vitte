// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native debugger interface
 *
 * File: native/include/shoebill_debugger.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_DEBUGGER_H
#define SHOEBILL_DEBUGGER_H

#include "shoebill_abi.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

SHOEBILL_EXTERN_C_BEGIN

/* ============================================================
 * Interface version
 * ============================================================ */

#define SHOEBILL_DEBUGGER_ABI_VERSION UINT32_C(1)

#define SHOEBILL_DEBUGGER_VERSION_MAJOR 1
#define SHOEBILL_DEBUGGER_VERSION_MINOR 0
#define SHOEBILL_DEBUGGER_VERSION_PATCH 0

#define SHOEBILL_DEBUGGER_VERSION "1.0.0"

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_DEBUGGER_DEFAULT_ADAPTER "lldb-dap"
#define SHOEBILL_DEBUGGER_GDB_ADAPTER "gdb"

#define SHOEBILL_DEBUGGER_MAX_PATH 4096
#define SHOEBILL_DEBUGGER_MAX_ARGUMENTS 128
#define SHOEBILL_DEBUGGER_MAX_HEADER 8192
#define SHOEBILL_DEBUGGER_MAX_MESSAGES 4096

#define SHOEBILL_DEBUGGER_MAX_MESSAGE_SIZE \
    UINT64_C(16777216)

#define SHOEBILL_DEBUGGER_MAX_QUEUE_SIZE \
    UINT64_C(33554432)

#define SHOEBILL_DEBUGGER_MAX_STDERR_SIZE \
    UINT64_C(4194304)

#define SHOEBILL_DEBUGGER_DEFAULT_TIMEOUT_MS \
    INT64_C(30000)

#define SHOEBILL_DEBUGGER_STOP_GRACE_MS \
    INT64_C(2000)

#define SHOEBILL_DEBUGGER_MAX_BREAKPOINTS 65536
#define SHOEBILL_DEBUGGER_MAX_THREADS 4096
#define SHOEBILL_DEBUGGER_MAX_STACK_FRAMES 65536
#define SHOEBILL_DEBUGGER_MAX_VARIABLES 1048576
#define SHOEBILL_DEBUGGER_MAX_REGISTERS 4096

#define SHOEBILL_DEBUGGER_INVALID_ID UINT64_C(0)

/* ============================================================
 * ABI types
 * ============================================================ */

typedef int32_t ShoebillDebuggerStatus;
typedef int32_t ShoebillDebuggerState;
typedef int32_t ShoebillDebuggerAdapter;
typedef int32_t ShoebillDebuggerEventType;

typedef uint64_t ShoebillDebuggerSessionId;
typedef uint64_t ShoebillDebuggerBreakpointId;
typedef uint64_t ShoebillDebuggerThreadId;
typedef uint64_t ShoebillDebuggerFrameId;
typedef uint64_t ShoebillDebuggerVariableId;
typedef uint64_t ShoebillDebuggerModuleId;
typedef uint64_t ShoebillDebuggerCapabilities;
typedef uint64_t ShoebillDebuggerAddress;

/* ============================================================
 * Native bridge status
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_STATUS_OK = 0,
    SHOEBILL_DEBUGGER_STATUS_ERROR = -1,
    SHOEBILL_DEBUGGER_STATUS_INVALID = -2,
    SHOEBILL_DEBUGGER_STATUS_NO_MEMORY = -3,
    SHOEBILL_DEBUGGER_STATUS_NOT_FOUND = -4,
    SHOEBILL_DEBUGGER_STATUS_BUSY = -5,
    SHOEBILL_DEBUGGER_STATUS_OVERFLOW = -6,
    SHOEBILL_DEBUGGER_STATUS_NOT_READY = -7,
    SHOEBILL_DEBUGGER_STATUS_TIMEOUT = -8,
    SHOEBILL_DEBUGGER_STATUS_PROTOCOL_ERROR = -9,
    SHOEBILL_DEBUGGER_STATUS_DISCONNECTED = -10,
    SHOEBILL_DEBUGGER_STATUS_UNSUPPORTED = -11,
    SHOEBILL_DEBUGGER_STATUS_WOULD_BLOCK = -12
};

/* ============================================================
 * Adapter process state
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_STATE_IDLE = 0,
    SHOEBILL_DEBUGGER_STATE_STARTING = 1,
    SHOEBILL_DEBUGGER_STATE_RUNNING = 2,
    SHOEBILL_DEBUGGER_STATE_STOPPING = 3,
    SHOEBILL_DEBUGGER_STATE_EXITED = 4,
    SHOEBILL_DEBUGGER_STATE_FAILED = 5
};

/* ============================================================
 * Debug target state
 *
 * Distinct from the adapter process state.
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_TARGET_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_TARGET_CREATED = 1,
    SHOEBILL_DEBUGGER_TARGET_CONFIGURING = 2,
    SHOEBILL_DEBUGGER_TARGET_RUNNING = 3,
    SHOEBILL_DEBUGGER_TARGET_STOPPED = 4,
    SHOEBILL_DEBUGGER_TARGET_EXITED = 5,
    SHOEBILL_DEBUGGER_TARGET_TERMINATED = 6,
    SHOEBILL_DEBUGGER_TARGET_DISCONNECTED = 7
};

/* ============================================================
 * Debug adapter
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_ADAPTER_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_ADAPTER_LLDB = 1,
    SHOEBILL_DEBUGGER_ADAPTER_GDB = 2,
    SHOEBILL_DEBUGGER_ADAPTER_CUSTOM = 3
};

/* ============================================================
 * Transport
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_TRANSPORT_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_TRANSPORT_STDIO = 1,
    SHOEBILL_DEBUGGER_TRANSPORT_TCP = 2,
    SHOEBILL_DEBUGGER_TRANSPORT_UNIX_SOCKET = 3,
    SHOEBILL_DEBUGGER_TRANSPORT_NAMED_PIPE = 4
};

/* ============================================================
 * Session modes
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_MODE_LAUNCH = 0,
    SHOEBILL_DEBUGGER_MODE_ATTACH = 1,
    SHOEBILL_DEBUGGER_MODE_REMOTE = 2,
    SHOEBILL_DEBUGGER_MODE_CORE_DUMP = 3
};

/* ============================================================
 * DAP message types
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_MESSAGE_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_MESSAGE_REQUEST = 1,
    SHOEBILL_DEBUGGER_MESSAGE_RESPONSE = 2,
    SHOEBILL_DEBUGGER_MESSAGE_EVENT = 3
};

/* ============================================================
 * Debugger events
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_EVENT_NONE = 0,
    SHOEBILL_DEBUGGER_EVENT_INITIALIZED = 1,
    SHOEBILL_DEBUGGER_EVENT_STOPPED = 2,
    SHOEBILL_DEBUGGER_EVENT_CONTINUED = 3,
    SHOEBILL_DEBUGGER_EVENT_EXITED = 4,
    SHOEBILL_DEBUGGER_EVENT_TERMINATED = 5,
    SHOEBILL_DEBUGGER_EVENT_THREAD = 6,
    SHOEBILL_DEBUGGER_EVENT_OUTPUT = 7,
    SHOEBILL_DEBUGGER_EVENT_BREAKPOINT = 8,
    SHOEBILL_DEBUGGER_EVENT_MODULE = 9,
    SHOEBILL_DEBUGGER_EVENT_LOADED_SOURCE = 10,
    SHOEBILL_DEBUGGER_EVENT_PROCESS = 11,
    SHOEBILL_DEBUGGER_EVENT_CAPABILITIES = 12,
    SHOEBILL_DEBUGGER_EVENT_PROGRESS_START = 13,
    SHOEBILL_DEBUGGER_EVENT_PROGRESS_UPDATE = 14,
    SHOEBILL_DEBUGGER_EVENT_PROGRESS_END = 15,
    SHOEBILL_DEBUGGER_EVENT_INVALIDATED = 16,
    SHOEBILL_DEBUGGER_EVENT_MEMORY = 17,
    SHOEBILL_DEBUGGER_EVENT_DISCONNECTED = 18,
    SHOEBILL_DEBUGGER_EVENT_ERROR = 19,
    SHOEBILL_DEBUGGER_EVENT_REVERSE_REQUEST = 20
};

/* ============================================================
 * Stop reasons
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_STOP_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_STOP_STEP = 1,
    SHOEBILL_DEBUGGER_STOP_BREAKPOINT = 2,
    SHOEBILL_DEBUGGER_STOP_EXCEPTION = 3,
    SHOEBILL_DEBUGGER_STOP_PAUSE = 4,
    SHOEBILL_DEBUGGER_STOP_ENTRY = 5,
    SHOEBILL_DEBUGGER_STOP_GOTO = 6,
    SHOEBILL_DEBUGGER_STOP_FUNCTION_BREAKPOINT = 7,
    SHOEBILL_DEBUGGER_STOP_DATA_BREAKPOINT = 8,
    SHOEBILL_DEBUGGER_STOP_INSTRUCTION_BREAKPOINT = 9,
    SHOEBILL_DEBUGGER_STOP_SIGNAL = 10
};

/* ============================================================
 * Breakpoint types
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_BREAKPOINT_SOURCE = 1,
    SHOEBILL_DEBUGGER_BREAKPOINT_FUNCTION = 2,
    SHOEBILL_DEBUGGER_BREAKPOINT_DATA = 3,
    SHOEBILL_DEBUGGER_BREAKPOINT_INSTRUCTION = 4,
    SHOEBILL_DEBUGGER_BREAKPOINT_EXCEPTION = 5,
    SHOEBILL_DEBUGGER_BREAKPOINT_LOGPOINT = 6
};

enum {
    SHOEBILL_DEBUGGER_BREAKPOINT_PENDING = 0,
    SHOEBILL_DEBUGGER_BREAKPOINT_VERIFIED = 1,
    SHOEBILL_DEBUGGER_BREAKPOINT_REJECTED = 2,
    SHOEBILL_DEBUGGER_BREAKPOINT_DISABLED = 3
};

/* ============================================================
 * Data breakpoint access
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_ACCESS_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_ACCESS_READ = 1,
    SHOEBILL_DEBUGGER_ACCESS_WRITE = 2,
    SHOEBILL_DEBUGGER_ACCESS_READ_WRITE = 3
};

/* ============================================================
 * Execution commands
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_EXECUTION_CONTINUE = 1,
    SHOEBILL_DEBUGGER_EXECUTION_PAUSE = 2,
    SHOEBILL_DEBUGGER_EXECUTION_STEP_OVER = 3,
    SHOEBILL_DEBUGGER_EXECUTION_STEP_INTO = 4,
    SHOEBILL_DEBUGGER_EXECUTION_STEP_OUT = 5,
    SHOEBILL_DEBUGGER_EXECUTION_STEP_BACK = 6,
    SHOEBILL_DEBUGGER_EXECUTION_REVERSE_CONTINUE = 7,
    SHOEBILL_DEBUGGER_EXECUTION_GOTO = 8,
    SHOEBILL_DEBUGGER_EXECUTION_RESTART_FRAME = 9
};

enum {
    SHOEBILL_DEBUGGER_GRANULARITY_STATEMENT = 0,
    SHOEBILL_DEBUGGER_GRANULARITY_LINE = 1,
    SHOEBILL_DEBUGGER_GRANULARITY_INSTRUCTION = 2
};

/* ============================================================
 * Variable scopes
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_SCOPE_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_SCOPE_ARGUMENTS = 1,
    SHOEBILL_DEBUGGER_SCOPE_LOCALS = 2,
    SHOEBILL_DEBUGGER_SCOPE_GLOBALS = 3,
    SHOEBILL_DEBUGGER_SCOPE_STATICS = 4,
    SHOEBILL_DEBUGGER_SCOPE_REGISTERS = 5,
    SHOEBILL_DEBUGGER_SCOPE_CAPTURES = 6,
    SHOEBILL_DEBUGGER_SCOPE_RETURN_VALUE = 7
};

/* ============================================================
 * Variable presentation
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_VARIABLE_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_VARIABLE_INTEGER = 1,
    SHOEBILL_DEBUGGER_VARIABLE_UNSIGNED = 2,
    SHOEBILL_DEBUGGER_VARIABLE_FLOAT = 3,
    SHOEBILL_DEBUGGER_VARIABLE_BOOLEAN = 4,
    SHOEBILL_DEBUGGER_VARIABLE_CHARACTER = 5,
    SHOEBILL_DEBUGGER_VARIABLE_STRING = 6,
    SHOEBILL_DEBUGGER_VARIABLE_POINTER = 7,
    SHOEBILL_DEBUGGER_VARIABLE_ARRAY = 8,
    SHOEBILL_DEBUGGER_VARIABLE_STRUCT = 9,
    SHOEBILL_DEBUGGER_VARIABLE_ENUM = 10,
    SHOEBILL_DEBUGGER_VARIABLE_FUNCTION = 11,
    SHOEBILL_DEBUGGER_VARIABLE_REFERENCE = 12,
    SHOEBILL_DEBUGGER_VARIABLE_REGISTER = 13,
    SHOEBILL_DEBUGGER_VARIABLE_VECTOR = 14,
    SHOEBILL_DEBUGGER_VARIABLE_NULL = 15
};

enum {
    SHOEBILL_DEBUGGER_FORMAT_NATURAL = 0,
    SHOEBILL_DEBUGGER_FORMAT_DECIMAL = 1,
    SHOEBILL_DEBUGGER_FORMAT_HEXADECIMAL = 2,
    SHOEBILL_DEBUGGER_FORMAT_BINARY = 3,
    SHOEBILL_DEBUGGER_FORMAT_OCTAL = 4,
    SHOEBILL_DEBUGGER_FORMAT_CHARACTER = 5,
    SHOEBILL_DEBUGGER_FORMAT_STRING = 6,
    SHOEBILL_DEBUGGER_FORMAT_ADDRESS = 7
};

/* ============================================================
 * Evaluation contexts
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_EVALUATE_WATCH = 1,
    SHOEBILL_DEBUGGER_EVALUATE_REPL = 2,
    SHOEBILL_DEBUGGER_EVALUATE_HOVER = 3,
    SHOEBILL_DEBUGGER_EVALUATE_CLIPBOARD = 4,
    SHOEBILL_DEBUGGER_EVALUATE_VARIABLES = 5
};

/* ============================================================
 * Register groups
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_REGISTER_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_REGISTER_GENERAL = 1,
    SHOEBILL_DEBUGGER_REGISTER_FLOAT = 2,
    SHOEBILL_DEBUGGER_REGISTER_VECTOR = 3,
    SHOEBILL_DEBUGGER_REGISTER_CONTROL = 4,
    SHOEBILL_DEBUGGER_REGISTER_STATUS = 5,
    SHOEBILL_DEBUGGER_REGISTER_DEBUG = 6,
    SHOEBILL_DEBUGGER_REGISTER_SEGMENT = 7,
    SHOEBILL_DEBUGGER_REGISTER_SYSTEM = 8
};

/* ============================================================
 * Symbol formats
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_SYMBOL_UNKNOWN = 0,
    SHOEBILL_DEBUGGER_SYMBOL_DWARF = 1,
    SHOEBILL_DEBUGGER_SYMBOL_PDB = 2,
    SHOEBILL_DEBUGGER_SYMBOL_STABS = 3,
    SHOEBILL_DEBUGGER_SYMBOL_DSYM = 4,
    SHOEBILL_DEBUGGER_SYMBOL_ELF = 5
};

/* ============================================================
 * Output categories
 * ============================================================ */

enum {
    SHOEBILL_DEBUGGER_OUTPUT_CONSOLE = 0,
    SHOEBILL_DEBUGGER_OUTPUT_STDOUT = 1,
    SHOEBILL_DEBUGGER_OUTPUT_STDERR = 2,
    SHOEBILL_DEBUGGER_OUTPUT_TELEMETRY = 3,
    SHOEBILL_DEBUGGER_OUTPUT_IMPORTANT = 4,
    SHOEBILL_DEBUGGER_OUTPUT_ADAPTER = 5
};

/* ============================================================
 * Adapter capability flags
 *
 * These flags must be populated from the adapter's initialize
 * response. Unsupported capabilities remain unset.
 * ============================================================ */

#define SHOEBILL_DEBUGGER_CAP_NONE UINT64_C(0)

#define SHOEBILL_DEBUGGER_CAP_CONFIGURATION_DONE \
    (UINT64_C(1) << 0)

#define SHOEBILL_DEBUGGER_CAP_FUNCTION_BREAKPOINTS \
    (UINT64_C(1) << 1)

#define SHOEBILL_DEBUGGER_CAP_CONDITIONAL_BREAKPOINTS \
    (UINT64_C(1) << 2)

#define SHOEBILL_DEBUGGER_CAP_HIT_CONDITIONAL_BREAKPOINTS \
    (UINT64_C(1) << 3)

#define SHOEBILL_DEBUGGER_CAP_EVALUATE_HOVER \
    (UINT64_C(1) << 4)

#define SHOEBILL_DEBUGGER_CAP_STEP_BACK \
    (UINT64_C(1) << 5)

#define SHOEBILL_DEBUGGER_CAP_SET_VARIABLE \
    (UINT64_C(1) << 6)

#define SHOEBILL_DEBUGGER_CAP_RESTART_FRAME \
    (UINT64_C(1) << 7)

#define SHOEBILL_DEBUGGER_CAP_GOTO_TARGETS \
    (UINT64_C(1) << 8)

#define SHOEBILL_DEBUGGER_CAP_STEP_IN_TARGETS \
    (UINT64_C(1) << 9)

#define SHOEBILL_DEBUGGER_CAP_COMPLETIONS \
    (UINT64_C(1) << 10)

#define SHOEBILL_DEBUGGER_CAP_MODULES \
    (UINT64_C(1) << 11)

#define SHOEBILL_DEBUGGER_CAP_RESTART \
    (UINT64_C(1) << 12)

#define SHOEBILL_DEBUGGER_CAP_EXCEPTION_OPTIONS \
    (UINT64_C(1) << 13)

#define SHOEBILL_DEBUGGER_CAP_VALUE_FORMATTING \
    (UINT64_C(1) << 14)

#define SHOEBILL_DEBUGGER_CAP_EXCEPTION_INFO \
    (UINT64_C(1) << 15)

#define SHOEBILL_DEBUGGER_CAP_TERMINATE_DEBUGGEE \
    (UINT64_C(1) << 16)

#define SHOEBILL_DEBUGGER_CAP_LOADED_SOURCES \
    (UINT64_C(1) << 17)

#define SHOEBILL_DEBUGGER_CAP_LOGPOINTS \
    (UINT64_C(1) << 18)

#define SHOEBILL_DEBUGGER_CAP_TERMINATE_THREADS \
    (UINT64_C(1) << 19)

#define SHOEBILL_DEBUGGER_CAP_SET_EXPRESSION \
    (UINT64_C(1) << 20)

#define SHOEBILL_DEBUGGER_CAP_TERMINATE \
    (UINT64_C(1) << 21)

#define SHOEBILL_DEBUGGER_CAP_DATA_BREAKPOINTS \
    (UINT64_C(1) << 22)

#define SHOEBILL_DEBUGGER_CAP_READ_MEMORY \
    (UINT64_C(1) << 23)

#define SHOEBILL_DEBUGGER_CAP_WRITE_MEMORY \
    (UINT64_C(1) << 24)

#define SHOEBILL_DEBUGGER_CAP_DISASSEMBLE \
    (UINT64_C(1) << 25)

#define SHOEBILL_DEBUGGER_CAP_CANCEL_REQUEST \
    (UINT64_C(1) << 26)

#define SHOEBILL_DEBUGGER_CAP_BREAKPOINT_LOCATIONS \
    (UINT64_C(1) << 27)

#define SHOEBILL_DEBUGGER_CAP_CLIPBOARD_CONTEXT \
    (UINT64_C(1) << 28)

#define SHOEBILL_DEBUGGER_CAP_STEPPING_GRANULARITY \
    (UINT64_C(1) << 29)

#define SHOEBILL_DEBUGGER_CAP_INSTRUCTION_BREAKPOINTS \
    (UINT64_C(1) << 30)

#define SHOEBILL_DEBUGGER_CAP_EXCEPTION_FILTER_OPTIONS \
    (UINT64_C(1) << 31)

#define SHOEBILL_DEBUGGER_CAP_SINGLE_THREAD_EXECUTION \
    (UINT64_C(1) << 32)

#define SHOEBILL_DEBUGGER_CAP_SUSPEND_DEBUGGEE \
    (UINT64_C(1) << 33)

#define SHOEBILL_DEBUGGER_CAP_DELAYED_STACK_LOADING \
    (UINT64_C(1) << 34)

/* ============================================================
 * Client capability flags
 * ============================================================ */

#define SHOEBILL_DEBUGGER_CLIENT_VARIABLE_TYPE \
    (UINT64_C(1) << 0)

#define SHOEBILL_DEBUGGER_CLIENT_VARIABLE_PAGING \
    (UINT64_C(1) << 1)

#define SHOEBILL_DEBUGGER_CLIENT_RUN_IN_TERMINAL \
    (UINT64_C(1) << 2)

#define SHOEBILL_DEBUGGER_CLIENT_MEMORY_REFERENCES \
    (UINT64_C(1) << 3)

#define SHOEBILL_DEBUGGER_CLIENT_PROGRESS_REPORTING \
    (UINT64_C(1) << 4)

#define SHOEBILL_DEBUGGER_CLIENT_INVALIDATED_EVENT \
    (UINT64_C(1) << 5)

#define SHOEBILL_DEBUGGER_CLIENT_MEMORY_EVENT \
    (UINT64_C(1) << 6)

#define SHOEBILL_DEBUGGER_CLIENT_START_DEBUGGING \
    (UINT64_C(1) << 7)

#define SHOEBILL_DEBUGGER_CLIENT_SHELL_ARGUMENTS \
    (UINT64_C(1) << 8)

/* ============================================================
 * Launch flags
 * ============================================================ */

#define SHOEBILL_DEBUGGER_LAUNCH_NONE UINT64_C(0)

#define SHOEBILL_DEBUGGER_LAUNCH_STOP_ON_ENTRY \
    (UINT64_C(1) << 0)

#define SHOEBILL_DEBUGGER_LAUNCH_NO_DEBUG \
    (UINT64_C(1) << 1)

#define SHOEBILL_DEBUGGER_LAUNCH_EXTERNAL_TERMINAL \
    (UINT64_C(1) << 2)

#define SHOEBILL_DEBUGGER_LAUNCH_INTEGRATED_TERMINAL \
    (UINT64_C(1) << 3)

#define SHOEBILL_DEBUGGER_LAUNCH_INHERIT_ENVIRONMENT \
    (UINT64_C(1) << 4)

#define SHOEBILL_DEBUGGER_LAUNCH_BUILD_BEFORE \
    (UINT64_C(1) << 5)

/* ============================================================
 * Memory permissions
 * ============================================================ */

#define SHOEBILL_DEBUGGER_MEMORY_READ UINT32_C(1)
#define SHOEBILL_DEBUGGER_MEMORY_WRITE UINT32_C(2)
#define SHOEBILL_DEBUGGER_MEMORY_EXECUTE UINT32_C(4)
#define SHOEBILL_DEBUGGER_MEMORY_SHARED UINT32_C(8)
#define SHOEBILL_DEBUGGER_MEMORY_PRIVATE UINT32_C(16)

/* ============================================================
 * Environment entry
 * ============================================================ */

typedef struct ShoebillDebuggerEnvironmentEntry {
    ShoebillStringView name;
    ShoebillStringView value;

    ShoebillBool remove;

    uint8_t reserved[7];
} ShoebillDebuggerEnvironmentEntry;

/* ============================================================
 * Source mapping
 * ============================================================ */

typedef struct ShoebillDebuggerSourceMapping {
    ShoebillStringView remote_path;
    ShoebillStringView local_path;
} ShoebillDebuggerSourceMapping;

/* ============================================================
 * Launch configuration
 * ============================================================ */

typedef struct ShoebillDebuggerLaunchOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t mode;
    uint32_t adapter;
    uint32_t transport;
    uint32_t reserved;

    uint64_t flags;
    uint64_t client_capabilities;

    int64_t timeout_ms;
    int64_t process_id;

    ShoebillStringView name;
    ShoebillStringView program;
    ShoebillStringView working_directory;
    ShoebillStringView adapter_path;

    ShoebillStringView remote_host;
    ShoebillStringView core_dump;

    uint32_t remote_port;
    uint32_t reserved_port;

    const ShoebillStringView *arguments;
    uint64_t argument_count;

    const ShoebillStringView *adapter_arguments;
    uint64_t adapter_argument_count;

    const ShoebillDebuggerEnvironmentEntry *environment;
    uint64_t environment_count;

    const ShoebillDebuggerSourceMapping *source_mappings;
    uint64_t source_mapping_count;

    ShoebillStringView custom_configuration_json;

    uint64_t reserved_fields[8];
} ShoebillDebuggerLaunchOptions;

/* ============================================================
 * Source reference
 * ============================================================ */

typedef struct ShoebillDebuggerSource {
    uint32_t struct_size;
    uint32_t abi_version;

    int64_t source_reference;

    ShoebillStringView name;
    ShoebillStringView path;
    ShoebillStringView origin;
    ShoebillStringView presentation_hint;

    ShoebillBool available;

    uint8_t reserved[7];
} ShoebillDebuggerSource;

/* ============================================================
 * Breakpoint
 * ============================================================ */

typedef struct ShoebillDebuggerBreakpoint {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;

    int64_t adapter_identifier;

    uint32_t type;
    uint32_t state;
    uint32_t access_type;
    uint32_t reserved;

    uint64_t line;
    uint64_t column;
    uint64_t end_line;
    uint64_t end_column;

    uint64_t hit_count;

    int64_t instruction_offset;

    ShoebillBool enabled;
    ShoebillBool verified;
    ShoebillBool temporary;
    ShoebillBool has_condition;

    uint8_t reserved_flags[4];

    ShoebillStringView path;
    ShoebillStringView function;
    ShoebillStringView condition;
    ShoebillStringView hit_condition;
    ShoebillStringView log_message;
    ShoebillStringView data_identifier;
    ShoebillStringView instruction_reference;
    ShoebillStringView message;

    uint64_t reserved_fields[8];
} ShoebillDebuggerBreakpoint;

/* ============================================================
 * Thread information
 * ============================================================ */

typedef struct ShoebillDebuggerThread {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;

    int64_t native_identifier;

    uint32_t state;
    uint32_t stop_reason;

    ShoebillBool selected;
    ShoebillBool stopped;
    ShoebillBool main_thread;

    uint8_t reserved[5];

    ShoebillStringView name;
    ShoebillStringView description;
} ShoebillDebuggerThread;

/* ============================================================
 * Stack frame
 * ============================================================ */

typedef struct ShoebillDebuggerStackFrame {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;
    uint64_t thread_id;

    uint64_t line;
    uint64_t column;
    uint64_t end_line;
    uint64_t end_column;

    ShoebillStringView name;
    ShoebillStringView module_id;
    ShoebillStringView instruction_reference;

    ShoebillDebuggerSource source;

    ShoebillBool selected;
    ShoebillBool has_source;
    ShoebillBool can_restart;

    uint8_t reserved[5];
} ShoebillDebuggerStackFrame;

/* ============================================================
 * Variable scope
 * ============================================================ */

typedef struct ShoebillDebuggerScope {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t frame_id;
    uint64_t variables_reference;

    uint64_t named_variables;
    uint64_t indexed_variables;

    uint32_t type;
    uint32_t reserved;

    ShoebillBool expensive;

    uint8_t reserved_flags[7];

    ShoebillStringView name;
    ShoebillStringView presentation_hint;

    ShoebillDebuggerSource source;
} ShoebillDebuggerScope;

/* ============================================================
 * Variable
 * ============================================================ */

typedef struct ShoebillDebuggerVariable {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;
    uint64_t parent_reference;
    uint64_t variables_reference;

    uint64_t named_variables;
    uint64_t indexed_variables;

    uint32_t kind;
    uint32_t format;

    ShoebillBool editable;
    ShoebillBool changed;
    ShoebillBool expandable;
    ShoebillBool read_only;

    uint8_t reserved[4];

    ShoebillStringView name;
    ShoebillStringView value;
    ShoebillStringView type;
    ShoebillStringView evaluate_name;
    ShoebillStringView memory_reference;
    ShoebillStringView presentation_hint;
} ShoebillDebuggerVariable;

/* ============================================================
 * Register
 * ============================================================ */

typedef struct ShoebillDebuggerRegister {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t index;
    uint32_t group;

    uint32_t bit_width;
    uint32_t format;

    uint64_t variables_reference;

    ShoebillBool changed;
    ShoebillBool writable;
    ShoebillBool available;

    uint8_t reserved[5];

    ShoebillStringView name;
    ShoebillStringView alternate_name;
    ShoebillStringView value;
    ShoebillStringView description;
} ShoebillDebuggerRegister;

/* ============================================================
 * Memory region
 * ============================================================ */

typedef struct ShoebillDebuggerMemoryRegion {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t address;
    uint64_t size;

    uint32_t permissions;
    uint32_t reserved;

    ShoebillStringView name;
    ShoebillStringView module;
    ShoebillStringView memory_reference;
} ShoebillDebuggerMemoryRegion;

/* ============================================================
 * Memory read result
 * ============================================================ */

typedef struct ShoebillDebuggerMemoryResult {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    uint32_t reserved;

    uint64_t address;
    uint64_t requested;
    uint64_t transferred;
    uint64_t unreadable;

    ShoebillStringView memory_reference;

    const uint8_t *data;
    uint64_t data_length;
} ShoebillDebuggerMemoryResult;

/* ============================================================
 * Disassembled instruction
 * ============================================================ */

typedef struct ShoebillDebuggerInstruction {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t address;

    uint64_t line;
    uint64_t column;

    ShoebillBool current;
    ShoebillBool breakpoint;
    ShoebillBool has_source;

    uint8_t reserved[5];

    ShoebillStringView address_text;
    ShoebillStringView instruction;
    ShoebillStringView instruction_bytes;
    ShoebillStringView symbol;

    ShoebillDebuggerSource source;
} ShoebillDebuggerInstruction;

/* ============================================================
 * Loaded module
 * ============================================================ */

typedef struct ShoebillDebuggerModule {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;

    uint64_t base_address;
    uint64_t size;

    uint32_t symbol_format;
    uint32_t architecture;

    ShoebillBool optimized;
    ShoebillBool user_code;
    ShoebillBool symbols_loaded;

    uint8_t reserved[5];

    ShoebillStringView adapter_identifier;
    ShoebillStringView name;
    ShoebillStringView path;
    ShoebillStringView version;
    ShoebillStringView symbol_path;
    ShoebillStringView symbol_status;
    ShoebillStringView address_range;
} ShoebillDebuggerModule;

/* ============================================================
 * Expression evaluation
 * ============================================================ */

typedef struct ShoebillDebuggerEvaluation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    uint32_t context;

    uint64_t frame_id;
    uint64_t variables_reference;

    uint64_t named_variables;
    uint64_t indexed_variables;

    ShoebillStringView expression;
    ShoebillStringView result;
    ShoebillStringView type;
    ShoebillStringView memory_reference;
    ShoebillStringView error;
} ShoebillDebuggerEvaluation;

/* ============================================================
 * Watch expression
 * ============================================================ */

typedef struct ShoebillDebuggerWatch {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;
    uint64_t frame_id;

    uint32_t format;
    uint32_t reserved;

    ShoebillBool enabled;
    ShoebillBool changed;
    ShoebillBool valid;

    uint8_t reserved_flags[5];

    ShoebillStringView expression;
    ShoebillStringView value;
    ShoebillStringView type;
    ShoebillStringView error;
} ShoebillDebuggerWatch;

/* ============================================================
 * Exception information
 * ============================================================ */

typedef struct ShoebillDebuggerException {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t thread_id;

    ShoebillStringView identifier;
    ShoebillStringView description;
    ShoebillStringView break_mode;
    ShoebillStringView type_name;
    ShoebillStringView full_type_name;
    ShoebillStringView message;
    ShoebillStringView stack_trace;
    ShoebillStringView evaluate_name;
} ShoebillDebuggerException;

/* ============================================================
 * DAP message
 *
 * String views and JSON bytes are borrowed.
 * ============================================================ */

typedef struct ShoebillDebuggerMessage {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t type;
    uint32_t reserved;

    int64_t sequence;
    int64_t request_sequence;

    ShoebillBool success;

    uint8_t reserved_flags[7];

    ShoebillStringView command;
    ShoebillStringView event;
    ShoebillStringView message;

    const uint8_t *json;
    uint64_t json_length;
} ShoebillDebuggerMessage;

/* ============================================================
 * Debugger event
 * ============================================================ */

typedef struct ShoebillDebuggerEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t type;
    uint32_t reason;

    uint64_t session_id;
    uint64_t thread_id;
    uint64_t breakpoint_id;

    int64_t sequence;
    int64_t timestamp_ns;

    int32_t exit_code;
    uint32_t output_category;

    ShoebillBool all_threads_stopped;
    ShoebillBool all_threads_continued;

    uint8_t reserved[6];

    ShoebillStringView name;
    ShoebillStringView description;
    ShoebillStringView output;

    const uint8_t *body_json;
    uint64_t body_length;
} ShoebillDebuggerEvent;

/* ============================================================
 * Progress information
 * ============================================================ */

typedef struct ShoebillDebuggerProgress {
    uint32_t struct_size;
    uint32_t abi_version;

    int64_t request_sequence;

    double percentage;

    ShoebillBool cancellable;
    ShoebillBool determinate;
    ShoebillBool completed;

    uint8_t reserved[5];

    ShoebillStringView identifier;
    ShoebillStringView title;
    ShoebillStringView message;
} ShoebillDebuggerProgress;

/* ============================================================
 * Session information
 * ============================================================ */

typedef struct ShoebillDebuggerSessionInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;

    int32_t adapter_state;
    int32_t target_state;

    uint32_t adapter_type;
    uint32_t transport;

    int64_t adapter_pid;
    int64_t target_pid;

    int32_t exit_code;
    int32_t exit_signal;

    int64_t started_ns;
    int64_t duration_ns;

    uint64_t capabilities;

    uint64_t selected_thread;
    uint64_t selected_frame;

    uint64_t thread_count;
    uint64_t breakpoint_count;
    uint64_t module_count;

    ShoebillBool initialized;
    ShoebillBool attached;
    ShoebillBool running;
    ShoebillBool stopped;

    uint8_t reserved[4];

    ShoebillStringView name;
    ShoebillStringView program;
    ShoebillStringView adapter_path;
} ShoebillDebuggerSessionInformation;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct ShoebillDebuggerStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t sessions_started;
    uint64_t sessions_completed;
    uint64_t sessions_failed;

    uint64_t requests_sent;
    uint64_t responses_received;
    uint64_t events_received;

    uint64_t messages_sent;
    uint64_t messages_received;
    uint64_t messages_discarded;

    uint64_t bytes_sent;
    uint64_t bytes_received;
    uint64_t stderr_bytes;

    uint64_t protocol_errors;
    uint64_t timeouts;
    uint64_t cancellations;

    uint64_t breakpoint_hits;
    uint64_t exceptions;
    uint64_t evaluations;

    uint64_t memory_reads;
    uint64_t memory_writes;

    int64_t total_duration_ns;

    uint64_t reserved[8];
} ShoebillDebuggerStatistics;

/* ============================================================
 * Native bridge lifecycle
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_init(void);

SHOEBILL_API void SHOEBILL_CALL
shoebill_debugger_shutdown(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_reset(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_discover(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_is_initialized(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_is_available(void);

/* ============================================================
 * Adapter discovery
 * ============================================================ */

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_has_lldb(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_has_lldb_dap(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_has_gdb(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_set_adapter(
    const char *path
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_set_adapter_bytes(
    const uint8_t *path,
    uint64_t length
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_get_adapter(
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_adapter_type(void);

/* ============================================================
 * Adapter process control
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_start(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_start_with_arguments(
    const char *const *arguments,
    uint32_t argument_count
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_stop(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_kill(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_update(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_poll(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_wait(
    int64_t timeout_ms
);

/* ============================================================
 * Adapter state
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_state(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_running(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_stopping(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_finished(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_failed(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_protocol_failed(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_pid(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_exit_code(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_exit_signal(void);

/* ============================================================
 * DAP transport
 *
 * JSON messages are framed by the native bridge.
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_send(
    const uint8_t *json,
    uint64_t length
);

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_debugger_pending_output(void);

SHOEBILL_API uint32_t SHOEBILL_CALL
shoebill_debugger_message_count(void);

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_debugger_message_bytes(void);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_debugger_has_message(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_message_length(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_peek_message(
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_read_message(
    uint8_t *output,
    uint64_t capacity
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_discard_message(void);

/* ============================================================
 * DAP request construction
 *
 * Successful requests return their sequence identifier.
 * Negative values represent native bridge errors.
 * ============================================================ */

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_next_sequence(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_request(
    const char *command,
    const uint8_t *arguments_json,
    uint64_t arguments_length
);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_request_bytes(
    const uint8_t *command,
    uint64_t command_length,
    const uint8_t *arguments_json,
    uint64_t arguments_length
);

/* ============================================================
 * Generic DAP command helpers
 *
 * These inline wrappers depend only on debugger_request.
 * They do not introduce additional external symbols.
 * ============================================================ */

#define SHOEBILL_DEBUGGER_DEFINE_REQUEST(name, command)       \
    static inline int64_t shoebill_debugger_dap_##name(       \
        const uint8_t *json,                                 \
        uint64_t length                                      \
    )                                                        \
    {                                                        \
        return shoebill_debugger_request(                    \
            command, json, length                            \
        );                                                   \
    }

/* Session management */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    initialize,
    "initialize"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    configuration_done,
    "configurationDone"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    launch,
    "launch"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    attach,
    "attach"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    disconnect,
    "disconnect"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    terminate,
    "terminate"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    restart,
    "restart"
)

/* Breakpoints */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_breakpoints,
    "setBreakpoints"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_function_breakpoints,
    "setFunctionBreakpoints"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_exception_breakpoints,
    "setExceptionBreakpoints"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_instruction_breakpoints,
    "setInstructionBreakpoints"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_data_breakpoints,
    "setDataBreakpoints"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    data_breakpoint_info,
    "dataBreakpointInfo"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    breakpoint_locations,
    "breakpointLocations"
)

/* Execution */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    continue,
    "continue"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    pause,
    "pause"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    step_over,
    "next"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    step_into,
    "stepIn"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    step_out,
    "stepOut"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    step_back,
    "stepBack"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    reverse_continue,
    "reverseContinue"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    goto,
    "goto"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    restart_frame,
    "restartFrame"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    goto_targets,
    "gotoTargets"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    step_in_targets,
    "stepInTargets"
)

/* Threads and stack */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    threads,
    "threads"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    terminate_threads,
    "terminateThreads"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    stack_trace,
    "stackTrace"
)

/* Variables and expressions */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    scopes,
    "scopes"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    variables,
    "variables"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_variable,
    "setVariable"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    set_expression,
    "setExpression"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    evaluate,
    "evaluate"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    completions,
    "completions"
)

/* Memory and disassembly */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    read_memory,
    "readMemory"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    write_memory,
    "writeMemory"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    disassemble,
    "disassemble"
)

/* Sources and modules */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    source,
    "source"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    loaded_sources,
    "loadedSources"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    modules,
    "modules"
)

/* Exceptions and cancellation */

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    exception_info,
    "exceptionInfo"
)

SHOEBILL_DEBUGGER_DEFINE_REQUEST(
    cancel,
    "cancel"
)

#undef SHOEBILL_DEBUGGER_DEFINE_REQUEST

/* ============================================================
 * Adapter stderr
 * ============================================================ */

SHOEBILL_API uint64_t SHOEBILL_CALL
shoebill_debugger_stderr_length(void);

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_read_stderr(
    uint8_t *output,
    uint64_t capacity
);

/* ============================================================
 * Timing
 * ============================================================ */

SHOEBILL_API int64_t SHOEBILL_CALL
shoebill_debugger_duration_ns(void);

SHOEBILL_API double SHOEBILL_CALL
shoebill_debugger_duration_ms(void);

/* ============================================================
 * Native error reporting
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_last_status(void);

SHOEBILL_API const char *SHOEBILL_CALL
shoebill_debugger_last_error(void);

/* ============================================================
 * ABI and self-tests
 * ============================================================ */

SHOEBILL_API uint32_t SHOEBILL_CALL
shoebill_debugger_abi_version(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_debugger_self_test(void);

SHOEBILL_API uint32_t SHOEBILL_CALL
shoebill_debugger_self_test_count(void);

/* ============================================================
 * Extended debugger callbacks
 *
 * Implemented by the session orchestration layer.
 * ============================================================ */

typedef void (SHOEBILL_CALL *ShoebillDebuggerEventCallback)(
    void *context,
    const ShoebillDebuggerEvent *event
);

typedef void (SHOEBILL_CALL *ShoebillDebuggerMessageCallback)(
    void *context,
    const ShoebillDebuggerMessage *message
);

typedef void (SHOEBILL_CALL *ShoebillDebuggerOutputCallback)(
    void *context,
    uint32_t category,
    const uint8_t *data,
    uint64_t length
);

typedef void (SHOEBILL_CALL *ShoebillDebuggerBreakpointCallback)(
    void *context,
    const ShoebillDebuggerBreakpoint *breakpoint
);

typedef void (SHOEBILL_CALL *ShoebillDebuggerProgressCallback)(
    void *context,
    const ShoebillDebuggerProgress *progress
);

typedef void (SHOEBILL_CALL *ShoebillDebuggerStateCallback)(
    void *context,
    uint64_t session_id,
    int32_t previous_state,
    int32_t current_state
);

typedef struct ShoebillDebuggerCallbacks {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillDebuggerEventCallback event;
    ShoebillDebuggerMessageCallback message;
    ShoebillDebuggerOutputCallback output;
    ShoebillDebuggerBreakpointCallback breakpoint;
    ShoebillDebuggerProgressCallback progress;
    ShoebillDebuggerStateCallback state;

    void *reserved[8];
} ShoebillDebuggerCallbacks;

/* ============================================================
 * Extended session interface
 * ============================================================ */

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerCreateFn)(
    void *context,
    const ShoebillDebuggerLaunchOptions *options,
    uint64_t *session_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerSessionControlFn)(
    void *context,
    uint64_t session_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerSessionWaitFn)(
    void *context,
    uint64_t session_id,
    int64_t timeout_ms
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerInformationFn)(
    void *context,
    uint64_t session_id,
    ShoebillDebuggerSessionInformation *output
);

typedef uint64_t (SHOEBILL_CALL *ShoebillDebuggerCapabilitiesFn)(
    void *context,
    uint64_t session_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerExecutionFn)(
    void *context,
    uint64_t session_id,
    uint64_t thread_id,
    uint32_t command,
    uint32_t granularity
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerBreakpointSetFn)(
    void *context,
    uint64_t session_id,
    const ShoebillDebuggerBreakpoint *breakpoint,
    uint64_t *breakpoint_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerBreakpointRemoveFn)(
    void *context,
    uint64_t session_id,
    uint64_t breakpoint_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerBreakpointGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t index,
    ShoebillDebuggerBreakpoint *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerThreadGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t index,
    ShoebillDebuggerThread *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerFrameGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t thread_id,
    uint64_t index,
    ShoebillDebuggerStackFrame *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerScopeGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t frame_id,
    uint64_t index,
    ShoebillDebuggerScope *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerVariableGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t variables_reference,
    uint64_t index,
    ShoebillDebuggerVariable *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerVariableSetFn)(
    void *context,
    uint64_t session_id,
    uint64_t variables_reference,
    ShoebillStringView name,
    ShoebillStringView value
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerRegisterGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t frame_id,
    uint64_t index,
    ShoebillDebuggerRegister *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerEvaluateFn)(
    void *context,
    uint64_t session_id,
    uint64_t frame_id,
    ShoebillStringView expression,
    uint32_t evaluation_context,
    ShoebillDebuggerEvaluation *output
);

typedef int64_t (SHOEBILL_CALL *ShoebillDebuggerReadMemoryFn)(
    void *context,
    uint64_t session_id,
    ShoebillStringView memory_reference,
    int64_t offset,
    uint8_t *output,
    uint64_t capacity
);

typedef int64_t (SHOEBILL_CALL *ShoebillDebuggerWriteMemoryFn)(
    void *context,
    uint64_t session_id,
    ShoebillStringView memory_reference,
    int64_t offset,
    const uint8_t *data,
    uint64_t length
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerDisassembleFn)(
    void *context,
    uint64_t session_id,
    ShoebillStringView memory_reference,
    int64_t instruction_offset,
    uint64_t instruction_count,
    ShoebillDebuggerInstruction *output,
    uint64_t output_capacity,
    uint64_t *written
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerModuleGetFn)(
    void *context,
    uint64_t session_id,
    uint64_t index,
    ShoebillDebuggerModule *output
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerEventGetFn)(
    void *context,
    uint64_t session_id,
    ShoebillDebuggerEvent *output
);

typedef uint64_t (SHOEBILL_CALL *ShoebillDebuggerCountFn)(
    void *context,
    uint64_t session_id
);

typedef uint64_t (SHOEBILL_CALL *ShoebillDebuggerChildCountFn)(
    void *context,
    uint64_t session_id,
    uint64_t parent_id
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerSetCallbacksFn)(
    void *context,
    const ShoebillDebuggerCallbacks *callbacks
);

typedef int32_t (SHOEBILL_CALL *ShoebillDebuggerStatisticsFn)(
    void *context,
    ShoebillDebuggerStatistics *output
);

/* ============================================================
 * Extended debugger API table
 *
 * Optional operations must be checked before invocation.
 * ============================================================ */

typedef struct ShoebillDebuggerApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillDebuggerCreateFn create;

    ShoebillDebuggerSessionControlFn start;
    ShoebillDebuggerSessionControlFn stop;
    ShoebillDebuggerSessionControlFn terminate;
    ShoebillDebuggerSessionControlFn restart;
    ShoebillDebuggerSessionControlFn disconnect;
    ShoebillDebuggerSessionControlFn destroy;
    ShoebillDebuggerSessionControlFn update;

    ShoebillDebuggerSessionWaitFn wait;

    ShoebillDebuggerInformationFn information;
    ShoebillDebuggerCapabilitiesFn capabilities;

    ShoebillDebuggerExecutionFn execute;

    ShoebillDebuggerBreakpointSetFn breakpoint_set;
    ShoebillDebuggerBreakpointRemoveFn breakpoint_remove;
    ShoebillDebuggerBreakpointGetFn breakpoint_get;
    ShoebillDebuggerCountFn breakpoint_count;

    ShoebillDebuggerThreadGetFn thread_get;
    ShoebillDebuggerCountFn thread_count;

    ShoebillDebuggerFrameGetFn frame_get;
    ShoebillDebuggerChildCountFn frame_count;

    ShoebillDebuggerScopeGetFn scope_get;
    ShoebillDebuggerChildCountFn scope_count;

    ShoebillDebuggerVariableGetFn variable_get;
    ShoebillDebuggerVariableSetFn variable_set;
    ShoebillDebuggerChildCountFn variable_count;

    ShoebillDebuggerRegisterGetFn register_get;
    ShoebillDebuggerChildCountFn register_count;

    ShoebillDebuggerEvaluateFn evaluate;

    ShoebillDebuggerReadMemoryFn read_memory;
    ShoebillDebuggerWriteMemoryFn write_memory;
    ShoebillDebuggerDisassembleFn disassemble;

    ShoebillDebuggerModuleGetFn module_get;
    ShoebillDebuggerCountFn module_count;

    ShoebillDebuggerEventGetFn next_event;
    ShoebillDebuggerCountFn event_count;

    ShoebillDebuggerSetCallbacksFn set_callbacks;
    ShoebillDebuggerStatisticsFn statistics;

    void *reserved[16];
} ShoebillDebuggerApi;

/* ============================================================
 * ABI field availability
 * ============================================================ */

#define SHOEBILL_DEBUGGER_API_HAS(api, field) \
    ((api) != NULL &&                         \
     (api)->struct_size >=                   \
         offsetof(ShoebillDebuggerApi, field) + \
         sizeof((api)->field) &&              \
     (api)->field != NULL)

/* ============================================================
 * Status predicates
 * ============================================================ */

static inline bool
shoebill_debugger_status_ok(int32_t status)
{
    return status == SHOEBILL_DEBUGGER_STATUS_OK;
}

static inline bool
shoebill_debugger_status_failed(int32_t status)
{
    return status < 0;
}

static inline bool
shoebill_debugger_status_retryable(int32_t status)
{
    return status == SHOEBILL_DEBUGGER_STATUS_BUSY ||
           status == SHOEBILL_DEBUGGER_STATUS_WOULD_BLOCK ||
           status == SHOEBILL_DEBUGGER_STATUS_NOT_READY;
}

/* ============================================================
 * State predicates
 * ============================================================ */

static inline bool
shoebill_debugger_state_valid(int32_t state)
{
    return state >= SHOEBILL_DEBUGGER_STATE_IDLE &&
           state <= SHOEBILL_DEBUGGER_STATE_FAILED;
}

static inline bool
shoebill_debugger_state_active(int32_t state)
{
    return state == SHOEBILL_DEBUGGER_STATE_STARTING ||
           state == SHOEBILL_DEBUGGER_STATE_RUNNING ||
           state == SHOEBILL_DEBUGGER_STATE_STOPPING;
}

static inline bool
shoebill_debugger_state_terminal(int32_t state)
{
    return state == SHOEBILL_DEBUGGER_STATE_EXITED ||
           state == SHOEBILL_DEBUGGER_STATE_FAILED;
}

static inline bool
shoebill_debugger_target_can_inspect(int32_t state)
{
    return state == SHOEBILL_DEBUGGER_TARGET_STOPPED;
}

static inline bool
shoebill_debugger_target_can_continue(int32_t state)
{
    return state == SHOEBILL_DEBUGGER_TARGET_STOPPED;
}

static inline bool
shoebill_debugger_target_can_pause(int32_t state)
{
    return state == SHOEBILL_DEBUGGER_TARGET_RUNNING;
}

/* ============================================================
 * Capability helpers
 * ============================================================ */

static inline bool
shoebill_debugger_has_capability(
    uint64_t capabilities,
    uint64_t required
)
{
    return (capabilities & required) == required;
}

static inline bool
shoebill_debugger_can_read_memory(uint64_t capabilities)
{
    return shoebill_debugger_has_capability(
        capabilities,
        SHOEBILL_DEBUGGER_CAP_READ_MEMORY
    );
}

static inline bool
shoebill_debugger_can_write_memory(uint64_t capabilities)
{
    return shoebill_debugger_has_capability(
        capabilities,
        SHOEBILL_DEBUGGER_CAP_WRITE_MEMORY
    );
}

static inline bool
shoebill_debugger_can_disassemble(uint64_t capabilities)
{
    return shoebill_debugger_has_capability(
        capabilities,
        SHOEBILL_DEBUGGER_CAP_DISASSEMBLE
    );
}

static inline bool
shoebill_debugger_can_reverse(uint64_t capabilities)
{
    return shoebill_debugger_has_capability(
        capabilities,
        SHOEBILL_DEBUGGER_CAP_STEP_BACK
    );
}

/* ============================================================
 * String validation
 * ============================================================ */

static inline bool
shoebill_debugger_string_valid(ShoebillStringView value)
{
    if (value.length == 0) {
        return true;
    }

    if (!value.data || value.length > SIZE_MAX) {
        return false;
    }

    return memchr(
        value.data,
        '\0',
        (size_t)value.length
    ) == NULL;
}

static inline bool
shoebill_debugger_path_valid(ShoebillStringView path)
{
    return path.length > 0 &&
           path.length < SHOEBILL_DEBUGGER_MAX_PATH &&
           shoebill_debugger_string_valid(path);
}

static inline bool
shoebill_debugger_optional_path_valid(
    ShoebillStringView path
)
{
    return path.length == 0 ||
           shoebill_debugger_path_valid(path);
}

static inline bool
shoebill_debugger_arguments_valid(
    const ShoebillStringView *arguments,
    uint64_t count
)
{
    if (count > SHOEBILL_DEBUGGER_MAX_ARGUMENTS) {
        return false;
    }

    if (count != 0 && !arguments) {
        return false;
    }

    for (uint64_t i = 0; i < count; ++i) {
        if (!shoebill_debugger_string_valid(arguments[i])) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Launch configuration initialization
 * ============================================================ */

static inline void
shoebill_debugger_launch_options_init(
    ShoebillDebuggerLaunchOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_DEBUGGER_ABI_VERSION;

    options->mode =
        SHOEBILL_DEBUGGER_MODE_LAUNCH;

    options->adapter =
        SHOEBILL_DEBUGGER_ADAPTER_LLDB;

    options->transport =
        SHOEBILL_DEBUGGER_TRANSPORT_STDIO;

    options->timeout_ms =
        SHOEBILL_DEBUGGER_DEFAULT_TIMEOUT_MS;

    options->process_id = -1;

    options->flags =
        SHOEBILL_DEBUGGER_LAUNCH_INHERIT_ENVIRONMENT;

    options->client_capabilities =
        SHOEBILL_DEBUGGER_CLIENT_VARIABLE_TYPE |
        SHOEBILL_DEBUGGER_CLIENT_VARIABLE_PAGING |
        SHOEBILL_DEBUGGER_CLIENT_MEMORY_REFERENCES;
}

static inline void
shoebill_debugger_launch_options_attach(
    ShoebillDebuggerLaunchOptions *options,
    int64_t process_id
)
{
    if (!options) {
        return;
    }

    shoebill_debugger_launch_options_init(options);

    options->mode =
        SHOEBILL_DEBUGGER_MODE_ATTACH;

    options->process_id = process_id;
}

static inline void
shoebill_debugger_launch_options_stop_on_entry(
    ShoebillDebuggerLaunchOptions *options,
    bool enabled
)
{
    if (!options) {
        return;
    }

    if (enabled) {
        options->flags |=
            SHOEBILL_DEBUGGER_LAUNCH_STOP_ON_ENTRY;
    } else {
        options->flags &=
            ~SHOEBILL_DEBUGGER_LAUNCH_STOP_ON_ENTRY;
    }
}

/* ============================================================
 * Environment validation
 * ============================================================ */

static inline bool
shoebill_debugger_environment_valid(
    const ShoebillDebuggerEnvironmentEntry *entries,
    uint64_t count
)
{
    if (count > SHOEBILL_DEBUGGER_MAX_ARGUMENTS) {
        return false;
    }

    if (count != 0 && !entries) {
        return false;
    }

    for (uint64_t i = 0; i < count; ++i) {
        const ShoebillDebuggerEnvironmentEntry *entry =
            &entries[i];

        if (entry->name.length == 0 ||
            !shoebill_debugger_string_valid(entry->name)) {
            return false;
        }

        if (memchr(
                entry->name.data,
                '=',
                (size_t)entry->name.length
            ) != NULL) {
            return false;
        }

        if (entry->remove != 0 && entry->remove != 1) {
            return false;
        }

        if (!entry->remove &&
            !shoebill_debugger_string_valid(entry->value)) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Launch configuration validation
 *
 * Validates representation, not adapter support.
 * ============================================================ */

static inline int32_t
shoebill_debugger_launch_options_validate(
    const ShoebillDebuggerLaunchOptions *options
)
{
    if (!options) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_DEBUGGER_ABI_VERSION) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->mode > SHOEBILL_DEBUGGER_MODE_CORE_DUMP ||
        options->adapter > SHOEBILL_DEBUGGER_ADAPTER_CUSTOM ||
        options->transport > SHOEBILL_DEBUGGER_TRANSPORT_NAMED_PIPE ||
        options->timeout_ms < -1) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->mode == SHOEBILL_DEBUGGER_MODE_LAUNCH &&
        !shoebill_debugger_path_valid(options->program)) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->mode == SHOEBILL_DEBUGGER_MODE_ATTACH &&
        options->process_id <= 0) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->mode == SHOEBILL_DEBUGGER_MODE_REMOTE) {
        if (options->remote_host.length == 0 ||
            !shoebill_debugger_string_valid(
                options->remote_host
            ) ||
            options->remote_port == 0 ||
            options->remote_port > 65535) {
            return SHOEBILL_DEBUGGER_STATUS_INVALID;
        }
    }

    if (options->mode == SHOEBILL_DEBUGGER_MODE_CORE_DUMP &&
        !shoebill_debugger_path_valid(options->core_dump)) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (!shoebill_debugger_optional_path_valid(
            options->program
        ) ||
        !shoebill_debugger_optional_path_valid(
            options->working_directory
        ) ||
        !shoebill_debugger_optional_path_valid(
            options->adapter_path
        ) ||
        !shoebill_debugger_optional_path_valid(
            options->core_dump
        )) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (!shoebill_debugger_arguments_valid(
            options->arguments,
            options->argument_count
        ) ||
        !shoebill_debugger_arguments_valid(
            options->adapter_arguments,
            options->adapter_argument_count
        )) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (!shoebill_debugger_environment_valid(
            options->environment,
            options->environment_count
        )) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (options->source_mapping_count >
        SHOEBILL_DEBUGGER_MAX_ARGUMENTS) {
        return SHOEBILL_DEBUGGER_STATUS_OVERFLOW;
    }

    if (options->source_mapping_count != 0 &&
        !options->source_mappings) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    for (uint64_t i = 0;
         i < options->source_mapping_count;
         ++i) {

        if (!shoebill_debugger_path_valid(
                options->source_mappings[i].local_path
            ) ||
            !shoebill_debugger_path_valid(
                options->source_mappings[i].remote_path
            )) {
            return SHOEBILL_DEBUGGER_STATUS_INVALID;
        }
    }

    if ((options->flags &
         SHOEBILL_DEBUGGER_LAUNCH_EXTERNAL_TERMINAL) &&
        (options->flags &
         SHOEBILL_DEBUGGER_LAUNCH_INTEGRATED_TERMINAL)) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    if (!shoebill_debugger_string_valid(
            options->custom_configuration_json
        ) ||
        options->custom_configuration_json.length >
            SHOEBILL_DEBUGGER_MAX_MESSAGE_SIZE) {
        return SHOEBILL_DEBUGGER_STATUS_INVALID;
    }

    return SHOEBILL_DEBUGGER_STATUS_OK;
}

/* ============================================================
 * Breakpoint initialization
 * ============================================================ */

static inline void
shoebill_debugger_breakpoint_init(
    ShoebillDebuggerBreakpoint *breakpoint
)
{
    if (!breakpoint) {
        return;
    }

    memset(breakpoint, 0, sizeof(*breakpoint));

    breakpoint->struct_size =
        (uint32_t)sizeof(*breakpoint);

    breakpoint->abi_version =
        SHOEBILL_DEBUGGER_ABI_VERSION;

    breakpoint->adapter_identifier = -1;

    breakpoint->type =
        SHOEBILL_DEBUGGER_BREAKPOINT_SOURCE;

    breakpoint->state =
        SHOEBILL_DEBUGGER_BREAKPOINT_PENDING;

    breakpoint->enabled = 1;
}

static inline void
shoebill_debugger_breakpoint_source(
    ShoebillDebuggerBreakpoint *breakpoint,
    ShoebillStringView path,
    uint64_t line
)
{
    if (!breakpoint) {
        return;
    }

    shoebill_debugger_breakpoint_init(breakpoint);

    breakpoint->path = path;
    breakpoint->line = line;
}

static inline void
shoebill_debugger_breakpoint_function(
    ShoebillDebuggerBreakpoint *breakpoint,
    ShoebillStringView function
)
{
    if (!breakpoint) {
        return;
    }

    shoebill_debugger_breakpoint_init(breakpoint);

    breakpoint->type =
        SHOEBILL_DEBUGGER_BREAKPOINT_FUNCTION;

    breakpoint->function = function;
}

static inline void
shoebill_debugger_breakpoint_condition(
    ShoebillDebuggerBreakpoint *breakpoint,
    ShoebillStringView condition
)
{
    if (!breakpoint) {
        return;
    }

    breakpoint->condition = condition;

    breakpoint->has_condition =
        condition.length != 0;
}

/* ============================================================
 * Breakpoint validation
 * ============================================================ */

static inline bool
shoebill_debugger_breakpoint_valid(
    const ShoebillDebuggerBreakpoint *breakpoint
)
{
    if (!breakpoint ||
        breakpoint->struct_size < sizeof(*breakpoint) ||
        breakpoint->abi_version !=
            SHOEBILL_DEBUGGER_ABI_VERSION) {
        return false;
    }

    if (!shoebill_debugger_string_valid(
            breakpoint->condition
        ) ||
        !shoebill_debugger_string_valid(
            breakpoint->hit_condition
        ) ||
        !shoebill_debugger_string_valid(
            breakpoint->log_message
        )) {
        return false;
    }

    switch (breakpoint->type) {
        case SHOEBILL_DEBUGGER_BREAKPOINT_SOURCE:
            return breakpoint->line > 0 &&
                   shoebill_debugger_path_valid(
                       breakpoint->path
                   );

        case SHOEBILL_DEBUGGER_BREAKPOINT_FUNCTION:
            return breakpoint->function.length > 0 &&
                   shoebill_debugger_string_valid(
                       breakpoint->function
                   );

        case SHOEBILL_DEBUGGER_BREAKPOINT_DATA:
            return breakpoint->data_identifier.length > 0 &&
                   shoebill_debugger_string_valid(
                       breakpoint->data_identifier
                   ) &&
                   breakpoint->access_type <=
                       SHOEBILL_DEBUGGER_ACCESS_READ_WRITE;

        case SHOEBILL_DEBUGGER_BREAKPOINT_INSTRUCTION:
            return breakpoint->instruction_reference.length > 0 &&
                   shoebill_debugger_string_valid(
                       breakpoint->instruction_reference
                   );

        case SHOEBILL_DEBUGGER_BREAKPOINT_EXCEPTION:
            return true;

        case SHOEBILL_DEBUGGER_BREAKPOINT_LOGPOINT:
            return breakpoint->line > 0 &&
                   breakpoint->log_message.length > 0 &&
                   shoebill_debugger_path_valid(
                       breakpoint->path
                   );

        default:
            return false;
    }
}

/* ============================================================
 * Breakpoint capability validation
 * ============================================================ */

static inline bool
shoebill_debugger_breakpoint_supported(
    const ShoebillDebuggerBreakpoint *breakpoint,
    uint64_t capabilities
)
{
    if (!shoebill_debugger_breakpoint_valid(breakpoint)) {
        return false;
    }

    if (breakpoint->condition.length != 0 &&
        !shoebill_debugger_has_capability(
            capabilities,
            SHOEBILL_DEBUGGER_CAP_CONDITIONAL_BREAKPOINTS
        )) {
        return false;
    }

    if (breakpoint->hit_condition.length != 0 &&
        !shoebill_debugger_has_capability(
            capabilities,
            SHOEBILL_DEBUGGER_CAP_HIT_CONDITIONAL_BREAKPOINTS
        )) {
        return false;
    }

    switch (breakpoint->type) {
        case SHOEBILL_DEBUGGER_BREAKPOINT_FUNCTION:
            return shoebill_debugger_has_capability(
                capabilities,
                SHOEBILL_DEBUGGER_CAP_FUNCTION_BREAKPOINTS
            );

        case SHOEBILL_DEBUGGER_BREAKPOINT_DATA:
            return shoebill_debugger_has_capability(
                capabilities,
                SHOEBILL_DEBUGGER_CAP_DATA_BREAKPOINTS
            );

        case SHOEBILL_DEBUGGER_BREAKPOINT_INSTRUCTION:
            return shoebill_debugger_has_capability(
                capabilities,
                SHOEBILL_DEBUGGER_CAP_INSTRUCTION_BREAKPOINTS
            );

        case SHOEBILL_DEBUGGER_BREAKPOINT_LOGPOINT:
            return shoebill_debugger_has_capability(
                capabilities,
                SHOEBILL_DEBUGGER_CAP_LOGPOINTS
            );

        default:
            return true;
    }
}

/* ============================================================
 * Variable helpers
 * ============================================================ */

static inline bool
shoebill_debugger_variable_has_children(
    const ShoebillDebuggerVariable *variable
)
{
    return variable != NULL &&
           variable->variables_reference != 0;
}

static inline bool
shoebill_debugger_variable_can_edit(
    const ShoebillDebuggerVariable *variable,
    uint64_t capabilities
)
{
    return variable != NULL &&
           variable->editable &&
           !variable->read_only &&
           shoebill_debugger_has_capability(
               capabilities,
               SHOEBILL_DEBUGGER_CAP_SET_VARIABLE
           );
}

static inline uint64_t
shoebill_debugger_variable_child_count(
    const ShoebillDebuggerVariable *variable
)
{
    if (!variable) {
        return 0;
    }

    if (UINT64_MAX - variable->named_variables <
        variable->indexed_variables) {
        return UINT64_MAX;
    }

    return variable->named_variables +
           variable->indexed_variables;
}

/* ============================================================
 * Memory helpers
 * ============================================================ */

static inline bool
shoebill_debugger_memory_range_valid(
    uint64_t address,
    uint64_t length
)
{
    return length == 0 ||
           length - 1 <= UINT64_MAX - address;
}

static inline bool
shoebill_debugger_memory_contains(
    const ShoebillDebuggerMemoryRegion *region,
    uint64_t address
)
{
    if (!region || address < region->address) {
        return false;
    }

    return address - region->address < region->size;
}

static inline bool
shoebill_debugger_memory_readable(
    const ShoebillDebuggerMemoryRegion *region
)
{
    return region != NULL &&
           (region->permissions &
            SHOEBILL_DEBUGGER_MEMORY_READ) != 0;
}

static inline bool
shoebill_debugger_memory_writable(
    const ShoebillDebuggerMemoryRegion *region
)
{
    return region != NULL &&
           (region->permissions &
            SHOEBILL_DEBUGGER_MEMORY_WRITE) != 0;
}

static inline bool
shoebill_debugger_memory_executable(
    const ShoebillDebuggerMemoryRegion *region
)
{
    return region != NULL &&
           (region->permissions &
            SHOEBILL_DEBUGGER_MEMORY_EXECUTE) != 0;
}

/* ============================================================
 * Progress helpers
 * ============================================================ */

static inline double
shoebill_debugger_progress_percentage(
    const ShoebillDebuggerProgress *progress
)
{
    if (!progress || !progress->determinate) {
        return -1.0;
    }

    if (!(progress->percentage >= 0.0)) {
        return -1.0;
    }

    if (progress->percentage > 100.0) {
        return 100.0;
    }

    return progress->percentage;
}

/* ============================================================
 * API validation
 * ============================================================ */

static inline bool
shoebill_debugger_api_valid(
    const ShoebillDebuggerApi *api
)
{
    if (!api ||
        api->abi_version != SHOEBILL_DEBUGGER_ABI_VERSION) {
        return false;
    }

    return SHOEBILL_DEBUGGER_API_HAS(api, create) &&
           SHOEBILL_DEBUGGER_API_HAS(api, start) &&
           SHOEBILL_DEBUGGER_API_HAS(api, stop) &&
           SHOEBILL_DEBUGGER_API_HAS(api, destroy) &&
           SHOEBILL_DEBUGGER_API_HAS(api, information);
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_debugger_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_DEBUGGER_STATUS_OK:
            return "OK";

        case SHOEBILL_DEBUGGER_STATUS_ERROR:
            return "ERROR";

        case SHOEBILL_DEBUGGER_STATUS_INVALID:
            return "INVALID";

        case SHOEBILL_DEBUGGER_STATUS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_DEBUGGER_STATUS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_DEBUGGER_STATUS_BUSY:
            return "BUSY";

        case SHOEBILL_DEBUGGER_STATUS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_DEBUGGER_STATUS_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_DEBUGGER_STATUS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_DEBUGGER_STATUS_PROTOCOL_ERROR:
            return "PROTOCOL_ERROR";

        case SHOEBILL_DEBUGGER_STATUS_DISCONNECTED:
            return "DISCONNECTED";

        case SHOEBILL_DEBUGGER_STATUS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_DEBUGGER_STATUS_WOULD_BLOCK:
            return "WOULD_BLOCK";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Adapter names
 * ============================================================ */

static inline const char *
shoebill_debugger_adapter_name(int32_t adapter)
{
    switch (adapter) {
        case SHOEBILL_DEBUGGER_ADAPTER_LLDB:
            return "LLDB";

        case SHOEBILL_DEBUGGER_ADAPTER_GDB:
            return "GDB";

        case SHOEBILL_DEBUGGER_ADAPTER_CUSTOM:
            return "Custom";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * State names
 * ============================================================ */

static inline const char *
shoebill_debugger_state_name(int32_t state)
{
    switch (state) {
        case SHOEBILL_DEBUGGER_STATE_IDLE:
            return "idle";

        case SHOEBILL_DEBUGGER_STATE_STARTING:
            return "starting";

        case SHOEBILL_DEBUGGER_STATE_RUNNING:
            return "running";

        case SHOEBILL_DEBUGGER_STATE_STOPPING:
            return "stopping";

        case SHOEBILL_DEBUGGER_STATE_EXITED:
            return "exited";

        case SHOEBILL_DEBUGGER_STATE_FAILED:
            return "failed";

        default:
            return "unknown";
    }
}

static inline const char *
shoebill_debugger_target_state_name(int32_t state)
{
    switch (state) {
        case SHOEBILL_DEBUGGER_TARGET_CREATED:
            return "created";

        case SHOEBILL_DEBUGGER_TARGET_CONFIGURING:
            return "configuring";

        case SHOEBILL_DEBUGGER_TARGET_RUNNING:
            return "running";

        case SHOEBILL_DEBUGGER_TARGET_STOPPED:
            return "stopped";

        case SHOEBILL_DEBUGGER_TARGET_EXITED:
            return "exited";

        case SHOEBILL_DEBUGGER_TARGET_TERMINATED:
            return "terminated";

        case SHOEBILL_DEBUGGER_TARGET_DISCONNECTED:
            return "disconnected";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Stop reason names
 * ============================================================ */

static inline const char *
shoebill_debugger_stop_reason_name(uint32_t reason)
{
    switch (reason) {
        case SHOEBILL_DEBUGGER_STOP_STEP:
            return "step";

        case SHOEBILL_DEBUGGER_STOP_BREAKPOINT:
            return "breakpoint";

        case SHOEBILL_DEBUGGER_STOP_EXCEPTION:
            return "exception";

        case SHOEBILL_DEBUGGER_STOP_PAUSE:
            return "pause";

        case SHOEBILL_DEBUGGER_STOP_ENTRY:
            return "entry";

        case SHOEBILL_DEBUGGER_STOP_GOTO:
            return "goto";

        case SHOEBILL_DEBUGGER_STOP_FUNCTION_BREAKPOINT:
            return "function breakpoint";

        case SHOEBILL_DEBUGGER_STOP_DATA_BREAKPOINT:
            return "data breakpoint";

        case SHOEBILL_DEBUGGER_STOP_INSTRUCTION_BREAKPOINT:
            return "instruction breakpoint";

        case SHOEBILL_DEBUGGER_STOP_SIGNAL:
            return "signal";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Event names
 * ============================================================ */

static inline const char *
shoebill_debugger_event_name(uint32_t type)
{
    switch (type) {
        case SHOEBILL_DEBUGGER_EVENT_INITIALIZED:
            return "initialized";

        case SHOEBILL_DEBUGGER_EVENT_STOPPED:
            return "stopped";

        case SHOEBILL_DEBUGGER_EVENT_CONTINUED:
            return "continued";

        case SHOEBILL_DEBUGGER_EVENT_EXITED:
            return "exited";

        case SHOEBILL_DEBUGGER_EVENT_TERMINATED:
            return "terminated";

        case SHOEBILL_DEBUGGER_EVENT_THREAD:
            return "thread";

        case SHOEBILL_DEBUGGER_EVENT_OUTPUT:
            return "output";

        case SHOEBILL_DEBUGGER_EVENT_BREAKPOINT:
            return "breakpoint";

        case SHOEBILL_DEBUGGER_EVENT_MODULE:
            return "module";

        case SHOEBILL_DEBUGGER_EVENT_LOADED_SOURCE:
            return "loadedSource";

        case SHOEBILL_DEBUGGER_EVENT_PROCESS:
            return "process";

        case SHOEBILL_DEBUGGER_EVENT_CAPABILITIES:
            return "capabilities";

        case SHOEBILL_DEBUGGER_EVENT_PROGRESS_START:
            return "progressStart";

        case SHOEBILL_DEBUGGER_EVENT_PROGRESS_UPDATE:
            return "progressUpdate";

        case SHOEBILL_DEBUGGER_EVENT_PROGRESS_END:
            return "progressEnd";

        case SHOEBILL_DEBUGGER_EVENT_INVALIDATED:
            return "invalidated";

        case SHOEBILL_DEBUGGER_EVENT_MEMORY:
            return "memory";

        case SHOEBILL_DEBUGGER_EVENT_DISCONNECTED:
            return "disconnected";

        case SHOEBILL_DEBUGGER_EVENT_ERROR:
            return "error";

        case SHOEBILL_DEBUGGER_EVENT_REVERSE_REQUEST:
            return "reverseRequest";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Evaluation context names
 * ============================================================ */

static inline const char *
shoebill_debugger_evaluation_context_name(
    uint32_t context
)
{
    switch (context) {
        case SHOEBILL_DEBUGGER_EVALUATE_WATCH:
            return "watch";

        case SHOEBILL_DEBUGGER_EVALUATE_REPL:
            return "repl";

        case SHOEBILL_DEBUGGER_EVALUATE_HOVER:
            return "hover";

        case SHOEBILL_DEBUGGER_EVALUATE_CLIPBOARD:
            return "clipboard";

        case SHOEBILL_DEBUGGER_EVALUATE_VARIABLES:
            return "variables";

        default:
            return "watch";
    }
}

/* ============================================================
 * Stepping granularity names
 * ============================================================ */

static inline const char *
shoebill_debugger_granularity_name(
    uint32_t granularity
)
{
    switch (granularity) {
        case SHOEBILL_DEBUGGER_GRANULARITY_STATEMENT:
            return "statement";

        case SHOEBILL_DEBUGGER_GRANULARITY_LINE:
            return "line";

        case SHOEBILL_DEBUGGER_GRANULARITY_INSTRUCTION:
            return "instruction";

        default:
            return "statement";
    }
}

/* ============================================================
 * Register group names
 * ============================================================ */

static inline const char *
shoebill_debugger_register_group_name(uint32_t group)
{
    switch (group) {
        case SHOEBILL_DEBUGGER_REGISTER_GENERAL:
            return "General purpose";

        case SHOEBILL_DEBUGGER_REGISTER_FLOAT:
            return "Floating point";

        case SHOEBILL_DEBUGGER_REGISTER_VECTOR:
            return "Vector";

        case SHOEBILL_DEBUGGER_REGISTER_CONTROL:
            return "Control";

        case SHOEBILL_DEBUGGER_REGISTER_STATUS:
            return "Status";

        case SHOEBILL_DEBUGGER_REGISTER_DEBUG:
            return "Debug";

        case SHOEBILL_DEBUGGER_REGISTER_SEGMENT:
            return "Segment";

        case SHOEBILL_DEBUGGER_REGISTER_SYSTEM:
            return "System";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Header self-tests
 * ============================================================ */

static inline uint32_t
shoebill_debugger_header_self_test(void)
{
    uint32_t failures = 0;

#define SB_DEBUG_TEST(condition) \
    do {                         \
        if (!(condition)) {      \
            ++failures;          \
        }                        \
    } while (0)

    SB_DEBUG_TEST(
        shoebill_debugger_status_ok(0)
    );

    SB_DEBUG_TEST(
        shoebill_debugger_status_failed(-1)
    );

    SB_DEBUG_TEST(
        shoebill_debugger_status_retryable(
            SHOEBILL_DEBUGGER_STATUS_WOULD_BLOCK
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_state_valid(
            SHOEBILL_DEBUGGER_STATE_RUNNING
        )
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_state_valid(99)
    );

    SB_DEBUG_TEST(
        shoebill_debugger_state_active(
            SHOEBILL_DEBUGGER_STATE_STARTING
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_state_terminal(
            SHOEBILL_DEBUGGER_STATE_EXITED
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_target_can_inspect(
            SHOEBILL_DEBUGGER_TARGET_STOPPED
        )
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_target_can_inspect(
            SHOEBILL_DEBUGGER_TARGET_RUNNING
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_target_can_pause(
            SHOEBILL_DEBUGGER_TARGET_RUNNING
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_can_read_memory(
            SHOEBILL_DEBUGGER_CAP_READ_MEMORY
        )
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_can_write_memory(
            SHOEBILL_DEBUGGER_CAP_READ_MEMORY
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_can_disassemble(
            SHOEBILL_DEBUGGER_CAP_DISASSEMBLE
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_memory_range_valid(
            UINT64_MAX,
            1
        )
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_memory_range_valid(
            UINT64_MAX,
            2
        )
    );

    ShoebillDebuggerLaunchOptions options;

    shoebill_debugger_launch_options_init(&options);

    SB_DEBUG_TEST(
        options.adapter ==
            SHOEBILL_DEBUGGER_ADAPTER_LLDB
    );

    SB_DEBUG_TEST(
        options.transport ==
            SHOEBILL_DEBUGGER_TRANSPORT_STDIO
    );

    SB_DEBUG_TEST(
        options.timeout_ms ==
            SHOEBILL_DEBUGGER_DEFAULT_TIMEOUT_MS
    );

    SB_DEBUG_TEST(
        shoebill_debugger_launch_options_validate(
            &options
        ) == SHOEBILL_DEBUGGER_STATUS_INVALID
    );

    shoebill_debugger_launch_options_attach(
        &options,
        1234
    );

    SB_DEBUG_TEST(
        shoebill_debugger_launch_options_validate(
            &options
        ) == SHOEBILL_DEBUGGER_STATUS_OK
    );

    options.process_id = -1;

    SB_DEBUG_TEST(
        shoebill_debugger_launch_options_validate(
            &options
        ) == SHOEBILL_DEBUGGER_STATUS_INVALID
    );

    ShoebillDebuggerBreakpoint breakpoint;

    shoebill_debugger_breakpoint_init(&breakpoint);

    SB_DEBUG_TEST(
        breakpoint.enabled == 1
    );

    SB_DEBUG_TEST(
        breakpoint.adapter_identifier == -1
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_breakpoint_valid(
            &breakpoint
        )
    );

    ShoebillDebuggerVariable variable;

    memset(&variable, 0, sizeof(variable));

    variable.variables_reference = 42;
    variable.named_variables = 5;
    variable.indexed_variables = 10;

    SB_DEBUG_TEST(
        shoebill_debugger_variable_has_children(
            &variable
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_variable_child_count(
            &variable
        ) == 15
    );

    variable.named_variables = UINT64_MAX;

    SB_DEBUG_TEST(
        shoebill_debugger_variable_child_count(
            &variable
        ) == UINT64_MAX
    );

    ShoebillDebuggerMemoryRegion region;

    memset(&region, 0, sizeof(region));

    region.address = 4096;
    region.size = 4096;

    region.permissions =
        SHOEBILL_DEBUGGER_MEMORY_READ |
        SHOEBILL_DEBUGGER_MEMORY_WRITE;

    SB_DEBUG_TEST(
        shoebill_debugger_memory_contains(
            &region,
            4096
        )
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_memory_contains(
            &region,
            8192
        )
    );

    SB_DEBUG_TEST(
        shoebill_debugger_memory_readable(&region)
    );

    SB_DEBUG_TEST(
        shoebill_debugger_memory_writable(&region)
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_memory_executable(&region)
    );

    ShoebillDebuggerProgress progress;

    memset(&progress, 0, sizeof(progress));

    progress.determinate = 1;
    progress.percentage = 50.0;

    SB_DEBUG_TEST(
        shoebill_debugger_progress_percentage(
            &progress
        ) == 50.0
    );

    progress.percentage = 120.0;

    SB_DEBUG_TEST(
        shoebill_debugger_progress_percentage(
            &progress
        ) == 100.0
    );

    progress.determinate = 0;

    SB_DEBUG_TEST(
        shoebill_debugger_progress_percentage(
            &progress
        ) == -1.0
    );

    SB_DEBUG_TEST(
        strcmp(
            shoebill_debugger_adapter_name(
                SHOEBILL_DEBUGGER_ADAPTER_LLDB
            ),
            "LLDB"
        ) == 0
    );

    SB_DEBUG_TEST(
        strcmp(
            shoebill_debugger_event_name(
                SHOEBILL_DEBUGGER_EVENT_STOPPED
            ),
            "stopped"
        ) == 0
    );

    SB_DEBUG_TEST(
        strcmp(
            shoebill_debugger_stop_reason_name(
                SHOEBILL_DEBUGGER_STOP_BREAKPOINT
            ),
            "breakpoint"
        ) == 0
    );

    SB_DEBUG_TEST(
        !shoebill_debugger_api_valid(NULL)
    );

#undef SB_DEBUG_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillDebuggerStatus) == 4,
    "Invalid debugger status ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillDebuggerState) == 4,
    "Invalid debugger state ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillDebuggerSessionId) == 8,
    "Invalid debugger session identifier ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillDebuggerAddress) == 8,
    "Invalid debugger address ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillDebuggerCapabilities) == 8,
    "Invalid debugger capability ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillDebuggerLaunchOptions, struct_size) == 0,
    "Invalid debugger launch options ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillDebuggerBreakpoint, abi_version) == 4,
    "Invalid debugger breakpoint ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillDebuggerEvent, abi_version) == 4,
    "Invalid debugger event ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillDebuggerApi, abi_version) == 4,
    "Invalid debugger API ABI"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_DEBUGGER_H */
