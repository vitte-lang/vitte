// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native public interface
 *
 * File: native/include/shoebill.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_H
#define SHOEBILL_H

/* ============================================================
 * Standard library
 * ============================================================ */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <string.h>

/* ============================================================
 * Shoebill native interfaces
 * ============================================================ */

#include "shoebill_types.h"
#include "shoebill_abi.h"
#include "shoebill_platform.h"
#include "shoebill_graphics.h"
#include "shoebill_compiler.h"
#include "shoebill_debugger.h"
#include "shoebill_terminal.h"

/* ============================================================
 * C++ compatibility
 * ============================================================ */

#if defined(__cplusplus)
extern "C" {
#endif

/* ============================================================
 * Product information
 * ============================================================ */

#define SHOEBILL_PRODUCT_NAME          "Shoebill IDE"
#define SHOEBILL_PRODUCT_SHORT_NAME    "Shoebill"
#define SHOEBILL_PRODUCT_IDENTIFIER    "org.vitte.shoebill"
#define SHOEBILL_PRODUCT_VENDOR        "Vitte Foundation"
#define SHOEBILL_PRODUCT_LANGUAGE      "Vitte"

#define SHOEBILL_PRODUCT_DESCRIPTION \
    "Native integrated development environment for Vitte"

#define SHOEBILL_PRODUCT_EXECUTABLE     "shoebill"
#define SHOEBILL_PRODUCT_LAUNCHER       "shoebill-launcher"
#define SHOEBILL_PRODUCT_COMPILER       "vitte"

#define SHOEBILL_PRODUCT_VERSION_MAJOR 1
#define SHOEBILL_PRODUCT_VERSION_MINOR 0
#define SHOEBILL_PRODUCT_VERSION_PATCH 0

#define SHOEBILL_PRODUCT_VERSION        "1.0.0"
#define SHOEBILL_PRODUCT_RELEASE        "1.0_12.2026"
#define SHOEBILL_PUBLIC_ABI_VERSION     UINT32_C(1)

/* ============================================================
 * Build configuration
 * ============================================================ */

#if defined(NDEBUG)
    #define SHOEBILL_PUBLIC_DEBUG_BUILD 0
    #define SHOEBILL_PUBLIC_RELEASE_BUILD 1
#else
    #define SHOEBILL_PUBLIC_DEBUG_BUILD 1
    #define SHOEBILL_PUBLIC_RELEASE_BUILD 0
#endif

#if defined(_WIN32)
    #define SHOEBILL_PUBLIC_WINDOWS 1
#else
    #define SHOEBILL_PUBLIC_WINDOWS 0
#endif

#if defined(__APPLE__) && defined(__MACH__)
    #define SHOEBILL_PUBLIC_DARWIN 1
#else
    #define SHOEBILL_PUBLIC_DARWIN 0
#endif

#if defined(__linux__)
    #define SHOEBILL_PUBLIC_LINUX 1
#else
    #define SHOEBILL_PUBLIC_LINUX 0
#endif

#if defined(__FreeBSD__)
    #define SHOEBILL_PUBLIC_FREEBSD 1
#else
    #define SHOEBILL_PUBLIC_FREEBSD 0
#endif

#if defined(__OpenBSD__)
    #define SHOEBILL_PUBLIC_OPENBSD 1
#else
    #define SHOEBILL_PUBLIC_OPENBSD 0
#endif

#if defined(__NetBSD__)
    #define SHOEBILL_PUBLIC_NETBSD 1
#else
    #define SHOEBILL_PUBLIC_NETBSD 0
#endif

#if defined(__sun)
    #define SHOEBILL_PUBLIC_SOLARIS 1
#else
    #define SHOEBILL_PUBLIC_SOLARIS 0
#endif

#if defined(__unix__) || \
    defined(__APPLE__) || \
    defined(__MACH__)

    #define SHOEBILL_PUBLIC_POSIX 1

#else

    #define SHOEBILL_PUBLIC_POSIX 0

#endif

/* ============================================================
 * Compiler identification
 * ============================================================ */

#if defined(__clang__)

    #define SHOEBILL_PUBLIC_COMPILER_NAME "Clang"
    #define SHOEBILL_PUBLIC_COMPILER_MAJOR __clang_major__
    #define SHOEBILL_PUBLIC_COMPILER_MINOR __clang_minor__
    #define SHOEBILL_PUBLIC_COMPILER_PATCH __clang_patchlevel__

#elif defined(__GNUC__)

    #define SHOEBILL_PUBLIC_COMPILER_NAME "GCC"
    #define SHOEBILL_PUBLIC_COMPILER_MAJOR __GNUC__
    #define SHOEBILL_PUBLIC_COMPILER_MINOR __GNUC_MINOR__
    #define SHOEBILL_PUBLIC_COMPILER_PATCH __GNUC_PATCHLEVEL__

#elif defined(_MSC_VER)

    #define SHOEBILL_PUBLIC_COMPILER_NAME "MSVC"
    #define SHOEBILL_PUBLIC_COMPILER_MAJOR (_MSC_VER / 100)
    #define SHOEBILL_PUBLIC_COMPILER_MINOR (_MSC_VER % 100)
    #define SHOEBILL_PUBLIC_COMPILER_PATCH 0

#else

    #define SHOEBILL_PUBLIC_COMPILER_NAME "Unknown"
    #define SHOEBILL_PUBLIC_COMPILER_MAJOR 0
    #define SHOEBILL_PUBLIC_COMPILER_MINOR 0
    #define SHOEBILL_PUBLIC_COMPILER_PATCH 0

#endif

/* ============================================================
 * Feature configuration
 *
 * Features must be enabled explicitly by the build system.
 * Header availability does not imply implementation availability.
 * ============================================================ */

#ifndef SHOEBILL_ENABLE_GRAPHICS
#define SHOEBILL_ENABLE_GRAPHICS 0
#endif

#ifndef SHOEBILL_ENABLE_SDL3
#define SHOEBILL_ENABLE_SDL3 0
#endif

#ifndef SHOEBILL_ENABLE_SDL3_TTF
#define SHOEBILL_ENABLE_SDL3_TTF 0
#endif

#ifndef SHOEBILL_ENABLE_COMPILER
#define SHOEBILL_ENABLE_COMPILER 0
#endif

#ifndef SHOEBILL_ENABLE_LLVM
#define SHOEBILL_ENABLE_LLVM 0
#endif

#ifndef SHOEBILL_ENABLE_TERMINAL
#define SHOEBILL_ENABLE_TERMINAL 0
#endif

#ifndef SHOEBILL_ENABLE_DEBUGGER
#define SHOEBILL_ENABLE_DEBUGGER 0
#endif

#ifndef SHOEBILL_ENABLE_DAP
#define SHOEBILL_ENABLE_DAP 0
#endif

#ifndef SHOEBILL_ENABLE_LSP
#define SHOEBILL_ENABLE_LSP 0
#endif

#ifndef SHOEBILL_ENABLE_GIT
#define SHOEBILL_ENABLE_GIT 0
#endif

#ifndef SHOEBILL_ENABLE_EXTENSIONS
#define SHOEBILL_ENABLE_EXTENSIONS 0
#endif

#ifndef SHOEBILL_ENABLE_FILESYSTEM
#define SHOEBILL_ENABLE_FILESYSTEM 0
#endif

#ifndef SHOEBILL_ENABLE_WATCHER
#define SHOEBILL_ENABLE_WATCHER 0
#endif

#ifndef SHOEBILL_ENABLE_CLIPBOARD
#define SHOEBILL_ENABLE_CLIPBOARD 0
#endif

#ifndef SHOEBILL_ENABLE_DIALOGS
#define SHOEBILL_ENABLE_DIALOGS 0
#endif

#ifndef SHOEBILL_ENABLE_NETWORK
#define SHOEBILL_ENABLE_NETWORK 0
#endif

#ifndef SHOEBILL_ENABLE_THREADS
#define SHOEBILL_ENABLE_THREADS 0
#endif

#ifndef SHOEBILL_ENABLE_ACCESSIBILITY
#define SHOEBILL_ENABLE_ACCESSIBILITY 0
#endif

#ifndef SHOEBILL_ENABLE_LOCALIZATION
#define SHOEBILL_ENABLE_LOCALIZATION 0
#endif

#ifndef SHOEBILL_ENABLE_SESSION
#define SHOEBILL_ENABLE_SESSION 0
#endif

#ifndef SHOEBILL_ENABLE_RECOVERY
#define SHOEBILL_ENABLE_RECOVERY 0
#endif

#ifndef SHOEBILL_ENABLE_BENCHMARKS
#define SHOEBILL_ENABLE_BENCHMARKS 0
#endif

#ifndef SHOEBILL_ENABLE_TESTS
#define SHOEBILL_ENABLE_TESTS 0
#endif

#ifndef SHOEBILL_ENABLE_PROFILING
#define SHOEBILL_ENABLE_PROFILING 0
#endif

#ifndef SHOEBILL_ENABLE_HEADLESS
#define SHOEBILL_ENABLE_HEADLESS 0
#endif

/* ============================================================
 * Feature dependencies
 * ============================================================ */

#if SHOEBILL_ENABLE_SDL3_TTF && !SHOEBILL_ENABLE_SDL3
#error "SDL3_ttf requires SDL3"
#endif

#if SHOEBILL_ENABLE_SDL3 && !SHOEBILL_ENABLE_GRAPHICS
#error "SDL3 requires the graphics subsystem"
#endif

#if SHOEBILL_ENABLE_DAP && !SHOEBILL_ENABLE_DEBUGGER
#error "DAP requires the debugger subsystem"
#endif

#if SHOEBILL_ENABLE_LLVM && !SHOEBILL_ENABLE_COMPILER
#error "LLVM integration requires the compiler subsystem"
#endif

/* ============================================================
 * Feature capability masks
 * ============================================================ */

#define SHOEBILL_FEATURE_GRAPHICS       (UINT64_C(1) << 0)
#define SHOEBILL_FEATURE_SDL3           (UINT64_C(1) << 1)
#define SHOEBILL_FEATURE_SDL3_TTF       (UINT64_C(1) << 2)
#define SHOEBILL_FEATURE_COMPILER       (UINT64_C(1) << 3)
#define SHOEBILL_FEATURE_LLVM            (UINT64_C(1) << 4)
#define SHOEBILL_FEATURE_TERMINAL       (UINT64_C(1) << 5)
#define SHOEBILL_FEATURE_DEBUGGER       (UINT64_C(1) << 6)
#define SHOEBILL_FEATURE_DAP            (UINT64_C(1) << 7)
#define SHOEBILL_FEATURE_LSP            (UINT64_C(1) << 8)
#define SHOEBILL_FEATURE_GIT            (UINT64_C(1) << 9)
#define SHOEBILL_FEATURE_EXTENSIONS     (UINT64_C(1) << 10)
#define SHOEBILL_FEATURE_FILESYSTEM     (UINT64_C(1) << 11)
#define SHOEBILL_FEATURE_WATCHER        (UINT64_C(1) << 12)
#define SHOEBILL_FEATURE_CLIPBOARD      (UINT64_C(1) << 13)
#define SHOEBILL_FEATURE_DIALOGS        (UINT64_C(1) << 14)
#define SHOEBILL_FEATURE_NETWORK        (UINT64_C(1) << 15)
#define SHOEBILL_FEATURE_THREADS        (UINT64_C(1) << 16)
#define SHOEBILL_FEATURE_ACCESSIBILITY  (UINT64_C(1) << 17)
#define SHOEBILL_FEATURE_LOCALIZATION   (UINT64_C(1) << 18)
#define SHOEBILL_FEATURE_SESSION        (UINT64_C(1) << 19)
#define SHOEBILL_FEATURE_RECOVERY       (UINT64_C(1) << 20)
#define SHOEBILL_FEATURE_BENCHMARKS     (UINT64_C(1) << 21)
#define SHOEBILL_FEATURE_TESTS          (UINT64_C(1) << 22)
#define SHOEBILL_FEATURE_PROFILING      (UINT64_C(1) << 23)
#define SHOEBILL_FEATURE_HEADLESS       (UINT64_C(1) << 24)

#define SHOEBILL_FEATURE_NONE UINT64_C(0)

#define SHOEBILL_FEATURE_ALL \
    ((UINT64_C(1) << 25) - UINT64_C(1))

#define SHOEBILL_FEATURE_COUNT 25

/* ============================================================
 * Application configuration defaults
 * ============================================================ */

#define SHOEBILL_DEFAULT_WINDOW_WIDTH  1280
#define SHOEBILL_DEFAULT_WINDOW_HEIGHT 800

#define SHOEBILL_MIN_WINDOW_WIDTH      640
#define SHOEBILL_MIN_WINDOW_HEIGHT     400

#define SHOEBILL_DEFAULT_FONT_SIZE     14
#define SHOEBILL_MIN_FONT_SIZE         6
#define SHOEBILL_MAX_FONT_SIZE         96

#define SHOEBILL_DEFAULT_TAB_WIDTH     4
#define SHOEBILL_MIN_TAB_WIDTH         1
#define SHOEBILL_MAX_TAB_WIDTH         16

#define SHOEBILL_DEFAULT_FRAME_RATE    60
#define SHOEBILL_DEFAULT_THEME         "shoebill-dark"
#define SHOEBILL_DEFAULT_LOCALE        "en"

#define SHOEBILL_DEFAULT_AUTOSAVE_MS   UINT64_C(30000)
#define SHOEBILL_DEFAULT_WATCHER_MS    UINT64_C(250)
#define SHOEBILL_DEFAULT_TIMEOUT_MS    UINT64_C(120000)

#define SHOEBILL_DEFAULT_SCROLLBACK    UINT64_C(10000)
#define SHOEBILL_DEFAULT_UNDO_LIMIT    UINT64_C(10000)
#define SHOEBILL_DEFAULT_RECENT_FILES  UINT64_C(100)

#define SHOEBILL_DEFAULT_DOCUMENT_LIMIT UINT64_C(1024)
#define SHOEBILL_DEFAULT_TERMINAL_LIMIT UINT64_C(64)

#define SHOEBILL_DEFAULT_FILE_LIMIT \
    (UINT64_C(512) * SHOEBILL_MIB)

/* ============================================================
 * Resource names
 * ============================================================ */

#define SHOEBILL_RESOURCE_ICONS         "icons"
#define SHOEBILL_RESOURCE_FONTS         "fonts"
#define SHOEBILL_RESOURCE_THEMES        "themes"
#define SHOEBILL_RESOURCE_KEYMAPS       "keymaps"
#define SHOEBILL_RESOURCE_SNIPPETS      "snippets"
#define SHOEBILL_RESOURCE_LANGUAGES     "languages"
#define SHOEBILL_RESOURCE_LOCALIZATION  "localization"
#define SHOEBILL_RESOURCE_TEMPLATES     "templates"

#define SHOEBILL_SETTINGS_FILENAME      "settings.json"
#define SHOEBILL_SESSION_FILENAME       "session.json"
#define SHOEBILL_KEYMAP_FILENAME        "keymap.json"
#define SHOEBILL_RECENT_FILENAME        "recent.json"
#define SHOEBILL_PROJECT_FILENAME       "shoebill.json"
#define SHOEBILL_WORKSPACE_FILENAME     "workspace.json"

/* ============================================================
 * Environment variables
 * ============================================================ */

#define SHOEBILL_ENV_HOME           "SHOEBILL_HOME"
#define SHOEBILL_ENV_BINARY         "SHOEBILL_BINARY"
#define SHOEBILL_ENV_RESOURCES      "SHOEBILL_RESOURCES"
#define SHOEBILL_ENV_CONFIG         "SHOEBILL_CONFIG"
#define SHOEBILL_ENV_CACHE          "SHOEBILL_CACHE"
#define SHOEBILL_ENV_DATA           "SHOEBILL_DATA"
#define SHOEBILL_ENV_LOGS           "SHOEBILL_LOGS"
#define SHOEBILL_ENV_EXTENSIONS     "SHOEBILL_EXTENSIONS"
#define SHOEBILL_ENV_TEMP           "SHOEBILL_TEMP"

#define SHOEBILL_ENV_COMPILER       "SHOEBILL_COMPILER"
#define SHOEBILL_ENV_DEBUGGER       "SHOEBILL_DEBUGGER"
#define SHOEBILL_ENV_LLVM_CONFIG     "SHOEBILL_LLVM_CONFIG"
#define SHOEBILL_ENV_GIT            "SHOEBILL_GIT"

#define SHOEBILL_ENV_PORTABLE       "SHOEBILL_PORTABLE"
#define SHOEBILL_ENV_SAFE_MODE      "SHOEBILL_SAFE_MODE"
#define SHOEBILL_ENV_HEADLESS       "SHOEBILL_HEADLESS"

#define SHOEBILL_ENV_DISABLE_GPU \
    "SHOEBILL_DISABLE_GPU"

#define SHOEBILL_ENV_DISABLE_EXTENSIONS \
    "SHOEBILL_DISABLE_EXTENSIONS"

#define SHOEBILL_ENV_DISABLE_SESSION_RESTORE \
    "SHOEBILL_DISABLE_SESSION_RESTORE"

/* ============================================================
 * Application flags
 * ============================================================ */

#define SHOEBILL_APP_SAFE_MODE          (UINT64_C(1) << 0)
#define SHOEBILL_APP_HEADLESS           (UINT64_C(1) << 1)
#define SHOEBILL_APP_PORTABLE           (UINT64_C(1) << 2)
#define SHOEBILL_APP_VERBOSE            (UINT64_C(1) << 3)
#define SHOEBILL_APP_DEBUG              (UINT64_C(1) << 4)
#define SHOEBILL_APP_DISABLE_GPU        (UINT64_C(1) << 5)
#define SHOEBILL_APP_DISABLE_EXTENSIONS (UINT64_C(1) << 6)
#define SHOEBILL_APP_DISABLE_SESSION    (UINT64_C(1) << 7)
#define SHOEBILL_APP_DISABLE_AUTOSAVE   (UINT64_C(1) << 8)
#define SHOEBILL_APP_READ_ONLY          (UINT64_C(1) << 9)
#define SHOEBILL_APP_NEW_WINDOW         (UINT64_C(1) << 10)
#define SHOEBILL_APP_WAIT               (UINT64_C(1) << 11)
#define SHOEBILL_APP_PROFILE            (UINT64_C(1) << 12)

#define SHOEBILL_APP_FLAGS_ALL \
    ((UINT64_C(1) << 13) - UINT64_C(1))

/* ============================================================
 * Application exit codes
 * ============================================================ */

enum {
    SHOEBILL_EXIT_SUCCESS = 0,
    SHOEBILL_EXIT_FAILURE = 1,
    SHOEBILL_EXIT_INVALID_ARGUMENT = 2,
    SHOEBILL_EXIT_INITIALIZATION = 3,
    SHOEBILL_EXIT_CONFIGURATION = 4,
    SHOEBILL_EXIT_GRAPHICS = 5,
    SHOEBILL_EXIT_COMPILER = 6,
    SHOEBILL_EXIT_TERMINAL = 7,
    SHOEBILL_EXIT_DEBUGGER = 8,
    SHOEBILL_EXIT_ABI_MISMATCH = 9,
    SHOEBILL_EXIT_OUT_OF_MEMORY = 10,
    SHOEBILL_EXIT_UNSUPPORTED = 11,
    SHOEBILL_EXIT_TEST_FAILURE = 12
};

/* ============================================================
 * Renderer preferences
 * ============================================================ */

enum {
    SHOEBILL_RENDERER_AUTO = 0,
    SHOEBILL_RENDERER_SOFTWARE = 1,
    SHOEBILL_RENDERER_OPENGL = 2,
    SHOEBILL_RENDERER_VULKAN = 3,
    SHOEBILL_RENDERER_METAL = 4,
    SHOEBILL_RENDERER_DIRECT3D = 5,
    SHOEBILL_RENDERER_HEADLESS = 6
};

/* ============================================================
 * Application startup modes
 * ============================================================ */

enum {
    SHOEBILL_STARTUP_NORMAL = 0,
    SHOEBILL_STARTUP_EMPTY = 1,
    SHOEBILL_STARTUP_RESTORE = 2,
    SHOEBILL_STARTUP_PROJECT = 3,
    SHOEBILL_STARTUP_FILE = 4,
    SHOEBILL_STARTUP_RECOVERY = 5,
    SHOEBILL_STARTUP_HEADLESS = 6
};

/* ============================================================
 * Product information structure
 * ============================================================ */

typedef struct ShoebillProductInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillVersion version;

    const char *name;
    const char *short_name;
    const char *identifier;
    const char *vendor;
    const char *description;
    const char *release;
    const char *language;

} ShoebillProductInformation;

