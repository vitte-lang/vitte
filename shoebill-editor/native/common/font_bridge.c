// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <math.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_FONT_ABI_VERSION       1
#define SHOEBILL_FONT_CACHE_CAPACITY    128
#define SHOEBILL_FONT_PATH_CAPACITY     4096
#define SHOEBILL_FONT_ERROR_CAPACITY    1024
#define SHOEBILL_FONT_MIN_SIZE          4.0f
#define SHOEBILL_FONT_MAX_SIZE          512.0f
#define SHOEBILL_FONT_DEFAULT_SIZE      14.0f
#define SHOEBILL_FONT_DEFAULT_DPI       96
#define SHOEBILL_FONT_MAX_TEXT_LENGTH   16777216

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_FONT_OK                0
#define SHOEBILL_FONT_ERROR            -1
#define SHOEBILL_FONT_INVALID          -2
#define SHOEBILL_FONT_NOT_FOUND        -3
#define SHOEBILL_FONT_NO_MEMORY        -4
#define SHOEBILL_FONT_NOT_INITIALIZED  -5
#define SHOEBILL_FONT_CACHE_FULL       -6
#define SHOEBILL_FONT_UNSUPPORTED      -7
#define SHOEBILL_FONT_OVERFLOW         -8
#define SHOEBILL_FONT_BUSY             -9

/* ============================================================
 * Font styles
 * ============================================================ */

#define SHOEBILL_FONT_STYLE_NORMAL         0
#define SHOEBILL_FONT_STYLE_BOLD           1
#define SHOEBILL_FONT_STYLE_ITALIC         2
#define SHOEBILL_FONT_STYLE_UNDERLINE      4
#define SHOEBILL_FONT_STYLE_STRIKETHROUGH  8

/* ============================================================
 * Font hinting
 * ============================================================ */

#define SHOEBILL_FONT_HINT_NORMAL       0
#define SHOEBILL_FONT_HINT_LIGHT        1
#define SHOEBILL_FONT_HINT_MONO         2
#define SHOEBILL_FONT_HINT_NONE         3
#define SHOEBILL_FONT_HINT_LIGHT_SUBPIXEL 4

/* ============================================================
 * Rendering modes
 * ============================================================ */

#define SHOEBILL_FONT_RENDER_SOLID      0
#define SHOEBILL_FONT_RENDER_BLENDED    1
#define SHOEBILL_FONT_RENDER_SHADED     2
#define SHOEBILL_FONT_RENDER_LCD        3

/* ============================================================
 * Text alignment
 * ============================================================ */

#define SHOEBILL_FONT_ALIGN_LEFT        0
#define SHOEBILL_FONT_ALIGN_CENTER      1
#define SHOEBILL_FONT_ALIGN_RIGHT       2

/* ============================================================
 * Font categories
 * ============================================================ */

#define SHOEBILL_FONT_CATEGORY_UNKNOWN    0
#define SHOEBILL_FONT_CATEGORY_MONOSPACE  1
#define SHOEBILL_FONT_CATEGORY_SERIF      2
#define SHOEBILL_FONT_CATEGORY_SANS       3
#define SHOEBILL_FONT_CATEGORY_SYMBOL     4
#define SHOEBILL_FONT_CATEGORY_EMOJI      5

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t alpha;

} ShoebillFontColor;

typedef struct {
    int32_t width;
    int32_t height;

} ShoebillFontDimensions;

typedef struct {
    int32_t height;
    int32_t ascent;
    int32_t descent;
    int32_t line_skip;

    int32_t outline;
    int32_t style;
    int32_t hinting;

    uint32_t fixed_width;
    uint32_t kerning;

    float point_size;

} ShoebillFontMetrics;

typedef struct {
    uint32_t codepoint;

    int32_t min_x;
    int32_t max_x;
    int32_t min_y;
    int32_t max_y;

    int32_t advance;

    uint32_t available;

} ShoebillGlyphMetrics;

typedef struct {
    float point_size;

    uint32_t horizontal_dpi;
    uint32_t vertical_dpi;

    int32_t style;
    int32_t hinting;
    int32_t outline;
    int32_t alignment;

    uint32_t kerning;

} ShoebillFontOptions;

typedef struct {
    uint64_t opened;
    uint64_t closed;
    uint64_t rendered;
    uint64_t measured;
    uint64_t cache_hits;
    uint64_t cache_misses;
    uint64_t cache_evictions;
    uint64_t errors;

} ShoebillFontStatistics;

typedef struct {
    TTF_Font *native;

    char *path;

    ShoebillFontOptions options;

    uint32_t references;
    uint64_t last_used;

} ShoebillFont;

typedef struct {
    ShoebillFont *entries[SHOEBILL_FONT_CACHE_CAPACITY];

    uint32_t count;
    uint64_t sequence;

} ShoebillFontCache;

typedef struct {
    SDL_Texture *native;

    int32_t width;
    int32_t height;

} ShoebillFontTexture;

/* ============================================================
 * Global state
 *
 * Font operations are expected to run on the UI thread.
 * ============================================================ */

static bool font_initialized = false;

static ShoebillFontCache font_cache;

static ShoebillFontStatistics font_statistics;

static uint64_t font_live_objects = 0;

#if defined(_MSC_VER)
#define SHOEBILL_FONT_THREAD_LOCAL __declspec(thread)
#else
#define SHOEBILL_FONT_THREAD_LOCAL _Thread_local
#endif

static SHOEBILL_FONT_THREAD_LOCAL int32_t font_last_status;

static SHOEBILL_FONT_THREAD_LOCAL char
    font_last_error[SHOEBILL_FONT_ERROR_CAPACITY];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t font_set_error(
    int32_t status,
    const char *message
)
{
    font_last_status = status;

    snprintf(
        font_last_error,
        sizeof(font_last_error),
        "%s",
        message != NULL ? message : ""
    );

    if (status != SHOEBILL_FONT_OK) {
        ++font_statistics.errors;
    }

    return status;
}

static int32_t font_success(void)
{
    return font_set_error(
        SHOEBILL_FONT_OK,
        ""
    );
}

static int32_t font_invalid(const char *message)
{
    return font_set_error(
        SHOEBILL_FONT_INVALID,
        message
    );
}

static int32_t font_sdl_error(void)
{
    return font_set_error(
        SHOEBILL_FONT_ERROR,
        SDL_GetError()
    );
}

static bool font_require_initialized(void)
{
    if (!font_initialized) {
        font_set_error(
            SHOEBILL_FONT_NOT_INITIALIZED,
            "Font subsystem is not initialized"
        );

        return false;
    }

    return true;
}

/* ============================================================
 * Validation
 * ============================================================ */

static bool font_size_valid(float size)
{
    return isfinite(size) &&
           size >= SHOEBILL_FONT_MIN_SIZE &&
           size <= SHOEBILL_FONT_MAX_SIZE;
}

static bool font_path_valid(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }

    size_t length = 0;

    while (length < SHOEBILL_FONT_PATH_CAPACITY &&
           path[length] != '\0') {
        ++length;
    }

    return length < SHOEBILL_FONT_PATH_CAPACITY;
}

static bool font_codepoint_valid(uint32_t value)
{
    if (value > UINT32_C(0x10FFFF)) {
        return false;
    }

    if (value >= UINT32_C(0xD800) &&
        value <= UINT32_C(0xDFFF)) {
        return false;
    }

    return true;
}

static bool font_handle_valid(
    const ShoebillFont *font
)
{
    return font != NULL &&
           font->native != NULL &&
           font->references > 0;
}

static bool font_text_valid(
    const char *text,
    uint64_t length
)
{
    if (text == NULL && length != 0) {
        return false;
    }

    if (length > SHOEBILL_FONT_MAX_TEXT_LENGTH ||
        length > SIZE_MAX) {
        return false;
    }

    return true;
}

/* ============================================================
 * UTF-8 validation
 * ============================================================ */

