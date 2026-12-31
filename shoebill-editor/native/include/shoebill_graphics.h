// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native graphics interface
 *
 * File: native/include/shoebill_graphics.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_GRAPHICS_H
#define SHOEBILL_GRAPHICS_H

#include "shoebill_abi.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

SHOEBILL_EXTERN_C_BEGIN

/* ============================================================
 * Version
 * ============================================================ */

#define SHOEBILL_GRAPHICS_ABI_VERSION UINT32_C(1)

#define SHOEBILL_GRAPHICS_VERSION_MAJOR 1
#define SHOEBILL_GRAPHICS_VERSION_MINOR 0
#define SHOEBILL_GRAPHICS_VERSION_PATCH 0

#define SHOEBILL_GRAPHICS_VERSION "1.0.0"

/* ============================================================
 * Default configuration
 * ============================================================ */

#define SHOEBILL_GRAPHICS_DEFAULT_WIDTH 1180
#define SHOEBILL_GRAPHICS_DEFAULT_HEIGHT 780

#define SHOEBILL_GRAPHICS_MIN_WIDTH 720
#define SHOEBILL_GRAPHICS_MIN_HEIGHT 480

#define SHOEBILL_GRAPHICS_MAX_WIDTH 16384
#define SHOEBILL_GRAPHICS_MAX_HEIGHT 16384

#define SHOEBILL_GRAPHICS_DEFAULT_DPI 96.0f
#define SHOEBILL_GRAPHICS_DEFAULT_SCALE 1.0f

#define SHOEBILL_GRAPHICS_MIN_SCALE 0.25f
#define SHOEBILL_GRAPHICS_MAX_SCALE 8.0f

#define SHOEBILL_GRAPHICS_DEFAULT_FPS 60
#define SHOEBILL_GRAPHICS_MAX_FPS 360

#define SHOEBILL_GRAPHICS_DEFAULT_FONT_SIZE 16.0f
#define SHOEBILL_GRAPHICS_MIN_FONT_SIZE 4.0f
#define SHOEBILL_GRAPHICS_MAX_FONT_SIZE 512.0f

#define SHOEBILL_GRAPHICS_MAX_TEXTURES 65536
#define SHOEBILL_GRAPHICS_MAX_SURFACES 65536
#define SHOEBILL_GRAPHICS_MAX_FONTS 128
#define SHOEBILL_GRAPHICS_MAX_WINDOWS 64
#define SHOEBILL_GRAPHICS_MAX_DISPLAYS 32

#define SHOEBILL_GRAPHICS_MAX_TEXT_LENGTH 16384
#define SHOEBILL_GRAPHICS_MAX_PATH_LENGTH 4096

#define SHOEBILL_GRAPHICS_MAX_CLIP_DEPTH 64
#define SHOEBILL_GRAPHICS_MAX_TRANSFORM_DEPTH 64

#define SHOEBILL_GRAPHICS_MAX_VERTICES 1048576
#define SHOEBILL_GRAPHICS_MAX_INDICES 3145728

#define SHOEBILL_GRAPHICS_INVALID_HANDLE UINT64_C(0)

/* ============================================================
 * ABI types
 * ============================================================ */

typedef int32_t ShoebillGraphicsStatus;
typedef int32_t ShoebillGraphicsBackend;
typedef int32_t ShoebillGraphicsEventType;

typedef uint64_t ShoebillWindowHandle;
typedef uint64_t ShoebillRendererHandle;
typedef uint64_t ShoebillSurfaceHandle;
typedef uint64_t ShoebillTextureHandle;
typedef uint64_t ShoebillFontHandle;
typedef uint64_t ShoebillDisplayHandle;
typedef uint64_t ShoebillGraphicsCapabilities;

struct vitte_string;

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_GRAPHICS_OK = 0,
    SHOEBILL_GRAPHICS_ERROR = -1,
    SHOEBILL_GRAPHICS_INVALID = -2,
    SHOEBILL_GRAPHICS_NO_MEMORY = -3,
    SHOEBILL_GRAPHICS_NOT_FOUND = -4,
    SHOEBILL_GRAPHICS_UNSUPPORTED = -5,
    SHOEBILL_GRAPHICS_NOT_INITIALIZED = -6,
    SHOEBILL_GRAPHICS_ALREADY_INITIALIZED = -7,
    SHOEBILL_GRAPHICS_OVERFLOW = -8,
    SHOEBILL_GRAPHICS_BUSY = -9,
    SHOEBILL_GRAPHICS_WRONG_THREAD = -10,
    SHOEBILL_GRAPHICS_DEVICE_LOST = -11,
    SHOEBILL_GRAPHICS_INVALID_HANDLE_ERROR = -12,
    SHOEBILL_GRAPHICS_BUFFER_TOO_SMALL = -13,
    SHOEBILL_GRAPHICS_TIMEOUT = -14,
    SHOEBILL_GRAPHICS_UNAVAILABLE = -15
};

/* ============================================================
 * Rendering backends
 * ============================================================ */

enum {
    SHOEBILL_GRAPHICS_BACKEND_UNKNOWN = 0,
    SHOEBILL_GRAPHICS_BACKEND_SOFTWARE = 1,
    SHOEBILL_GRAPHICS_BACKEND_OPENGL = 2,
    SHOEBILL_GRAPHICS_BACKEND_OPENGLES = 3,
    SHOEBILL_GRAPHICS_BACKEND_METAL = 4,
    SHOEBILL_GRAPHICS_BACKEND_VULKAN = 5,
    SHOEBILL_GRAPHICS_BACKEND_DIRECT3D11 = 6,
    SHOEBILL_GRAPHICS_BACKEND_DIRECT3D12 = 7,
    SHOEBILL_GRAPHICS_BACKEND_GPU = 8
};

/* ============================================================
 * Graphics capabilities
 * ============================================================ */

#define SHOEBILL_GRAPHICS_CAP_SOFTWARE \
    (UINT64_C(1) << 0)

#define SHOEBILL_GRAPHICS_CAP_HARDWARE \
    (UINT64_C(1) << 1)

#define SHOEBILL_GRAPHICS_CAP_TEXTURES \
    (UINT64_C(1) << 2)

#define SHOEBILL_GRAPHICS_CAP_RENDER_TARGETS \
    (UINT64_C(1) << 3)

#define SHOEBILL_GRAPHICS_CAP_ALPHA_BLEND \
    (UINT64_C(1) << 4)

#define SHOEBILL_GRAPHICS_CAP_CUSTOM_BLEND \
    (UINT64_C(1) << 5)

#define SHOEBILL_GRAPHICS_CAP_GEOMETRY \
    (UINT64_C(1) << 6)

#define SHOEBILL_GRAPHICS_CAP_CLIPPING \
    (UINT64_C(1) << 7)

#define SHOEBILL_GRAPHICS_CAP_VSYNC \
    (UINT64_C(1) << 8)

#define SHOEBILL_GRAPHICS_CAP_HIDPI \
    (UINT64_C(1) << 9)

#define SHOEBILL_GRAPHICS_CAP_MULTIPLE_WINDOWS \
    (UINT64_C(1) << 10)

#define SHOEBILL_GRAPHICS_CAP_MULTIPLE_DISPLAYS \
    (UINT64_C(1) << 11)

#define SHOEBILL_GRAPHICS_CAP_FONT_RENDERING \
    (UINT64_C(1) << 12)

#define SHOEBILL_GRAPHICS_CAP_FONT_KERNING \
    (UINT64_C(1) << 13)

#define SHOEBILL_GRAPHICS_CAP_UNICODE \
    (UINT64_C(1) << 14)

#define SHOEBILL_GRAPHICS_CAP_TEXT_SHAPING \
    (UINT64_C(1) << 15)

#define SHOEBILL_GRAPHICS_CAP_TEXTURE_ATLAS \
    (UINT64_C(1) << 16)

#define SHOEBILL_GRAPHICS_CAP_SCREENSHOT \
    (UINT64_C(1) << 17)

#define SHOEBILL_GRAPHICS_CAP_TRANSPARENT_WINDOW \
    (UINT64_C(1) << 18)

#define SHOEBILL_GRAPHICS_CAP_HDR \
    (UINT64_C(1) << 19)

#define SHOEBILL_GRAPHICS_CAP_DIRTY_RECTANGLES \
    (UINT64_C(1) << 20)

#define SHOEBILL_GRAPHICS_CAP_BATCH_RENDERING \
    (UINT64_C(1) << 21)

#define SHOEBILL_GRAPHICS_CAP_IME \
    (UINT64_C(1) << 22)

#define SHOEBILL_GRAPHICS_CAP_ACCESSIBILITY \
    (UINT64_C(1) << 23)

/* ============================================================
 * Window flags
 * ============================================================ */

#define SHOEBILL_WINDOW_RESIZABLE \
    (UINT64_C(1) << 0)

#define SHOEBILL_WINDOW_BORDERLESS \
    (UINT64_C(1) << 1)

#define SHOEBILL_WINDOW_FULLSCREEN \
    (UINT64_C(1) << 2)

#define SHOEBILL_WINDOW_HIDDEN \
    (UINT64_C(1) << 3)

#define SHOEBILL_WINDOW_MAXIMIZED \
    (UINT64_C(1) << 4)

#define SHOEBILL_WINDOW_MINIMIZED \
    (UINT64_C(1) << 5)

#define SHOEBILL_WINDOW_HIGH_DPI \
    (UINT64_C(1) << 6)

#define SHOEBILL_WINDOW_ALWAYS_ON_TOP \
    (UINT64_C(1) << 7)

#define SHOEBILL_WINDOW_TRANSPARENT \
    (UINT64_C(1) << 8)

#define SHOEBILL_WINDOW_UTILITY \
    (UINT64_C(1) << 9)

#define SHOEBILL_WINDOW_DEFAULT_FLAGS \
    (SHOEBILL_WINDOW_RESIZABLE | SHOEBILL_WINDOW_HIGH_DPI)

/* ============================================================
 * Renderer flags
 * ============================================================ */

#define SHOEBILL_RENDERER_SOFTWARE \
    (UINT64_C(1) << 0)

#define SHOEBILL_RENDERER_ACCELERATED \
    (UINT64_C(1) << 1)

#define SHOEBILL_RENDERER_VSYNC \
    (UINT64_C(1) << 2)

#define SHOEBILL_RENDERER_TARGET_TEXTURE \
    (UINT64_C(1) << 3)

#define SHOEBILL_RENDERER_BATCHING \
    (UINT64_C(1) << 4)

#define SHOEBILL_RENDERER_DEBUG \
    (UINT64_C(1) << 5)

/* ============================================================
 * Pixel formats
 *
 * Independent from SDL pixel-format identifiers.
 * ============================================================ */

enum {
    SHOEBILL_PIXEL_UNKNOWN = 0,
    SHOEBILL_PIXEL_RGBA8888 = 1,
    SHOEBILL_PIXEL_BGRA8888 = 2,
    SHOEBILL_PIXEL_ARGB8888 = 3,
    SHOEBILL_PIXEL_ABGR8888 = 4,
    SHOEBILL_PIXEL_RGB888 = 5,
    SHOEBILL_PIXEL_BGR888 = 6,
    SHOEBILL_PIXEL_RGB565 = 7,
    SHOEBILL_PIXEL_RGBA4444 = 8,
    SHOEBILL_PIXEL_A8 = 9,
    SHOEBILL_PIXEL_R8 = 10,
    SHOEBILL_PIXEL_RGBA16F = 11,
    SHOEBILL_PIXEL_RGBA32F = 12
};

/* ============================================================
 * Texture access
 * ============================================================ */

enum {
    SHOEBILL_TEXTURE_STATIC = 0,
    SHOEBILL_TEXTURE_STREAMING = 1,
    SHOEBILL_TEXTURE_TARGET = 2
};

/* ============================================================
 * Texture filtering
 * ============================================================ */

enum {
    SHOEBILL_FILTER_NEAREST = 0,
    SHOEBILL_FILTER_LINEAR = 1,
    SHOEBILL_FILTER_ANISOTROPIC = 2
};

/* ============================================================
 * Blending
 * ============================================================ */

enum {
    SHOEBILL_BLEND_NONE = 0,
    SHOEBILL_BLEND_ALPHA = 1,
    SHOEBILL_BLEND_ADD = 2,
    SHOEBILL_BLEND_MODULATE = 3,
    SHOEBILL_BLEND_MULTIPLY = 4,
    SHOEBILL_BLEND_PREMULTIPLIED = 5
};

/* ============================================================
 * Texture transformations
 * ============================================================ */

#define SHOEBILL_FLIP_NONE UINT32_C(0)
#define SHOEBILL_FLIP_HORIZONTAL UINT32_C(1)
#define SHOEBILL_FLIP_VERTICAL UINT32_C(2)

/* ============================================================
 * Font configuration
 * ============================================================ */

#define SHOEBILL_FONT_STYLE_NORMAL UINT32_C(0)
#define SHOEBILL_FONT_STYLE_BOLD UINT32_C(1)
#define SHOEBILL_FONT_STYLE_ITALIC UINT32_C(2)
#define SHOEBILL_FONT_STYLE_UNDERLINE UINT32_C(4)
#define SHOEBILL_FONT_STYLE_STRIKETHROUGH UINT32_C(8)

enum {
    SHOEBILL_FONT_HINTING_NORMAL = 0,
    SHOEBILL_FONT_HINTING_LIGHT = 1,
    SHOEBILL_FONT_HINTING_MONO = 2,
    SHOEBILL_FONT_HINTING_NONE = 3,
    SHOEBILL_FONT_HINTING_SUBPIXEL = 4
};