/* ============================================================
 * Build information
 * ============================================================ */

typedef struct ShoebillBuildInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillVersion version;

    uint32_t compiler_major;
    uint32_t compiler_minor;
    uint32_t compiler_patch;

    int32_t operating_system;
    int32_t architecture;
    int32_t endianness;
    int32_t build_type;

    uint32_t pointer_bits;

    uint64_t features;

    const char *compiler_name;
    const char *system_name;
    const char *architecture_name;
    const char *release;

    uint8_t debug_build;
    uint8_t release_build;

    uint8_t reserved[6];

} ShoebillBuildInformation;

/* ============================================================
 * Application configuration
 *
 * All string views are borrowed.
 * ============================================================ */

typedef struct ShoebillApplicationConfiguration {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t flags;

    uint64_t requested_features;
    uint64_t required_features;

    int32_t startup_mode;
    int32_t renderer;

    int32_t window_width;
    int32_t window_height;

    int32_t minimum_width;
    int32_t minimum_height;

    uint32_t frame_rate;
    uint32_t font_size;
    uint32_t tab_width;

    uint32_t reserved0;

    uint64_t autosave_interval_ms;
    uint64_t watcher_interval_ms;
    uint64_t operation_timeout_ms;

    uint64_t scrollback_limit;
    uint64_t undo_limit;
    uint64_t recent_file_limit;
    uint64_t document_limit;
    uint64_t terminal_limit;
    uint64_t file_size_limit;

    ShoebillStringView title;
    ShoebillStringView theme;
    ShoebillStringView locale;

    ShoebillStringView working_directory;
    ShoebillStringView project_path;
    ShoebillStringView initial_file;

    ShoebillStringView compiler_path;
    ShoebillStringView debugger_path;
    ShoebillStringView resource_path;

    ShoebillStringView configuration_path;
    ShoebillStringView cache_path;
    ShoebillStringView data_path;
    ShoebillStringView log_path;
    ShoebillStringView extension_path;

    uint8_t vertical_sync;
    uint8_t high_dpi;
    uint8_t resizable;
    uint8_t maximized;

    uint8_t restore_session;
    uint8_t autosave;
    uint8_t recovery;
    uint8_t reserved1;

} ShoebillApplicationConfiguration;