bool shoebill_font_validate_utf8(
    const uint8_t *text,
    uint64_t length
)
{
    if (!font_text_valid(
            (const char *)text,
            length
        )) {
        return false;
    }

    uint64_t position = 0;

    while (position < length) {
        uint8_t first = text[position++];

        if (first <= 0x7F) {
            continue;
        }

        uint32_t codepoint;
        uint32_t minimum;
        uint32_t continuation;

        if (first >= 0xC2 && first <= 0xDF) {
            codepoint = first & 0x1F;
            minimum = 0x80;
            continuation = 1;

        } else if (first >= 0xE0 && first <= 0xEF) {
            codepoint = first & 0x0F;
            minimum = 0x800;
            continuation = 2;

        } else if (first >= 0xF0 && first <= 0xF4) {
            codepoint = first & 0x07;
            minimum = 0x10000;
            continuation = 3;

        } else {
            return false;
        }

        if (continuation > length - position) {
            return false;
        }

        for (uint32_t index = 0;
             index < continuation;
             ++index) {

            uint8_t next = text[position++];

            if ((next & 0xC0) != 0x80) {
                return false;
            }

            codepoint =
                (codepoint << 6) |
                (next & 0x3F);
        }

        if (codepoint < minimum ||
            !font_codepoint_valid(codepoint)) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * UTF-8 encoding
 * ============================================================ */

static uint32_t font_encode_utf8(
    uint32_t codepoint,
    char output[5]
)
{
    if (!font_codepoint_valid(codepoint)) {
        return 0;
    }

    if (codepoint <= 0x7F) {
        output[0] = (char)codepoint;
        output[1] = '\0';

        return 1;
    }

    if (codepoint <= 0x7FF) {
        output[0] = (char)(0xC0 | (codepoint >> 6));
        output[1] = (char)(0x80 | (codepoint & 0x3F));
        output[2] = '\0';

        return 2;
    }

    if (codepoint <= 0xFFFF) {
        output[0] = (char)(0xE0 | (codepoint >> 12));
        output[1] = (char)(
            0x80 | ((codepoint >> 6) & 0x3F)
        );
        output[2] = (char)(0x80 | (codepoint & 0x3F));
        output[3] = '\0';

        return 3;
    }

    output[0] = (char)(0xF0 | (codepoint >> 18));
    output[1] = (char)(
        0x80 | ((codepoint >> 12) & 0x3F)
    );
    output[2] = (char)(
        0x80 | ((codepoint >> 6) & 0x3F)
    );
    output[3] = (char)(0x80 | (codepoint & 0x3F));
    output[4] = '\0';

    return 4;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static char *font_duplicate(const char *text)
{
    if (text == NULL) {
        return NULL;
    }

    size_t length = strlen(text);

    char *result = malloc(length + 1);

    if (result == NULL) {
        font_set_error(
            SHOEBILL_FONT_NO_MEMORY,
            "Unable to allocate string"
        );

        return NULL;
    }

    memcpy(result, text, length + 1);

    return result;
}

static char *font_duplicate_path(
    const uint8_t *path,
    uint64_t length
)
{
    if (path == NULL ||
        length == 0 ||
        length >= SHOEBILL_FONT_PATH_CAPACITY) {

        font_invalid("Invalid font path");

        return NULL;
    }

    if (memchr(path, 0, (size_t)length) != NULL) {
        font_invalid("Embedded NUL in font path");

        return NULL;
    }

    if (!shoebill_font_validate_utf8(path, length)) {
        font_invalid("Invalid UTF-8 font path");

        return NULL;
    }

    char *result = malloc((size_t)length + 1);

    if (result == NULL) {
        font_set_error(
            SHOEBILL_FONT_NO_MEMORY,
            "Unable to allocate font path"
        );

        return NULL;
    }

    memcpy(result, path, (size_t)length);

    result[length] = '\0';

    return result;
}

static int64_t font_copy_string(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (source == NULL) {
        return font_invalid("Invalid source string");
    }

    size_t length = strlen(source);

    if (destination == NULL && capacity == 0) {
        font_success();

        return (int64_t)length;
    }

    if (destination == NULL) {
        return font_invalid("Invalid destination");
    }

    if (capacity <= length) {
        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Destination buffer is too small"
        );
    }

    memcpy(destination, source, length + 1);

    font_success();

    return (int64_t)length;
}

/* ============================================================
 * Color conversion
 * ============================================================ */

static SDL_Color font_native_color(
    ShoebillFontColor color
)
{
    SDL_Color result;

    result.r = color.red;
    result.g = color.green;
    result.b = color.blue;
    result.a = color.alpha;

    return result;
}

static ShoebillFontColor font_unpack_color(
    uint32_t rgba
)
{
    ShoebillFontColor color;

    color.red   = (uint8_t)(rgba >> 24);
    color.green = (uint8_t)(rgba >> 16);
    color.blue  = (uint8_t)(rgba >> 8);
    color.alpha = (uint8_t)rgba;

    return color;
}

uint32_t shoebill_font_pack_color(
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

/* ============================================================
 * Style conversion
 * ============================================================ */

static TTF_FontStyleFlags font_native_style(
    int32_t style
)
{
    TTF_FontStyleFlags result = TTF_STYLE_NORMAL;

    if (style & SHOEBILL_FONT_STYLE_BOLD) {
        result |= TTF_STYLE_BOLD;
    }

    if (style & SHOEBILL_FONT_STYLE_ITALIC) {
        result |= TTF_STYLE_ITALIC;
    }

    if (style & SHOEBILL_FONT_STYLE_UNDERLINE) {
        result |= TTF_STYLE_UNDERLINE;
    }

    if (style & SHOEBILL_FONT_STYLE_STRIKETHROUGH) {
        result |= TTF_STYLE_STRIKETHROUGH;
    }

    return result;
}

static TTF_HintingFlags font_native_hinting(
    int32_t hinting
)
{
    switch (hinting) {
        case SHOEBILL_FONT_HINT_LIGHT:
            return TTF_HINTING_LIGHT;

        case SHOEBILL_FONT_HINT_MONO:
            return TTF_HINTING_MONO;

        case SHOEBILL_FONT_HINT_NONE:
            return TTF_HINTING_NONE;

        case SHOEBILL_FONT_HINT_LIGHT_SUBPIXEL:
            return TTF_HINTING_LIGHT_SUBPIXEL;

        default:
            return TTF_HINTING_NORMAL;
    }
}

static TTF_HorizontalAlignment font_native_alignment(
    int32_t alignment
)
{
    switch (alignment) {
        case SHOEBILL_FONT_ALIGN_CENTER:
            return TTF_HORIZONTAL_ALIGN_CENTER;

        case SHOEBILL_FONT_ALIGN_RIGHT:
            return TTF_HORIZONTAL_ALIGN_RIGHT;

        default:
            return TTF_HORIZONTAL_ALIGN_LEFT;
    }
}

/* ============================================================
 * Default font options
 * ============================================================ */

void shoebill_font_default_options(
    ShoebillFontOptions *output
)
{
    if (output == NULL) {
        return;
    }

    memset(output, 0, sizeof(*output));

    output->point_size = SHOEBILL_FONT_DEFAULT_SIZE;

    output->horizontal_dpi = SHOEBILL_FONT_DEFAULT_DPI;
    output->vertical_dpi = SHOEBILL_FONT_DEFAULT_DPI;

    output->style = SHOEBILL_FONT_STYLE_NORMAL;
    output->hinting = SHOEBILL_FONT_HINT_NORMAL;
    output->alignment = SHOEBILL_FONT_ALIGN_LEFT;

    output->outline = 0;
    output->kerning = 1;
}

static bool font_options_valid(
    const ShoebillFontOptions *options
)
{
    if (options == NULL ||
        !font_size_valid(options->point_size)) {
        return false;
    }

    if (options->horizontal_dpi == 0 ||
        options->vertical_dpi == 0 ||
        options->horizontal_dpi > 1200 ||
        options->vertical_dpi > 1200) {
        return false;
    }

    if (options->style < 0 ||
        (options->style & ~15) != 0) {
        return false;
    }

    if (options->hinting < 0 ||
        options->hinting > 4) {
        return false;
    }

    if (options->outline < 0 ||
        options->outline > 64) {
        return false;
    }

    if (options->alignment < 0 ||
        options->alignment > 2) {
        return false;
    }

    return options->kerning <= 1;
}

static bool font_options_equal(
    const ShoebillFontOptions *left,
    const ShoebillFontOptions *right
)
{
    return left->point_size == right->point_size &&
           left->horizontal_dpi == right->horizontal_dpi &&
           left->vertical_dpi == right->vertical_dpi &&
           left->style == right->style &&
           left->hinting == right->hinting &&
           left->outline == right->outline &&
           left->alignment == right->alignment &&
           left->kerning == right->kerning;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_font_initialize(void)
{
    if (font_initialized) {
        return font_success();
    }

    if (!TTF_Init()) {
        return font_sdl_error();
    }

    memset(&font_cache, 0, sizeof(font_cache));

    memset(
        &font_statistics,
        0,
        sizeof(font_statistics)
    );

    font_live_objects = 0;
    font_initialized = true;

    return font_success();
}

bool shoebill_font_is_initialized(void)
{
    return font_initialized;
}

/* ============================================================
 * Font destruction
 * ============================================================ */

static void font_destroy(ShoebillFont *font)
{
    if (font == NULL) {
        return;
    }

    if (font->native != NULL) {
        TTF_CloseFont(font->native);
    }

    free(font->path);
    free(font);

    if (font_live_objects > 0) {
        --font_live_objects;
    }

    ++font_statistics.closed;
}

/* ============================================================
 * Native font configuration
 * ============================================================ */

static bool font_apply_options(
    TTF_Font *native,
    const ShoebillFontOptions *options
)
{
    if (!TTF_SetFontSizeDPI(
            native,
            options->point_size,
            (int)options->horizontal_dpi,
            (int)options->vertical_dpi
        )) {
        return false;
    }

    TTF_SetFontStyle(
        native,
        font_native_style(options->style)
    );

    TTF_SetFontHinting(
        native,
        font_native_hinting(options->hinting)
    );

    TTF_SetFontKerning(
        native,
        options->kerning != 0
    );

    TTF_SetFontWrapAlignment(
        native,
        font_native_alignment(options->alignment)
    );

    if (!TTF_SetFontOutline(
            native,
            options->outline
        )) {
        return false;
    }

    return true;
}

/* ============================================================
 * Font creation
 * ============================================================ */

static ShoebillFont *font_create(
    const char *path,
    const ShoebillFontOptions *options
)
{
    if (!font_require_initialized()) {
        return NULL;
    }

    if (!font_path_valid(path) ||
        !font_options_valid(options)) {

        font_invalid("Invalid font configuration");

        return NULL;
    }

    ShoebillFont *font = calloc(
        1,
        sizeof(*font)
    );

    if (font == NULL) {
        font_set_error(
            SHOEBILL_FONT_NO_MEMORY,
            "Unable to allocate font"
        );

        return NULL;
    }

    font->path = font_duplicate(path);

    if (font->path == NULL) {
        free(font);

        return NULL;
    }

    font->native = TTF_OpenFont(
        path,
        options->point_size
    );

    if (font->native == NULL) {
        font_sdl_error();

        free(font->path);
        free(font);

        return NULL;
    }

    if (!font_apply_options(
            font->native,
            options
        )) {

        font_sdl_error();

        TTF_CloseFont(font->native);

        free(font->path);
        free(font);

        return NULL;
    }

    font->options = *options;
    font->references = 1;

    ++font_live_objects;
    ++font_statistics.opened;

    font_success();

    return font;
}

/* ============================================================
 * Public font opening
 * ============================================================ */

ShoebillFont *shoebill_font_open(
    const char *path,
    float point_size
)
{
    ShoebillFontOptions options;

    shoebill_font_default_options(&options);

    options.point_size = point_size;

    return font_create(path, &options);
}

ShoebillFont *shoebill_font_open_with_options(
    const char *path,
    const ShoebillFontOptions *options
)
{
    return font_create(path, options);
}

ShoebillFont *shoebill_font_open_bytes(
    const uint8_t *path,
    uint64_t length,
    float point_size
)
{
    char *copy = font_duplicate_path(path, length);

    if (copy == NULL) {
        return NULL;
    }

    ShoebillFont *font = shoebill_font_open(
        copy,
        point_size
    );

    free(copy);

    return font;
}

ShoebillFont *shoebill_font_open_configured(
    const uint8_t *path,
    uint64_t length,
    float point_size,
    uint32_t horizontal_dpi,
    uint32_t vertical_dpi,
    int32_t style,
    int32_t hinting,
    int32_t outline,
    bool kerning
)
{
    char *copy = font_duplicate_path(path, length);

    if (copy == NULL) {
        return NULL;
    }

    ShoebillFontOptions options;

    shoebill_font_default_options(&options);

    options.point_size = point_size;
    options.horizontal_dpi = horizontal_dpi;
    options.vertical_dpi = vertical_dpi;
    options.style = style;
    options.hinting = hinting;
    options.outline = outline;
    options.kerning = kerning ? 1 : 0;

    ShoebillFont *font = font_create(
        copy,
        &options
    );

    free(copy);

    return font;
}

/* ============================================================
 * Reference management
 * ============================================================ */

ShoebillFont *shoebill_font_retain(
    ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    if (font->references == UINT32_MAX) {
        font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Font reference count overflow"
        );

        return NULL;
    }

    ++font->references;

    font_success();

    return font;
}

int32_t shoebill_font_close(
    ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    --font->references;

    if (font->references == 0) {
        font_destroy(font);
    }

    return font_success();
}

uint32_t shoebill_font_reference_count(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return 0;
    }

    return font->references;
}

/* ============================================================
 * Font cache
 * ============================================================ */

static int32_t font_cache_find(
    const char *path,
    const ShoebillFontOptions *options
)
{
    for (uint32_t index = 0;
         index < SHOEBILL_FONT_CACHE_CAPACITY;
         ++index) {

        ShoebillFont *font =
            font_cache.entries[index];

        if (font == NULL) {
            continue;
        }

        if (strcmp(font->path, path) == 0 &&
            font_options_equal(
                &font->options,
                options
            )) {

            return (int32_t)index;
        }
    }

    return -1;
}

static int32_t font_cache_empty_slot(void)
{
    for (uint32_t index = 0;
         index < SHOEBILL_FONT_CACHE_CAPACITY;
         ++index) {

        if (font_cache.entries[index] == NULL) {
            return (int32_t)index;
        }
    }

    return -1;
}

static int32_t font_cache_oldest_unused(void)
{
    int32_t result = -1;
    uint64_t oldest = UINT64_MAX;

    for (uint32_t index = 0;
         index < SHOEBILL_FONT_CACHE_CAPACITY;
         ++index) {

        ShoebillFont *font =
            font_cache.entries[index];

        if (font == NULL ||
            font->references != 1) {
            continue;
        }

        if (font->last_used < oldest) {
            oldest = font->last_used;
            result = (int32_t)index;
        }
    }

    return result;
}

static void font_cache_remove(uint32_t index)
{
    ShoebillFont *font =
        font_cache.entries[index];

    if (font == NULL) {
        return;
    }

    font_cache.entries[index] = NULL;

    --font_cache.count;

    shoebill_font_close(font);
}

ShoebillFont *shoebill_font_cache_acquire(
    const char *path,
    const ShoebillFontOptions *options
)
{
    if (!font_require_initialized()) {
        return NULL;
    }

    if (!font_path_valid(path) ||
        !font_options_valid(options)) {

        font_invalid("Invalid cached font request");

        return NULL;
    }

    int32_t index = font_cache_find(
        path,
        options
    );

    if (index >= 0) {
        ShoebillFont *font =
            font_cache.entries[index];

        font->last_used = ++font_cache.sequence;

        ++font_statistics.cache_hits;

        return shoebill_font_retain(font);
    }

    ++font_statistics.cache_misses;

    index = font_cache_empty_slot();

    if (index < 0) {
        index = font_cache_oldest_unused();

        if (index < 0) {
            font_set_error(
                SHOEBILL_FONT_CACHE_FULL,
                "All cached fonts are currently in use"
            );

            return NULL;
        }

        font_cache_remove((uint32_t)index);

        ++font_statistics.cache_evictions;
    }

    ShoebillFont *font = font_create(
        path,
        options
    );

    if (font == NULL) {
        return NULL;
    }

    font->last_used = ++font_cache.sequence;

    font_cache.entries[index] = font;

    ++font_cache.count;

    return shoebill_font_retain(font);
}

ShoebillFont *shoebill_font_cache_open(
    const char *path,
    float point_size
)
{
    ShoebillFontOptions options;

    shoebill_font_default_options(&options);

    options.point_size = point_size;

    return shoebill_font_cache_acquire(
        path,
        &options
    );
}

ShoebillFont *shoebill_font_cache_open_bytes(
    const uint8_t *path,
    uint64_t length,
    float point_size
)
{
    char *copy = font_duplicate_path(path, length);

    if (copy == NULL) {
        return NULL;
    }

    ShoebillFont *font =
        shoebill_font_cache_open(
            copy,
            point_size
        );

    free(copy);

    return font;
}

uint32_t shoebill_font_cache_count(void)
{
    return font_cache.count;
}

uint32_t shoebill_font_cache_capacity(void)
{
    return SHOEBILL_FONT_CACHE_CAPACITY;
}

uint32_t shoebill_font_cache_available(void)
{
    return SHOEBILL_FONT_CACHE_CAPACITY -
           font_cache.count;
}

uint32_t shoebill_font_cache_prune(void)
{
    uint32_t removed = 0;

    for (uint32_t index = 0;
         index < SHOEBILL_FONT_CACHE_CAPACITY;
         ++index) {

        ShoebillFont *font =
            font_cache.entries[index];

        if (font != NULL &&
            font->references == 1) {

            font_cache_remove(index);

            ++removed;
        }
    }

    font_success();

    return removed;
}

void shoebill_font_cache_clear(void)
{
    for (uint32_t index = 0;
         index < SHOEBILL_FONT_CACHE_CAPACITY;
         ++index) {

        font_cache_remove(index);
    }

    font_success();
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t shoebill_font_shutdown(void)
{
    if (!font_initialized) {
        return font_success();
    }

    shoebill_font_cache_clear();

    if (font_live_objects != 0) {
        return font_set_error(
            SHOEBILL_FONT_BUSY,
            "Font handles are still in use"
        );
    }

    TTF_Quit();

    font_initialized = false;

    memset(&font_cache, 0, sizeof(font_cache));

    return font_success();
}

/* ============================================================
 * Font metadata
 * ============================================================ */

int64_t shoebill_font_family(
    const ShoebillFont *font,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    const char *name =
        TTF_GetFontFamilyName(font->native);

    return font_copy_string(
        name != NULL ? name : "",
        destination,
        capacity
    );
}

int64_t shoebill_font_style_name(
    const ShoebillFont *font,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    const char *name =
        TTF_GetFontStyleName(font->native);

    return font_copy_string(
        name != NULL ? name : "",
        destination,
        capacity
    );
}

int64_t shoebill_font_path(
    const ShoebillFont *font,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    return font_copy_string(
        font->path,
        destination,
        capacity
    );
}

float shoebill_font_size(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return -1.0f;
    }

    font_success();

    return TTF_GetFontSize(font->native);
}

bool shoebill_font_is_monospace(
    const ShoebillFont *font
)
{
    return font_handle_valid(font) &&
           TTF_FontIsFixedWidth(font->native);
}

bool shoebill_font_is_scalable(
    const ShoebillFont *font
)
{
    return font_handle_valid(font) &&
           TTF_FontIsScalable(font->native);
}

int32_t shoebill_font_category(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return SHOEBILL_FONT_CATEGORY_UNKNOWN;
    }

    if (TTF_FontIsFixedWidth(font->native)) {
        return SHOEBILL_FONT_CATEGORY_MONOSPACE;
    }

    return SHOEBILL_FONT_CATEGORY_UNKNOWN;
}

/* ============================================================
 * Font metrics
 * ============================================================ */

int32_t shoebill_font_height(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    font_success();

    return TTF_GetFontHeight(font->native);
}

int32_t shoebill_font_ascent(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    font_success();

    return TTF_GetFontAscent(font->native);
}

int32_t shoebill_font_descent(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    font_success();

    return TTF_GetFontDescent(font->native);
}

int32_t shoebill_font_line_skip(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        return font_invalid("Invalid font handle");
    }

    font_success();

    return TTF_GetFontLineSkip(font->native);
}