enum {
    SHOEBILL_FONT_RENDER_SOLID = 0,
    SHOEBILL_FONT_RENDER_BLENDED = 1,
    SHOEBILL_FONT_RENDER_SHADED = 2,
    SHOEBILL_FONT_RENDER_LCD = 3
};

/* ============================================================
 * Text alignment
 * ============================================================ */

enum {
    SHOEBILL_ALIGN_LEFT = 0,
    SHOEBILL_ALIGN_CENTER = 1,
    SHOEBILL_ALIGN_RIGHT = 2
};

enum {
    SHOEBILL_ALIGN_TOP = 0,
    SHOEBILL_ALIGN_MIDDLE = 1,
    SHOEBILL_ALIGN_BOTTOM = 2,
    SHOEBILL_ALIGN_BASELINE = 3
};

/* ============================================================
 * Mouse buttons
 * ============================================================ */

enum {
    SHOEBILL_MOUSE_LEFT = 1,
    SHOEBILL_MOUSE_MIDDLE = 2,
    SHOEBILL_MOUSE_RIGHT = 3,
    SHOEBILL_MOUSE_X1 = 4,
    SHOEBILL_MOUSE_X2 = 5
};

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

/* ============================================================
 * Native event identifiers
 *
 * Values 1-17 preserve the original SDL3 bridge identifiers.
 * ============================================================ */

enum {
    SHOEBILL_EVENT_NONE = 0,

    SHOEBILL_EVENT_QUIT = 1,
    SHOEBILL_EVENT_RESIZE = 2,
    SHOEBILL_EVENT_TEXT = 3,
    SHOEBILL_EVENT_SAVE = 4,
    SHOEBILL_EVENT_QUIT_KEY = 5,

    SHOEBILL_EVENT_LEFT = 6,
    SHOEBILL_EVENT_RIGHT = 7,
    SHOEBILL_EVENT_UP = 8,
    SHOEBILL_EVENT_DOWN = 9,

    SHOEBILL_EVENT_BACKSPACE = 10,
    SHOEBILL_EVENT_DELETE = 11,
    SHOEBILL_EVENT_ENTER = 12,
    SHOEBILL_EVENT_TAB = 13,

    SHOEBILL_EVENT_HOME = 14,
    SHOEBILL_EVENT_END = 15,
    SHOEBILL_EVENT_SAVE_AS = 16,
    SHOEBILL_EVENT_ESCAPE = 17,

    SHOEBILL_EVENT_KEY_DOWN = 18,
    SHOEBILL_EVENT_KEY_UP = 19,

    SHOEBILL_EVENT_MOUSE_MOVE = 20,
    SHOEBILL_EVENT_MOUSE_DOWN = 21,
    SHOEBILL_EVENT_MOUSE_UP = 22,
    SHOEBILL_EVENT_MOUSE_WHEEL = 23,

    SHOEBILL_EVENT_FOCUS_GAINED = 24,
    SHOEBILL_EVENT_FOCUS_LOST = 25,

    SHOEBILL_EVENT_WINDOW_MOVED = 26,
    SHOEBILL_EVENT_WINDOW_MINIMIZED = 27,
    SHOEBILL_EVENT_WINDOW_MAXIMIZED = 28,
    SHOEBILL_EVENT_WINDOW_RESTORED = 29,
    SHOEBILL_EVENT_WINDOW_EXPOSED = 30,

    SHOEBILL_EVENT_DISPLAY_CHANGED = 31,
    SHOEBILL_EVENT_DPI_CHANGED = 32,
    SHOEBILL_EVENT_THEME_CHANGED = 33,

    SHOEBILL_EVENT_FILE_DROP = 34,
    SHOEBILL_EVENT_TEXT_DROP = 35,

    SHOEBILL_EVENT_CLIPBOARD_CHANGED = 36,

    SHOEBILL_EVENT_IME_EDITING = 37,
    SHOEBILL_EVENT_IME_COMMIT = 38,

    SHOEBILL_EVENT_RENDERER_RESET = 39,
    SHOEBILL_EVENT_RENDER_TARGET_RESET = 40,

    SHOEBILL_EVENT_MOUSE_ENTER = 41,
    SHOEBILL_EVENT_MOUSE_LEAVE = 42,

    SHOEBILL_EVENT_WINDOW_CLOSE = 43,
    SHOEBILL_EVENT_USER = 44
};

/* ============================================================
 * Geometry
 * ============================================================ */

typedef struct ShoebillPoint {
    int32_t x;
    int32_t y;
} ShoebillPoint;

typedef struct ShoebillPointF {
    float x;
    float y;
} ShoebillPointF;

typedef struct ShoebillSize {
    int32_t width;
    int32_t height;
} ShoebillSize;

typedef struct ShoebillSizeF {
    float width;
    float height;
} ShoebillSizeF;

typedef struct ShoebillRect {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
} ShoebillRect;

typedef struct ShoebillRectF {
    float x;
    float y;
    float width;
    float height;
} ShoebillRectF;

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

typedef struct ShoebillTransform {
    float m11;
    float m12;
    float m21;
    float m22;
    float tx;
    float ty;
} ShoebillTransform;

/* ============================================================
 * Colors
 * ============================================================ */

typedef struct ShoebillColor {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} ShoebillColor;

typedef struct ShoebillColorF {
    float r;
    float g;
    float b;
    float a;
} ShoebillColorF;

typedef struct ShoebillGradientStop {
    float position;
    ShoebillColor color;
} ShoebillGradientStop;

#define SHOEBILL_COLOR_TRANSPARENT UINT32_C(0x00000000)
#define SHOEBILL_COLOR_BLACK UINT32_C(0x000000FF)
#define SHOEBILL_COLOR_WHITE UINT32_C(0xFFFFFFFF)
#define SHOEBILL_COLOR_RED UINT32_C(0xFF0000FF)
#define SHOEBILL_COLOR_GREEN UINT32_C(0x00FF00FF)
#define SHOEBILL_COLOR_BLUE UINT32_C(0x0000FFFF)
#define SHOEBILL_COLOR_YELLOW UINT32_C(0xFFFF00FF)
#define SHOEBILL_COLOR_CYAN UINT32_C(0x00FFFFFF)
#define SHOEBILL_COLOR_MAGENTA UINT32_C(0xFF00FFFF)

/* ============================================================
 * Vertex
 * ============================================================ */

typedef struct ShoebillVertex {
    ShoebillPointF position;
    ShoebillColorF color;
    ShoebillPointF texture_coordinate;
} ShoebillVertex;

/* ============================================================
 * Window configuration
 * ============================================================ */

typedef struct ShoebillWindowOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView title;

    int32_t x;
    int32_t y;

    int32_t width;
    int32_t height;

    int32_t minimum_width;
    int32_t minimum_height;

    int32_t maximum_width;
    int32_t maximum_height;

    uint64_t flags;

    uint64_t display_id;

    ShoebillBool centered;
    ShoebillBool visible;

    uint8_t reserved[6];

    uint64_t reserved_fields[8];
} ShoebillWindowOptions;

/* ============================================================
 * Window information
 * ============================================================ */

typedef struct ShoebillWindowInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;
    uint64_t display_id;

    int32_t x;
    int32_t y;

    int32_t width;
    int32_t height;

    int32_t pixel_width;
    int32_t pixel_height;

    float scale;
    float dpi;

    uint64_t flags;

    ShoebillBool focused;
    ShoebillBool visible;
    ShoebillBool minimized;
    ShoebillBool maximized;
    ShoebillBool fullscreen;

    uint8_t reserved[3];
} ShoebillWindowInformation;

/* ============================================================
 * Renderer configuration
 * ============================================================ */

typedef struct ShoebillRendererOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t preferred_backend;
    uint32_t blend_mode;

    uint64_t flags;

    int32_t logical_width;
    int32_t logical_height;

    int32_t vsync;
    int32_t target_fps;

    float scale_x;
    float scale_y;

    ShoebillColor clear_color;

    uint32_t reserved;

    uint64_t reserved_fields[8];
} ShoebillRendererOptions;

/* ============================================================
 * Renderer information
 * ============================================================ */

typedef struct ShoebillRendererInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;
    uint64_t window;

    uint32_t backend;
    uint32_t pixel_format;

    uint64_t capabilities;

    int32_t width;
    int32_t height;

    int32_t maximum_texture_width;
    int32_t maximum_texture_height;

    float scale_x;
    float scale_y;

    int32_t vsync;

    ShoebillBool accelerated;
    ShoebillBool software;
    ShoebillBool target_textures;

    uint8_t reserved[5];

    ShoebillStringView name;
} ShoebillRendererInformation;

/* ============================================================
 * Display information
 * ============================================================ */

typedef struct ShoebillDisplayInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;

    ShoebillRect bounds;
    ShoebillRect usable_bounds;

    int32_t pixel_width;
    int32_t pixel_height;

    float scale;
    float horizontal_dpi;
    float vertical_dpi;
    float refresh_rate;

    ShoebillBool primary;
    ShoebillBool high_dpi;
    ShoebillBool hdr;

    uint8_t reserved[5];

    ShoebillStringView name;
} ShoebillDisplayInformation;

/* ============================================================
 * Surface information
 * ============================================================ */

typedef struct ShoebillSurfaceInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;

    int32_t width;
    int32_t height;
    int32_t pitch;

    uint32_t format;

    uint64_t byte_length;

    ShoebillBool locked;

    uint8_t reserved[7];
} ShoebillSurfaceInformation;

/* ============================================================
 * Texture configuration
 * ============================================================ */

typedef struct ShoebillTextureOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t width;
    int32_t height;

    uint32_t format;
    uint32_t access;

    uint32_t filtering;
    uint32_t blend_mode;

    ShoebillColor modulation;

    uint32_t reserved;

    uint64_t reserved_fields[4];
} ShoebillTextureOptions;

/* ============================================================
 * Texture information
 * ============================================================ */

typedef struct ShoebillTextureInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t handle;
    uint64_t renderer;

    int32_t width;
    int32_t height;

    uint32_t format;
    uint32_t access;
    uint32_t filtering;
    uint32_t blend_mode;

    uint64_t estimated_bytes;

    ShoebillColor modulation;

    ShoebillBool locked;

    uint8_t reserved[3];
} ShoebillTextureInformation;

/* ============================================================
 * Pixel buffer
 *
 * Borrowed memory. Invalidated when unlocked or destroyed.
 * ============================================================ */

typedef struct ShoebillPixelBuffer {
    uint32_t struct_size;
    uint32_t abi_version;

    uint8_t *pixels;

    uint64_t length;

    int32_t width;
    int32_t height;
    int32_t pitch;

    uint32_t format;
} ShoebillPixelBuffer;

/* ============================================================
 * Font configuration
 * ============================================================ */

typedef struct ShoebillFontOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView path;

    float point_size;

    uint32_t horizontal_dpi;
    uint32_t vertical_dpi;

    uint32_t style;
    uint32_t hinting;
    uint32_t render_mode;

    int32_t outline;

    ShoebillBool kerning;
    ShoebillBool monospace_required;

    uint8_t reserved[6];

    uint64_t reserved_fields[4];
} ShoebillFontOptions;

/* ============================================================
 * Font metrics
 * ============================================================ */

typedef struct ShoebillFontMetrics {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t height;
    int32_t ascent;
    int32_t descent;
    int32_t line_skip;

    int32_t cell_width;
    int32_t space_width;

    int32_t underline_position;
    int32_t underline_thickness;

    float point_size;

    ShoebillBool monospace;
    ShoebillBool scalable;

    uint8_t reserved[6];
} ShoebillFontMetrics;

/* ============================================================
 * Glyph metrics
 * ============================================================ */

typedef struct ShoebillGlyphMetrics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t codepoint;

    int32_t minimum_x;
    int32_t maximum_x;
    int32_t minimum_y;
    int32_t maximum_y;

    int32_t advance;

    ShoebillBool available;

    uint8_t reserved[7];
} ShoebillGlyphMetrics;

/* ============================================================
 * Text metrics
 * ============================================================ */

typedef struct ShoebillTextMetrics {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t width;
    int32_t height;

    int32_t ascent;
    int32_t descent;

    int32_t line_count;

    uint32_t reserved;

    uint64_t byte_count;
    uint64_t codepoint_count;
} ShoebillTextMetrics;

/* ============================================================
 * Text rendering options
 * ============================================================ */

typedef struct ShoebillTextOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t font;

    ShoebillColor foreground;
    ShoebillColor background;

    uint32_t horizontal_alignment;
    uint32_t vertical_alignment;

    uint32_t render_mode;
    uint32_t tab_width;

    int32_t wrap_width;
    int32_t maximum_lines;

    float line_spacing;
    float letter_spacing;

    ShoebillBool wrap;
    ShoebillBool ellipsis;
    ShoebillBool clip;

    uint8_t reserved[5];
} ShoebillTextOptions;

/* ============================================================
 * Texture atlas entry
 * ============================================================ */

typedef struct ShoebillAtlasEntry {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t identifier;
    uint64_t texture;

    ShoebillRect bounds;

    float u0;
    float v0;
    float u1;
    float v1;

    uint64_t last_used_frame;
} ShoebillAtlasEntry;

/* ============================================================
 * Editor glyph cache entry
 * ============================================================ */

typedef struct ShoebillCachedGlyph {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t font;
    uint64_t texture;

    uint32_t codepoint;
    uint32_t style;

    ShoebillRect bounds;

    int32_t advance;
    int32_t bearing_x;
    int32_t bearing_y;

    uint32_t reserved;

    uint64_t last_used_frame;
} ShoebillCachedGlyph;

/* ============================================================
 * Graphics event
 * ============================================================ */