/* ============================================================
 * Feature descriptors
 * ============================================================ */

typedef struct ShoebillFeatureInformation {
    uint64_t feature;

    const char *name;
    const char *description;

    uint8_t compiled;

    uint8_t reserved[7];

} ShoebillFeatureInformation;

/* ============================================================
 * Public ABI information
 * ============================================================ */

typedef struct ShoebillPublicAbiInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t types_abi_version;

    uint32_t pointer_bits;
    uint32_t size_t_bits;

    int32_t endianness;

    uint32_t bool_size;
    uint32_t string_view_size;
    uint32_t byte_view_size;
    uint32_t event_size;
    uint32_t event_payload_size;

    uint32_t document_information_size;
    uint32_t diagnostic_size;
    uint32_t symbol_size;

    uint32_t application_configuration_size;
    uint32_t build_information_size;

    uint32_t string_data_offset;
    uint32_t string_length_offset;

    uint32_t event_type_offset;
    uint32_t event_payload_offset;

    uint64_t features;

} ShoebillPublicAbiInformation;

/* ============================================================
 * Validation report
 * ============================================================ */

typedef struct ShoebillValidationReport {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t checks;
    uint32_t failures;
    uint32_t warnings;

    int32_t status;

    uint64_t requested_features;
    uint64_t available_features;
    uint64_t missing_features;

    char message[512];

} ShoebillValidationReport;

/* ============================================================
 * Version helpers
 * ============================================================ */

static inline ShoebillVersion
shoebill_public_version(void)
{
    return shoebill_types_version(
        SHOEBILL_PRODUCT_VERSION_MAJOR,
        SHOEBILL_PRODUCT_VERSION_MINOR,
        SHOEBILL_PRODUCT_VERSION_PATCH,
        0
    );
}

static inline const char *
shoebill_public_version_string(void)
{
    return SHOEBILL_PRODUCT_VERSION;
}

static inline const char *
shoebill_public_release_string(void)
{
    return SHOEBILL_PRODUCT_RELEASE;
}

static inline uint32_t
shoebill_public_abi_version(void)
{
    return SHOEBILL_PUBLIC_ABI_VERSION;
}

static inline bool
shoebill_public_version_at_least(
    uint32_t major,
    uint32_t minor,
    uint32_t patch
)
{
    ShoebillVersion required =
        shoebill_types_version(
            major,
            minor,
            patch,
            0
        );

    return shoebill_types_version_compare(
        shoebill_public_version(),
        required
    ) >= 0;
}

/* ============================================================
 * Compile-time feature detection
 * ============================================================ */

static inline uint64_t
shoebill_public_compiled_features(void)
{
    uint64_t features = 0;

#if SHOEBILL_ENABLE_GRAPHICS
    features |= SHOEBILL_FEATURE_GRAPHICS;
#endif

#if SHOEBILL_ENABLE_SDL3
    features |= SHOEBILL_FEATURE_SDL3;
#endif

#if SHOEBILL_ENABLE_SDL3_TTF
    features |= SHOEBILL_FEATURE_SDL3_TTF;
#endif

#if SHOEBILL_ENABLE_COMPILER
    features |= SHOEBILL_FEATURE_COMPILER;
#endif

#if SHOEBILL_ENABLE_LLVM
    features |= SHOEBILL_FEATURE_LLVM;
#endif

#if SHOEBILL_ENABLE_TERMINAL
    features |= SHOEBILL_FEATURE_TERMINAL;
#endif

#if SHOEBILL_ENABLE_DEBUGGER
    features |= SHOEBILL_FEATURE_DEBUGGER;
#endif

#if SHOEBILL_ENABLE_DAP
    features |= SHOEBILL_FEATURE_DAP;
#endif

#if SHOEBILL_ENABLE_LSP
    features |= SHOEBILL_FEATURE_LSP;
#endif

#if SHOEBILL_ENABLE_GIT
    features |= SHOEBILL_FEATURE_GIT;
#endif

#if SHOEBILL_ENABLE_EXTENSIONS
    features |= SHOEBILL_FEATURE_EXTENSIONS;
#endif

#if SHOEBILL_ENABLE_FILESYSTEM
    features |= SHOEBILL_FEATURE_FILESYSTEM;
#endif

#if SHOEBILL_ENABLE_WATCHER
    features |= SHOEBILL_FEATURE_WATCHER;
#endif

#if SHOEBILL_ENABLE_CLIPBOARD
    features |= SHOEBILL_FEATURE_CLIPBOARD;
#endif

#if SHOEBILL_ENABLE_DIALOGS
    features |= SHOEBILL_FEATURE_DIALOGS;
#endif

#if SHOEBILL_ENABLE_NETWORK
    features |= SHOEBILL_FEATURE_NETWORK;
#endif

#if SHOEBILL_ENABLE_THREADS
    features |= SHOEBILL_FEATURE_THREADS;
#endif

#if SHOEBILL_ENABLE_ACCESSIBILITY
    features |= SHOEBILL_FEATURE_ACCESSIBILITY;
#endif

#if SHOEBILL_ENABLE_LOCALIZATION
    features |= SHOEBILL_FEATURE_LOCALIZATION;
#endif

#if SHOEBILL_ENABLE_SESSION
    features |= SHOEBILL_FEATURE_SESSION;
#endif

#if SHOEBILL_ENABLE_RECOVERY
    features |= SHOEBILL_FEATURE_RECOVERY;
#endif

#if SHOEBILL_ENABLE_BENCHMARKS
    features |= SHOEBILL_FEATURE_BENCHMARKS;
#endif

#if SHOEBILL_ENABLE_TESTS
    features |= SHOEBILL_FEATURE_TESTS;
#endif

#if SHOEBILL_ENABLE_PROFILING
    features |= SHOEBILL_FEATURE_PROFILING;
#endif

#if SHOEBILL_ENABLE_HEADLESS
    features |= SHOEBILL_FEATURE_HEADLESS;
#endif

    return features;
}