int32_t shoebill_font_metrics(
    const ShoebillFont *font,
    ShoebillFontMetrics *output
)
{
    if (!font_handle_valid(font) ||
        output == NULL) {

        return font_invalid(
            "Invalid font metrics request"
        );
    }

    memset(output, 0, sizeof(*output));

    output->height =
        TTF_GetFontHeight(font->native);

    output->ascent =
        TTF_GetFontAscent(font->native);

    output->descent =
        TTF_GetFontDescent(font->native);

    output->line_skip =
        TTF_GetFontLineSkip(font->native);

    output->outline = font->options.outline;
    output->style = font->options.style;
    output->hinting = font->options.hinting;

    output->fixed_width =
        TTF_FontIsFixedWidth(font->native);

    output->kerning =
        TTF_GetFontKerning(font->native);

    output->point_size =
        TTF_GetFontSize(font->native);

    return font_success();
}

/* ============================================================
 * Font variants
 *
 * Cached fonts are immutable. Changes create a new font.
 * ============================================================ */

ShoebillFont *shoebill_font_with_size(
    const ShoebillFont *font,
    float point_size
)
{
    if (!font_handle_valid(font) ||
        !font_size_valid(point_size)) {

        font_invalid("Invalid font size");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.point_size = point_size;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_with_style(
    const ShoebillFont *font,
    int32_t style
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.style = style;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_with_dpi(
    const ShoebillFont *font,
    uint32_t horizontal,
    uint32_t vertical
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.horizontal_dpi = horizontal;
    options.vertical_dpi = vertical;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_with_outline(
    const ShoebillFont *font,
    int32_t outline
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.outline = outline;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_with_hinting(
    const ShoebillFont *font,
    int32_t hinting
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.hinting = hinting;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_with_kerning(
    const ShoebillFont *font,
    bool enabled
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    ShoebillFontOptions options = font->options;

    options.kerning = enabled ? 1 : 0;

    return shoebill_font_cache_acquire(
        font->path,
        &options
    );
}

ShoebillFont *shoebill_font_bold(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    return shoebill_font_with_style(
        font,
        font->options.style |
        SHOEBILL_FONT_STYLE_BOLD
    );
}

ShoebillFont *shoebill_font_italic(
    const ShoebillFont *font
)
{
    if (!font_handle_valid(font)) {
        font_invalid("Invalid font handle");

        return NULL;
    }

    return shoebill_font_with_style(
        font,
        font->options.style |
        SHOEBILL_FONT_STYLE_ITALIC
    );
}

ShoebillFont *shoebill_font_regular(
    const ShoebillFont *font
)
{
    return shoebill_font_with_style(
        font,
        SHOEBILL_FONT_STYLE_NORMAL
    );
}

/* ============================================================
 * Glyph availability
 * ============================================================ */

bool shoebill_font_has_glyph(
    const ShoebillFont *font,
    uint32_t codepoint
)
{
    if (!font_handle_valid(font) ||
        !font_codepoint_valid(codepoint)) {
        return false;
    }

    return TTF_FontHasGlyph(
        font->native,
        codepoint
    );
}

int32_t shoebill_font_glyph_metrics(
    const ShoebillFont *font,
    uint32_t codepoint,
    ShoebillGlyphMetrics *output
)
{
    if (!font_handle_valid(font) ||
        !font_codepoint_valid(codepoint) ||
        output == NULL) {

        return font_invalid(
            "Invalid glyph metrics request"
        );
    }

    memset(output, 0, sizeof(*output));

    output->codepoint = codepoint;

    if (!TTF_FontHasGlyph(
            font->native,
            codepoint
        )) {

        return font_set_error(
            SHOEBILL_FONT_NOT_FOUND,
            "Glyph is unavailable"
        );
    }

    int min_x;
    int max_x;
    int min_y;
    int max_y;
    int advance;

    if (!TTF_GetGlyphMetrics(
            font->native,
            codepoint,
            &min_x,
            &max_x,
            &min_y,
            &max_y,
            &advance
        )) {

        return font_sdl_error();
    }

    output->min_x = min_x;
    output->max_x = max_x;
    output->min_y = min_y;
    output->max_y = max_y;
    output->advance = advance;
    output->available = 1;

    return font_success();
}

int32_t shoebill_font_glyph_advance(
    const ShoebillFont *font,
    uint32_t codepoint,
    int32_t *advance
)
{
    if (advance == NULL) {
        return font_invalid("Missing advance output");
    }

    ShoebillGlyphMetrics metrics;

    int32_t status = shoebill_font_glyph_metrics(
        font,
        codepoint,
        &metrics
    );

    if (status != SHOEBILL_FONT_OK) {
        return status;
    }

    *advance = metrics.advance;

    return font_success();
}

/* ============================================================
 * Glyph kerning
 * ============================================================ */

int32_t shoebill_font_glyph_kerning(
    const ShoebillFont *font,
    uint32_t left,
    uint32_t right,
    int32_t *output
)
{
    if (!font_handle_valid(font) ||
        !font_codepoint_valid(left) ||
        !font_codepoint_valid(right) ||
        output == NULL) {

        return font_invalid(
            "Invalid kerning request"
        );
    }

    int kerning = 0;

    if (!TTF_GetGlyphKerning(
            font->native,
            left,
            right,
            &kerning
        )) {

        return font_sdl_error();
    }

    *output = kerning;

    return font_success();
}

/* ============================================================
 * Text measurement
 * ============================================================ */

int32_t shoebill_font_measure(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    int32_t *width,
    int32_t *height
)
{
    if (!font_handle_valid(font) ||
        !font_text_valid(
            (const char *)text,
            length
        ) ||
        width == NULL ||
        height == NULL) {

        return font_invalid(
            "Invalid text measurement request"
        );
    }

    *width = 0;
    *height = TTF_GetFontHeight(font->native);

    if (length == 0) {
        return font_success();
    }

    if (!shoebill_font_validate_utf8(
            text,
            length
        )) {

        return font_invalid("Invalid UTF-8 text");
    }

    int native_width;
    int native_height;

    if (!TTF_GetStringSize(
            font->native,
            (const char *)text,
            (size_t)length,
            &native_width,
            &native_height
        )) {

        return font_sdl_error();
    }

    *width = native_width;
    *height = native_height;

    ++font_statistics.measured;

    return font_success();
}

int32_t shoebill_font_measure_wrapped(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    int32_t wrap_width,
    int32_t *width,
    int32_t *height
)
{
    if (!font_handle_valid(font) ||
        !font_text_valid(
            (const char *)text,
            length
        ) ||
        wrap_width < 0 ||
        width == NULL ||
        height == NULL) {

        return font_invalid(
            "Invalid wrapped measurement request"
        );
    }

    if (length == 0) {
        *width = 0;
        *height = TTF_GetFontHeight(font->native);

        return font_success();
    }

    if (!shoebill_font_validate_utf8(
            text,
            length
        )) {

        return font_invalid("Invalid UTF-8 text");
    }

    int native_width;
    int native_height;

    if (!TTF_GetStringSizeWrapped(
            font->native,
            (const char *)text,
            (size_t)length,
            wrap_width,
            &native_width,
            &native_height
        )) {

        return font_sdl_error();
    }

    *width = native_width;
    *height = native_height;

    ++font_statistics.measured;

    return font_success();
}

int32_t shoebill_font_measure_fit(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    int32_t maximum_width,
    int32_t *measured_width,
    uint64_t *byte_count
)
{
    if (!font_handle_valid(font) ||
        !font_text_valid(
            (const char *)text,
            length
        ) ||
        maximum_width < 0 ||
        measured_width == NULL ||
        byte_count == NULL) {

        return font_invalid(
            "Invalid text fitting request"
        );
    }

    *measured_width = 0;
    *byte_count = 0;

    if (length == 0) {
        return font_success();
    }

    if (!shoebill_font_validate_utf8(
            text,
            length
        )) {

        return font_invalid("Invalid UTF-8 text");
    }

    int width = 0;
    size_t count = 0;

    if (!TTF_MeasureString(
            font->native,
            (const char *)text,
            (size_t)length,
            maximum_width,
            &width,
            &count
        )) {

        return font_sdl_error();
    }

    *measured_width = width;
    *byte_count = (uint64_t)count;

    ++font_statistics.measured;

    return font_success();
}

int32_t shoebill_font_text_width(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length
)
{
    int32_t width;
    int32_t height;

    int32_t status = shoebill_font_measure(
        font,
        text,
        length,
        &width,
        &height
    );

    return status == SHOEBILL_FONT_OK
        ? width
        : status;
}

/* ============================================================
 * Editor cell metrics
 * ============================================================ */

int32_t shoebill_font_cell_width(
    const ShoebillFont *font
)
{
    static const uint8_t sample[] = "M";

    return shoebill_font_text_width(
        font,
        sample,
        1
    );
}

int32_t shoebill_font_space_width(
    const ShoebillFont *font
)
{
    static const uint8_t sample[] = " ";

    return shoebill_font_text_width(
        font,
        sample,
        1
    );
}

int32_t shoebill_font_tab_width(
    const ShoebillFont *font,
    uint32_t tab_size
)
{
    if (tab_size == 0 || tab_size > 64) {
        return font_invalid("Invalid tab size");
    }

    int32_t width =
        shoebill_font_space_width(font);

    if (width < 0) {
        return width;
    }

    if ((uint64_t)width * tab_size > INT32_MAX) {
        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Tab width overflow"
        );
    }

    return width * (int32_t)tab_size;
}

int32_t shoebill_font_visible_columns(
    const ShoebillFont *font,
    int32_t viewport_width
)
{
    if (viewport_width < 0) {
        return font_invalid("Invalid viewport width");
    }

    if (!shoebill_font_is_monospace(font)) {
        return font_set_error(
            SHOEBILL_FONT_UNSUPPORTED,
            "Fixed columns require a monospace font"
        );
    }

    int32_t width =
        shoebill_font_cell_width(font);

    if (width <= 0) {
        return SHOEBILL_FONT_ERROR;
    }

    return viewport_width / width;
}

int32_t shoebill_font_visible_rows(
    const ShoebillFont *font,
    int32_t viewport_height
)
{
    if (viewport_height < 0) {
        return font_invalid(
            "Invalid viewport height"
        );
    }

    int32_t height =
        shoebill_font_line_skip(font);

    if (height <= 0) {
        return SHOEBILL_FONT_ERROR;
    }

    return viewport_height / height;
}

int64_t shoebill_font_column_to_x(
    const ShoebillFont *font,
    uint64_t column
)
{
    if (!shoebill_font_is_monospace(font)) {
        return font_set_error(
            SHOEBILL_FONT_UNSUPPORTED,
            "Fixed columns require a monospace font"
        );
    }

    int32_t width =
        shoebill_font_cell_width(font);

    if (width <= 0) {
        return SHOEBILL_FONT_ERROR;
    }

    if (column > (uint64_t)INT64_MAX /
                 (uint64_t)width) {

        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Column coordinate overflow"
        );
    }

    return (int64_t)(column * (uint64_t)width);
}

int64_t shoebill_font_row_to_y(
    const ShoebillFont *font,
    uint64_t row
)
{
    int32_t height =
        shoebill_font_line_skip(font);

    if (height <= 0) {
        return SHOEBILL_FONT_ERROR;
    }

    if (row > (uint64_t)INT64_MAX /
              (uint64_t)height) {

        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Row coordinate overflow"
        );
    }

    return (int64_t)(row * (uint64_t)height);
}

/* ============================================================
 * Surface rendering
 * ============================================================ */

SDL_Surface *shoebill_font_render_surface(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    uint32_t foreground,
    uint32_t background,
    int32_t mode
)
{
    if (!font_handle_valid(font) ||
        !font_text_valid(
            (const char *)text,
            length
        ) ||
        length == 0) {

        font_invalid("Invalid rendering request");

        return NULL;
    }

    if (!shoebill_font_validate_utf8(
            text,
            length
        )) {

        font_invalid("Invalid UTF-8 text");

        return NULL;
    }

    SDL_Color fg = font_native_color(
        font_unpack_color(foreground)
    );

    SDL_Color bg = font_native_color(
        font_unpack_color(background)
    );

    SDL_Surface *surface = NULL;

    switch (mode) {
        case SHOEBILL_FONT_RENDER_SOLID:

            surface = TTF_RenderText_Solid(
                font->native,
                (const char *)text,
                (size_t)length,
                fg
            );

            break;

        case SHOEBILL_FONT_RENDER_BLENDED:

            surface = TTF_RenderText_Blended(
                font->native,
                (const char *)text,
                (size_t)length,
                fg
            );

            break;

        case SHOEBILL_FONT_RENDER_SHADED:

            surface = TTF_RenderText_Shaded(
                font->native,
                (const char *)text,
                (size_t)length,
                fg,
                bg
            );

            break;

        case SHOEBILL_FONT_RENDER_LCD:

            surface = TTF_RenderText_LCD(
                font->native,
                (const char *)text,
                (size_t)length,
                fg,
                bg
            );

            break;

        default:

            font_invalid("Invalid rendering mode");

            return NULL;
    }

    if (surface == NULL) {
        font_sdl_error();

        return NULL;
    }

    ++font_statistics.rendered;

    font_success();

    return surface;
}

SDL_Surface *shoebill_font_render_wrapped(
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    uint32_t foreground,
    int32_t wrap_width
)
{
    if (!font_handle_valid(font) ||
        !font_text_valid(
            (const char *)text,
            length
        ) ||
        length == 0 ||
        wrap_width < 0) {

        font_invalid(
            "Invalid wrapped rendering request"
        );

        return NULL;
    }

    if (!shoebill_font_validate_utf8(
            text,
            length
        )) {

        font_invalid("Invalid UTF-8 text");

        return NULL;
    }

    SDL_Color color = font_native_color(
        font_unpack_color(foreground)
    );

    SDL_Surface *surface =
        TTF_RenderText_Blended_Wrapped(
            font->native,
            (const char *)text,
            (size_t)length,
            color,
            wrap_width
        );

    if (surface == NULL) {
        font_sdl_error();

        return NULL;
    }

    ++font_statistics.rendered;

    font_success();

    return surface;
}

SDL_Surface *shoebill_font_render_glyph(
    const ShoebillFont *font,
    uint32_t codepoint,
    uint32_t foreground
)
{
    if (!font_handle_valid(font) ||
        !font_codepoint_valid(codepoint)) {

        font_invalid("Invalid glyph");

        return NULL;
    }

    if (!shoebill_font_has_glyph(
            font,
            codepoint
        )) {

        font_set_error(
            SHOEBILL_FONT_NOT_FOUND,
            "Glyph is unavailable"
        );

        return NULL;
    }

    SDL_Color color = font_native_color(
        font_unpack_color(foreground)
    );

    SDL_Surface *surface =
        TTF_RenderGlyph_Blended(
            font->native,
            codepoint,
            color
        );

    if (surface == NULL) {
        font_sdl_error();

        return NULL;
    }

    ++font_statistics.rendered;

    font_success();

    return surface;
}

/* ============================================================
 * Surface lifecycle
 * ============================================================ */

void shoebill_font_surface_destroy(
    SDL_Surface *surface
)
{
    if (surface != NULL) {
        SDL_DestroySurface(surface);
    }
}

int32_t shoebill_font_surface_width(
    const SDL_Surface *surface
)
{
    return surface != NULL
        ? surface->w
        : SHOEBILL_FONT_INVALID;
}

int32_t shoebill_font_surface_height(
    const SDL_Surface *surface
)
{
    return surface != NULL
        ? surface->h
        : SHOEBILL_FONT_INVALID;
}

int32_t shoebill_font_surface_pitch(
    const SDL_Surface *surface
)
{
    return surface != NULL
        ? surface->pitch
        : SHOEBILL_FONT_INVALID;
}

SDL_Surface *shoebill_font_surface_rgba(
    SDL_Surface *surface
)
{
    if (surface == NULL) {
        font_invalid("Invalid surface");

        return NULL;
    }

    SDL_Surface *result = SDL_ConvertSurface(
        surface,
        SDL_PIXELFORMAT_RGBA32
    );

    if (result == NULL) {
        font_sdl_error();

        return NULL;
    }

    font_success();

    return result;
}

/* ============================================================
 * Surface pixel extraction
 * ============================================================ */

int64_t shoebill_font_surface_copy_pixels(
    SDL_Surface *surface,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (surface == NULL ||
        surface->w < 0 ||
        surface->h < 0) {

        return font_invalid("Invalid surface");
    }

    uint64_t row_size =
        (uint64_t)surface->w * 4;

    uint64_t required =
        row_size * (uint64_t)surface->h;

    if (required > INT64_MAX ||
        required > SIZE_MAX) {

        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Pixel buffer exceeds platform limits"
        );
    }

    if (destination == NULL && capacity == 0) {
        font_success();

        return (int64_t)required;
    }

    if (destination == NULL ||
        capacity < required) {

        return font_set_error(
            SHOEBILL_FONT_OVERFLOW,
            "Pixel destination is too small"
        );
    }

    SDL_Surface *rgba =
        shoebill_font_surface_rgba(surface);

    if (rgba == NULL) {
        return font_last_status;
    }

    if (!SDL_LockSurface(rgba)) {
        int32_t status = font_sdl_error();

        SDL_DestroySurface(rgba);

        return status;
    }

    for (int32_t row = 0;
         row < rgba->h;
         ++row) {

        const uint8_t *source =
            (const uint8_t *)rgba->pixels +
            (size_t)row * (size_t)rgba->pitch;

        memcpy(
            destination + (size_t)row * (size_t)row_size,
            source,
            (size_t)row_size
        );
    }

    SDL_UnlockSurface(rgba);

    SDL_DestroySurface(rgba);

    font_success();

    return (int64_t)required;
}

/* ============================================================
 * Texture creation
 * ============================================================ */

static ShoebillFontTexture *font_texture_create(
    SDL_Renderer *renderer,
    SDL_Surface *surface
)
{
    if (renderer == NULL || surface == NULL) {
        font_invalid("Invalid texture request");

        return NULL;
    }

    ShoebillFontTexture *texture = calloc(
        1,
        sizeof(*texture)
    );

    if (texture == NULL) {
        font_set_error(
            SHOEBILL_FONT_NO_MEMORY,
            "Unable to allocate font texture"
        );

        return NULL;
    }

    texture->native = SDL_CreateTextureFromSurface(
        renderer,
        surface
    );

    if (texture->native == NULL) {
        font_sdl_error();

        free(texture);

        return NULL;
    }

    texture->width = surface->w;
    texture->height = surface->h;

    if (!SDL_SetTextureBlendMode(
            texture->native,
            SDL_BLENDMODE_BLEND
        )) {

        font_sdl_error();

        SDL_DestroyTexture(texture->native);

        free(texture);

        return NULL;
    }

    font_success();

    return texture;
}

ShoebillFontTexture *shoebill_font_render_texture(
    SDL_Renderer *renderer,
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    uint32_t foreground
)
{
    if (renderer == NULL) {
        font_invalid("Invalid renderer");

        return NULL;
    }

    SDL_Surface *surface =
        shoebill_font_render_surface(
            font,
            text,
            length,
            foreground,
            0,
            SHOEBILL_FONT_RENDER_BLENDED
        );

    if (surface == NULL) {
        return NULL;
    }

    ShoebillFontTexture *texture =
        font_texture_create(
            renderer,
            surface
        );

    SDL_DestroySurface(surface);

    return texture;
}

ShoebillFontTexture *shoebill_font_render_glyph_texture(
    SDL_Renderer *renderer,
    const ShoebillFont *font,
    uint32_t codepoint,
    uint32_t foreground
)
{
    if (renderer == NULL) {
        font_invalid("Invalid renderer");

        return NULL;
    }

    SDL_Surface *surface =
        shoebill_font_render_glyph(
            font,
            codepoint,
            foreground
        );

    if (surface == NULL) {
        return NULL;
    }

    ShoebillFontTexture *texture =
        font_texture_create(
            renderer,
            surface
        );

    SDL_DestroySurface(surface);

    return texture;
}

/* ============================================================
 * Texture lifecycle
 * ============================================================ */

void shoebill_font_texture_destroy(
    ShoebillFontTexture *texture
)
{
    if (texture == NULL) {
        return;
    }

    if (texture->native != NULL) {
        SDL_DestroyTexture(texture->native);
    }

    free(texture);
}

int32_t shoebill_font_texture_width(
    const ShoebillFontTexture *texture
)
{
    return texture != NULL
        ? texture->width
        : SHOEBILL_FONT_INVALID;
}

int32_t shoebill_font_texture_height(
    const ShoebillFontTexture *texture
)
{
    return texture != NULL
        ? texture->height
        : SHOEBILL_FONT_INVALID;
}

SDL_Texture *shoebill_font_texture_native(
    ShoebillFontTexture *texture
)
{
    return texture != NULL
        ? texture->native
        : NULL;
}

/* ============================================================
 * Texture drawing
 * ============================================================ */

int32_t shoebill_font_texture_draw(
    SDL_Renderer *renderer,
    const ShoebillFontTexture *texture,
    float x,
    float y
)
{
    if (renderer == NULL ||
        texture == NULL ||
        texture->native == NULL ||
        !isfinite(x) ||
        !isfinite(y)) {

        return font_invalid("Invalid draw request");
    }

    SDL_FRect destination;

    destination.x = x;
    destination.y = y;
    destination.w = (float)texture->width;
    destination.h = (float)texture->height;

    if (!SDL_RenderTexture(
            renderer,
            texture->native,
            NULL,
            &destination
        )) {

        return font_sdl_error();
    }

    return font_success();
}

int32_t shoebill_font_texture_draw_scaled(
    SDL_Renderer *renderer,
    const ShoebillFontTexture *texture,
    float x,
    float y,
    float width,
    float height
)
{
    if (renderer == NULL ||
        texture == NULL ||
        texture->native == NULL ||
        !isfinite(x) ||
        !isfinite(y) ||
        !isfinite(width) ||
        !isfinite(height) ||
        width <= 0.0f ||
        height <= 0.0f) {

        return font_invalid(
            "Invalid scaled drawing request"
        );
    }

    SDL_FRect destination = {
        x,
        y,
        width,
        height
    };

    if (!SDL_RenderTexture(
            renderer,
            texture->native,
            NULL,
            &destination
        )) {

        return font_sdl_error();
    }

    return font_success();
}

/* ============================================================
 * Direct text drawing
 * ============================================================ */

int32_t shoebill_font_draw(
    SDL_Renderer *renderer,
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    float x,
    float y,
    uint32_t foreground
)
{
    if (renderer == NULL ||
        !font_handle_valid(font)) {

        return font_invalid("Invalid draw request");
    }

    if (length == 0) {
        return font_success();
    }

    ShoebillFontTexture *texture =
        shoebill_font_render_texture(
            renderer,
            font,
            text,
            length,
            foreground
        );

    if (texture == NULL) {
        return font_last_status;
    }

    int32_t status =
        shoebill_font_texture_draw(
            renderer,
            texture,
            x,
            y
        );

    shoebill_font_texture_destroy(texture);

    return status;
}

int32_t shoebill_font_draw_glyph(
    SDL_Renderer *renderer,
    const ShoebillFont *font,
    uint32_t codepoint,
    float x,
    float y,
    uint32_t foreground
)
{
    ShoebillFontTexture *texture =
        shoebill_font_render_glyph_texture(
            renderer,
            font,
            codepoint,
            foreground
        );

    if (texture == NULL) {
        return font_last_status;
    }

    int32_t status =
        shoebill_font_texture_draw(
            renderer,
            texture,
            x,
            y
        );

    shoebill_font_texture_destroy(texture);

    return status;
}

int32_t shoebill_font_draw_aligned(
    SDL_Renderer *renderer,
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    float x,
    float y,
    float available_width,
    int32_t alignment,
    uint32_t foreground
)
{
    if (!isfinite(available_width) ||
        available_width < 0.0f ||
        alignment < SHOEBILL_FONT_ALIGN_LEFT ||
        alignment > SHOEBILL_FONT_ALIGN_RIGHT) {

        return font_invalid("Invalid text alignment");
    }

    int32_t width = shoebill_font_text_width(
        font,
        text,
        length
    );

    if (width < 0) {
        return width;
    }

    float remaining =
        available_width - (float)width;

    if (remaining < 0.0f) {
        remaining = 0.0f;
    }

    switch (alignment) {
        case SHOEBILL_FONT_ALIGN_CENTER:
            x += remaining / 2.0f;
            break;

        case SHOEBILL_FONT_ALIGN_RIGHT:
            x += remaining;
            break;
    }

    return shoebill_font_draw(
        renderer,
        font,
        text,
        length,
        x,
        y,
        foreground
    );
}

/* ============================================================
 * Software rendering
 * ============================================================ */

int32_t shoebill_font_blit(
    SDL_Surface *destination,
    const ShoebillFont *font,
    const uint8_t *text,
    uint64_t length,
    int32_t x,
    int32_t y,
    uint32_t foreground
)
{
    if (destination == NULL ||
        !font_handle_valid(font)) {

        return font_invalid("Invalid blit request");
    }

    if (length == 0) {
        return font_success();
    }

    SDL_Surface *surface =
        shoebill_font_render_surface(
            font,
            text,
            length,
            foreground,
            0,
            SHOEBILL_FONT_RENDER_BLENDED
        );

    if (surface == NULL) {
        return font_last_status;
    }

    SDL_Rect rectangle = {
        x,
        y,
        surface->w,
        surface->h
    };

    bool result = SDL_BlitSurface(
        surface,
        NULL,
        destination,
        &rectangle
    );

    int32_t status = result
        ? font_success()
        : font_sdl_error();

    SDL_DestroySurface(surface);

    return status;
}

/* ============================================================
 * Font zoom
 * ============================================================ */

ShoebillFont *shoebill_font_zoom(
    const ShoebillFont *font,
    float factor
)
{
    if (!font_handle_valid(font) ||
        !isfinite(factor) ||
        factor <= 0.0f) {

        font_invalid("Invalid zoom factor");

        return NULL;
    }

    float size =
        font->options.point_size * factor;

    if (size < SHOEBILL_FONT_MIN_SIZE) {
        size = SHOEBILL_FONT_MIN_SIZE;
    }

    if (size > SHOEBILL_FONT_MAX_SIZE) {
        size = SHOEBILL_FONT_MAX_SIZE;
    }

    return shoebill_font_with_size(
        font,
        size
    );
}

ShoebillFont *shoebill_font_zoom_in(
    const ShoebillFont *font
)
{
    return shoebill_font_zoom(
        font,
        1.1f
    );
}

ShoebillFont *shoebill_font_zoom_out(
    const ShoebillFont *font
)
{
    return shoebill_font_zoom(
        font,
        1.0f / 1.1f
    );
}

ShoebillFont *shoebill_font_zoom_reset(
    const ShoebillFont *font
)
{
    return shoebill_font_with_size(
        font,
        SHOEBILL_FONT_DEFAULT_SIZE
    );
}

/* ============================================================
 * DPI conversion
 * ============================================================ */

float shoebill_font_points_to_pixels(
    float points,
    uint32_t dpi
)
{
    if (!isfinite(points) ||
        points < 0.0f ||
        dpi == 0) {

        font_invalid("Invalid DPI conversion");

        return -1.0f;
    }

    return points * (float)dpi / 72.0f;
}

float shoebill_font_pixels_to_points(
    float pixels,
    uint32_t dpi
)
{
    if (!isfinite(pixels) ||
        pixels < 0.0f ||
        dpi == 0) {

        font_invalid("Invalid DPI conversion");

        return -1.0f;
    }

    return pixels * 72.0f / (float)dpi;
}

float shoebill_font_dpi_scale(
    uint32_t dpi
)
{
    if (dpi == 0) {
        font_invalid("Invalid DPI");

        return -1.0f;
    }

    return (float)dpi /
           (float)SHOEBILL_FONT_DEFAULT_DPI;
}

/* ============================================================
 * Font extension detection
 * ============================================================ */

static char font_ascii_lower(char value)
{
    if (value >= 'A' && value <= 'Z') {
        return (char)(value + ('a' - 'A'));
    }

    return value;
}

static bool font_ascii_equal(
    const char *left,
    const char *right
)
{
    while (*left != '\0' &&
           *right != '\0') {

        if (font_ascii_lower(*left) !=
            font_ascii_lower(*right)) {

            return false;
        }

        ++left;
        ++right;
    }

    return *left == *right;
}

bool shoebill_font_supported_extension(
    const char *path
)
{
    if (!font_path_valid(path)) {
        return false;
    }

    const char *extension = strrchr(path, '.');

    if (extension == NULL) {
        return false;
    }

    return font_ascii_equal(extension, ".ttf") ||
           font_ascii_equal(extension, ".otf") ||
           font_ascii_equal(extension, ".ttc") ||
           font_ascii_equal(extension, ".otc") ||
           font_ascii_equal(extension, ".woff") ||
           font_ascii_equal(extension, ".woff2");
}

/* ============================================================
 * System font candidates
 *
 * Candidate paths are not guaranteed to exist.
 * ============================================================ */

static const char *font_monospace_candidates[] = {

#if defined(__APPLE__)

    "/System/Library/Fonts/Menlo.ttc",
    "/System/Library/Fonts/Monaco.ttf",
    "/System/Library/Fonts/Supplemental/Courier New.ttf",

#elif defined(_WIN32)

    "C:/Windows/Fonts/consola.ttf",
    "C:/Windows/Fonts/cour.ttf",
    "C:/Windows/Fonts/lucon.ttf",

#elif defined(__FreeBSD__)

    "/usr/local/share/fonts/dejavu/DejaVuSansMono.ttf",
    "/usr/local/share/fonts/TTF/DejaVuSansMono.ttf",
    "/usr/local/share/fonts/liberation/LiberationMono-Regular.ttf",

#else

    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf",
    "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",

#endif

    NULL
};

static const char *font_interface_candidates[] = {

#if defined(__APPLE__)

    "/System/Library/Fonts/Helvetica.ttc",
    "/System/Library/Fonts/Supplemental/Arial.ttf",

#elif defined(_WIN32)

    "C:/Windows/Fonts/segoeui.ttf",
    "C:/Windows/Fonts/arial.ttf",

#elif defined(__FreeBSD__)

    "/usr/local/share/fonts/dejavu/DejaVuSans.ttf",
    "/usr/local/share/fonts/TTF/DejaVuSans.ttf",

#else

    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
    "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",

#endif

    NULL
};

static ShoebillFont *font_open_candidates(
    const char *const *candidates,
    float point_size,
    bool require_monospace
)
{
    if (!font_require_initialized()) {
        return NULL;
    }

    if (!font_size_valid(point_size)) {
        font_invalid("Invalid font size");

        return NULL;
    }

    for (size_t index = 0;
         candidates[index] != NULL;
         ++index) {

        ShoebillFont *font =
            shoebill_font_cache_open(
                candidates[index],
                point_size
            );

        if (font == NULL) {
            continue;
        }

        if (require_monospace &&
            !shoebill_font_is_monospace(font)) {

            shoebill_font_close(font);

            continue;
        }

        return font;
    }

    font_set_error(
        SHOEBILL_FONT_NOT_FOUND,
        "No compatible system font was found"
    );

    return NULL;
}

ShoebillFont *shoebill_font_open_default_editor(
    float point_size
)
{
    return font_open_candidates(
        font_monospace_candidates,
        point_size,
        true
    );
}

ShoebillFont *shoebill_font_open_default_interface(
    float point_size
)
{
    return font_open_candidates(
        font_interface_candidates,
        point_size,
        false
    );
}

ShoebillFont *shoebill_font_open_default_terminal(
    float point_size
)
{
    return shoebill_font_open_default_editor(
        point_size
    );
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_font_statistics(
    ShoebillFontStatistics *output
)
{
    if (output == NULL) {
        return font_invalid(
            "Missing statistics output"
        );
    }

    *output = font_statistics;

    return font_success();
}

void shoebill_font_statistics_reset(void)
{
    memset(
        &font_statistics,
        0,
        sizeof(font_statistics)
    );
}

uint64_t shoebill_font_live_count(void)
{
    return font_live_objects;
}

uint64_t shoebill_font_render_count(void)
{
    return font_statistics.rendered;
}

uint64_t shoebill_font_measure_count(void)
{
    return font_statistics.measured;
}

uint64_t shoebill_font_cache_hits(void)
{
    return font_statistics.cache_hits;
}

uint64_t shoebill_font_cache_misses(void)
{
    return font_statistics.cache_misses;
}

double shoebill_font_cache_hit_rate(void)
{
    double hits =
        (double)font_statistics.cache_hits;

    double misses =
        (double)font_statistics.cache_misses;

    double total = hits + misses;

    return total > 0.0
        ? hits / total
        : 0.0;
}

/* ============================================================
 * Error access
 * ============================================================ */

int32_t shoebill_font_last_status(void)
{
    return font_last_status;
}

const char *shoebill_font_last_error(void)
{
    return font_last_error;
}

int64_t shoebill_font_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(font_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_FONT_INVALID;
    }

    if (capacity <= length) {
        return SHOEBILL_FONT_OVERFLOW;
    }

    memcpy(
        destination,
        font_last_error,
        length + 1
    );

    return (int64_t)length;
}

void shoebill_font_clear_error(void)
{
    font_success();
}

const char *shoebill_font_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_FONT_OK:
            return "OK";

        case SHOEBILL_FONT_ERROR:
            return "ERROR";

        case SHOEBILL_FONT_INVALID:
            return "INVALID";

        case SHOEBILL_FONT_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_FONT_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_FONT_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_FONT_CACHE_FULL:
            return "CACHE_FULL";

        case SHOEBILL_FONT_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_FONT_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_FONT_BUSY:
            return "BUSY";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t shoebill_font_abi_version(void)
{
    return SHOEBILL_FONT_ABI_VERSION;
}

uint64_t shoebill_font_metrics_size(void)
{
    return sizeof(ShoebillFontMetrics);
}

uint64_t shoebill_font_glyph_metrics_size(void)
{
    return sizeof(ShoebillGlyphMetrics);
}

uint64_t shoebill_font_options_size(void)
{
    return sizeof(ShoebillFontOptions);
}

uint64_t shoebill_font_statistics_size(void)
{
    return sizeof(ShoebillFontStatistics);
}

float shoebill_font_minimum_size(void)
{
    return SHOEBILL_FONT_MIN_SIZE;
}

float shoebill_font_maximum_size(void)
{
    return SHOEBILL_FONT_MAX_SIZE;
}

float shoebill_font_default_size(void)
{
    return SHOEBILL_FONT_DEFAULT_SIZE;
}

uint32_t shoebill_font_default_dpi(void)
{
    return SHOEBILL_FONT_DEFAULT_DPI;
}

const char *shoebill_font_backend(void)
{
    return "SDL3_ttf";
}

int32_t shoebill_font_backend_version(void)
{
    return TTF_Version();
}

/* ============================================================
 * Internal tests
 * ============================================================ */

static bool font_test_size(void)
{
    return font_size_valid(14.0f) &&
           font_size_valid(4.0f) &&
           font_size_valid(512.0f) &&
           !font_size_valid(0.0f) &&
           !font_size_valid(-1.0f) &&
           !font_size_valid(513.0f);
}

static bool font_test_codepoints(void)
{
    return font_codepoint_valid(0x41) &&
           font_codepoint_valid(0x20AC) &&
           font_codepoint_valid(0x1F600) &&
           !font_codepoint_valid(0xD800) &&
           !font_codepoint_valid(0x110000);
}

static bool font_test_utf8_ascii(void)
{
    static const uint8_t text[] = "Shoebill";

    return shoebill_font_validate_utf8(
        text,
        sizeof(text) - 1
    );
}

static bool font_test_utf8_multibyte(void)
{
    static const uint8_t text[] = {
        0xC3, 0xA9,
        0xE2, 0x82, 0xAC,
        0xF0, 0x9F, 0x98, 0x80
    };

    return shoebill_font_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool font_test_utf8_invalid(void)
{
    static const uint8_t text[] = {
        0xC0, 0x80
    };

    return !shoebill_font_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool font_test_utf8_truncated(void)
{
    static const uint8_t text[] = {
        0xE2, 0x82
    };

    return !shoebill_font_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool font_test_utf8_surrogate(void)
{
    static const uint8_t text[] = {
        0xED, 0xA0, 0x80
    };

    return !shoebill_font_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool font_test_utf8_encoding(void)
{
    char output[5];

    return font_encode_utf8(0x20AC, output) == 3 &&
           (uint8_t)output[0] == 0xE2 &&
           (uint8_t)output[1] == 0x82 &&
           (uint8_t)output[2] == 0xAC;
}

static bool font_test_utf8_encoding_four(void)
{
    char output[5];

    return font_encode_utf8(0x1F600, output) == 4 &&
           shoebill_font_validate_utf8(
               (const uint8_t *)output,
               4
           );
}

static bool font_test_color(void)
{
    uint32_t packed = shoebill_font_pack_color(
        255,
        128,
        64,
        255
    );

    ShoebillFontColor color =
        font_unpack_color(packed);

    return color.red == 255 &&
           color.green == 128 &&
           color.blue == 64 &&
           color.alpha == 255;
}

static bool font_test_options(void)
{
    ShoebillFontOptions options;

    shoebill_font_default_options(&options);

    return font_options_valid(&options) &&
           options.point_size ==
               SHOEBILL_FONT_DEFAULT_SIZE &&
           options.kerning == 1;
}

static bool font_test_options_equal(void)
{
    ShoebillFontOptions first;
    ShoebillFontOptions second;

    shoebill_font_default_options(&first);
    shoebill_font_default_options(&second);

    if (!font_options_equal(&first, &second)) {
        return false;
    }

    second.point_size += 1.0f;

    return !font_options_equal(
        &first,
        &second
    );
}

static bool font_test_options_invalid(void)
{
    ShoebillFontOptions options;

    shoebill_font_default_options(&options);

    options.horizontal_dpi = 0;

    return !font_options_valid(&options);
}

static bool font_test_extensions(void)
{
    return shoebill_font_supported_extension(
               "font.ttf"
           ) &&
           shoebill_font_supported_extension(
               "font.OTF"
           ) &&
           shoebill_font_supported_extension(
               "font.ttc"
           ) &&
           !shoebill_font_supported_extension(
               "main.vit"
           );
}

static bool font_test_dpi(void)
{
    return fabsf(
        shoebill_font_points_to_pixels(12.0f, 96) -
        16.0f
    ) < 0.001f;
}

static bool font_test_dpi_reverse(void)
{
    return fabsf(
        shoebill_font_pixels_to_points(16.0f, 96) -
        12.0f
    ) < 0.001f;
}

static bool font_test_dpi_scale(void)
{
    return fabsf(
        shoebill_font_dpi_scale(192) -
        2.0f
    ) < 0.001f;
}

static bool font_test_style(void)
{
    TTF_FontStyleFlags style = font_native_style(
        SHOEBILL_FONT_STYLE_BOLD |
        SHOEBILL_FONT_STYLE_ITALIC
    );

    return (style & TTF_STYLE_BOLD) != 0 &&
           (style & TTF_STYLE_ITALIC) != 0;
}

static bool font_test_path(void)
{
    return font_path_valid("fonts/editor.ttf") &&
           !font_path_valid(NULL) &&
           !font_path_valid("");
}

static bool font_test_copy_string(void)
{
    uint8_t output[32];

    return font_copy_string(
               "Shoebill",
               output,
               sizeof(output)
           ) == 8 &&
           strcmp(
               (const char *)output,
               "Shoebill"
           ) == 0;
}

/* ============================================================
 * Self-test entry point
 * ============================================================ */

int32_t shoebill_font_self_test(void)
{
    int32_t failures = 0;

    failures += !font_test_size();
    failures += !font_test_codepoints();

    failures += !font_test_utf8_ascii();
    failures += !font_test_utf8_multibyte();
    failures += !font_test_utf8_invalid();
    failures += !font_test_utf8_truncated();
    failures += !font_test_utf8_surrogate();

    failures += !font_test_utf8_encoding();
    failures += !font_test_utf8_encoding_four();

    failures += !font_test_color();

    failures += !font_test_options();
    failures += !font_test_options_equal();
    failures += !font_test_options_invalid();

    failures += !font_test_extensions();

    failures += !font_test_dpi();
    failures += !font_test_dpi_reverse();
    failures += !font_test_dpi_scale();

    failures += !font_test_style();
    failures += !font_test_path();
    failures += !font_test_copy_string();

    font_success();

    return failures;
}

uint32_t shoebill_font_self_test_count(void)
{
    return 20;
}

/* ============================================================
 * Integration test with a real font
 * ============================================================ */

int32_t shoebill_font_integration_test(
    const char *path
)
{
    if (!font_require_initialized()) {
        return font_last_status;
    }

    ShoebillFont *font =
        shoebill_font_open(path, 14.0f);

    if (font == NULL) {
        return font_last_status;
    }

    int32_t failures = 0;

    static const uint8_t text[] =
        "Shoebill IDE - Vitte";

    int32_t width = 0;
    int32_t height = 0;

    if (shoebill_font_measure(
            font,
            text,
            sizeof(text) - 1,
            &width,
            &height
        ) != SHOEBILL_FONT_OK ||
        width <= 0 ||
        height <= 0) {

        ++failures;
    }

    if (shoebill_font_height(font) <= 0) {
        ++failures;
    }

    if (shoebill_font_line_skip(font) <= 0) {
        ++failures;
    }

    if (!shoebill_font_has_glyph(font, 'A')) {
        ++failures;
    }

    ShoebillGlyphMetrics metrics;

    if (shoebill_font_glyph_metrics(
            font,
            'A',
            &metrics
        ) != SHOEBILL_FONT_OK) {

        ++failures;
    }

    SDL_Surface *surface =
        shoebill_font_render_surface(
            font,
            text,
            sizeof(text) - 1,
            UINT32_C(0xFFFFFFFF),
            0,
            SHOEBILL_FONT_RENDER_BLENDED
        );

    if (surface == NULL) {
        ++failures;
    } else {
        if (surface->w <= 0 ||
            surface->h <= 0) {

            ++failures;
        }

        SDL_DestroySurface(surface);
    }

    shoebill_font_close(font);

    font_success();

    return failures;
}