typedef struct ShoebillGraphicsEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    uint32_t type;
    uint32_t modifiers;

    uint64_t window;

    int64_t timestamp_ns;

    int32_t keycode;
    int32_t scancode;

    uint32_t mouse_button;
    uint32_t click_count;

    float mouse_x;
    float mouse_y;

    float mouse_delta_x;
    float mouse_delta_y;

    float wheel_x;
    float wheel_y;

    int32_t window_x;
    int32_t window_y;

    int32_t width;
    int32_t height;

    float scale;

    int32_t ime_start;
    int32_t ime_length;

    ShoebillBool pressed;
    ShoebillBool repeat;

    uint8_t reserved[6];

    ShoebillStringView text;

    uint64_t user_code;
    uint64_t reserved_fields[4];
} ShoebillGraphicsEvent;

/* ============================================================
 * Frame statistics
 * ============================================================ */

typedef struct ShoebillFrameStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t frame_number;

    int64_t frame_start_ns;
    int64_t frame_end_ns;

    int64_t update_duration_ns;
    int64_t render_duration_ns;
    int64_t present_duration_ns;

    double frame_time_ms;
    double frames_per_second;

    uint64_t draw_calls;
    uint64_t vertices;
    uint64_t triangles;

    uint64_t texture_switches;
    uint64_t font_draws;

    uint64_t glyph_cache_hits;
    uint64_t glyph_cache_misses;

    uint64_t dirty_rectangles;
    uint64_t rendered_pixels;
} ShoebillFrameStatistics;

/* ============================================================
 * Global graphics statistics
 * ============================================================ */

typedef struct ShoebillGraphicsStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t frames_rendered;
    uint64_t frames_dropped;

    uint64_t total_draw_calls;
    uint64_t total_vertices;
    uint64_t total_triangles;

    uint64_t windows_created;
    uint64_t windows_destroyed;

    uint64_t textures_created;
    uint64_t textures_destroyed;

    uint64_t surfaces_created;
    uint64_t surfaces_destroyed;

    uint64_t fonts_loaded;
    uint64_t fonts_released;

    uint64_t texture_memory_bytes;
    uint64_t surface_memory_bytes;
    uint64_t font_memory_bytes;

    uint64_t peak_texture_memory_bytes;
    uint64_t peak_surface_memory_bytes;

    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t cache_evictions;

    uint64_t events_processed;
    uint64_t renderer_resets;

    uint64_t errors;

    double average_frame_time_ms;
    double minimum_frame_time_ms;
    double maximum_frame_time_ms;

    uint64_t reserved[8];
} ShoebillGraphicsStatistics;

/* ============================================================
 * Original SDL3 bridge ABI
 *
 * Preserve existing public native symbols.
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_init(void);

SHOEBILL_API void SHOEBILL_CALL
shoebill_native_shutdown(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_window_size(
    int32_t *width,
    int32_t *height
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_font_metrics(
    int32_t *cell_width,
    int32_t *line_height
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_renderer_name(
    uint8_t *output,
    int32_t capacity
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_wait_event(
    int32_t *kind,
    uint8_t *text,
    int32_t capacity,
    int32_t *text_length
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_begin_frame(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_fill_rect(
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t height,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_bytes(
    const uint8_t *text,
    int32_t length,
    int32_t x,
    int32_t y,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_bytes_clipped(
    const uint8_t *text,
    int32_t length,
    int32_t x,
    int32_t y,
    int32_t clip_width,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_string(
    const struct vitte_string *text,
    int32_t x,
    int32_t y,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_string_clipped(
    const struct vitte_string *text,
    int32_t x,
    int32_t y,
    int32_t clip_width,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_number(
    int32_t value,
    int32_t x,
    int32_t y,
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_draw_logo(
    int32_t x,
    int32_t y,
    int32_t size
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_native_present(void);

/* ============================================================
 * Extended graphics API
 *
 * Function-pointer interface for future graphics backends.
 * NULL operations indicate unavailable functionality.
 * ============================================================ */

typedef struct ShoebillGraphicsApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    /* Lifecycle */

    int32_t (SHOEBILL_CALL *initialize)(
        void *context
    );

    void (SHOEBILL_CALL *shutdown)(
        void *context
    );

    uint64_t (SHOEBILL_CALL *capabilities)(
        void *context
    );

    /* Window management */

    int32_t (SHOEBILL_CALL *window_create)(
        void *context,
        const ShoebillWindowOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *window_destroy)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_information)(
        void *context,
        uint64_t window,
        ShoebillWindowInformation *output
    );

    int32_t (SHOEBILL_CALL *window_set_title)(
        void *context,
        uint64_t window,
        ShoebillStringView title
    );

    int32_t (SHOEBILL_CALL *window_set_size)(
        void *context,
        uint64_t window,
        int32_t width,
        int32_t height
    );

    int32_t (SHOEBILL_CALL *window_set_position)(
        void *context,
        uint64_t window,
        int32_t x,
        int32_t y
    );

    int32_t (SHOEBILL_CALL *window_show)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_hide)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_maximize)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_minimize)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_restore)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *window_fullscreen)(
        void *context,
        uint64_t window,
        bool enabled
    );

    int32_t (SHOEBILL_CALL *window_set_icon)(
        void *context,
        uint64_t window,
        uint64_t surface
    );

    /* Displays */

    uint32_t (SHOEBILL_CALL *display_count)(
        void *context
    );

    int32_t (SHOEBILL_CALL *display_information)(
        void *context,
        uint32_t index,
        ShoebillDisplayInformation *output
    );

    /* Renderer */

    int32_t (SHOEBILL_CALL *renderer_create)(
        void *context,
        uint64_t window,
        const ShoebillRendererOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *renderer_destroy)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *renderer_information)(
        void *context,
        uint64_t renderer,
        ShoebillRendererInformation *output
    );

    int32_t (SHOEBILL_CALL *renderer_set_vsync)(
        void *context,
        uint64_t renderer,
        int32_t interval
    );

    int32_t (SHOEBILL_CALL *renderer_set_scale)(
        void *context,
        uint64_t renderer,
        float scale_x,
        float scale_y
    );

    int32_t (SHOEBILL_CALL *renderer_set_viewport)(
        void *context,
        uint64_t renderer,
        const ShoebillRect *viewport
    );

    int32_t (SHOEBILL_CALL *renderer_set_blend)(
        void *context,
        uint64_t renderer,
        uint32_t blend_mode
    );

    int32_t (SHOEBILL_CALL *renderer_set_target)(
        void *context,
        uint64_t renderer,
        uint64_t texture
    );

    /* Frame management */

    int32_t (SHOEBILL_CALL *begin_frame)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *clear)(
        void *context,
        uint64_t renderer,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *present)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *flush)(
        void *context,
        uint64_t renderer
    );

    /* Primitive rendering */

    int32_t (SHOEBILL_CALL *draw_point)(
        void *context,
        uint64_t renderer,
        ShoebillPointF point,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_line)(
        void *context,
        uint64_t renderer,
        ShoebillPointF start,
        ShoebillPointF end,
        float thickness,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_lines)(
        void *context,
        uint64_t renderer,
        const ShoebillPointF *points,
        uint64_t count,
        float thickness,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_rect)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *rect,
        float thickness,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_rect)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *rect,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_rects)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *rects,
        uint64_t count,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_rounded_rect)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *rect,
        float radius,
        float thickness,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_rounded_rect)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *rect,
        float radius,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_circle)(
        void *context,
        uint64_t renderer,
        ShoebillPointF center,
        float radius,
        float thickness,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_circle)(
        void *context,
        uint64_t renderer,
        ShoebillPointF center,
        float radius,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_ellipse)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *bounds,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *fill_triangle)(
        void *context,
        uint64_t renderer,
        ShoebillPointF a,
        ShoebillPointF b,
        ShoebillPointF c,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *draw_geometry)(
        void *context,
        uint64_t renderer,
        uint64_t texture,
        const ShoebillVertex *vertices,
        uint64_t vertex_count,
        const uint32_t *indices,
        uint64_t index_count
    );

    int32_t (SHOEBILL_CALL *fill_gradient)(
        void *context,
        uint64_t renderer,
        const ShoebillRectF *bounds,
        ShoebillPointF start,
        ShoebillPointF end,
        const ShoebillGradientStop *stops,
        uint32_t stop_count
    );

    /* Clipping */

    int32_t (SHOEBILL_CALL *clip_set)(
        void *context,
        uint64_t renderer,
        const ShoebillRect *rect
    );

    int32_t (SHOEBILL_CALL *clip_get)(
        void *context,
        uint64_t renderer,
        ShoebillRect *output
    );

    int32_t (SHOEBILL_CALL *clip_push)(
        void *context,
        uint64_t renderer,
        const ShoebillRect *rect
    );

    int32_t (SHOEBILL_CALL *clip_pop)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *clip_reset)(
        void *context,
        uint64_t renderer
    );

    /* Transformations */

    int32_t (SHOEBILL_CALL *transform_set)(
        void *context,
        uint64_t renderer,
        const ShoebillTransform *transform
    );

    int32_t (SHOEBILL_CALL *transform_push)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *transform_pop)(
        void *context,
        uint64_t renderer
    );

    int32_t (SHOEBILL_CALL *transform_reset)(
        void *context,
        uint64_t renderer
    );

    /* Surfaces */

    int32_t (SHOEBILL_CALL *surface_create)(
        void *context,
        int32_t width,
        int32_t height,
        uint32_t format,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *surface_load)(
        void *context,
        ShoebillStringView path,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *surface_load_memory)(
        void *context,
        const uint8_t *data,
        uint64_t length,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *surface_destroy)(
        void *context,
        uint64_t surface
    );

    int32_t (SHOEBILL_CALL *surface_information)(
        void *context,
        uint64_t surface,
        ShoebillSurfaceInformation *output
    );

    int32_t (SHOEBILL_CALL *surface_lock)(
        void *context,
        uint64_t surface,
        ShoebillPixelBuffer *output
    );

    int32_t (SHOEBILL_CALL *surface_unlock)(
        void *context,
        uint64_t surface
    );

    int32_t (SHOEBILL_CALL *surface_fill)(
        void *context,
        uint64_t surface,
        const ShoebillRect *rect,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *surface_blit)(
        void *context,
        uint64_t source,
        const ShoebillRect *source_rect,
        uint64_t destination,
        const ShoebillRect *destination_rect
    );

    int32_t (SHOEBILL_CALL *surface_convert)(
        void *context,
        uint64_t surface,
        uint32_t format,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *surface_save)(
        void *context,
        uint64_t surface,
        ShoebillStringView path
    );

    /* Textures */

    int32_t (SHOEBILL_CALL *texture_create)(
        void *context,
        uint64_t renderer,
        const ShoebillTextureOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *texture_from_surface)(
        void *context,
        uint64_t renderer,
        uint64_t surface,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *texture_destroy)(
        void *context,
        uint64_t texture
    );

    int32_t (SHOEBILL_CALL *texture_information)(
        void *context,
        uint64_t texture,
        ShoebillTextureInformation *output
    );

    int32_t (SHOEBILL_CALL *texture_update)(
        void *context,
        uint64_t texture,
        const ShoebillRect *rect,
        const uint8_t *pixels,
        uint64_t length,
        int32_t pitch
    );

    int32_t (SHOEBILL_CALL *texture_lock)(
        void *context,
        uint64_t texture,
        const ShoebillRect *rect,
        ShoebillPixelBuffer *output
    );

    int32_t (SHOEBILL_CALL *texture_unlock)(
        void *context,
        uint64_t texture
    );

    int32_t (SHOEBILL_CALL *texture_set_filter)(
        void *context,
        uint64_t texture,
        uint32_t filter
    );

    int32_t (SHOEBILL_CALL *texture_set_blend)(
        void *context,
        uint64_t texture,
        uint32_t blend_mode
    );

    int32_t (SHOEBILL_CALL *texture_set_modulation)(
        void *context,
        uint64_t texture,
        ShoebillColor color
    );

    int32_t (SHOEBILL_CALL *texture_draw)(
        void *context,
        uint64_t renderer,
        uint64_t texture,
        const ShoebillRectF *source,
        const ShoebillRectF *destination
    );

    int32_t (SHOEBILL_CALL *texture_draw_rotated)(
        void *context,
        uint64_t renderer,
        uint64_t texture,
        const ShoebillRectF *source,
        const ShoebillRectF *destination,
        double angle,
        const ShoebillPointF *center,
        uint32_t flip
    );

    /* Fonts */

    int32_t (SHOEBILL_CALL *font_open)(
        void *context,
        const ShoebillFontOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *font_close)(
        void *context,
        uint64_t font
    );

    int32_t (SHOEBILL_CALL *font_retain)(
        void *context,
        uint64_t font
    );

    int32_t (SHOEBILL_CALL *font_metrics)(
        void *context,
        uint64_t font,
        ShoebillFontMetrics *output
    );

    int32_t (SHOEBILL_CALL *font_glyph_metrics)(
        void *context,
        uint64_t font,
        uint32_t codepoint,
        ShoebillGlyphMetrics *output
    );

    bool (SHOEBILL_CALL *font_has_glyph)(
        void *context,
        uint64_t font,
        uint32_t codepoint
    );

    int32_t (SHOEBILL_CALL *font_kerning)(
        void *context,
        uint64_t font,
        uint32_t left,
        uint32_t right,
        int32_t *output
    );

    /* Text */

    int32_t (SHOEBILL_CALL *text_measure)(
        void *context,
        uint64_t font,
        ShoebillStringView text,
        ShoebillTextMetrics *output
    );

    int32_t (SHOEBILL_CALL *text_measure_wrapped)(
        void *context,
        uint64_t font,
        ShoebillStringView text,
        int32_t width,
        ShoebillTextMetrics *output
    );

    int32_t (SHOEBILL_CALL *text_draw)(
        void *context,
        uint64_t renderer,
        ShoebillStringView text,
        ShoebillPointF position,
        const ShoebillTextOptions *options
    );

    int32_t (SHOEBILL_CALL *text_draw_box)(
        void *context,
        uint64_t renderer,
        ShoebillStringView text,
        const ShoebillRectF *bounds,
        const ShoebillTextOptions *options
    );

    int32_t (SHOEBILL_CALL *text_render_surface)(
        void *context,
        ShoebillStringView text,
        const ShoebillTextOptions *options,
        uint64_t *output
    );

    int32_t (SHOEBILL_CALL *glyph_draw)(
        void *context,
        uint64_t renderer,
        uint64_t font,
        uint32_t codepoint,
        ShoebillPointF position,
        ShoebillColor color
    );

    /* Events */

    int32_t (SHOEBILL_CALL *poll_event)(
        void *context,
        ShoebillGraphicsEvent *output
    );

    int32_t (SHOEBILL_CALL *wait_event)(
        void *context,
        int64_t timeout_ms,
        ShoebillGraphicsEvent *output
    );

    int32_t (SHOEBILL_CALL *text_input_start)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *text_input_stop)(
        void *context,
        uint64_t window
    );

    int32_t (SHOEBILL_CALL *text_input_area)(
        void *context,
        uint64_t window,
        const ShoebillRect *rect,
        int32_t cursor
    );

    /* Screenshot and readback */

    int32_t (SHOEBILL_CALL *read_pixels)(
        void *context,
        uint64_t renderer,
        const ShoebillRect *rect,
        uint64_t *surface
    );

    int32_t (SHOEBILL_CALL *screenshot)(
        void *context,
        uint64_t renderer,
        ShoebillStringView path
    );

    /* Statistics */

    int32_t (SHOEBILL_CALL *frame_statistics)(
        void *context,
        uint64_t renderer,
        ShoebillFrameStatistics *output
    );

    int32_t (SHOEBILL_CALL *statistics)(
        void *context,
        ShoebillGraphicsStatistics *output
    );

    int32_t (SHOEBILL_CALL *reset_statistics)(
        void *context
    );

    int32_t (SHOEBILL_CALL *last_status)(
        void *context
    );

    const char *(SHOEBILL_CALL *last_error)(
        void *context
    );

    void *reserved[32];

} ShoebillGraphicsApi;