static inline bool
shoebill_public_has_feature(uint64_t feature)
{
    return feature != 0 &&
           (feature & ~SHOEBILL_FEATURE_ALL) == 0 &&
           (shoebill_public_compiled_features() & feature)
               == feature;
}

static inline uint64_t
shoebill_public_missing_features(uint64_t requested)
{
    return requested &
           ~shoebill_public_compiled_features();
}

static inline uint32_t
shoebill_public_feature_count(uint64_t features)
{
    uint32_t count = 0;

    while (features != 0) {
        features &= features - 1;
        ++count;
    }

    return count;
}

/* ============================================================
 * Feature names
 * ============================================================ */

static inline const char *
shoebill_public_feature_name(uint64_t feature)
{
    switch (feature) {
        case SHOEBILL_FEATURE_GRAPHICS:
            return "graphics";

        case SHOEBILL_FEATURE_SDL3:
            return "sdl3";

        case SHOEBILL_FEATURE_SDL3_TTF:
            return "sdl3_ttf";

        case SHOEBILL_FEATURE_COMPILER:
            return "compiler";

        case SHOEBILL_FEATURE_LLVM:
            return "llvm";

        case SHOEBILL_FEATURE_TERMINAL:
            return "terminal";

        case SHOEBILL_FEATURE_DEBUGGER:
            return "debugger";

        case SHOEBILL_FEATURE_DAP:
            return "dap";

        case SHOEBILL_FEATURE_LSP:
            return "lsp";

        case SHOEBILL_FEATURE_GIT:
            return "git";

        case SHOEBILL_FEATURE_EXTENSIONS:
            return "extensions";

        case SHOEBILL_FEATURE_FILESYSTEM:
            return "filesystem";

        case SHOEBILL_FEATURE_WATCHER:
            return "watcher";

        case SHOEBILL_FEATURE_CLIPBOARD:
            return "clipboard";

        case SHOEBILL_FEATURE_DIALOGS:
            return "dialogs";

        case SHOEBILL_FEATURE_NETWORK:
            return "network";

        case SHOEBILL_FEATURE_THREADS:
            return "threads";

        case SHOEBILL_FEATURE_ACCESSIBILITY:
            return "accessibility";

        case SHOEBILL_FEATURE_LOCALIZATION:
            return "localization";

        case SHOEBILL_FEATURE_SESSION:
            return "session";

        case SHOEBILL_FEATURE_RECOVERY:
            return "recovery";

        case SHOEBILL_FEATURE_BENCHMARKS:
            return "benchmarks";

        case SHOEBILL_FEATURE_TESTS:
            return "tests";

        case SHOEBILL_FEATURE_PROFILING:
            return "profiling";

        case SHOEBILL_FEATURE_HEADLESS:
            return "headless";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Feature descriptions
 * ============================================================ */

static inline const char *
shoebill_public_feature_description(uint64_t feature)
{
    switch (feature) {
        case SHOEBILL_FEATURE_GRAPHICS:
            return "Native graphical interface";

        case SHOEBILL_FEATURE_SDL3:
            return "SDL3 rendering and input";

        case SHOEBILL_FEATURE_SDL3_TTF:
            return "TrueType font rendering";

        case SHOEBILL_FEATURE_COMPILER:
            return "Vitte compiler integration";

        case SHOEBILL_FEATURE_LLVM:
            return "LLVM backend integration";

        case SHOEBILL_FEATURE_TERMINAL:
            return "Integrated terminal";

        case SHOEBILL_FEATURE_DEBUGGER:
            return "Native debugger integration";

        case SHOEBILL_FEATURE_DAP:
            return "Debug Adapter Protocol";

        case SHOEBILL_FEATURE_LSP:
            return "Language Server Protocol";

        case SHOEBILL_FEATURE_GIT:
            return "Git version control";

        case SHOEBILL_FEATURE_EXTENSIONS:
            return "Extension management";

        case SHOEBILL_FEATURE_FILESYSTEM:
            return "Native filesystem operations";

        case SHOEBILL_FEATURE_WATCHER:
            return "Filesystem change notifications";

        case SHOEBILL_FEATURE_CLIPBOARD:
            return "System clipboard integration";

        case SHOEBILL_FEATURE_DIALOGS:
            return "Native system dialogs";

        case SHOEBILL_FEATURE_NETWORK:
            return "Native network transport";

        case SHOEBILL_FEATURE_THREADS:
            return "Multithreaded execution";

        case SHOEBILL_FEATURE_ACCESSIBILITY:
            return "Accessibility integration";

        case SHOEBILL_FEATURE_LOCALIZATION:
            return "Interface localization";

        case SHOEBILL_FEATURE_SESSION:
            return "Persistent application sessions";

        case SHOEBILL_FEATURE_RECOVERY:
            return "Document recovery";

        case SHOEBILL_FEATURE_BENCHMARKS:
            return "Performance benchmarks";

        case SHOEBILL_FEATURE_TESTS:
            return "Automated testing";

        case SHOEBILL_FEATURE_PROFILING:
            return "Performance profiling";

        case SHOEBILL_FEATURE_HEADLESS:
            return "Headless execution";

        default:
            return "Unknown feature";
    }
}

static inline bool
shoebill_public_feature_information(
    uint32_t index,
    ShoebillFeatureInformation *output
)
{
    if (!output ||
        index >= SHOEBILL_FEATURE_COUNT) {
        return false;
    }

    uint64_t feature = UINT64_C(1) << index;

    memset(output, 0, sizeof(*output));

    output->feature = feature;

    output->name =
        shoebill_public_feature_name(feature);

    output->description =
        shoebill_public_feature_description(feature);

    output->compiled =
        shoebill_public_has_feature(feature) ? 1 : 0;

    return true;
}

/* ============================================================
 * Feature lookup
 * ============================================================ */

static inline uint64_t
shoebill_public_feature_from_name(
    const char *name
)
{
    if (!name) {
        return SHOEBILL_FEATURE_NONE;
    }

    for (uint32_t i = 0;
         i < SHOEBILL_FEATURE_COUNT;
         ++i) {

        uint64_t feature = UINT64_C(1) << i;

        if (strcmp(
                name,
                shoebill_public_feature_name(feature)
            ) == 0) {

            return feature;
        }
    }

    return SHOEBILL_FEATURE_NONE;
}

/* ============================================================
 * Feature dependency resolution
 * ============================================================ */

static inline uint64_t
shoebill_public_resolve_dependencies(
    uint64_t features
)
{
    if (features & SHOEBILL_FEATURE_SDL3_TTF) {
        features |= SHOEBILL_FEATURE_SDL3;
    }

    if (features & SHOEBILL_FEATURE_SDL3) {
        features |= SHOEBILL_FEATURE_GRAPHICS;
    }

    if (features & SHOEBILL_FEATURE_DAP) {
        features |= SHOEBILL_FEATURE_DEBUGGER;
    }

    if (features & SHOEBILL_FEATURE_LLVM) {
        features |= SHOEBILL_FEATURE_COMPILER;
    }

    return features;
}

static inline bool
shoebill_public_features_available(
    uint64_t features
)
{
    features =
        shoebill_public_resolve_dependencies(features);

    return shoebill_public_missing_features(features)
        == 0;
}

/* ============================================================
 * Product information
 * ============================================================ */

static inline bool
shoebill_public_product_information(
    ShoebillProductInformation *output
)
{
    if (!output) {
        return false;
    }

    memset(output, 0, sizeof(*output));

    output->struct_size =
        (uint32_t)sizeof(*output);

    output->abi_version =
        SHOEBILL_PUBLIC_ABI_VERSION;

    output->version =
        shoebill_public_version();

    output->name =
        SHOEBILL_PRODUCT_NAME;

    output->short_name =
        SHOEBILL_PRODUCT_SHORT_NAME;

    output->identifier =
        SHOEBILL_PRODUCT_IDENTIFIER;

    output->vendor =
        SHOEBILL_PRODUCT_VENDOR;

    output->description =
        SHOEBILL_PRODUCT_DESCRIPTION;

    output->release =
        SHOEBILL_PRODUCT_RELEASE;

    output->language =
        SHOEBILL_PRODUCT_LANGUAGE;

    return true;
}

/* ============================================================
 * Build information
 * ============================================================ */

static inline bool
shoebill_public_build_information(
    ShoebillBuildInformation *output
)
{
    if (!output) {
        return false;
    }

    memset(output, 0, sizeof(*output));

    output->struct_size =
        (uint32_t)sizeof(*output);

    output->abi_version =
        SHOEBILL_PUBLIC_ABI_VERSION;

    output->version =
        shoebill_public_version();

    output->compiler_major =
        SHOEBILL_PUBLIC_COMPILER_MAJOR;

    output->compiler_minor =
        SHOEBILL_PUBLIC_COMPILER_MINOR;

    output->compiler_patch =
        SHOEBILL_PUBLIC_COMPILER_PATCH;

    output->operating_system =
        shoebill_types_native_os();

    output->architecture =
        shoebill_types_native_architecture();

    output->endianness =
        shoebill_types_native_endianness();

    output->pointer_bits =
        shoebill_types_pointer_bits();

    output->features =
        shoebill_public_compiled_features();

    output->compiler_name =
        SHOEBILL_PUBLIC_COMPILER_NAME;

    output->system_name =
        shoebill_types_os_name(
            output->operating_system
        );

    output->architecture_name =
        shoebill_types_architecture_name(
            output->architecture
        );

    output->release =
        SHOEBILL_PRODUCT_RELEASE;

    output->debug_build =
        SHOEBILL_PUBLIC_DEBUG_BUILD;

    output->release_build =
        SHOEBILL_PUBLIC_RELEASE_BUILD;

#if SHOEBILL_PUBLIC_DEBUG_BUILD

    output->build_type = SHOEBILL_BUILD_DEBUG;

#else

    output->build_type = SHOEBILL_BUILD_RELEASE;

#endif

    return true;
}

/* ============================================================
 * ABI inspection
 * ============================================================ */

static inline bool
shoebill_public_abi_information(
    ShoebillPublicAbiInformation *output
)
{
    if (!output) {
        return false;
    }

    memset(output, 0, sizeof(*output));

    output->struct_size =
        (uint32_t)sizeof(*output);

    output->abi_version =
        SHOEBILL_PUBLIC_ABI_VERSION;

    output->types_abi_version =
        SHOEBILL_TYPES_ABI_VERSION;

    output->pointer_bits =
        (uint32_t)(sizeof(void *) * CHAR_BIT);

    output->size_t_bits =
        (uint32_t)(sizeof(size_t) * CHAR_BIT);

    output->endianness =
        shoebill_types_native_endianness();

    output->bool_size =
        (uint32_t)sizeof(ShoebillBool);

    output->string_view_size =
        (uint32_t)sizeof(ShoebillStringView);

    output->byte_view_size =
        (uint32_t)sizeof(ShoebillByteView);

    output->event_size =
        (uint32_t)sizeof(ShoebillEvent);

    output->event_payload_size =
        (uint32_t)sizeof(ShoebillEventPayload);

    output->document_information_size =
        (uint32_t)sizeof(ShoebillDocumentInformation);

    output->diagnostic_size =
        (uint32_t)sizeof(ShoebillDiagnostic);

    output->symbol_size =
        (uint32_t)sizeof(ShoebillSymbol);

    output->application_configuration_size =
        (uint32_t)sizeof(
            ShoebillApplicationConfiguration
        );

    output->build_information_size =
        (uint32_t)sizeof(
            ShoebillBuildInformation
        );

    output->string_data_offset =
        (uint32_t)offsetof(
            ShoebillStringView,
            data
        );

    output->string_length_offset =
        (uint32_t)offsetof(
            ShoebillStringView,
            length
        );

    output->event_type_offset =
        (uint32_t)offsetof(
            ShoebillEvent,
            type
        );

    output->event_payload_offset =
        (uint32_t)offsetof(
            ShoebillEvent,
            payload
        );

    output->features =
        shoebill_public_compiled_features();

    return true;
}

/* ============================================================
 * ABI compatibility
 *
 * This verifies selected structure sizes and offsets.
 * It does not replace compiler-level ABI validation.
 * ============================================================ */

static inline bool
shoebill_public_abi_compatible(
    const ShoebillPublicAbiInformation *remote
)
{
    if (!remote ||
        remote->struct_size != sizeof(*remote)) {
        return false;
    }

    ShoebillPublicAbiInformation local;

    if (!shoebill_public_abi_information(&local)) {
        return false;
    }

    return
        local.abi_version ==
            remote->abi_version &&

        local.types_abi_version ==
            remote->types_abi_version &&

        local.pointer_bits ==
            remote->pointer_bits &&

        local.size_t_bits ==
            remote->size_t_bits &&

        local.endianness ==
            remote->endianness &&

        local.bool_size ==
            remote->bool_size &&

        local.string_view_size ==
            remote->string_view_size &&

        local.byte_view_size ==
            remote->byte_view_size &&

        local.event_size ==
            remote->event_size &&

        local.event_payload_size ==
            remote->event_payload_size &&

        local.document_information_size ==
            remote->document_information_size &&

        local.diagnostic_size ==
            remote->diagnostic_size &&

        local.symbol_size ==
            remote->symbol_size &&

        local.application_configuration_size ==
            remote->application_configuration_size &&

        local.build_information_size ==
            remote->build_information_size &&

        local.string_data_offset ==
            remote->string_data_offset &&

        local.string_length_offset ==
            remote->string_length_offset &&

        local.event_type_offset ==
            remote->event_type_offset &&

        local.event_payload_offset ==
            remote->event_payload_offset;
}

/* ============================================================
 * ABI fingerprint
 *
 * Diagnostic fingerprint, not a cryptographic signature.
 * ============================================================ */

static inline uint64_t
shoebill_public_abi_fingerprint(void)
{
    ShoebillPublicAbiInformation information;

    if (!shoebill_public_abi_information(
            &information
        )) {
        return 0;
    }

    const uint64_t fields[] = {
        information.abi_version,
        information.types_abi_version,
        information.pointer_bits,
        information.size_t_bits,
        (uint64_t)information.endianness,
        information.bool_size,
        information.string_view_size,
        information.byte_view_size,
        information.event_size,
        information.event_payload_size,
        information.document_information_size,
        information.diagnostic_size,
        information.symbol_size,
        information.application_configuration_size,
        information.build_information_size,
        information.string_data_offset,
        information.string_length_offset,
        information.event_type_offset,
        information.event_payload_offset
    };

    uint64_t hash =
        UINT64_C(14695981039346656037);

    for (size_t i = 0;
         i < sizeof(fields) / sizeof(fields[0]);
         ++i) {

        uint64_t value = fields[i];

        for (uint32_t byte = 0;
             byte < 8;
             ++byte) {

            hash ^= value & UINT64_C(0xFF);

            hash *= UINT64_C(1099511628211);

            value >>= 8;
        }
    }

    return hash;
}

/* ============================================================
 * Default application configuration
 * ============================================================ */

static inline bool
shoebill_public_configuration_default(
    ShoebillApplicationConfiguration *configuration
)
{
    if (!configuration) {
        return false;
    }

    memset(
        configuration,
        0,
        sizeof(*configuration)
    );

    configuration->struct_size =
        (uint32_t)sizeof(*configuration);

    configuration->abi_version =
        SHOEBILL_PUBLIC_ABI_VERSION;

    configuration->requested_features =
        shoebill_public_compiled_features();

    configuration->startup_mode =
        SHOEBILL_STARTUP_NORMAL;

    configuration->renderer =
        SHOEBILL_RENDERER_AUTO;

    configuration->window_width =
        SHOEBILL_DEFAULT_WINDOW_WIDTH;

    configuration->window_height =
        SHOEBILL_DEFAULT_WINDOW_HEIGHT;

    configuration->minimum_width =
        SHOEBILL_MIN_WINDOW_WIDTH;

    configuration->minimum_height =
        SHOEBILL_MIN_WINDOW_HEIGHT;

    configuration->frame_rate =
        SHOEBILL_DEFAULT_FRAME_RATE;

    configuration->font_size =
        SHOEBILL_DEFAULT_FONT_SIZE;

    configuration->tab_width =
        SHOEBILL_DEFAULT_TAB_WIDTH;

    configuration->autosave_interval_ms =
        SHOEBILL_DEFAULT_AUTOSAVE_MS;

    configuration->watcher_interval_ms =
        SHOEBILL_DEFAULT_WATCHER_MS;

    configuration->operation_timeout_ms =
        SHOEBILL_DEFAULT_TIMEOUT_MS;

    configuration->scrollback_limit =
        SHOEBILL_DEFAULT_SCROLLBACK;

    configuration->undo_limit =
        SHOEBILL_DEFAULT_UNDO_LIMIT;

    configuration->recent_file_limit =
        SHOEBILL_DEFAULT_RECENT_FILES;

    configuration->document_limit =
        SHOEBILL_DEFAULT_DOCUMENT_LIMIT;

    configuration->terminal_limit =
        SHOEBILL_DEFAULT_TERMINAL_LIMIT;

    configuration->file_size_limit =
        SHOEBILL_DEFAULT_FILE_LIMIT;

    configuration->title =
        shoebill_types_string_from_cstr(
            SHOEBILL_PRODUCT_NAME
        );

    configuration->theme =
        shoebill_types_string_from_cstr(
            SHOEBILL_DEFAULT_THEME
        );

    configuration->locale =
        shoebill_types_string_from_cstr(
            SHOEBILL_DEFAULT_LOCALE
        );

    configuration->vertical_sync = 1;
    configuration->high_dpi = 1;
    configuration->resizable = 1;

    configuration->restore_session =
        SHOEBILL_ENABLE_SESSION ? 1 : 0;

    configuration->autosave =
        SHOEBILL_ENABLE_FILESYSTEM ? 1 : 0;

    configuration->recovery =
        SHOEBILL_ENABLE_RECOVERY ? 1 : 0;

    return true;
}

/* ============================================================
 * Configuration presets
 * ============================================================ */

static inline bool
shoebill_public_configuration_safe(
    ShoebillApplicationConfiguration *configuration
)
{
    if (!shoebill_public_configuration_default(
            configuration
        )) {
        return false;
    }

    configuration->flags |=
        SHOEBILL_APP_SAFE_MODE |
        SHOEBILL_APP_DISABLE_GPU |
        SHOEBILL_APP_DISABLE_EXTENSIONS |
        SHOEBILL_APP_DISABLE_SESSION;

    configuration->renderer =
        SHOEBILL_RENDERER_SOFTWARE;

    configuration->startup_mode =
        SHOEBILL_STARTUP_EMPTY;

    configuration->restore_session = 0;

    configuration->requested_features &=
        ~(SHOEBILL_FEATURE_EXTENSIONS |
          SHOEBILL_FEATURE_SESSION);

    return true;
}

static inline bool
shoebill_public_configuration_headless(
    ShoebillApplicationConfiguration *configuration
)
{
    if (!shoebill_public_configuration_default(
            configuration
        )) {
        return false;
    }

    configuration->flags |=
        SHOEBILL_APP_HEADLESS |
        SHOEBILL_APP_DISABLE_GPU |
        SHOEBILL_APP_DISABLE_SESSION;

    configuration->startup_mode =
        SHOEBILL_STARTUP_HEADLESS;

    configuration->renderer =
        SHOEBILL_RENDERER_HEADLESS;

    configuration->vertical_sync = 0;
    configuration->restore_session = 0;

    configuration->requested_features &=
        ~(SHOEBILL_FEATURE_GRAPHICS |
          SHOEBILL_FEATURE_SDL3 |
          SHOEBILL_FEATURE_SDL3_TTF |
          SHOEBILL_FEATURE_DIALOGS |
          SHOEBILL_FEATURE_CLIPBOARD |
          SHOEBILL_FEATURE_SESSION);

    configuration->requested_features |=
        SHOEBILL_FEATURE_HEADLESS;

    configuration->required_features |=
        SHOEBILL_FEATURE_HEADLESS;

    return true;
}

static inline bool
shoebill_public_configuration_portable(
    ShoebillApplicationConfiguration *configuration
)
{
    if (!shoebill_public_configuration_default(
            configuration
        )) {
        return false;
    }

    configuration->flags |=
        SHOEBILL_APP_PORTABLE;

    return true;
}

/* ============================================================
 * Configuration flag helpers
 * ============================================================ */

static inline bool
shoebill_public_configuration_has_flag(
    const ShoebillApplicationConfiguration *configuration,
    uint64_t flag
)
{
    return configuration &&
           flag != 0 &&
           (configuration->flags & flag) == flag;
}

static inline bool
shoebill_public_configuration_set_flag(
    ShoebillApplicationConfiguration *configuration,
    uint64_t flag,
    bool enabled
)
{
    if (!configuration ||
        flag == 0 ||
        (flag & ~SHOEBILL_APP_FLAGS_ALL) != 0) {
        return false;
    }

    if (enabled) {
        configuration->flags |= flag;
    } else {
        configuration->flags &= ~flag;
    }

    return true;
}

/* ============================================================
 * Configuration normalization
 * ============================================================ */

static inline bool
shoebill_public_configuration_normalize(
    ShoebillApplicationConfiguration *configuration
)
{
    if (!configuration ||
        configuration->struct_size !=
            sizeof(*configuration) ||
        configuration->abi_version !=
            SHOEBILL_PUBLIC_ABI_VERSION) {

        return false;
    }

    configuration->requested_features |=
        configuration->required_features;

    configuration->requested_features =
        shoebill_public_resolve_dependencies(
            configuration->requested_features
        );

    configuration->required_features =
        shoebill_public_resolve_dependencies(
            configuration->required_features
        );

    if (configuration->flags &
        SHOEBILL_APP_SAFE_MODE) {

        configuration->flags |=
            SHOEBILL_APP_DISABLE_GPU |
            SHOEBILL_APP_DISABLE_EXTENSIONS |
            SHOEBILL_APP_DISABLE_SESSION;
    }

    if (configuration->flags &
        SHOEBILL_APP_DISABLE_GPU) {

        configuration->renderer =
            SHOEBILL_RENDERER_SOFTWARE;
    }

    if (configuration->flags &
        SHOEBILL_APP_DISABLE_EXTENSIONS) {

        configuration->requested_features &=
            ~SHOEBILL_FEATURE_EXTENSIONS;
    }

    if (configuration->flags &
        SHOEBILL_APP_DISABLE_SESSION) {

        configuration->restore_session = 0;

        configuration->requested_features &=
            ~SHOEBILL_FEATURE_SESSION;
    }

    if (configuration->flags &
        SHOEBILL_APP_DISABLE_AUTOSAVE) {

        configuration->autosave = 0;
    }

    if (configuration->flags &
        SHOEBILL_APP_READ_ONLY) {

        configuration->autosave = 0;
    }

    if (configuration->flags &
        SHOEBILL_APP_HEADLESS) {

        configuration->startup_mode =
            SHOEBILL_STARTUP_HEADLESS;

        configuration->renderer =
            SHOEBILL_RENDERER_HEADLESS;

        configuration->vertical_sync = 0;
        configuration->restore_session = 0;

        configuration->requested_features &=
            ~(SHOEBILL_FEATURE_GRAPHICS |
              SHOEBILL_FEATURE_SDL3 |
              SHOEBILL_FEATURE_SDL3_TTF |
              SHOEBILL_FEATURE_DIALOGS |
              SHOEBILL_FEATURE_CLIPBOARD |
              SHOEBILL_FEATURE_SESSION);

        configuration->requested_features |=
            SHOEBILL_FEATURE_HEADLESS;

        configuration->required_features |=
            SHOEBILL_FEATURE_HEADLESS;
    }

    /*
     * Do not silently remove required features.
     * Conflicts must be reported to the caller.
     */

    return
        (configuration->required_features &
         ~configuration->requested_features) == 0;
}

/* ============================================================
 * Validation report initialization
 * ============================================================ */

static inline void
shoebill_public_validation_init(
    ShoebillValidationReport *report
)
{
    if (!report) {
        return;
    }

    memset(report, 0, sizeof(*report));

    report->struct_size =
        (uint32_t)sizeof(*report);

    report->abi_version =
        SHOEBILL_PUBLIC_ABI_VERSION;

    report->status =
        SHOEBILL_STATUS_OK;

    report->available_features =
        shoebill_public_compiled_features();
}

/* ============================================================
 * Validation checks
 * ============================================================ */

static inline void
shoebill_public_validation_check(
    ShoebillValidationReport *report,
    bool condition,
    const char *message
)
{
    if (!report) {
        return;
    }

    ++report->checks;

    if (condition) {
        return;
    }

    ++report->failures;

    report->status =
        SHOEBILL_STATUS_INVALID;

    if (report->message[0] == '\0' &&
        message) {

        size_t length = strlen(message);

        if (length >= sizeof(report->message)) {
            length = sizeof(report->message) - 1;
        }

        memcpy(
            report->message,
            message,
            length
        );

        report->message[length] = '\0';
    }
}

/* ============================================================
 * Path validation
 *
 * Structural validation only.
 * Does not access the filesystem.
 * ============================================================ */

static inline bool
shoebill_public_path_valid(
    ShoebillStringView path
)
{
    return
        shoebill_types_string_valid(path) &&

        path.length < SHOEBILL_MAX_PATH &&

        !shoebill_types_string_contains_nul(path);
}

/* ============================================================
 * Text configuration validation
 * ============================================================ */

static inline bool
shoebill_public_text_valid(
    ShoebillStringView text,
    uint64_t maximum_length
)
{
    return
        shoebill_types_string_valid(text) &&

        text.length <= maximum_length &&

        !shoebill_types_string_contains_nul(text) &&

        shoebill_types_utf8_valid(text);
}

/* ============================================================
 * Application configuration validation
 * ============================================================ */

static inline int32_t
shoebill_public_configuration_validate(
    const ShoebillApplicationConfiguration *configuration,
    ShoebillValidationReport *report
)
{
    ShoebillValidationReport local;

    if (!report) {
        report = &local;
    }

    shoebill_public_validation_init(report);

    if (!configuration) {
        shoebill_public_validation_check(
            report,
            false,
            "Missing application configuration"
        );

        return report->status;
    }

    if (configuration->struct_size !=
            sizeof(*configuration) ||

        configuration->abi_version !=
            SHOEBILL_PUBLIC_ABI_VERSION) {

        report->status =
            SHOEBILL_STATUS_VERSION_MISMATCH;

        report->failures = 1;
        report->checks = 1;

        const char message[] =
            "Application configuration ABI mismatch";

        memcpy(
            report->message,
            message,
            sizeof(message)
        );

        return report->status;
    }

#define SB_PUBLIC_CHECK(condition, message) \
    shoebill_public_validation_check( \
        report, \
        (condition), \
        (message) \
    )

    SB_PUBLIC_CHECK(
        (configuration->flags &
         ~SHOEBILL_APP_FLAGS_ALL) == 0,

        "Unknown application flags"
    );

    SB_PUBLIC_CHECK(
        (configuration->requested_features &
         ~SHOEBILL_FEATURE_ALL) == 0,

        "Unknown requested features"
    );

    SB_PUBLIC_CHECK(
        (configuration->required_features &
         ~SHOEBILL_FEATURE_ALL) == 0,

        "Unknown required features"
    );

    SB_PUBLIC_CHECK(
        (configuration->required_features &
         ~configuration->requested_features) == 0,

        "Required features are not requested"
    );

    SB_PUBLIC_CHECK(
        configuration->startup_mode >=
            SHOEBILL_STARTUP_NORMAL &&

        configuration->startup_mode <=
            SHOEBILL_STARTUP_HEADLESS,

        "Invalid startup mode"
    );

    SB_PUBLIC_CHECK(
        configuration->renderer >=
            SHOEBILL_RENDERER_AUTO &&

        configuration->renderer <=
            SHOEBILL_RENDERER_HEADLESS,

        "Invalid renderer"
    );

    SB_PUBLIC_CHECK(
        configuration->minimum_width > 0 &&
        configuration->minimum_height > 0,

        "Invalid minimum window dimensions"
    );

    SB_PUBLIC_CHECK(
        configuration->window_width >=
            configuration->minimum_width &&

        configuration->window_height >=
            configuration->minimum_height,

        "Invalid window dimensions"
    );

    SB_PUBLIC_CHECK(
        configuration->font_size >=
            SHOEBILL_MIN_FONT_SIZE &&

        configuration->font_size <=
            SHOEBILL_MAX_FONT_SIZE,

        "Invalid font size"
    );

    SB_PUBLIC_CHECK(
        configuration->tab_width >=
            SHOEBILL_MIN_TAB_WIDTH &&

        configuration->tab_width <=
            SHOEBILL_MAX_TAB_WIDTH,

        "Invalid tab width"
    );

    SB_PUBLIC_CHECK(
        configuration->frame_rate <= 1000,

        "Invalid frame rate"
    );

    SB_PUBLIC_CHECK(
        configuration->document_limit > 0,

        "Invalid document limit"
    );

    SB_PUBLIC_CHECK(
        configuration->terminal_limit > 0,

        "Invalid terminal limit"
    );

    SB_PUBLIC_CHECK(
        configuration->file_size_limit > 0,

        "Invalid file size limit"
    );

    SB_PUBLIC_CHECK(
        !configuration->autosave ||
        configuration->autosave_interval_ms > 0,

        "Invalid autosave interval"
    );

    SB_PUBLIC_CHECK(
        configuration->operation_timeout_ms > 0,

        "Invalid operation timeout"
    );

    SB_PUBLIC_CHECK(
        shoebill_public_text_valid(
            configuration->title,
            SHOEBILL_MAX_TITLE
        ),

        "Invalid application title"
    );

    SB_PUBLIC_CHECK(
        shoebill_public_text_valid(
            configuration->theme,
            SHOEBILL_MAX_NAME
        ),

        "Invalid theme"
    );

    SB_PUBLIC_CHECK(
        shoebill_public_text_valid(
            configuration->locale,
            64
        ),

        "Invalid locale"
    );

    const ShoebillStringView paths[] = {
        configuration->working_directory,
        configuration->project_path,
        configuration->initial_file,
        configuration->compiler_path,
        configuration->debugger_path,
        configuration->resource_path,
        configuration->configuration_path,
        configuration->cache_path,
        configuration->data_path,
        configuration->log_path,
        configuration->extension_path
    };

    for (size_t i = 0;
         i < sizeof(paths) / sizeof(paths[0]);
         ++i) {

        SB_PUBLIC_CHECK(
            shoebill_public_path_valid(paths[i]),
            "Invalid configuration path"
        );
    }

    const uint8_t booleans[] = {
        configuration->vertical_sync,
        configuration->high_dpi,
        configuration->resizable,
        configuration->maximized,
        configuration->restore_session,
        configuration->autosave,
        configuration->recovery
    };

    for (size_t i = 0;
         i < sizeof(booleans) / sizeof(booleans[0]);
         ++i) {

        SB_PUBLIC_CHECK(
            shoebill_types_bool_valid(booleans[i]),
            "Invalid boolean value"
        );
    }

    uint64_t requested =
        shoebill_public_resolve_dependencies(
            configuration->requested_features
        );

    uint64_t required =
        shoebill_public_resolve_dependencies(
            configuration->required_features
        );

    report->requested_features = requested;

    report->missing_features =
        shoebill_public_missing_features(requested);

    SB_PUBLIC_CHECK(
        shoebill_public_missing_features(required) == 0,
        "Required feature unavailable"
    );

    if (report->missing_features != 0) {
        ++report->warnings;
    }

    if (configuration->flags &
        SHOEBILL_APP_HEADLESS) {

        SB_PUBLIC_CHECK(
            configuration->renderer ==
                SHOEBILL_RENDERER_HEADLESS,

            "Headless renderer required"
        );

        SB_PUBLIC_CHECK(
            (requested &
             SHOEBILL_FEATURE_HEADLESS) != 0,

            "Headless feature not requested"
        );
    }

    if (configuration->flags &
        SHOEBILL_APP_DISABLE_EXTENSIONS) {

        SB_PUBLIC_CHECK(
            (requested &
             SHOEBILL_FEATURE_EXTENSIONS) == 0,

            "Extensions disabled by configuration"
        );
    }

    if (configuration->flags &
        SHOEBILL_APP_READ_ONLY) {

        SB_PUBLIC_CHECK(
            configuration->autosave == 0,

            "Autosave enabled in read-only mode"
        );
    }

#undef SB_PUBLIC_CHECK

    return report->status;
}

/* ============================================================
 * Effective feature selection
 * ============================================================ */

static inline uint64_t
shoebill_public_effective_features(
    const ShoebillApplicationConfiguration *configuration
)
{
    if (!configuration) {
        return 0;
    }

    ShoebillApplicationConfiguration normalized =
        *configuration;

    if (!shoebill_public_configuration_normalize(
            &normalized
        )) {

        return 0;
    }

    if (shoebill_public_configuration_validate(
            &normalized,
            NULL
        ) != SHOEBILL_STATUS_OK) {

        return 0;
    }

    return normalized.requested_features &
           shoebill_public_compiled_features();
}

/* ============================================================
 * Platform helpers
 * ============================================================ */

static inline bool
shoebill_public_is_windows(void)
{
    return SHOEBILL_PUBLIC_WINDOWS != 0;
}

static inline bool
shoebill_public_is_macos(void)
{
    return shoebill_types_native_os() ==
        SHOEBILL_OS_MACOS;
}

static inline bool
shoebill_public_is_linux(void)
{
    return shoebill_types_native_os() ==
        SHOEBILL_OS_LINUX;
}

static inline bool
shoebill_public_is_freebsd(void)
{
    return SHOEBILL_PUBLIC_FREEBSD != 0;
}

static inline bool
shoebill_public_is_posix(void)
{
    return SHOEBILL_PUBLIC_POSIX != 0;
}

static inline bool
shoebill_public_is_64bit(void)
{
    return sizeof(void *) == 8;
}

static inline bool
shoebill_public_is_32bit(void)
{
    return sizeof(void *) == 4;
}

static inline bool
shoebill_public_is_little_endian(void)
{
    return shoebill_types_native_endianness() ==
        SHOEBILL_ENDIAN_LITTLE;
}

static inline bool
shoebill_public_is_big_endian(void)
{
    return shoebill_types_native_endianness() ==
        SHOEBILL_ENDIAN_BIG;
}

static inline bool
shoebill_public_is_debug_build(void)
{
    return SHOEBILL_PUBLIC_DEBUG_BUILD != 0;
}

static inline bool
shoebill_public_is_release_build(void)
{
    return SHOEBILL_PUBLIC_RELEASE_BUILD != 0;
}

/* ============================================================
 * Platform separators
 * ============================================================ */

static inline char
shoebill_public_path_separator(void)
{
#if SHOEBILL_PUBLIC_WINDOWS
    return '\\';
#else
    return '/';
#endif
}

static inline char
shoebill_public_path_list_separator(void)
{
#if SHOEBILL_PUBLIC_WINDOWS
    return ';';
#else
    return ':';
#endif
}

static inline const char *
shoebill_public_executable_suffix(void)
{
#if SHOEBILL_PUBLIC_WINDOWS
    return ".exe";
#else
    return "";
#endif
}

static inline const char *
shoebill_public_library_suffix(void)
{
#if SHOEBILL_PUBLIC_WINDOWS
    return ".dll";
#elif SHOEBILL_PUBLIC_DARWIN
    return ".dylib";
#else
    return ".so";
#endif
}

static inline const char *
shoebill_public_static_library_suffix(void)
{
#if defined(_MSC_VER)
    return ".lib";
#else
    return ".a";
#endif
}

/* ============================================================
 * Renderer names
 * ============================================================ */

static inline const char *
shoebill_public_renderer_name(int32_t renderer)
{
    switch (renderer) {
        case SHOEBILL_RENDERER_AUTO:
            return "auto";

        case SHOEBILL_RENDERER_SOFTWARE:
            return "software";

        case SHOEBILL_RENDERER_OPENGL:
            return "opengl";

        case SHOEBILL_RENDERER_VULKAN:
            return "vulkan";

        case SHOEBILL_RENDERER_METAL:
            return "metal";

        case SHOEBILL_RENDERER_DIRECT3D:
            return "direct3d";

        case SHOEBILL_RENDERER_HEADLESS:
            return "headless";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Startup mode names
 * ============================================================ */

static inline const char *
shoebill_public_startup_name(int32_t mode)
{
    switch (mode) {
        case SHOEBILL_STARTUP_NORMAL:
            return "normal";

        case SHOEBILL_STARTUP_EMPTY:
            return "empty";

        case SHOEBILL_STARTUP_RESTORE:
            return "restore";

        case SHOEBILL_STARTUP_PROJECT:
            return "project";

        case SHOEBILL_STARTUP_FILE:
            return "file";

        case SHOEBILL_STARTUP_RECOVERY:
            return "recovery";

        case SHOEBILL_STARTUP_HEADLESS:
            return "headless";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Exit code names
 * ============================================================ */

static inline const char *
shoebill_public_exit_name(int32_t code)
{
    switch (code) {
        case SHOEBILL_EXIT_SUCCESS:
            return "success";

        case SHOEBILL_EXIT_FAILURE:
            return "failure";

        case SHOEBILL_EXIT_INVALID_ARGUMENT:
            return "invalid_argument";

        case SHOEBILL_EXIT_INITIALIZATION:
            return "initialization_failure";

        case SHOEBILL_EXIT_CONFIGURATION:
            return "configuration_failure";

        case SHOEBILL_EXIT_GRAPHICS:
            return "graphics_failure";

        case SHOEBILL_EXIT_COMPILER:
            return "compiler_failure";

        case SHOEBILL_EXIT_TERMINAL:
            return "terminal_failure";

        case SHOEBILL_EXIT_DEBUGGER:
            return "debugger_failure";

        case SHOEBILL_EXIT_ABI_MISMATCH:
            return "abi_mismatch";

        case SHOEBILL_EXIT_OUT_OF_MEMORY:
            return "out_of_memory";

        case SHOEBILL_EXIT_UNSUPPORTED:
            return "unsupported";

        case SHOEBILL_EXIT_TEST_FAILURE:
            return "test_failure";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Header self-tests
 *
 * These tests verify header-level utilities only.
 * They do not initialize native subsystems.
 * ============================================================ */

static inline uint32_t
shoebill_public_self_test(void)
{
    uint32_t failures = 0;

#define SB_PUBLIC_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    failures += shoebill_types_self_test();

    SB_PUBLIC_TEST(
        shoebill_public_abi_version() ==
            SHOEBILL_PUBLIC_ABI_VERSION
    );

    SB_PUBLIC_TEST(
        shoebill_public_version_at_least(1, 0, 0)
    );

    SB_PUBLIC_TEST(
        !shoebill_public_version_at_least(
            UINT32_MAX,
            0,
            0
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_feature_count(
            SHOEBILL_FEATURE_ALL
        ) == SHOEBILL_FEATURE_COUNT
    );

    SB_PUBLIC_TEST(
        shoebill_public_feature_count(0) == 0
    );

    SB_PUBLIC_TEST(
        shoebill_public_feature_from_name(
            "compiler"
        ) == SHOEBILL_FEATURE_COMPILER
    );

    SB_PUBLIC_TEST(
        shoebill_public_feature_from_name(
            "unknown_feature"
        ) == 0
    );

    SB_PUBLIC_TEST(
        shoebill_public_feature_from_name(NULL) == 0
    );

    SB_PUBLIC_TEST(
        shoebill_public_resolve_dependencies(
            SHOEBILL_FEATURE_SDL3_TTF
        ) ==
        (SHOEBILL_FEATURE_SDL3_TTF |
         SHOEBILL_FEATURE_SDL3 |
         SHOEBILL_FEATURE_GRAPHICS)
    );

    SB_PUBLIC_TEST(
        shoebill_public_resolve_dependencies(
            SHOEBILL_FEATURE_DAP
        ) ==
        (SHOEBILL_FEATURE_DAP |
         SHOEBILL_FEATURE_DEBUGGER)
    );

    SB_PUBLIC_TEST(
        shoebill_public_resolve_dependencies(
            SHOEBILL_FEATURE_LLVM
        ) ==
        (SHOEBILL_FEATURE_LLVM |
         SHOEBILL_FEATURE_COMPILER)
    );

    ShoebillFeatureInformation feature;

    SB_PUBLIC_TEST(
        shoebill_public_feature_information(
            0,
            &feature
        )
    );

    SB_PUBLIC_TEST(
        feature.feature ==
            SHOEBILL_FEATURE_GRAPHICS
    );

    SB_PUBLIC_TEST(
        !shoebill_public_feature_information(
            SHOEBILL_FEATURE_COUNT,
            &feature
        )
    );

    ShoebillProductInformation product;

    SB_PUBLIC_TEST(
        shoebill_public_product_information(
            &product
        )
    );

    SB_PUBLIC_TEST(
        strcmp(
            product.name,
            SHOEBILL_PRODUCT_NAME
        ) == 0
    );

    SB_PUBLIC_TEST(
        product.abi_version ==
            SHOEBILL_PUBLIC_ABI_VERSION
    );

    ShoebillBuildInformation build;

    SB_PUBLIC_TEST(
        shoebill_public_build_information(&build)
    );

    SB_PUBLIC_TEST(
        build.pointer_bits ==
            sizeof(void *) * CHAR_BIT
    );

    SB_PUBLIC_TEST(
        build.features ==
            shoebill_public_compiled_features()
    );

    ShoebillPublicAbiInformation abi;

    SB_PUBLIC_TEST(
        shoebill_public_abi_information(&abi)
    );

    SB_PUBLIC_TEST(
        shoebill_public_abi_compatible(&abi)
    );

    abi.pointer_bits ^= UINT32_C(32);

    SB_PUBLIC_TEST(
        !shoebill_public_abi_compatible(&abi)
    );

    SB_PUBLIC_TEST(
        shoebill_public_abi_fingerprint() != 0
    );

    ShoebillApplicationConfiguration configuration;

    SB_PUBLIC_TEST(
        shoebill_public_configuration_default(
            &configuration
        )
    );

    SB_PUBLIC_TEST(
        configuration.window_width ==
            SHOEBILL_DEFAULT_WINDOW_WIDTH
    );

    SB_PUBLIC_TEST(
        configuration.font_size ==
            SHOEBILL_DEFAULT_FONT_SIZE
    );

    SB_PUBLIC_TEST(
        configuration.tab_width ==
            SHOEBILL_DEFAULT_TAB_WIDTH
    );

    ShoebillValidationReport report;

    SB_PUBLIC_TEST(
        shoebill_public_configuration_validate(
            &configuration,
            &report
        ) == SHOEBILL_STATUS_OK
    );

    configuration.font_size = 0;

    SB_PUBLIC_TEST(
        shoebill_public_configuration_validate(
            &configuration,
            &report
        ) != SHOEBILL_STATUS_OK
    );

    SB_PUBLIC_TEST(report.failures > 0);

    SB_PUBLIC_TEST(
        shoebill_public_configuration_safe(
            &configuration
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_has_flag(
            &configuration,
            SHOEBILL_APP_SAFE_MODE
        )
    );

    SB_PUBLIC_TEST(
        configuration.renderer ==
            SHOEBILL_RENDERER_SOFTWARE
    );

    SB_PUBLIC_TEST(
        configuration.restore_session == 0
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_headless(
            &configuration
        )
    );

    SB_PUBLIC_TEST(
        configuration.renderer ==
            SHOEBILL_RENDERER_HEADLESS
    );

    SB_PUBLIC_TEST(
        configuration.vertical_sync == 0
    );

    SB_PUBLIC_TEST(
        configuration.required_features &
            SHOEBILL_FEATURE_HEADLESS
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_portable(
            &configuration
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_has_flag(
            &configuration,
            SHOEBILL_APP_PORTABLE
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_set_flag(
            &configuration,
            SHOEBILL_APP_READ_ONLY,
            true
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_configuration_normalize(
            &configuration
        )
    );

    SB_PUBLIC_TEST(
        configuration.autosave == 0
    );

    SB_PUBLIC_TEST(
        shoebill_public_path_valid(
            shoebill_types_string_from_cstr(
                "src/main.vit"
            )
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_path_valid(
            shoebill_types_string_empty()
        )
    );

    const uint8_t invalid_path[] = {
        'a', 0, 'b'
    };

    SB_PUBLIC_TEST(
        !shoebill_public_path_valid(
            shoebill_types_string_view(
                invalid_path,
                sizeof(invalid_path)
            )
        )
    );

    SB_PUBLIC_TEST(
        shoebill_public_is_32bit() ||
        shoebill_public_is_64bit()
    );

    SB_PUBLIC_TEST(
        shoebill_public_is_little_endian() ||
        shoebill_public_is_big_endian()
    );

    SB_PUBLIC_TEST(
        strcmp(
            shoebill_public_renderer_name(
                SHOEBILL_RENDERER_SOFTWARE
            ),
            "software"
        ) == 0
    );

    SB_PUBLIC_TEST(
        strcmp(
            shoebill_public_startup_name(
                SHOEBILL_STARTUP_RECOVERY
            ),
            "recovery"
        ) == 0
    );

    SB_PUBLIC_TEST(
        strcmp(
            shoebill_public_exit_name(
                SHOEBILL_EXIT_SUCCESS
            ),
            "success"
        ) == 0
    );

#undef SB_PUBLIC_TEST

    return failures;
}

/* ============================================================
 * Compile-time assertions
 * ============================================================ */

SHOEBILL_TYPES_ASSERT(
    CHAR_BIT == 8,
    "Shoebill requires eight-bit bytes"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(void *) == 4 ||
    sizeof(void *) == 8,
    "Unsupported pointer representation"
);

SHOEBILL_TYPES_ASSERT(
    sizeof(uint64_t) == 8,
    "Invalid capability representation"
);

SHOEBILL_TYPES_ASSERT(
    SHOEBILL_FEATURE_COUNT < 64,
    "Feature mask capacity exceeded"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(
        ShoebillProductInformation,
        struct_size
    ) == 0,
    "Invalid product information layout"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(
        ShoebillBuildInformation,
        abi_version
    ) == 4,
    "Invalid build information ABI"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(
        ShoebillApplicationConfiguration,
        abi_version
    ) == 4,
    "Invalid application configuration ABI"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(
        ShoebillPublicAbiInformation,
        abi_version
    ) == 4,
    "Invalid public ABI information layout"
);

SHOEBILL_TYPES_ASSERT(
    offsetof(
        ShoebillValidationReport,
        abi_version
    ) == 4,
    "Invalid validation report ABI"
);

/* ============================================================
 * C++ compatibility
 * ============================================================ */

#if defined(__cplusplus)
}
#endif

#endif /* SHOEBILL_H */