/* ============================================================
 * ABI field availability
 * ============================================================ */

#define SHOEBILL_GRAPHICS_API_HAS(api, field) \
    ((api) != NULL && \
     (api)->struct_size >= \
         offsetof(ShoebillGraphicsApi, field) + \
         sizeof((api)->field) && \
     (api)->field != NULL)

/* ============================================================
 * Status helpers
 * ============================================================ */

static inline bool
shoebill_graphics_status_ok(int32_t status)
{
    return status == SHOEBILL_GRAPHICS_OK;
}

static inline bool
shoebill_graphics_status_failed(int32_t status)
{
    return status < 0;
}

static inline bool
shoebill_graphics_handle_valid(uint64_t handle)
{
    return handle != SHOEBILL_GRAPHICS_INVALID_HANDLE;
}

static inline bool
shoebill_graphics_has_capability(
    uint64_t capabilities,
    uint64_t required
)
{
    return (capabilities & required) == required;
}

/* ============================================================
 * Numeric helpers
 * ============================================================ */

static inline int32_t
shoebill_graphics_clamp_i32(
    int32_t value,
    int32_t minimum,
    int32_t maximum
)
{
    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

static inline float
shoebill_graphics_clamp_f32(
    float value,
    float minimum,
    float maximum
)
{
    if (!(value >= minimum)) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

static inline float
shoebill_graphics_lerp(
    float a,
    float b,
    float amount
)
{
    return a + (b - a) * amount;
}

static inline int32_t
shoebill_graphics_saturate_i64(int64_t value)
{
    if (value > INT32_MAX) {
        return INT32_MAX;
    }

    if (value < INT32_MIN) {
        return INT32_MIN;
    }

    return (int32_t)value;
}

/* ============================================================
 * Color construction
 * ============================================================ */

static inline ShoebillColor
shoebill_color_rgba(
    uint8_t r,
    uint8_t g,
    uint8_t b,
    uint8_t a
)
{
    ShoebillColor color;

    color.r = r;
    color.g = g;
    color.b = b;
    color.a = a;

    return color;
}

static inline ShoebillColor
shoebill_color_rgb(
    uint8_t r,
    uint8_t g,
    uint8_t b
)
{
    return shoebill_color_rgba(r, g, b, 255);
}

static inline ShoebillColor
shoebill_color_from_rgba32(uint32_t value)
{
    return shoebill_color_rgba(
        (uint8_t)(value >> 24),
        (uint8_t)(value >> 16),
        (uint8_t)(value >> 8),
        (uint8_t)value
    );
}

static inline uint32_t
shoebill_color_to_rgba32(ShoebillColor color)
{
    return ((uint32_t)color.r << 24) |
           ((uint32_t)color.g << 16) |
           ((uint32_t)color.b << 8) |
           (uint32_t)color.a;
}

static inline ShoebillColor
shoebill_color_from_argb32(uint32_t value)
{
    return shoebill_color_rgba(
        (uint8_t)(value >> 16),
        (uint8_t)(value >> 8),
        (uint8_t)value,
        (uint8_t)(value >> 24)
    );
}

static inline uint32_t
shoebill_color_to_argb32(ShoebillColor color)
{
    return ((uint32_t)color.a << 24) |
           ((uint32_t)color.r << 16) |
           ((uint32_t)color.g << 8) |
           (uint32_t)color.b;
}

static inline bool
shoebill_color_equal(
    ShoebillColor a,
    ShoebillColor b
)
{
    return a.r == b.r &&
           a.g == b.g &&
           a.b == b.b &&
           a.a == b.a;
}

static inline ShoebillColor
shoebill_color_with_alpha(
    ShoebillColor color,
    uint8_t alpha
)
{
    color.a = alpha;

    return color;
}

static inline ShoebillColor
shoebill_color_invert(ShoebillColor color)
{
    color.r = (uint8_t)(255 - color.r);
    color.g = (uint8_t)(255 - color.g);
    color.b = (uint8_t)(255 - color.b);

    return color;
}

static inline ShoebillColor
shoebill_color_grayscale(ShoebillColor color)
{
    uint32_t luminance =
        54u * color.r +
        183u * color.g +
        19u * color.b;

    uint8_t gray =
        (uint8_t)((luminance + 128u) >> 8);

    return shoebill_color_rgba(
        gray,
        gray,
        gray,
        color.a
    );
}

static inline ShoebillColorF
shoebill_color_to_float(ShoebillColor color)
{
    ShoebillColorF result;

    result.r = color.r / 255.0f;
    result.g = color.g / 255.0f;
    result.b = color.b / 255.0f;
    result.a = color.a / 255.0f;

    return result;
}

static inline uint8_t
shoebill_color_float_channel(float value)
{
    value = shoebill_graphics_clamp_f32(
        value,
        0.0f,
        1.0f
    );

    return (uint8_t)(value * 255.0f + 0.5f);
}

static inline ShoebillColor
shoebill_color_from_float(ShoebillColorF color)
{
    return shoebill_color_rgba(
        shoebill_color_float_channel(color.r),
        shoebill_color_float_channel(color.g),
        shoebill_color_float_channel(color.b),
        shoebill_color_float_channel(color.a)
    );
}

/* ============================================================
 * Color interpolation
 * ============================================================ */

static inline ShoebillColor
shoebill_color_mix(
    ShoebillColor a,
    ShoebillColor b,
    float amount
)
{
    amount = shoebill_graphics_clamp_f32(
        amount,
        0.0f,
        1.0f
    );

    ShoebillColorF af =
        shoebill_color_to_float(a);

    ShoebillColorF bf =
        shoebill_color_to_float(b);

    ShoebillColorF result;

    result.r = shoebill_graphics_lerp(
        af.r, bf.r, amount
    );

    result.g = shoebill_graphics_lerp(
        af.g, bf.g, amount
    );

    result.b = shoebill_graphics_lerp(
        af.b, bf.b, amount
    );

    result.a = shoebill_graphics_lerp(
        af.a, bf.a, amount
    );

    return shoebill_color_from_float(result);
}

static inline ShoebillColor
shoebill_color_lighten(
    ShoebillColor color,
    float amount
)
{
    ShoebillColor white =
        shoebill_color_rgba(
            255, 255, 255, color.a
        );

    return shoebill_color_mix(
        color,
        white,
        amount
    );
}

static inline ShoebillColor
shoebill_color_darken(
    ShoebillColor color,
    float amount
)
{
    ShoebillColor black =
        shoebill_color_rgba(
            0, 0, 0, color.a
        );

    return shoebill_color_mix(
        color,
        black,
        amount
    );
}

static inline ShoebillColor
shoebill_color_premultiply(ShoebillColor color)
{
    uint32_t alpha = color.a;

    color.r = (uint8_t)(
        (color.r * alpha + 127u) / 255u
    );

    color.g = (uint8_t)(
        (color.g * alpha + 127u) / 255u
    );

    color.b = (uint8_t)(
        (color.b * alpha + 127u) / 255u
    );

    return color;
}

static inline ShoebillColor
shoebill_color_blend_over(
    ShoebillColor source,
    ShoebillColor destination
)
{
    ShoebillColorF s =
        shoebill_color_to_float(source);

    ShoebillColorF d =
        shoebill_color_to_float(destination);

    ShoebillColorF result;

    result.a = s.a + d.a * (1.0f - s.a);

    if (result.a <= 0.0f) {
        return shoebill_color_rgba(0, 0, 0, 0);
    }

    float remaining = d.a * (1.0f - s.a);

    result.r =
        (s.r * s.a + d.r * remaining) / result.a;

    result.g =
        (s.g * s.a + d.g * remaining) / result.a;

    result.b =
        (s.b * s.a + d.b * remaining) / result.a;

    return shoebill_color_from_float(result);
}

/* ============================================================
 * Color contrast and accessibility
 * ============================================================ */

static inline double
shoebill_color_srgb_to_linear(double channel)
{
    if (channel <= 0.04045) {
        return channel / 12.92;
    }

    return pow(
        (channel + 0.055) / 1.055,
        2.4
    );
}

static inline double
shoebill_color_relative_luminance(
    ShoebillColor color
)
{
    double r = shoebill_color_srgb_to_linear(
        color.r / 255.0
    );

    double g = shoebill_color_srgb_to_linear(
        color.g / 255.0
    );

    double b = shoebill_color_srgb_to_linear(
        color.b / 255.0
    );

    return 0.2126 * r +
           0.7152 * g +
           0.0722 * b;
}

static inline double
shoebill_color_contrast_ratio(
    ShoebillColor a,
    ShoebillColor b
)
{
    double la =
        shoebill_color_relative_luminance(a);

    double lb =
        shoebill_color_relative_luminance(b);

    double lighter = la > lb ? la : lb;
    double darker = la < lb ? la : lb;

    return (lighter + 0.05) /
           (darker + 0.05);
}

static inline bool
shoebill_color_contrast_aa(
    ShoebillColor foreground,
    ShoebillColor background
)
{
    return shoebill_color_contrast_ratio(
        foreground,
        background
    ) >= 4.5;
}

static inline bool
shoebill_color_contrast_aaa(
    ShoebillColor foreground,
    ShoebillColor background
)
{
    return shoebill_color_contrast_ratio(
        foreground,
        background
    ) >= 7.0;
}

static inline ShoebillColor
shoebill_color_readable_foreground(
    ShoebillColor background
)
{
    ShoebillColor black =
        shoebill_color_rgb(0, 0, 0);

    ShoebillColor white =
        shoebill_color_rgb(255, 255, 255);

    double cb = shoebill_color_contrast_ratio(
        black,
        background
    );

    double cw = shoebill_color_contrast_ratio(
        white,
        background
    );

    return cb >= cw ? black : white;
}

/* ============================================================
 * Geometry construction
 * ============================================================ */

static inline ShoebillPoint
shoebill_point(int32_t x, int32_t y)
{
    ShoebillPoint result;

    result.x = x;
    result.y = y;

    return result;
}

static inline ShoebillPointF
shoebill_point_f(float x, float y)
{
    ShoebillPointF result;

    result.x = x;
    result.y = y;

    return result;
}

static inline ShoebillSize
shoebill_size(int32_t width, int32_t height)
{
    ShoebillSize result;

    result.width = width;
    result.height = height;

    return result;
}

static inline ShoebillRect
shoebill_rect(
    int32_t x,
    int32_t y,
    int32_t width,
    int32_t height
)
{
    ShoebillRect result;

    result.x = x;
    result.y = y;
    result.width = width;
    result.height = height;

    return result;
}

static inline ShoebillRectF
shoebill_rect_f(
    float x,
    float y,
    float width,
    float height
)
{
    ShoebillRectF result;

    result.x = x;
    result.y = y;
    result.width = width;
    result.height = height;

    return result;
}

/* ============================================================
 * Geometry validation
 * ============================================================ */

static inline bool
shoebill_size_valid(ShoebillSize size)
{
    return size.width > 0 &&
           size.height > 0;
}

static inline bool
shoebill_rect_valid(ShoebillRect rect)
{
    return rect.width >= 0 &&
           rect.height >= 0;
}

static inline bool
shoebill_rect_empty(ShoebillRect rect)
{
    return rect.width <= 0 ||
           rect.height <= 0;
}

static inline bool
shoebill_rect_f_valid(ShoebillRectF rect)
{
    return isfinite(rect.x) &&
           isfinite(rect.y) &&
           isfinite(rect.width) &&
           isfinite(rect.height) &&
           rect.width >= 0.0f &&
           rect.height >= 0.0f;
}

static inline int64_t
shoebill_rect_right(ShoebillRect rect)
{
    return (int64_t)rect.x + rect.width;
}

static inline int64_t
shoebill_rect_bottom(ShoebillRect rect)
{
    return (int64_t)rect.y + rect.height;
}

static inline uint64_t
shoebill_rect_area(ShoebillRect rect)
{
    if (shoebill_rect_empty(rect)) {
        return 0;
    }

    return (uint64_t)rect.width *
           (uint64_t)rect.height;
}

static inline bool
shoebill_rect_equal(
    ShoebillRect a,
    ShoebillRect b
)
{
    return a.x == b.x &&
           a.y == b.y &&
           a.width == b.width &&
           a.height == b.height;
}

static inline bool
shoebill_rect_contains_point(
    ShoebillRect rect,
    ShoebillPoint point
)
{
    if (shoebill_rect_empty(rect)) {
        return false;
    }

    return point.x >= rect.x &&
           point.y >= rect.y &&
           (int64_t)point.x <
               shoebill_rect_right(rect) &&
           (int64_t)point.y <
               shoebill_rect_bottom(rect);
}

static inline bool
shoebill_rect_contains_rect(
    ShoebillRect outer,
    ShoebillRect inner
)
{
    if (!shoebill_rect_valid(outer) ||
        !shoebill_rect_valid(inner)) {
        return false;
    }

    return inner.x >= outer.x &&
           inner.y >= outer.y &&
           shoebill_rect_right(inner) <=
               shoebill_rect_right(outer) &&
           shoebill_rect_bottom(inner) <=
               shoebill_rect_bottom(outer);
}

static inline bool
shoebill_rect_intersects(
    ShoebillRect a,
    ShoebillRect b
)
{
    if (shoebill_rect_empty(a) ||
        shoebill_rect_empty(b)) {
        return false;
    }

    return (int64_t)a.x <
               shoebill_rect_right(b) &&
           (int64_t)b.x <
               shoebill_rect_right(a) &&
           (int64_t)a.y <
               shoebill_rect_bottom(b) &&
           (int64_t)b.y <
               shoebill_rect_bottom(a);
}

/* ============================================================
 * Rectangle operations
 * ============================================================ */

static inline ShoebillRect
shoebill_rect_intersection(
    ShoebillRect a,
    ShoebillRect b
)
{
    int64_t left = a.x > b.x ? a.x : b.x;
    int64_t top = a.y > b.y ? a.y : b.y;

    int64_t ar = shoebill_rect_right(a);
    int64_t br = shoebill_rect_right(b);

    int64_t ab = shoebill_rect_bottom(a);
    int64_t bb = shoebill_rect_bottom(b);

    int64_t right = ar < br ? ar : br;
    int64_t bottom = ab < bb ? ab : bb;

    if (!shoebill_rect_intersects(a, b)) {
        return shoebill_rect(
            (int32_t)left,
            (int32_t)top,
            0,
            0
        );
    }

    return shoebill_rect(
        (int32_t)left,
        (int32_t)top,
        (int32_t)(right - left),
        (int32_t)(bottom - top)
    );
}

static inline bool
shoebill_rect_union_checked(
    ShoebillRect a,
    ShoebillRect b,
    ShoebillRect *output
)
{
    if (!output ||
        !shoebill_rect_valid(a) ||
        !shoebill_rect_valid(b)) {
        return false;
    }

    if (shoebill_rect_empty(a)) {
        *output = b;
        return true;
    }

    if (shoebill_rect_empty(b)) {
        *output = a;
        return true;
    }

    int64_t left = a.x < b.x ? a.x : b.x;
    int64_t top = a.y < b.y ? a.y : b.y;

    int64_t ar = shoebill_rect_right(a);
    int64_t br = shoebill_rect_right(b);

    int64_t ab = shoebill_rect_bottom(a);
    int64_t bb = shoebill_rect_bottom(b);

    int64_t right = ar > br ? ar : br;
    int64_t bottom = ab > bb ? ab : bb;

    int64_t width = right - left;
    int64_t height = bottom - top;

    if (width > INT32_MAX ||
        height > INT32_MAX) {
        return false;
    }

    *output = shoebill_rect(
        (int32_t)left,
        (int32_t)top,
        (int32_t)width,
        (int32_t)height
    );

    return true;
}

static inline ShoebillRect
shoebill_rect_translate(
    ShoebillRect rect,
    int32_t dx,
    int32_t dy
)
{
    rect.x = shoebill_graphics_saturate_i64(
        (int64_t)rect.x + dx
    );

    rect.y = shoebill_graphics_saturate_i64(
        (int64_t)rect.y + dy
    );

    return rect;
}

static inline ShoebillRect
shoebill_rect_inset(
    ShoebillRect rect,
    ShoebillInsets insets
)
{
    if (!shoebill_rect_valid(rect)) {
        return shoebill_rect(0, 0, 0, 0);
    }

    int64_t width =
        (int64_t)rect.width -
        insets.left -
        insets.right;

    int64_t height =
        (int64_t)rect.height -
        insets.top -
        insets.bottom;

    if (width < 0) {
        width = 0;
    }

    if (height < 0) {
        height = 0;
    }

    return shoebill_rect(
        shoebill_graphics_saturate_i64(
            (int64_t)rect.x + insets.left
        ),
        shoebill_graphics_saturate_i64(
            (int64_t)rect.y + insets.top
        ),
        shoebill_graphics_saturate_i64(width),
        shoebill_graphics_saturate_i64(height)
    );
}

static inline ShoebillPoint
shoebill_rect_center(ShoebillRect rect)
{
    return shoebill_point(
        shoebill_graphics_saturate_i64(
            (int64_t)rect.x + rect.width / 2
        ),
        shoebill_graphics_saturate_i64(
            (int64_t)rect.y + rect.height / 2
        )
    );
}

/* ============================================================
 * Vector mathematics
 * ============================================================ */

static inline ShoebillVector2
shoebill_vector2(float x, float y)
{
    ShoebillVector2 result;

    result.x = x;
    result.y = y;

    return result;
}

static inline ShoebillVector2
shoebill_vector2_add(
    ShoebillVector2 a,
    ShoebillVector2 b
)
{
    return shoebill_vector2(
        a.x + b.x,
        a.y + b.y
    );
}

static inline ShoebillVector2
shoebill_vector2_subtract(
    ShoebillVector2 a,
    ShoebillVector2 b
)
{
    return shoebill_vector2(
        a.x - b.x,
        a.y - b.y
    );
}

static inline ShoebillVector2
shoebill_vector2_scale(
    ShoebillVector2 value,
    float scale
)
{
    return shoebill_vector2(
        value.x * scale,
        value.y * scale
    );
}

static inline float
shoebill_vector2_dot(
    ShoebillVector2 a,
    ShoebillVector2 b
)
{
    return a.x * b.x + a.y * b.y;
}

static inline float
shoebill_vector2_cross(
    ShoebillVector2 a,
    ShoebillVector2 b
)
{
    return a.x * b.y - a.y * b.x;
}

static inline float
shoebill_vector2_length(ShoebillVector2 value)
{
    return hypotf(value.x, value.y);
}

static inline ShoebillVector2
shoebill_vector2_normalize(ShoebillVector2 value)
{
    float length = shoebill_vector2_length(value);

    if (!(length > 0.0f) || !isfinite(length)) {
        return shoebill_vector2(0.0f, 0.0f);
    }

    return shoebill_vector2(
        value.x / length,
        value.y / length
    );
}

/* ============================================================
 * Affine transformations
 *
 * Column-vector convention.
 * multiply(a, b) applies b before a.
 * ============================================================ */

static inline ShoebillTransform
shoebill_transform_identity(void)
{
    ShoebillTransform result;

    result.m11 = 1.0f;
    result.m12 = 0.0f;
    result.m21 = 0.0f;
    result.m22 = 1.0f;
    result.tx = 0.0f;
    result.ty = 0.0f;

    return result;
}

static inline ShoebillTransform
shoebill_transform_translation(
    float x,
    float y
)
{
    ShoebillTransform result =
        shoebill_transform_identity();

    result.tx = x;
    result.ty = y;

    return result;
}

static inline ShoebillTransform
shoebill_transform_scale(
    float x,
    float y
)
{
    ShoebillTransform result =
        shoebill_transform_identity();

    result.m11 = x;
    result.m22 = y;

    return result;
}

static inline ShoebillTransform
shoebill_transform_rotation(float radians)
{
    ShoebillTransform result =
        shoebill_transform_identity();

    float c = cosf(radians);
    float s = sinf(radians);

    result.m11 = c;
    result.m12 = -s;
    result.m21 = s;
    result.m22 = c;

    return result;
}

static inline ShoebillTransform
shoebill_transform_multiply(
    ShoebillTransform a,
    ShoebillTransform b
)
{
    ShoebillTransform result;

    result.m11 =
        a.m11 * b.m11 + a.m12 * b.m21;

    result.m12 =
        a.m11 * b.m12 + a.m12 * b.m22;

    result.m21 =
        a.m21 * b.m11 + a.m22 * b.m21;

    result.m22 =
        a.m21 * b.m12 + a.m22 * b.m22;

    result.tx =
        a.m11 * b.tx +
        a.m12 * b.ty +
        a.tx;

    result.ty =
        a.m21 * b.tx +
        a.m22 * b.ty +
        a.ty;

    return result;
}

static inline ShoebillPointF
shoebill_transform_point(
    ShoebillTransform transform,
    ShoebillPointF point
)
{
    return shoebill_point_f(
        transform.m11 * point.x +
        transform.m12 * point.y +
        transform.tx,

        transform.m21 * point.x +
        transform.m22 * point.y +
        transform.ty
    );
}

static inline float
shoebill_transform_determinant(
    ShoebillTransform transform
)
{
    return transform.m11 * transform.m22 -
           transform.m12 * transform.m21;
}

static inline bool
shoebill_transform_inverse(
    ShoebillTransform transform,
    ShoebillTransform *output
)
{
    if (!output) {
        return false;
    }

    double determinant =
        (double)transform.m11 * transform.m22 -
        (double)transform.m12 * transform.m21;

    if (!isfinite(determinant) ||
        determinant == 0.0) {
        return false;
    }

    double inverse = 1.0 / determinant;

    ShoebillTransform result;

    result.m11 =
        (float)(transform.m22 * inverse);

    result.m12 =
        (float)(-transform.m12 * inverse);

    result.m21 =
        (float)(-transform.m21 * inverse);

    result.m22 =
        (float)(transform.m11 * inverse);

    result.tx =
        -(result.m11 * transform.tx +
          result.m12 * transform.ty);

    result.ty =
        -(result.m21 * transform.tx +
          result.m22 * transform.ty);

    if (!isfinite(result.m11) ||
        !isfinite(result.m12) ||
        !isfinite(result.m21) ||
        !isfinite(result.m22) ||
        !isfinite(result.tx) ||
        !isfinite(result.ty)) {
        return false;
    }

    *output = result;

    return true;
}

/* ============================================================
 * Pixel format helpers
 * ============================================================ */

static inline uint32_t
shoebill_pixel_bytes_per_pixel(uint32_t format)
{
    switch (format) {
        case SHOEBILL_PIXEL_RGBA8888:
        case SHOEBILL_PIXEL_BGRA8888:
        case SHOEBILL_PIXEL_ARGB8888:
        case SHOEBILL_PIXEL_ABGR8888:
            return 4;

        case SHOEBILL_PIXEL_RGB888:
        case SHOEBILL_PIXEL_BGR888:
            return 3;

        case SHOEBILL_PIXEL_RGB565:
        case SHOEBILL_PIXEL_RGBA4444:
            return 2;

        case SHOEBILL_PIXEL_A8:
        case SHOEBILL_PIXEL_R8:
            return 1;

        case SHOEBILL_PIXEL_RGBA16F:
            return 8;

        case SHOEBILL_PIXEL_RGBA32F:
            return 16;

        default:
            return 0;
    }
}

static inline bool
shoebill_pixel_format_valid(uint32_t format)
{
    return shoebill_pixel_bytes_per_pixel(format) != 0;
}

static inline bool
shoebill_pixel_format_has_alpha(uint32_t format)
{
    switch (format) {
        case SHOEBILL_PIXEL_RGBA8888:
        case SHOEBILL_PIXEL_BGRA8888:
        case SHOEBILL_PIXEL_ARGB8888:
        case SHOEBILL_PIXEL_ABGR8888:
        case SHOEBILL_PIXEL_RGBA4444:
        case SHOEBILL_PIXEL_A8:
        case SHOEBILL_PIXEL_RGBA16F:
        case SHOEBILL_PIXEL_RGBA32F:
            return true;

        default:
            return false;
    }
}

static inline bool
shoebill_pixel_buffer_size(
    int32_t width,
    int32_t height,
    uint32_t format,
    uint64_t *output
)
{
    if (!output || width <= 0 || height <= 0) {
        return false;
    }

    uint64_t bpp =
        shoebill_pixel_bytes_per_pixel(format);

    if (bpp == 0) {
        return false;
    }

    uint64_t row = (uint64_t)width * bpp;

    if ((uint64_t)height > UINT64_MAX / row) {
        return false;
    }

    *output = row * (uint64_t)height;

    return true;
}

static inline bool
shoebill_pixel_buffer_valid(
    const ShoebillPixelBuffer *buffer
)
{
    if (!buffer ||
        !buffer->pixels ||
        buffer->width <= 0 ||
        buffer->height <= 0 ||
        buffer->pitch <= 0) {
        return false;
    }

    uint64_t bpp =
        shoebill_pixel_bytes_per_pixel(
            buffer->format
        );

    if (bpp == 0) {
        return false;
    }

    uint64_t row =
        (uint64_t)buffer->width * bpp;

    if ((uint64_t)buffer->pitch < row) {
        return false;
    }

    uint64_t required =
        (uint64_t)buffer->pitch *
        (uint64_t)(buffer->height - 1) +
        row;

    return required <= buffer->length &&
           required <= SIZE_MAX;
}

static inline uint8_t *
shoebill_pixel_buffer_at(
    const ShoebillPixelBuffer *buffer,
    int32_t x,
    int32_t y
)
{
    if (!shoebill_pixel_buffer_valid(buffer) ||
        x < 0 ||
        y < 0 ||
        x >= buffer->width ||
        y >= buffer->height) {
        return NULL;
    }

    uint64_t bpp =
        shoebill_pixel_bytes_per_pixel(
            buffer->format
        );

    uint64_t offset =
        (uint64_t)y * (uint64_t)buffer->pitch +
        (uint64_t)x * bpp;

    return buffer->pixels + (size_t)offset;
}

/* ============================================================
 * DPI and scaling
 * ============================================================ */

static inline bool
shoebill_graphics_scale_valid(float scale)
{
    return isfinite(scale) &&
           scale >= SHOEBILL_GRAPHICS_MIN_SCALE &&
           scale <= SHOEBILL_GRAPHICS_MAX_SCALE;
}

static inline float
shoebill_graphics_dpi_to_scale(float dpi)
{
    if (!isfinite(dpi) || dpi <= 0.0f) {
        return SHOEBILL_GRAPHICS_DEFAULT_SCALE;
    }

    return dpi / SHOEBILL_GRAPHICS_DEFAULT_DPI;
}

static inline float
shoebill_graphics_scale_to_dpi(float scale)
{
    if (!shoebill_graphics_scale_valid(scale)) {
        return SHOEBILL_GRAPHICS_DEFAULT_DPI;
    }

    return scale * SHOEBILL_GRAPHICS_DEFAULT_DPI;
}

static inline int32_t
shoebill_graphics_logical_to_pixel(
    int32_t logical,
    float scale
)
{
    if (!shoebill_graphics_scale_valid(scale)) {
        return logical;
    }

    double value = (double)logical * scale;

    if (value >= INT32_MAX) {
        return INT32_MAX;
    }

    if (value <= INT32_MIN) {
        return INT32_MIN;
    }

    return (int32_t)round(value);
}

static inline int32_t
shoebill_graphics_pixel_to_logical(
    int32_t pixel,
    float scale
)
{
    if (!shoebill_graphics_scale_valid(scale)) {
        return pixel;
    }

    double value = (double)pixel / scale;

    if (value >= INT32_MAX) {
        return INT32_MAX;
    }

    if (value <= INT32_MIN) {
        return INT32_MIN;
    }

    return (int32_t)round(value);
}

static inline bool
shoebill_graphics_is_high_dpi(float scale)
{
    return isfinite(scale) && scale > 1.0f;
}

/* ============================================================
 * Font and editor geometry
 * ============================================================ */

static inline int32_t
shoebill_graphics_visible_columns(
    int32_t width,
    int32_t cell_width
)
{
    if (width <= 0 || cell_width <= 0) {
        return 0;
    }

    return width / cell_width;
}

static inline int32_t
shoebill_graphics_visible_rows(
    int32_t height,
    int32_t line_height
)
{
    if (height <= 0 || line_height <= 0) {
        return 0;
    }

    return height / line_height;
}

static inline int32_t
shoebill_graphics_column_to_x(
    int32_t column,
    int32_t cell_width
)
{
    if (column < 0 || cell_width <= 0) {
        return 0;
    }

    return shoebill_graphics_saturate_i64(
        (int64_t)column * cell_width
    );
}

static inline int32_t
shoebill_graphics_row_to_y(
    int32_t row,
    int32_t line_height
)
{
    if (row < 0 || line_height <= 0) {
        return 0;
    }

    return shoebill_graphics_saturate_i64(
        (int64_t)row * line_height
    );
}

static inline int32_t
shoebill_graphics_x_to_column(
    int32_t x,
    int32_t cell_width
)
{
    if (x <= 0 || cell_width <= 0) {
        return 0;
    }

    return x / cell_width;
}

static inline int32_t
shoebill_graphics_y_to_row(
    int32_t y,
    int32_t line_height
)
{
    if (y <= 0 || line_height <= 0) {
        return 0;
    }

    return y / line_height;
}

static inline uint64_t
shoebill_graphics_next_tab_stop(
    uint64_t column,
    uint32_t tab_width
)
{
    if (tab_width == 0) {
        return column;
    }

    uint64_t distance =
        tab_width - column % tab_width;

    if (column > UINT64_MAX - distance) {
        return UINT64_MAX;
    }

    return column + distance;
}

static inline ShoebillRect
shoebill_graphics_caret_rect(
    int32_t x,
    int32_t y,
    int32_t line_height,
    int32_t thickness
)
{
    if (line_height <= 0) {
        line_height = 1;
    }

    if (thickness <= 0) {
        thickness = 1;
    }

    return shoebill_rect(
        x,
        y,
        thickness,
        line_height
    );
}

static inline ShoebillRect
shoebill_graphics_selection_rect(
    int32_t origin_x,
    int32_t origin_y,
    int32_t first_column,
    int32_t last_column,
    int32_t cell_width,
    int32_t line_height
)
{
    if (first_column < 0 ||
        last_column < first_column ||
        cell_width <= 0 ||
        line_height <= 0) {
        return shoebill_rect(0, 0, 0, 0);
    }

    int64_t x =
        (int64_t)origin_x +
        (int64_t)first_column * cell_width;

    int64_t width =
        (int64_t)(last_column - first_column) *
        cell_width;

    return shoebill_rect(
        shoebill_graphics_saturate_i64(x),
        origin_y,
        shoebill_graphics_saturate_i64(width),
        line_height
    );
}

/* ============================================================
 * UTF-8 validation
 * ============================================================ */

static inline bool
shoebill_graphics_unicode_scalar_valid(
    uint32_t codepoint
)
{
    return codepoint <= UINT32_C(0x10FFFF) &&
           !(codepoint >= UINT32_C(0xD800) &&
             codepoint <= UINT32_C(0xDFFF));
}

static inline bool
shoebill_graphics_utf8_continuation(uint8_t byte)
{
    return (byte & UINT8_C(0xC0)) ==
           UINT8_C(0x80);
}

static inline bool
shoebill_graphics_utf8_decode(
    const uint8_t *data,
    uint64_t length,
    uint32_t *codepoint,
    uint32_t *consumed
)
{
    if (!data ||
        length == 0 ||
        !codepoint ||
        !consumed) {
        return false;
    }

    uint8_t first = data[0];

    uint32_t value;
    uint32_t count;
    uint32_t minimum;

    if (first <= 0x7F) {
        value = first;
        count = 1;
        minimum = 0;
    } else if (first >= 0xC2 && first <= 0xDF) {
        value = first & 0x1F;
        count = 2;
        minimum = 0x80;
    } else if (first >= 0xE0 && first <= 0xEF) {
        value = first & 0x0F;
        count = 3;
        minimum = 0x800;
    } else if (first >= 0xF0 && first <= 0xF4) {
        value = first & 0x07;
        count = 4;
        minimum = 0x10000;
    } else {
        return false;
    }

    if (length < count) {
        return false;
    }

    for (uint32_t i = 1; i < count; ++i) {
        if (!shoebill_graphics_utf8_continuation(
                data[i]
            )) {
            return false;
        }

        value = (value << 6) |
                (data[i] & 0x3F);
    }

    if (value < minimum ||
        !shoebill_graphics_unicode_scalar_valid(value)) {
        return false;
    }

    *codepoint = value;
    *consumed = count;

    return true;
}

static inline uint32_t
shoebill_graphics_utf8_encode(
    uint32_t codepoint,
    uint8_t output[4]
)
{
    if (!output ||
        !shoebill_graphics_unicode_scalar_valid(
            codepoint
        )) {
        return 0;
    }

    if (codepoint <= 0x7F) {
        output[0] = (uint8_t)codepoint;
        return 1;
    }

    if (codepoint <= 0x7FF) {
        output[0] = (uint8_t)(
            0xC0 | (codepoint >> 6)
        );

        output[1] = (uint8_t)(
            0x80 | (codepoint & 0x3F)
        );

        return 2;
    }

    if (codepoint <= 0xFFFF) {
        output[0] = (uint8_t)(
            0xE0 | (codepoint >> 12)
        );

        output[1] = (uint8_t)(
            0x80 | ((codepoint >> 6) & 0x3F)
        );

        output[2] = (uint8_t)(
            0x80 | (codepoint & 0x3F)
        );

        return 3;
    }

    output[0] = (uint8_t)(
        0xF0 | (codepoint >> 18)
    );

    output[1] = (uint8_t)(
        0x80 | ((codepoint >> 12) & 0x3F)
    );

    output[2] = (uint8_t)(
        0x80 | ((codepoint >> 6) & 0x3F)
    );

    output[3] = (uint8_t)(
        0x80 | (codepoint & 0x3F)
    );

    return 4;
}

static inline bool
shoebill_graphics_utf8_validate(
    const uint8_t *data,
    uint64_t length
)
{
    if (length == 0) {
        return true;
    }

    if (!data || length > SIZE_MAX) {
        return false;
    }

    uint64_t offset = 0;

    while (offset < length) {
        uint32_t codepoint;
        uint32_t consumed;

        if (!shoebill_graphics_utf8_decode(
                data + (size_t)offset,
                length - offset,
                &codepoint,
                &consumed
            )) {
            return false;
        }

        offset += consumed;
    }

    return true;
}

static inline bool
shoebill_graphics_utf8_count(
    const uint8_t *data,
    uint64_t length,
    uint64_t *output
)
{
    if (!output ||
        length > SIZE_MAX ||
        (length != 0 && !data)) {
        return false;
    }

    uint64_t count = 0;
    uint64_t offset = 0;

    while (offset < length) {
        uint32_t codepoint;
        uint32_t consumed;

        if (!shoebill_graphics_utf8_decode(
                data + (size_t)offset,
                length - offset,
                &codepoint,
                &consumed
            )) {
            return false;
        }

        offset += consumed;
        ++count;
    }

    *output = count;

    return true;
}

/* ============================================================
 * Configuration initialization
 * ============================================================ */

static inline void
shoebill_window_options_init(
    ShoebillWindowOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    options->width =
        SHOEBILL_GRAPHICS_DEFAULT_WIDTH;

    options->height =
        SHOEBILL_GRAPHICS_DEFAULT_HEIGHT;

    options->minimum_width =
        SHOEBILL_GRAPHICS_MIN_WIDTH;

    options->minimum_height =
        SHOEBILL_GRAPHICS_MIN_HEIGHT;

    options->maximum_width =
        SHOEBILL_GRAPHICS_MAX_WIDTH;

    options->maximum_height =
        SHOEBILL_GRAPHICS_MAX_HEIGHT;

    options->flags =
        SHOEBILL_WINDOW_DEFAULT_FLAGS;

    options->centered = 1;
    options->visible = 1;
}

static inline void
shoebill_renderer_options_init(
    ShoebillRendererOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    options->preferred_backend =
        SHOEBILL_GRAPHICS_BACKEND_UNKNOWN;

    options->blend_mode =
        SHOEBILL_BLEND_ALPHA;

    options->flags =
        SHOEBILL_RENDERER_VSYNC |
        SHOEBILL_RENDERER_BATCHING;

    options->vsync = 1;

    options->target_fps =
        SHOEBILL_GRAPHICS_DEFAULT_FPS;

    options->scale_x = 1.0f;
    options->scale_y = 1.0f;

    options->clear_color =
        shoebill_color_rgb(30, 30, 30);
}

static inline void
shoebill_texture_options_init(
    ShoebillTextureOptions *options,
    int32_t width,
    int32_t height
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    options->width = width;
    options->height = height;

    options->format =
        SHOEBILL_PIXEL_RGBA8888;

    options->access =
        SHOEBILL_TEXTURE_STATIC;

    options->filtering =
        SHOEBILL_FILTER_LINEAR;

    options->blend_mode =
        SHOEBILL_BLEND_ALPHA;

    options->modulation =
        shoebill_color_rgb(255, 255, 255);
}

static inline void
shoebill_font_options_init(
    ShoebillFontOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    options->point_size =
        SHOEBILL_GRAPHICS_DEFAULT_FONT_SIZE;

    options->horizontal_dpi = 96;
    options->vertical_dpi = 96;

    options->style =
        SHOEBILL_FONT_STYLE_NORMAL;

    options->hinting =
        SHOEBILL_FONT_HINTING_NORMAL;

    options->render_mode =
        SHOEBILL_FONT_RENDER_BLENDED;

    options->kerning = 1;
    options->monospace_required = 1;
}

static inline void
shoebill_text_options_init(
    ShoebillTextOptions *options
)
{
    if (!options) {
        return;
    }

    memset(options, 0, sizeof(*options));

    options->struct_size =
        (uint32_t)sizeof(*options);

    options->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    options->foreground =
        shoebill_color_rgb(255, 255, 255);

    options->background =
        shoebill_color_rgba(0, 0, 0, 0);

    options->horizontal_alignment =
        SHOEBILL_ALIGN_LEFT;

    options->vertical_alignment =
        SHOEBILL_ALIGN_TOP;

    options->render_mode =
        SHOEBILL_FONT_RENDER_BLENDED;

    options->tab_width = 4;
    options->line_spacing = 1.0f;
    options->clip = 1;
}

static inline void
shoebill_graphics_event_init(
    ShoebillGraphicsEvent *event
)
{
    if (!event) {
        return;
    }

    memset(event, 0, sizeof(*event));

    event->struct_size =
        (uint32_t)sizeof(*event);

    event->abi_version =
        SHOEBILL_GRAPHICS_ABI_VERSION;

    event->type = SHOEBILL_EVENT_NONE;
    event->scale = 1.0f;
}

/* ============================================================
 * Configuration validation
 * ============================================================ */

static inline bool
shoebill_graphics_string_valid(
    ShoebillStringView text
)
{
    return shoebill_graphics_utf8_validate(
        (const uint8_t *)text.data,
        text.length
    );
}

static inline bool
shoebill_graphics_path_valid(
    ShoebillStringView path
)
{
    if (path.length == 0 ||
        path.length >=
            SHOEBILL_GRAPHICS_MAX_PATH_LENGTH ||
        !shoebill_graphics_string_valid(path)) {
        return false;
    }

    return memchr(
        path.data,
        '\0',
        (size_t)path.length
    ) == NULL;
}

static inline bool
shoebill_window_options_valid(
    const ShoebillWindowOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    if (options->width <= 0 ||
        options->height <= 0 ||
        options->minimum_width <= 0 ||
        options->minimum_height <= 0 ||
        options->maximum_width <
            options->minimum_width ||
        options->maximum_height <
            options->minimum_height) {
        return false;
    }

    if (options->width < options->minimum_width ||
        options->height < options->minimum_height ||
        options->width > options->maximum_width ||
        options->height > options->maximum_height) {
        return false;
    }

    if (options->maximum_width >
            SHOEBILL_GRAPHICS_MAX_WIDTH ||
        options->maximum_height >
            SHOEBILL_GRAPHICS_MAX_HEIGHT) {
        return false;
    }

    if (!shoebill_graphics_string_valid(
            options->title
        )) {
        return false;
    }

    if (options->title.length != 0 &&
        memchr(
            options->title.data,
            '\0',
            (size_t)options->title.length
        )) {
        return false;
    }

    return true;
}

static inline bool
shoebill_renderer_options_valid(
    const ShoebillRendererOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    if (options->preferred_backend >
            SHOEBILL_GRAPHICS_BACKEND_GPU ||
        options->blend_mode >
            SHOEBILL_BLEND_PREMULTIPLIED) {
        return false;
    }

    if (!shoebill_graphics_scale_valid(
            options->scale_x
        ) ||
        !shoebill_graphics_scale_valid(
            options->scale_y
        )) {
        return false;
    }

    if (options->target_fps < 0 ||
        options->target_fps >
            SHOEBILL_GRAPHICS_MAX_FPS) {
        return false;
    }

    if (options->logical_width < 0 ||
        options->logical_height < 0 ||
        ((options->logical_width == 0) !=
         (options->logical_height == 0))) {
        return false;
    }

    if ((options->flags &
         SHOEBILL_RENDERER_SOFTWARE) &&
        (options->flags &
         SHOEBILL_RENDERER_ACCELERATED)) {
        return false;
    }

    return true;
}

static inline bool
shoebill_texture_options_valid(
    const ShoebillTextureOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    if (options->width <= 0 ||
        options->height <= 0 ||
        options->width >
            SHOEBILL_GRAPHICS_MAX_WIDTH ||
        options->height >
            SHOEBILL_GRAPHICS_MAX_HEIGHT) {
        return false;
    }

    return shoebill_pixel_format_valid(
               options->format
           ) &&
           options->access <=
               SHOEBILL_TEXTURE_TARGET &&
           options->filtering <=
               SHOEBILL_FILTER_ANISOTROPIC &&
           options->blend_mode <=
               SHOEBILL_BLEND_PREMULTIPLIED;
}

static inline bool
shoebill_font_options_valid(
    const ShoebillFontOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    if (!isfinite(options->point_size) ||
        options->point_size <
            SHOEBILL_GRAPHICS_MIN_FONT_SIZE ||
        options->point_size >
            SHOEBILL_GRAPHICS_MAX_FONT_SIZE) {
        return false;
    }

    if (options->horizontal_dpi == 0 ||
        options->vertical_dpi == 0 ||
        options->outline < 0) {
        return false;
    }

    if (options->path.length != 0 &&
        !shoebill_graphics_path_valid(
            options->path
        )) {
        return false;
    }

    return options->hinting <=
               SHOEBILL_FONT_HINTING_SUBPIXEL &&
           options->render_mode <=
               SHOEBILL_FONT_RENDER_LCD;
}

static inline bool
shoebill_text_options_valid(
    const ShoebillTextOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    return options->horizontal_alignment <=
               SHOEBILL_ALIGN_RIGHT &&
           options->vertical_alignment <=
               SHOEBILL_ALIGN_BASELINE &&
           options->render_mode <=
               SHOEBILL_FONT_RENDER_LCD &&
           options->tab_width > 0 &&
           options->wrap_width >= 0 &&
           options->maximum_lines >= 0 &&
           isfinite(options->line_spacing) &&
           options->line_spacing > 0.0f &&
           isfinite(options->letter_spacing);
}

/* ============================================================
 * Original bridge convenience wrappers
 * ============================================================ */

static inline int32_t
shoebill_graphics_fill_rectangle(
    ShoebillRect rect,
    ShoebillColor color
)
{
    if (!shoebill_rect_valid(rect)) {
        return SHOEBILL_GRAPHICS_INVALID;
    }

    if (shoebill_rect_empty(rect)) {
        return SHOEBILL_GRAPHICS_OK;
    }

    return shoebill_native_fill_rect(
        rect.x,
        rect.y,
        rect.width,
        rect.height,
        color.r,
        color.g,
        color.b,
        color.a
    );
}

static inline int32_t
shoebill_graphics_draw_text(
    const uint8_t *text,
    uint64_t length,
    ShoebillPoint position,
    ShoebillColor color
)
{
    if (length > INT32_MAX ||
        (length != 0 && !text)) {
        return SHOEBILL_GRAPHICS_INVALID;
    }

    if (length == 0) {
        return SHOEBILL_GRAPHICS_OK;
    }

    return shoebill_native_draw_bytes(
        text,
        (int32_t)length,
        position.x,
        position.y,
        color.r,
        color.g,
        color.b,
        color.a
    );
}

static inline int32_t
shoebill_graphics_draw_text_clipped(
    const uint8_t *text,
    uint64_t length,
    ShoebillPoint position,
    int32_t clip_width,
    ShoebillColor color
)
{
    if (length > INT32_MAX ||
        clip_width < 0 ||
        (length != 0 && !text)) {
        return SHOEBILL_GRAPHICS_INVALID;
    }

    if (length == 0 || clip_width == 0) {
        return SHOEBILL_GRAPHICS_OK;
    }

    return shoebill_native_draw_bytes_clipped(
        text,
        (int32_t)length,
        position.x,
        position.y,
        clip_width,
        color.r,
        color.g,
        color.b,
        color.a
    );
}

/* ============================================================
 * Frame timing
 * ============================================================ */

static inline double
shoebill_graphics_frame_time_ms(
    int64_t duration_ns
)
{
    if (duration_ns < 0) {
        return 0.0;
    }

    return (double)duration_ns / 1000000.0;
}

static inline double
shoebill_graphics_fps(int64_t duration_ns)
{
    if (duration_ns <= 0) {
        return 0.0;
    }

    return 1000000000.0 / (double)duration_ns;
}

static inline int64_t
shoebill_graphics_frame_budget_ns(uint32_t fps)
{
    if (fps == 0) {
        return 0;
    }

    return INT64_C(1000000000) / fps;
}

static inline bool
shoebill_graphics_frame_over_budget(
    int64_t duration_ns,
    uint32_t fps
)
{
    int64_t budget =
        shoebill_graphics_frame_budget_ns(fps);

    return budget > 0 &&
           duration_ns > budget;
}

/* ============================================================
 * Event predicates
 * ============================================================ */

static inline bool
shoebill_graphics_event_is_keyboard(
    uint32_t event
)
{
    return event == SHOEBILL_EVENT_KEY_DOWN ||
           event == SHOEBILL_EVENT_KEY_UP ||
           event == SHOEBILL_EVENT_SAVE ||
           event == SHOEBILL_EVENT_SAVE_AS ||
           event == SHOEBILL_EVENT_QUIT_KEY ||
           (event >= SHOEBILL_EVENT_LEFT &&
            event <= SHOEBILL_EVENT_END) ||
           event == SHOEBILL_EVENT_ESCAPE;
}

static inline bool
shoebill_graphics_event_is_mouse(
    uint32_t event
)
{
    return (event >= SHOEBILL_EVENT_MOUSE_MOVE &&
            event <= SHOEBILL_EVENT_MOUSE_WHEEL) ||
           event == SHOEBILL_EVENT_MOUSE_ENTER ||
           event == SHOEBILL_EVENT_MOUSE_LEAVE;
}

static inline bool
shoebill_graphics_event_is_text(
    uint32_t event
)
{
    return event == SHOEBILL_EVENT_TEXT ||
           event == SHOEBILL_EVENT_TEXT_DROP ||
           event == SHOEBILL_EVENT_IME_EDITING ||
           event == SHOEBILL_EVENT_IME_COMMIT;
}

static inline bool
shoebill_graphics_event_requires_redraw(
    uint32_t event
)
{
    switch (event) {
        case SHOEBILL_EVENT_NONE:
        case SHOEBILL_EVENT_QUIT:
        case SHOEBILL_EVENT_QUIT_KEY:
        case SHOEBILL_EVENT_WINDOW_CLOSE:
            return false;

        default:
            return true;
    }
}

static inline bool
shoebill_graphics_modifier_pressed(
    uint32_t modifiers,
    uint32_t required
)
{
    return (modifiers & required) == required;
}

static inline bool
shoebill_graphics_primary_modifier_pressed(
    uint32_t modifiers
)
{
#if defined(__APPLE__)
    return shoebill_graphics_modifier_pressed(
        modifiers,
        SHOEBILL_MOD_SUPER
    );
#else
    return shoebill_graphics_modifier_pressed(
        modifiers,
        SHOEBILL_MOD_CONTROL
    );
#endif
}

/* ============================================================
 * API validation
 * ============================================================ */

static inline bool
shoebill_graphics_api_valid(
    const ShoebillGraphicsApi *api
)
{
    if (!api ||
        api->struct_size <
            offsetof(ShoebillGraphicsApi, context) ||
        api->abi_version !=
            SHOEBILL_GRAPHICS_ABI_VERSION) {
        return false;
    }

    return SHOEBILL_GRAPHICS_API_HAS(
               api, initialize
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, shutdown
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, window_create
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, window_destroy
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, renderer_create
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, renderer_destroy
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, begin_frame
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, fill_rect
           ) &&
           SHOEBILL_GRAPHICS_API_HAS(
               api, present
           );
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_graphics_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_GRAPHICS_OK:
            return "OK";

        case SHOEBILL_GRAPHICS_ERROR:
            return "ERROR";

        case SHOEBILL_GRAPHICS_INVALID:
            return "INVALID";

        case SHOEBILL_GRAPHICS_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_GRAPHICS_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_GRAPHICS_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_GRAPHICS_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_GRAPHICS_ALREADY_INITIALIZED:
            return "ALREADY_INITIALIZED";

        case SHOEBILL_GRAPHICS_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_GRAPHICS_BUSY:
            return "BUSY";

        case SHOEBILL_GRAPHICS_WRONG_THREAD:
            return "WRONG_THREAD";

        case SHOEBILL_GRAPHICS_DEVICE_LOST:
            return "DEVICE_LOST";

        case SHOEBILL_GRAPHICS_INVALID_HANDLE_ERROR:
            return "INVALID_HANDLE";

        case SHOEBILL_GRAPHICS_BUFFER_TOO_SMALL:
            return "BUFFER_TOO_SMALL";

        case SHOEBILL_GRAPHICS_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_GRAPHICS_UNAVAILABLE:
            return "UNAVAILABLE";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Backend names
 * ============================================================ */

static inline const char *
shoebill_graphics_backend_name(uint32_t backend)
{
    switch (backend) {
        case SHOEBILL_GRAPHICS_BACKEND_SOFTWARE:
            return "Software";

        case SHOEBILL_GRAPHICS_BACKEND_OPENGL:
            return "OpenGL";

        case SHOEBILL_GRAPHICS_BACKEND_OPENGLES:
            return "OpenGL ES";

        case SHOEBILL_GRAPHICS_BACKEND_METAL:
            return "Metal";

        case SHOEBILL_GRAPHICS_BACKEND_VULKAN:
            return "Vulkan";

        case SHOEBILL_GRAPHICS_BACKEND_DIRECT3D11:
            return "Direct3D 11";

        case SHOEBILL_GRAPHICS_BACKEND_DIRECT3D12:
            return "Direct3D 12";

        case SHOEBILL_GRAPHICS_BACKEND_GPU:
            return "GPU";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Pixel format names
 * ============================================================ */

static inline const char *
shoebill_pixel_format_name(uint32_t format)
{
    switch (format) {
        case SHOEBILL_PIXEL_RGBA8888:
            return "RGBA8888";

        case SHOEBILL_PIXEL_BGRA8888:
            return "BGRA8888";

        case SHOEBILL_PIXEL_ARGB8888:
            return "ARGB8888";

        case SHOEBILL_PIXEL_ABGR8888:
            return "ABGR8888";

        case SHOEBILL_PIXEL_RGB888:
            return "RGB888";

        case SHOEBILL_PIXEL_BGR888:
            return "BGR888";

        case SHOEBILL_PIXEL_RGB565:
            return "RGB565";

        case SHOEBILL_PIXEL_RGBA4444:
            return "RGBA4444";

        case SHOEBILL_PIXEL_A8:
            return "A8";

        case SHOEBILL_PIXEL_R8:
            return "R8";

        case SHOEBILL_PIXEL_RGBA16F:
            return "RGBA16F";

        case SHOEBILL_PIXEL_RGBA32F:
            return "RGBA32F";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Event names
 * ============================================================ */

static inline const char *
shoebill_graphics_event_name(uint32_t event)
{
    switch (event) {
        case SHOEBILL_EVENT_NONE:
            return "none";

        case SHOEBILL_EVENT_QUIT:
            return "quit";

        case SHOEBILL_EVENT_RESIZE:
            return "resize";

        case SHOEBILL_EVENT_TEXT:
            return "text";

        case SHOEBILL_EVENT_SAVE:
            return "save";

        case SHOEBILL_EVENT_QUIT_KEY:
            return "quit_key";

        case SHOEBILL_EVENT_LEFT:
            return "left";

        case SHOEBILL_EVENT_RIGHT:
            return "right";

        case SHOEBILL_EVENT_UP:
            return "up";

        case SHOEBILL_EVENT_DOWN:
            return "down";

        case SHOEBILL_EVENT_BACKSPACE:
            return "backspace";

        case SHOEBILL_EVENT_DELETE:
            return "delete";

        case SHOEBILL_EVENT_ENTER:
            return "enter";

        case SHOEBILL_EVENT_TAB:
            return "tab";

        case SHOEBILL_EVENT_HOME:
            return "home";

        case SHOEBILL_EVENT_END:
            return "end";

        case SHOEBILL_EVENT_SAVE_AS:
            return "save_as";

        case SHOEBILL_EVENT_ESCAPE:
            return "escape";

        case SHOEBILL_EVENT_KEY_DOWN:
            return "key_down";

        case SHOEBILL_EVENT_KEY_UP:
            return "key_up";

        case SHOEBILL_EVENT_MOUSE_MOVE:
            return "mouse_move";

        case SHOEBILL_EVENT_MOUSE_DOWN:
            return "mouse_down";

        case SHOEBILL_EVENT_MOUSE_UP:
            return "mouse_up";

        case SHOEBILL_EVENT_MOUSE_WHEEL:
            return "mouse_wheel";

        case SHOEBILL_EVENT_FOCUS_GAINED:
            return "focus_gained";

        case SHOEBILL_EVENT_FOCUS_LOST:
            return "focus_lost";

        case SHOEBILL_EVENT_WINDOW_MOVED:
            return "window_moved";

        case SHOEBILL_EVENT_WINDOW_MINIMIZED:
            return "window_minimized";

        case SHOEBILL_EVENT_WINDOW_MAXIMIZED:
            return "window_maximized";

        case SHOEBILL_EVENT_WINDOW_RESTORED:
            return "window_restored";

        case SHOEBILL_EVENT_WINDOW_EXPOSED:
            return "window_exposed";

        case SHOEBILL_EVENT_DISPLAY_CHANGED:
            return "display_changed";

        case SHOEBILL_EVENT_DPI_CHANGED:
            return "dpi_changed";

        case SHOEBILL_EVENT_THEME_CHANGED:
            return "theme_changed";

        case SHOEBILL_EVENT_FILE_DROP:
            return "file_drop";

        case SHOEBILL_EVENT_TEXT_DROP:
            return "text_drop";

        case SHOEBILL_EVENT_CLIPBOARD_CHANGED:
            return "clipboard_changed";

        case SHOEBILL_EVENT_IME_EDITING:
            return "ime_editing";

        case SHOEBILL_EVENT_IME_COMMIT:
            return "ime_commit";

        case SHOEBILL_EVENT_RENDERER_RESET:
            return "renderer_reset";

        case SHOEBILL_EVENT_RENDER_TARGET_RESET:
            return "render_target_reset";

        case SHOEBILL_EVENT_MOUSE_ENTER:
            return "mouse_enter";

        case SHOEBILL_EVENT_MOUSE_LEAVE:
            return "mouse_leave";

        case SHOEBILL_EVENT_WINDOW_CLOSE:
            return "window_close";

        case SHOEBILL_EVENT_USER:
            return "user";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Header self-tests
 *
 * Return the number of failed assertions.
 * No SDL initialization is required.
 * ============================================================ */

static inline uint32_t
shoebill_graphics_header_self_test(void)
{
    uint32_t failures = 0;

#define SB_GRAPHICS_TEST(condition) \
    do {                            \
        if (!(condition)) {         \
            ++failures;             \
        }                           \
    } while (0)

    SB_GRAPHICS_TEST(
        shoebill_graphics_status_ok(0)
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_status_failed(-1)
    );

    SB_GRAPHICS_TEST(
        !shoebill_graphics_handle_valid(0)
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_handle_valid(1)
    );

    ShoebillColor red =
        shoebill_color_rgb(255, 0, 0);

    SB_GRAPHICS_TEST(
        shoebill_color_to_rgba32(red) ==
            SHOEBILL_COLOR_RED
    );

    SB_GRAPHICS_TEST(
        shoebill_color_equal(
            red,
            shoebill_color_from_rgba32(
                SHOEBILL_COLOR_RED
            )
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_color_to_argb32(red) ==
            UINT32_C(0xFFFF0000)
    );

    SB_GRAPHICS_TEST(
        shoebill_color_equal(
            red,
            shoebill_color_from_argb32(
                UINT32_C(0xFFFF0000)
            )
        )
    );

    ShoebillColor black =
        shoebill_color_rgb(0, 0, 0);

    ShoebillColor white =
        shoebill_color_rgb(255, 255, 255);

    SB_GRAPHICS_TEST(
        shoebill_color_equal(
            shoebill_color_invert(black),
            white
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_color_contrast_ratio(
            black,
            white
        ) >= 20.99
    );

    SB_GRAPHICS_TEST(
        shoebill_color_contrast_aaa(
            black,
            white
        )
    );

    SB_GRAPHICS_TEST(
        !shoebill_color_contrast_aa(
            white,
            white
        )
    );

    ShoebillColor gray =
        shoebill_color_mix(
            black,
            white,
            0.5f
        );

    SB_GRAPHICS_TEST(gray.r == 128);
    SB_GRAPHICS_TEST(gray.g == 128);
    SB_GRAPHICS_TEST(gray.b == 128);

    ShoebillColor transparent =
        shoebill_color_rgba(0, 0, 0, 0);

    SB_GRAPHICS_TEST(
        shoebill_color_equal(
            shoebill_color_blend_over(
                transparent,
                red
            ),
            red
        )
    );

    ShoebillRect a =
        shoebill_rect(0, 0, 100, 100);

    ShoebillRect b =
        shoebill_rect(50, 50, 100, 100);

    SB_GRAPHICS_TEST(
        shoebill_rect_area(a) == 10000
    );

    SB_GRAPHICS_TEST(
        shoebill_rect_intersects(a, b)
    );

    ShoebillRect intersection =
        shoebill_rect_intersection(a, b);

    SB_GRAPHICS_TEST(
        intersection.width == 50
    );

    SB_GRAPHICS_TEST(
        intersection.height == 50
    );

    SB_GRAPHICS_TEST(
        intersection.x == 50
    );

    SB_GRAPHICS_TEST(
        intersection.y == 50
    );

    ShoebillRect combined;

    SB_GRAPHICS_TEST(
        shoebill_rect_union_checked(
            a, b, &combined
        )
    );

    SB_GRAPHICS_TEST(
        combined.width == 150
    );

    SB_GRAPHICS_TEST(
        combined.height == 150
    );

    SB_GRAPHICS_TEST(
        shoebill_rect_contains_point(
            a,
            shoebill_point(99, 99)
        )
    );

    SB_GRAPHICS_TEST(
        !shoebill_rect_contains_point(
            a,
            shoebill_point(100, 100)
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_rect_contains_rect(
            a,
            shoebill_rect(10, 10, 20, 20)
        )
    );

    ShoebillTransform identity =
        shoebill_transform_identity();

    ShoebillPointF point =
        shoebill_point_f(10.0f, 20.0f);

    ShoebillPointF transformed =
        shoebill_transform_point(
            identity,
            point
        );

    SB_GRAPHICS_TEST(
        transformed.x == 10.0f
    );

    SB_GRAPHICS_TEST(
        transformed.y == 20.0f
    );

    ShoebillTransform translation =
        shoebill_transform_translation(
            5.0f,
            10.0f
        );

    transformed = shoebill_transform_point(
        translation,
        point
    );

    SB_GRAPHICS_TEST(
        transformed.x == 15.0f
    );

    SB_GRAPHICS_TEST(
        transformed.y == 30.0f
    );

    ShoebillTransform inverse;

    SB_GRAPHICS_TEST(
        shoebill_transform_inverse(
            translation,
            &inverse
        )
    );

    transformed = shoebill_transform_point(
        inverse,
        transformed
    );

    SB_GRAPHICS_TEST(
        transformed.x == 10.0f
    );

    SB_GRAPHICS_TEST(
        transformed.y == 20.0f
    );

    ShoebillTransform singular =
        shoebill_transform_scale(
            0.0f,
            1.0f
        );

    SB_GRAPHICS_TEST(
        !shoebill_transform_inverse(
            singular,
            &inverse
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_pixel_bytes_per_pixel(
            SHOEBILL_PIXEL_RGBA8888
        ) == 4
    );

    SB_GRAPHICS_TEST(
        shoebill_pixel_bytes_per_pixel(
            SHOEBILL_PIXEL_RGB565
        ) == 2
    );

    SB_GRAPHICS_TEST(
        shoebill_pixel_bytes_per_pixel(
            SHOEBILL_PIXEL_RGBA32F
        ) == 16
    );

    uint64_t bytes = 0;

    SB_GRAPHICS_TEST(
        shoebill_pixel_buffer_size(
            1920,
            1080,
            SHOEBILL_PIXEL_RGBA8888,
            &bytes
        )
    );

    SB_GRAPHICS_TEST(
        bytes == UINT64_C(8294400)
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_dpi_to_scale(
            192.0f
        ) == 2.0f
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_logical_to_pixel(
            100,
            2.0f
        ) == 200
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_pixel_to_logical(
            200,
            2.0f
        ) == 100
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_visible_columns(
            800,
            8
        ) == 100
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_visible_rows(
            600,
            20
        ) == 30
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_next_tab_stop(
            5,
            4
        ) == 8
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_next_tab_stop(
            8,
            4
        ) == 12
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_unicode_scalar_valid(
            0x10FFFF
        )
    );

    SB_GRAPHICS_TEST(
        !shoebill_graphics_unicode_scalar_valid(
            0xD800
        )
    );

    uint8_t utf8[4];

    uint32_t encoded =
        shoebill_graphics_utf8_encode(
            0x1F600,
            utf8
        );

    SB_GRAPHICS_TEST(encoded == 4);

    SB_GRAPHICS_TEST(
        shoebill_graphics_utf8_validate(
            utf8,
            encoded
        )
    );

    uint32_t codepoint = 0;
    uint32_t consumed = 0;

    SB_GRAPHICS_TEST(
        shoebill_graphics_utf8_decode(
            utf8,
            encoded,
            &codepoint,
            &consumed
        )
    );

    SB_GRAPHICS_TEST(
        codepoint == 0x1F600
    );

    SB_GRAPHICS_TEST(
        consumed == 4
    );

    const uint8_t invalid_utf8[] = {
        0xC0, 0x80
    };

    SB_GRAPHICS_TEST(
        !shoebill_graphics_utf8_validate(
            invalid_utf8,
            sizeof(invalid_utf8)
        )
    );

    ShoebillWindowOptions window_options;

    shoebill_window_options_init(
        &window_options
    );

    SB_GRAPHICS_TEST(
        shoebill_window_options_valid(
            &window_options
        )
    );

    ShoebillRendererOptions renderer_options;

    shoebill_renderer_options_init(
        &renderer_options
    );

    SB_GRAPHICS_TEST(
        shoebill_renderer_options_valid(
            &renderer_options
        )
    );

    ShoebillTextureOptions texture_options;

    shoebill_texture_options_init(
        &texture_options,
        256,
        256
    );

    SB_GRAPHICS_TEST(
        shoebill_texture_options_valid(
            &texture_options
        )
    );

    texture_options.width = -1;

    SB_GRAPHICS_TEST(
        !shoebill_texture_options_valid(
            &texture_options
        )
    );

    ShoebillFontOptions font_options;

    shoebill_font_options_init(
        &font_options
    );

    SB_GRAPHICS_TEST(
        shoebill_font_options_valid(
            &font_options
        )
    );

    ShoebillTextOptions text_options;

    shoebill_text_options_init(
        &text_options
    );

    SB_GRAPHICS_TEST(
        shoebill_text_options_valid(
            &text_options
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_fps(
            INT64_C(10000000)
        ) == 100.0
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_frame_budget_ns(
            60
        ) == INT64_C(16666666)
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_event_is_keyboard(
            SHOEBILL_EVENT_KEY_DOWN
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_event_is_mouse(
            SHOEBILL_EVENT_MOUSE_MOVE
        )
    );

    SB_GRAPHICS_TEST(
        shoebill_graphics_event_is_text(
            SHOEBILL_EVENT_IME_COMMIT
        )
    );

    SB_GRAPHICS_TEST(
        !shoebill_graphics_api_valid(NULL)
    );

#undef SB_GRAPHICS_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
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
    sizeof(ShoebillRect) == 16,
    "Invalid rectangle ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTransform) == 24,
    "Invalid transform ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillGraphicsStatus) == 4,
    "Invalid graphics status ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTextureHandle) == 8,
    "Invalid texture handle ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillFontHandle) == 8,
    "Invalid font handle ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillGraphicsApi, struct_size) == 0,
    "Invalid graphics API layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillGraphicsApi, abi_version) == 4,
    "Invalid graphics ABI version layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillGraphicsEvent, abi_version) == 4,
    "Invalid graphics event ABI"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_GRAPHICS_H */
