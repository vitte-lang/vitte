// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Clipboard Bridge
 *
 * Language: ISO C17
 * Backend: SDL3
 * ABI version: 1
 *
 * Copyright (c) Vitte Foundation
 */

#include <SDL3/SDL.h>

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_CLIPBOARD_ABI_VERSION 1

#define SHOEBILL_CLIPBOARD_MAX_SIZE \
    (UINT64_C(64) * 1024 * 1024)

#define SHOEBILL_CLIPBOARD_HISTORY_MAX_SIZE \
    (UINT64_C(16) * 1024 * 1024)

#define SHOEBILL_CLIPBOARD_HISTORY_CAPACITY 64
#define SHOEBILL_CLIPBOARD_ERROR_CAPACITY 512

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_CLIPBOARD_OK             0
#define SHOEBILL_CLIPBOARD_ERROR         -1
#define SHOEBILL_CLIPBOARD_INVALID       -2
#define SHOEBILL_CLIPBOARD_OVERFLOW      -3
#define SHOEBILL_CLIPBOARD_NO_MEMORY     -4
#define SHOEBILL_CLIPBOARD_UNAVAILABLE   -5
#define SHOEBILL_CLIPBOARD_EMPTY         -6
#define SHOEBILL_CLIPBOARD_INVALID_UTF8  -7
#define SHOEBILL_CLIPBOARD_NOT_READY     -8
#define SHOEBILL_CLIPBOARD_WRONG_THREAD  -9

#define SHOEBILL_CLIPBOARD_SYSTEM  0
#define SHOEBILL_CLIPBOARD_PRIMARY 1

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint8_t *data;
    uint64_t length;
    uint64_t timestamp_ns;
    uint64_t generation;
} ShoebillClipboardEntry;

typedef struct {
    uint64_t reads;
    uint64_t writes;
    uint64_t clears;
    uint64_t failures;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t history_insertions;
    uint64_t history_evictions;
    uint64_t history_restorations;

    uint64_t external_changes;
} ShoebillClipboardStatistics;

typedef struct {
    bool initialized;
    bool history_enabled;

    SDL_ThreadID owner_thread;

    uint64_t generation;
    uint64_t history_bytes;

    uint32_t history_count;

    ShoebillClipboardEntry
        history[SHOEBILL_CLIPBOARD_HISTORY_CAPACITY];

    ShoebillClipboardStatistics statistics;
} ShoebillClipboardContext;

/* ============================================================
 * Global state
 * ============================================================ */

static ShoebillClipboardContext clipboard_context;

static _Thread_local int32_t clipboard_last_status;

static _Thread_local char clipboard_last_error[
    SHOEBILL_CLIPBOARD_ERROR_CAPACITY
];

/* ============================================================
 * Counters
 * ============================================================ */

static void clipboard_increment(uint64_t *value)
{
    if (*value < UINT64_MAX) {
        ++*value;
    }
}

static void clipboard_add_counter(
    uint64_t *value,
    uint64_t amount
)
{
    if (UINT64_MAX - *value < amount) {
        *value = UINT64_MAX;
    } else {
        *value += amount;
    }
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t clipboard_error(
    int32_t status,
    const char *message
)
{
    clipboard_last_status = status;

    snprintf(
        clipboard_last_error,
        sizeof(clipboard_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t clipboard_failure(
    int32_t status,
    const char *message
)
{
    clipboard_increment(
        &clipboard_context.statistics.failures
    );

    return clipboard_error(status, message);
}

static int32_t clipboard_success(void)
{
    return clipboard_error(
        SHOEBILL_CLIPBOARD_OK,
        ""
    );
}

static int32_t clipboard_sdl_error(void)
{
    return clipboard_failure(
        SHOEBILL_CLIPBOARD_ERROR,
        SDL_GetError()
    );
}

int32_t shoebill_clipboard_last_status(void)
{
    return clipboard_last_status;
}

const char *shoebill_clipboard_last_error(void)
{
    return clipboard_last_error;
}

void shoebill_clipboard_clear_error(void)
{
    clipboard_success();
}

int64_t shoebill_clipboard_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(clipboard_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity <= length) {

        return SHOEBILL_CLIPBOARD_OVERFLOW;
    }

    memcpy(
        destination,
        clipboard_last_error,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Memory operations
 * ============================================================ */

static void clipboard_secure_zero(
    void *memory,
    size_t length
)
{
    volatile uint8_t *pointer = memory;

    while (length > 0) {
        *pointer++ = 0;
        --length;
    }
}

static void clipboard_secure_free(
    uint8_t *memory,
    uint64_t length
)
{
    if (memory == NULL) {
        return;
    }

    clipboard_secure_zero(
        memory,
        (size_t)length
    );

    free(memory);
}

static uint8_t *clipboard_duplicate(
    const uint8_t *data,
    uint64_t length
)
{
    if (length > SHOEBILL_CLIPBOARD_MAX_SIZE ||
        length >= SIZE_MAX ||
        (data == NULL && length != 0)) {

        return NULL;
    }

    uint8_t *copy = malloc((size_t)length + 1);

    if (copy == NULL) {
        return NULL;
    }

    if (length > 0) {
        memcpy(copy, data, (size_t)length);
    }

    copy[length] = 0;

    return copy;
}

void shoebill_clipboard_free(void *memory)
{
    free(memory);
}

/* ============================================================
 * UTF-8 validation
 * ============================================================ */

static bool clipboard_utf8_continuation(
    uint8_t value
)
{
    return (value & 0xC0) == 0x80;
}

bool shoebill_clipboard_validate_utf8(
    const uint8_t *data,
    uint64_t length
)
{
    if (data == NULL && length != 0) {
        return false;
    }

    uint64_t position = 0;

    while (position < length) {
        uint8_t first = data[position];

        if (first <= 0x7F) {
            ++position;
            continue;
        }

        if (first >= 0xC2 && first <= 0xDF) {
            if (length - position < 2 ||
                !clipboard_utf8_continuation(
                    data[position + 1]
                )) {

                return false;
            }

            position += 2;
            continue;
        }

        if (first >= 0xE0 && first <= 0xEF) {
            if (length - position < 3) {
                return false;
            }

            uint8_t second = data[position + 1];
            uint8_t third = data[position + 2];

            if (!clipboard_utf8_continuation(second) ||
                !clipboard_utf8_continuation(third)) {

                return false;
            }

            if (first == 0xE0 && second < 0xA0) {
                return false;
            }

            if (first == 0xED && second >= 0xA0) {
                return false;
            }

            position += 3;
            continue;
        }

        if (first >= 0xF0 && first <= 0xF4) {
            if (length - position < 4) {
                return false;
            }

            uint8_t second = data[position + 1];
            uint8_t third = data[position + 2];
            uint8_t fourth = data[position + 3];

            if (!clipboard_utf8_continuation(second) ||
                !clipboard_utf8_continuation(third) ||
                !clipboard_utf8_continuation(fourth)) {

                return false;
            }

            if (first == 0xF0 && second < 0x90) {
                return false;
            }

            if (first == 0xF4 && second > 0x8F) {
                return false;
            }

            position += 4;
            continue;
        }

        return false;
    }

    return true;
}

static bool clipboard_contains_null(
    const uint8_t *data,
    uint64_t length
)
{
    return length > 0 &&
           memchr(data, 0, (size_t)length) != NULL;
}

static bool clipboard_valid_target(int32_t target)
{
    return target == SHOEBILL_CLIPBOARD_SYSTEM ||
           target == SHOEBILL_CLIPBOARD_PRIMARY;
}

/* ============================================================
 * Lifecycle
 * ============================================================ */

int32_t shoebill_clipboard_init(void)
{
    if (!SDL_IsMainThread()) {
        return clipboard_error(
            SHOEBILL_CLIPBOARD_WRONG_THREAD,
            "Clipboard requires the SDL main thread"
        );
    }

    if (clipboard_context.initialized) {
        return clipboard_success();
    }

    if (!(SDL_WasInit(SDL_INIT_VIDEO) &
          SDL_INIT_VIDEO)) {

        return clipboard_error(
            SHOEBILL_CLIPBOARD_NOT_READY,
            "SDL video subsystem is not initialized"
        );
    }

    memset(
        &clipboard_context,
        0,
        sizeof(clipboard_context)
    );

    clipboard_context.owner_thread =
        SDL_GetCurrentThreadID();

    clipboard_context.initialized = true;

    /*
     * History is disabled by default to avoid retaining
     * passwords, tokens and confidential clipboard data.
     */

    clipboard_context.history_enabled = false;

    return clipboard_success();
}

static bool clipboard_ready(void)
{
    if (!clipboard_context.initialized) {
        clipboard_error(
            SHOEBILL_CLIPBOARD_NOT_READY,
            "Clipboard is not initialized"
        );

        return false;
    }

    if (SDL_GetCurrentThreadID() !=
        clipboard_context.owner_thread) {

        clipboard_error(
            SHOEBILL_CLIPBOARD_WRONG_THREAD,
            "Invalid clipboard thread"
        );

        return false;
    }

    return true;
}

bool shoebill_clipboard_is_initialized(void)
{
    return clipboard_context.initialized;
}

bool shoebill_clipboard_is_available(void)
{
    return clipboard_context.initialized &&
           (SDL_WasInit(SDL_INIT_VIDEO) &
            SDL_INIT_VIDEO) != 0;
}

/* ============================================================
 * History management
 * ============================================================ */

static void clipboard_history_destroy_entry(
    ShoebillClipboardEntry *entry
)
{
    if (entry->data != NULL) {
        clipboard_secure_free(
            entry->data,
            entry->length + 1
        );
    }

    memset(entry, 0, sizeof(*entry));
}

static void clipboard_history_remove_internal(
    uint32_t index
)
{
    if (index >= clipboard_context.history_count) {
        return;
    }

    ShoebillClipboardEntry *entry =
        &clipboard_context.history[index];

    clipboard_context.history_bytes -=
        entry->length;

    clipboard_history_destroy_entry(entry);

    uint32_t remaining =
        clipboard_context.history_count -
        index - 1;

    if (remaining > 0) {
        memmove(
            &clipboard_context.history[index],
            &clipboard_context.history[index + 1],
            remaining * sizeof(*entry)
        );
    }

    --clipboard_context.history_count;

    memset(
        &clipboard_context.history[
            clipboard_context.history_count
        ],
        0,
        sizeof(*entry)
    );
}

static void clipboard_history_evict_oldest(void)
{
    if (clipboard_context.history_count == 0) {
        return;
    }

    clipboard_history_remove_internal(
        clipboard_context.history_count - 1
    );

    clipboard_increment(
        &clipboard_context.statistics.history_evictions
    );
}

void shoebill_clipboard_history_clear(void)
{
    if (!clipboard_ready()) {
        return;
    }

    while (clipboard_context.history_count > 0) {
        clipboard_history_remove_internal(
            clipboard_context.history_count - 1
        );
    }

    clipboard_context.history_bytes = 0;
}

void shoebill_clipboard_history_enable(bool enabled)
{
    if (!clipboard_ready()) {
        return;
    }

    clipboard_context.history_enabled = enabled;

    if (!enabled) {
        shoebill_clipboard_history_clear();
    }
}

bool shoebill_clipboard_history_enabled(void)
{
    return clipboard_context.history_enabled;
}

uint32_t shoebill_clipboard_history_count(void)
{
    return clipboard_context.history_count;
}

uint32_t shoebill_clipboard_history_capacity(void)
{
    return SHOEBILL_CLIPBOARD_HISTORY_CAPACITY;
}

uint64_t shoebill_clipboard_history_memory(void)
{
    return clipboard_context.history_bytes;
}

static int32_t clipboard_history_insert(
    const uint8_t *data,
    uint64_t length
)
{
    if (!clipboard_context.history_enabled ||
        length == 0) {

        return SHOEBILL_CLIPBOARD_OK;
    }

    if (length >
        SHOEBILL_CLIPBOARD_HISTORY_MAX_SIZE) {

        return SHOEBILL_CLIPBOARD_OVERFLOW;
    }

    if (clipboard_context.history_count > 0) {
        ShoebillClipboardEntry *latest =
            &clipboard_context.history[0];

        if (latest->length == length &&
            memcmp(
                latest->data,
                data,
                (size_t)length
            ) == 0) {

            return SHOEBILL_CLIPBOARD_OK;
        }
    }

    uint8_t *copy =
        clipboard_duplicate(data, length);

    if (copy == NULL) {
        return SHOEBILL_CLIPBOARD_NO_MEMORY;
    }

    while (
        clipboard_context.history_count >=
            SHOEBILL_CLIPBOARD_HISTORY_CAPACITY ||
        clipboard_context.history_bytes >
            SHOEBILL_CLIPBOARD_HISTORY_MAX_SIZE -
            length
    ) {
        clipboard_history_evict_oldest();
    }

    if (clipboard_context.history_count > 0) {
        memmove(
            &clipboard_context.history[1],
            &clipboard_context.history[0],
            clipboard_context.history_count *
                sizeof(ShoebillClipboardEntry)
        );
    }

    ShoebillClipboardEntry *entry =
        &clipboard_context.history[0];

    entry->data = copy;
    entry->length = length;
    entry->timestamp_ns = SDL_GetTicksNS();

    entry->generation =
        clipboard_context.generation;

    ++clipboard_context.history_count;

    clipboard_context.history_bytes += length;

    clipboard_increment(
        &clipboard_context.statistics.history_insertions
    );

    return SHOEBILL_CLIPBOARD_OK;
}

void shoebill_clipboard_shutdown(void)
{
    if (!clipboard_ready()) {
        return;
    }

    shoebill_clipboard_history_clear();

    memset(
        &clipboard_context,
        0,
        sizeof(clipboard_context)
    );

    clipboard_success();
}

/* ============================================================
 * Clipboard backend
 * ============================================================ */

static char *clipboard_backend_read(int32_t target)
{
    if (target == SHOEBILL_CLIPBOARD_PRIMARY) {
        return SDL_GetPrimarySelectionText();
    }

    return SDL_GetClipboardText();
}

static bool clipboard_backend_write(
    int32_t target,
    const char *text
)
{
    if (target == SHOEBILL_CLIPBOARD_PRIMARY) {
        return SDL_SetPrimarySelectionText(text);
    }

    return SDL_SetClipboardText(text);
}

static bool clipboard_backend_has_text(
    int32_t target
)
{
    if (target == SHOEBILL_CLIPBOARD_PRIMARY) {
        return SDL_HasPrimarySelectionText();
    }

    return SDL_HasClipboardText();
}

/* ============================================================
 * Clipboard inspection
 * ============================================================ */

bool shoebill_clipboard_has_text(void)
{
    return clipboard_ready() &&
           SDL_HasClipboardText();
}

bool shoebill_clipboard_primary_has_text(void)
{
    return clipboard_ready() &&
           SDL_HasPrimarySelectionText();
}

bool shoebill_clipboard_is_empty(void)
{
    return clipboard_ready() &&
           !SDL_HasClipboardText();
}

bool shoebill_clipboard_has_target_text(
    int32_t target
)
{
    if (!clipboard_ready() ||
        !clipboard_valid_target(target)) {

        return false;
    }

    return clipboard_backend_has_text(target);
}

/* ============================================================
 * Clipboard reading
 *
 * Returned lengths exclude the terminating null byte.
 * A NULL destination and zero capacity query the length.
 * ============================================================ */

static int64_t clipboard_read_target(
    int32_t target,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (!clipboard_valid_target(target)) {
        return clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid clipboard target"
        );
    }

    char *text = clipboard_backend_read(target);

    if (text == NULL) {
        return clipboard_sdl_error();
    }

    size_t length = strlen(text);

    if (length > SHOEBILL_CLIPBOARD_MAX_SIZE) {
        SDL_free(text);

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Clipboard content exceeds size limit"
        );
    }

    if (!shoebill_clipboard_validate_utf8(
            (const uint8_t *)text,
            length
        )) {

        SDL_free(text);

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID_UTF8,
            "Invalid UTF-8 clipboard content"
        );
    }

    if (destination == NULL && capacity == 0) {
        SDL_free(text);
        clipboard_success();

        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity <= length) {

        SDL_free(text);

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Clipboard destination is too small"
        );
    }

    memcpy(destination, text, length + 1);

    SDL_free(text);

    clipboard_increment(
        &clipboard_context.statistics.reads
    );

    clipboard_add_counter(
        &clipboard_context.statistics.bytes_read,
        length
    );

    clipboard_success();

    return (int64_t)length;
}

int64_t shoebill_clipboard_read(
    uint8_t *destination,
    uint64_t capacity
)
{
    return clipboard_read_target(
        SHOEBILL_CLIPBOARD_SYSTEM,
        destination,
        capacity
    );
}

int64_t shoebill_clipboard_primary_read(
    uint8_t *destination,
    uint64_t capacity
)
{
    return clipboard_read_target(
        SHOEBILL_CLIPBOARD_PRIMARY,
        destination,
        capacity
    );
}

int64_t shoebill_clipboard_length(void)
{
    return shoebill_clipboard_read(NULL, 0);
}

int64_t shoebill_clipboard_primary_length(void)
{
    return shoebill_clipboard_primary_read(NULL, 0);
}

/* ============================================================
 * Allocated reading
 * ============================================================ */

uint8_t *shoebill_clipboard_read_alloc(
    int32_t target,
    uint64_t *output_length
)
{
    if (output_length == NULL) {
        clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Missing clipboard length output"
        );

        return NULL;
    }

    *output_length = 0;

    if (!clipboard_ready() ||
        !clipboard_valid_target(target)) {

        return NULL;
    }

    char *text = clipboard_backend_read(target);

    if (text == NULL) {
        clipboard_sdl_error();
        return NULL;
    }

    size_t length = strlen(text);

    if (length > SHOEBILL_CLIPBOARD_MAX_SIZE) {
        SDL_free(text);

        clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Clipboard content exceeds size limit"
        );

        return NULL;
    }

    if (!shoebill_clipboard_validate_utf8(
            (const uint8_t *)text,
            length
        )) {

        SDL_free(text);

        clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID_UTF8,
            "Invalid UTF-8 clipboard content"
        );

        return NULL;
    }

    uint8_t *result = clipboard_duplicate(
        (const uint8_t *)text,
        length
    );

    SDL_free(text);

    if (result == NULL) {
        clipboard_failure(
            SHOEBILL_CLIPBOARD_NO_MEMORY,
            "Cannot allocate clipboard content"
        );

        return NULL;
    }

    *output_length = length;

    clipboard_increment(
        &clipboard_context.statistics.reads
    );

    clipboard_add_counter(
        &clipboard_context.statistics.bytes_read,
        length
    );

    clipboard_success();

    return result;
}

/* ============================================================
 * Clipboard writing
 * ============================================================ */

static int32_t clipboard_write_target(
    int32_t target,
    const uint8_t *data,
    uint64_t length,
    bool record_history
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (!clipboard_valid_target(target) ||
        (data == NULL && length != 0)) {

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid clipboard input"
        );
    }

    if (length > SHOEBILL_CLIPBOARD_MAX_SIZE ||
        length >= SIZE_MAX) {

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Clipboard content exceeds size limit"
        );
    }

    if (clipboard_contains_null(data, length)) {
        return clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID,
            "Clipboard text contains null bytes"
        );
    }

    if (!shoebill_clipboard_validate_utf8(
            data,
            length
        )) {

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_INVALID_UTF8,
            "Invalid UTF-8 input"
        );
    }

    uint8_t *copy =
        clipboard_duplicate(data, length);

    if (copy == NULL) {
        return clipboard_failure(
            SHOEBILL_CLIPBOARD_NO_MEMORY,
            "Cannot allocate clipboard input"
        );
    }

    bool result = clipboard_backend_write(
        target,
        (const char *)copy
    );

    if (!result) {
        clipboard_secure_free(copy, length + 1);

        return clipboard_sdl_error();
    }

    clipboard_increment(
        &clipboard_context.generation
    );

    clipboard_increment(
        &clipboard_context.statistics.writes
    );

    clipboard_add_counter(
        &clipboard_context.statistics.bytes_written,
        length
    );

    if (record_history &&
        target == SHOEBILL_CLIPBOARD_SYSTEM) {

        /*
         * History is best-effort. A history allocation
         * failure must not invalidate a successful copy.
         */

        clipboard_history_insert(copy, length);
    }

    clipboard_secure_free(copy, length + 1);

    return clipboard_success();
}

int32_t shoebill_clipboard_write(
    const uint8_t *data,
    uint64_t length
)
{
    return clipboard_write_target(
        SHOEBILL_CLIPBOARD_SYSTEM,
        data,
        length,
        true
    );
}

int32_t shoebill_clipboard_write_private(
    const uint8_t *data,
    uint64_t length
)
{
    return clipboard_write_target(
        SHOEBILL_CLIPBOARD_SYSTEM,
        data,
        length,
        false
    );
}

int32_t shoebill_clipboard_primary_write(
    const uint8_t *data,
    uint64_t length
)
{
    return clipboard_write_target(
        SHOEBILL_CLIPBOARD_PRIMARY,
        data,
        length,
        false
    );
}

int32_t shoebill_clipboard_write_string(
    const char *text
)
{
    if (text == NULL) {
        return clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Missing clipboard text"
        );
    }

    return shoebill_clipboard_write(
        (const uint8_t *)text,
        strlen(text)
    );
}

/* ============================================================
 * Clipboard clearing
 * ============================================================ */

int32_t shoebill_clipboard_clear(void)
{
    int32_t result =
        shoebill_clipboard_write_private(NULL, 0);

    if (result == SHOEBILL_CLIPBOARD_OK) {
        clipboard_increment(
            &clipboard_context.statistics.clears
        );
    }

    return result;
}

int32_t shoebill_clipboard_primary_clear(void)
{
    return shoebill_clipboard_primary_write(NULL, 0);
}

int32_t shoebill_clipboard_clear_all(void)
{
    int32_t result = shoebill_clipboard_clear();

    if (result != SHOEBILL_CLIPBOARD_OK) {
        return result;
    }

    return shoebill_clipboard_primary_clear();
}

/* ============================================================
 * Clipboard concatenation
 * ============================================================ */

static int32_t clipboard_concatenate(
    const uint8_t *data,
    uint64_t length,
    bool prepend
)
{
    if ((data == NULL && length != 0) ||
        length > SHOEBILL_CLIPBOARD_MAX_SIZE) {

        return clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid clipboard input"
        );
    }

    uint64_t previous_length = 0;

    uint8_t *previous =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &previous_length
        );

    if (previous == NULL) {
        return clipboard_last_status;
    }

    if (length >
        SHOEBILL_CLIPBOARD_MAX_SIZE -
        previous_length) {

        clipboard_secure_free(
            previous,
            previous_length + 1
        );

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Combined clipboard content is too large"
        );
    }

    uint64_t total = previous_length + length;

    uint8_t *combined = malloc((size_t)total + 1);

    if (combined == NULL) {
        clipboard_secure_free(
            previous,
            previous_length + 1
        );

        return clipboard_failure(
            SHOEBILL_CLIPBOARD_NO_MEMORY,
            "Cannot allocate combined clipboard"
        );
    }

    if (prepend) {
        if (length > 0) {
            memcpy(combined, data, (size_t)length);
        }

        memcpy(
            combined + length,
            previous,
            (size_t)previous_length
        );
    } else {
        memcpy(
            combined,
            previous,
            (size_t)previous_length
        );

        if (length > 0) {
            memcpy(
                combined + previous_length,
                data,
                (size_t)length
            );
        }
    }

    combined[total] = 0;

    int32_t result =
        shoebill_clipboard_write(combined, total);

    clipboard_secure_free(
        previous,
        previous_length + 1
    );

    clipboard_secure_free(combined, total + 1);

    return result;
}

int32_t shoebill_clipboard_append(
    const uint8_t *data,
    uint64_t length
)
{
    return clipboard_concatenate(
        data,
        length,
        false
    );
}

int32_t shoebill_clipboard_prepend(
    const uint8_t *data,
    uint64_t length
)
{
    return clipboard_concatenate(
        data,
        length,
        true
    );
}

/* ============================================================
 * Clipboard transfer
 * ============================================================ */

int32_t shoebill_clipboard_transfer(
    int32_t source,
    int32_t destination
)
{
    if (!clipboard_valid_target(source) ||
        !clipboard_valid_target(destination)) {

        return clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid clipboard transfer target"
        );
    }

    if (source == destination) {
        return clipboard_ready()
            ? clipboard_success()
            : clipboard_last_status;
    }

    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            source,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status;
    }

    int32_t result = clipboard_write_target(
        destination,
        data,
        length,
        destination == SHOEBILL_CLIPBOARD_SYSTEM
    );

    clipboard_secure_free(data, length + 1);

    return result;
}

int32_t shoebill_clipboard_copy_to_primary(void)
{
    return shoebill_clipboard_transfer(
        SHOEBILL_CLIPBOARD_SYSTEM,
        SHOEBILL_CLIPBOARD_PRIMARY
    );
}

int32_t shoebill_clipboard_copy_from_primary(void)
{
    return shoebill_clipboard_transfer(
        SHOEBILL_CLIPBOARD_PRIMARY,
        SHOEBILL_CLIPBOARD_SYSTEM
    );
}

/* ============================================================
 * History inspection
 * ============================================================ */

int64_t shoebill_clipboard_history_length(
    uint32_t index
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (index >= clipboard_context.history_count) {
        return SHOEBILL_CLIPBOARD_INVALID;
    }

    return (int64_t)
        clipboard_context.history[index].length;
}

int64_t shoebill_clipboard_history_read(
    uint32_t index,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (index >= clipboard_context.history_count) {
        return SHOEBILL_CLIPBOARD_INVALID;
    }

    ShoebillClipboardEntry *entry =
        &clipboard_context.history[index];

    if (destination == NULL && capacity == 0) {
        return (int64_t)entry->length;
    }

    if (destination == NULL ||
        capacity <= entry->length) {

        return SHOEBILL_CLIPBOARD_OVERFLOW;
    }

    memcpy(
        destination,
        entry->data,
        (size_t)entry->length + 1
    );

    return (int64_t)entry->length;
}

uint64_t shoebill_clipboard_history_timestamp(
    uint32_t index
)
{
    if (!clipboard_ready() ||
        index >= clipboard_context.history_count) {

        return 0;
    }

    return clipboard_context.history[index]
        .timestamp_ns;
}

uint64_t shoebill_clipboard_history_generation(
    uint32_t index
)
{
    if (!clipboard_ready() ||
        index >= clipboard_context.history_count) {

        return 0;
    }

    return clipboard_context.history[index]
        .generation;
}

int32_t shoebill_clipboard_history_remove(
    uint32_t index
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (index >= clipboard_context.history_count) {
        return SHOEBILL_CLIPBOARD_INVALID;
    }

    clipboard_history_remove_internal(index);

    return clipboard_success();
}

int32_t shoebill_clipboard_history_restore(
    uint32_t index
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (index >= clipboard_context.history_count) {
        return SHOEBILL_CLIPBOARD_INVALID;
    }

    ShoebillClipboardEntry *entry =
        &clipboard_context.history[index];

    int32_t result =
        shoebill_clipboard_write_private(
            entry->data,
            entry->length
        );

    if (result == SHOEBILL_CLIPBOARD_OK) {
        clipboard_increment(
            &clipboard_context.statistics
                .history_restorations
        );
    }

    return result;
}

int32_t shoebill_clipboard_history_capture(void)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (!clipboard_context.history_enabled) {
        return clipboard_error(
            SHOEBILL_CLIPBOARD_UNAVAILABLE,
            "Clipboard history is disabled"
        );
    }

    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status;
    }

    int32_t result =
        clipboard_history_insert(data, length);

    clipboard_secure_free(data, length + 1);

    return clipboard_error(
        result,
        result == SHOEBILL_CLIPBOARD_OK
            ? ""
            : "Cannot capture clipboard history"
    );
}

/* ============================================================
 * Editor selection integration
 * ============================================================ */

int32_t shoebill_clipboard_copy_selection(
    const uint8_t *document,
    uint64_t document_length,
    uint64_t start,
    uint64_t end
)
{
    if (document == NULL ||
        start > end ||
        end > document_length ||
        document_length > SIZE_MAX) {

        return clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid editor selection"
        );
    }

    return shoebill_clipboard_write(
        document + start,
        end - start
    );
}

int32_t shoebill_clipboard_copy_private_selection(
    const uint8_t *document,
    uint64_t document_length,
    uint64_t start,
    uint64_t end
)
{
    if (document == NULL ||
        start > end ||
        end > document_length ||
        document_length > SIZE_MAX) {

        return clipboard_error(
            SHOEBILL_CLIPBOARD_INVALID,
            "Invalid editor selection"
        );
    }

    return shoebill_clipboard_write_private(
        document + start,
        end - start
    );
}

/* ============================================================
 * Text analysis
 * ============================================================ */

int64_t shoebill_clipboard_character_count(void)
{
    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status;
    }

    uint64_t count = 0;

    for (uint64_t index = 0;
         index < length;
         ++index) {

        if (!clipboard_utf8_continuation(
                data[index]
            )) {

            ++count;
        }
    }

    clipboard_secure_free(data, length + 1);

    return (int64_t)count;
}

int64_t shoebill_clipboard_line_count(void)
{
    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status;
    }

    uint64_t count = length == 0 ? 0 : 1;

    for (uint64_t index = 0;
         index < length;
         ++index) {

        if (data[index] == '\r') {
            ++count;

            if (index + 1 < length &&
                data[index + 1] == '\n') {

                ++index;
            }
        } else if (data[index] == '\n') {
            ++count;
        }
    }

    clipboard_secure_free(data, length + 1);

    return (int64_t)count;
}

bool shoebill_clipboard_is_multiline(void)
{
    return shoebill_clipboard_line_count() > 1;
}

bool shoebill_clipboard_is_ascii(void)
{
    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &length
        );

    if (data == NULL) {
        return false;
    }

    bool result = true;

    for (uint64_t index = 0;
         index < length;
         ++index) {

        if (data[index] > 127) {
            result = false;
            break;
        }
    }

    clipboard_secure_free(data, length + 1);

    return result;
}

/* ============================================================
 * Newline normalization
 * ============================================================ */

int32_t shoebill_clipboard_normalize_newlines(void)
{
    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_alloc(
            SHOEBILL_CLIPBOARD_SYSTEM,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status;
    }

    uint64_t output = 0;

    for (uint64_t input = 0;
         input < length;
         ++input) {

        if (data[input] == '\r') {
            data[output++] = '\n';

            if (input + 1 < length &&
                data[input + 1] == '\n') {

                ++input;
            }
        } else {
            data[output++] = data[input];
        }
    }

    data[output] = 0;

    int32_t result =
        shoebill_clipboard_write(data, output);

    clipboard_secure_free(data, length + 1);

    return result;
}

/* ============================================================
 * MIME data
 * ============================================================ */

bool shoebill_clipboard_has_mime(
    const char *mime_type
)
{
    if (!clipboard_ready() ||
        mime_type == NULL ||
        mime_type[0] == '\0') {

        return false;
    }

    return SDL_HasClipboardData(mime_type);
}

bool shoebill_clipboard_has_html(void)
{
    return shoebill_clipboard_has_mime(
        "text/html"
    );
}

bool shoebill_clipboard_has_png(void)
{
    return shoebill_clipboard_has_mime(
        "image/png"
    );
}

bool shoebill_clipboard_has_jpeg(void)
{
    return shoebill_clipboard_has_mime(
        "image/jpeg"
    );
}

bool shoebill_clipboard_has_uri_list(void)
{
    return shoebill_clipboard_has_mime(
        "text/uri-list"
    );
}

uint8_t *shoebill_clipboard_read_mime_alloc(
    const char *mime_type,
    uint64_t *output_length
)
{
    if (output_length == NULL) {
        return NULL;
    }

    *output_length = 0;

    if (!clipboard_ready() ||
        mime_type == NULL ||
        mime_type[0] == '\0') {

        return NULL;
    }

    size_t length = 0;

    void *native_data = SDL_GetClipboardData(
        mime_type,
        &length
    );

    if (native_data == NULL) {
        clipboard_sdl_error();
        return NULL;
    }

    if (length > SHOEBILL_CLIPBOARD_MAX_SIZE) {
        SDL_free(native_data);

        clipboard_failure(
            SHOEBILL_CLIPBOARD_OVERFLOW,
            "Clipboard MIME content is too large"
        );

        return NULL;
    }

    uint8_t *result = clipboard_duplicate(
        native_data,
        length
    );

    SDL_free(native_data);

    if (result == NULL) {
        clipboard_failure(
            SHOEBILL_CLIPBOARD_NO_MEMORY,
            "Cannot allocate MIME content"
        );

        return NULL;
    }

    *output_length = length;

    clipboard_success();

    return result;
}

int64_t shoebill_clipboard_read_mime(
    const char *mime_type,
    uint8_t *destination,
    uint64_t capacity
)
{
    uint64_t length = 0;

    uint8_t *data =
        shoebill_clipboard_read_mime_alloc(
            mime_type,
            &length
        );

    if (data == NULL) {
        return clipboard_last_status < 0
            ? clipboard_last_status
            : SHOEBILL_CLIPBOARD_ERROR;
    }

    if (destination == NULL && capacity == 0) {
        clipboard_secure_free(data, length + 1);

        return (int64_t)length;
    }

    if (destination == NULL ||
        capacity < length) {

        clipboard_secure_free(data, length + 1);

        return SHOEBILL_CLIPBOARD_OVERFLOW;
    }

    memcpy(destination, data, (size_t)length);

    clipboard_secure_free(data, length + 1);

    return (int64_t)length;
}

/* ============================================================
 * Clipboard events
 * ============================================================ */

bool shoebill_clipboard_handle_event(
    const SDL_Event *event
)
{
    if (!clipboard_ready() ||
        event == NULL) {

        return false;
    }

    if (event->type != SDL_EVENT_CLIPBOARD_UPDATE) {
        return false;
    }

    clipboard_increment(
        &clipboard_context.generation
    );

    if (!event->clipboard.owner) {
        clipboard_increment(
            &clipboard_context.statistics
                .external_changes
        );
    }

    /*
     * External content is not captured automatically.
     * History capture must be explicitly requested.
     */

    return true;
}

uint64_t shoebill_clipboard_generation(void)
{
    return clipboard_context.generation;
}

bool shoebill_clipboard_changed_since(
    uint64_t generation
)
{
    return clipboard_context.generation != generation;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_clipboard_statistics(
    ShoebillClipboardStatistics *output
)
{
    if (!clipboard_ready()) {
        return clipboard_last_status;
    }

    if (output == NULL) {
        return SHOEBILL_CLIPBOARD_INVALID;
    }

    *output = clipboard_context.statistics;

    return clipboard_success();
}

void shoebill_clipboard_reset_statistics(void)
{
    if (!clipboard_ready()) {
        return;
    }

    memset(
        &clipboard_context.statistics,
        0,
        sizeof(clipboard_context.statistics)
    );
}

uint64_t shoebill_clipboard_total_reads(void)
{
    return clipboard_context.statistics.reads;
}

uint64_t shoebill_clipboard_total_writes(void)
{
    return clipboard_context.statistics.writes;
}

uint64_t shoebill_clipboard_total_failures(void)
{
    return clipboard_context.statistics.failures;
}

uint64_t shoebill_clipboard_bytes_read(void)
{
    return clipboard_context.statistics.bytes_read;
}

uint64_t shoebill_clipboard_bytes_written(void)
{
    return clipboard_context.statistics.bytes_written;
}

uint64_t shoebill_clipboard_external_changes(void)
{
    return clipboard_context.statistics.external_changes;
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_clipboard_platform(void)
{
#if defined(__APPLE__)
    return "macOS";
#elif defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#elif defined(__FreeBSD__)
    return "FreeBSD";
#elif defined(__OpenBSD__)
    return "OpenBSD";
#elif defined(__NetBSD__)
    return "NetBSD";
#else
    return "Unknown";
#endif
}

const char *shoebill_clipboard_backend(void)
{
    return "SDL3";
}

uint32_t shoebill_clipboard_abi_version(void)
{
    return SHOEBILL_CLIPBOARD_ABI_VERSION;
}

uint64_t shoebill_clipboard_max_size(void)
{
    return SHOEBILL_CLIPBOARD_MAX_SIZE;
}

uint64_t shoebill_clipboard_history_max_size(void)
{
    return SHOEBILL_CLIPBOARD_HISTORY_MAX_SIZE;
}

uint64_t shoebill_clipboard_statistics_size(void)
{
    return sizeof(ShoebillClipboardStatistics);
}

const char *shoebill_clipboard_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_CLIPBOARD_OK:
            return "OK";

        case SHOEBILL_CLIPBOARD_ERROR:
            return "ERROR";

        case SHOEBILL_CLIPBOARD_INVALID:
            return "INVALID";

        case SHOEBILL_CLIPBOARD_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_CLIPBOARD_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_CLIPBOARD_UNAVAILABLE:
            return "UNAVAILABLE";

        case SHOEBILL_CLIPBOARD_EMPTY:
            return "EMPTY";

        case SHOEBILL_CLIPBOARD_INVALID_UTF8:
            return "INVALID_UTF8";

        case SHOEBILL_CLIPBOARD_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_CLIPBOARD_WRONG_THREAD:
            return "WRONG_THREAD";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool clipboard_test_ascii(void)
{
    static const uint8_t text[] = {
        'V', 'i', 't', 't', 'e'
    };

    return shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_utf8_two_bytes(void)
{
    static const uint8_t text[] = {
        0xC3, 0xA9
    };

    return shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_utf8_three_bytes(void)
{
    static const uint8_t text[] = {
        0xE2, 0x82, 0xAC
    };

    return shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_utf8_four_bytes(void)
{
    static const uint8_t text[] = {
        0xF0, 0x9F, 0x98, 0x80
    };

    return shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_invalid_utf8(void)
{
    static const uint8_t text[] = {
        0xFF, 0xFE
    };

    return !shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_overlong_utf8(void)
{
    static const uint8_t text[] = {
        0xC0, 0xAF
    };

    return !shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_surrogate(void)
{
    static const uint8_t text[] = {
        0xED, 0xA0, 0x80
    };

    return !shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_truncated_utf8(void)
{
    static const uint8_t text[] = {
        0xE2, 0x82
    };

    return !shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_unicode_limit(void)
{
    static const uint8_t text[] = {
        0xF4, 0x90, 0x80, 0x80
    };

    return !shoebill_clipboard_validate_utf8(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_empty_utf8(void)
{
    return shoebill_clipboard_validate_utf8(
        NULL,
        0
    );
}

static bool clipboard_test_null_detection(void)
{
    static const uint8_t text[] = {
        'a', 0, 'b'
    };

    return clipboard_contains_null(
        text,
        sizeof(text)
    );
}

static bool clipboard_test_duplicate(void)
{
    static const uint8_t text[] = {
        'V', 'i', 't', 't', 'e'
    };

    uint8_t *copy = clipboard_duplicate(
        text,
        sizeof(text)
    );

    if (copy == NULL) {
        return false;
    }

    bool result =
        memcmp(copy, text, sizeof(text)) == 0 &&
        copy[sizeof(text)] == 0;

    clipboard_secure_free(
        copy,
        sizeof(text) + 1
    );

    return result;
}

static bool clipboard_test_secure_zero(void)
{
    uint8_t data[] = {1, 2, 3, 4};

    clipboard_secure_zero(
        data,
        sizeof(data)
    );

    return data[0] == 0 &&
           data[1] == 0 &&
           data[2] == 0 &&
           data[3] == 0;
}

static bool clipboard_test_targets(void)
{
    return clipboard_valid_target(
               SHOEBILL_CLIPBOARD_SYSTEM
           ) &&
           clipboard_valid_target(
               SHOEBILL_CLIPBOARD_PRIMARY
           ) &&
           !clipboard_valid_target(-1);
}

static bool clipboard_test_counter(void)
{
    uint64_t value = UINT64_MAX - 1;

    clipboard_increment(&value);
    clipboard_increment(&value);

    return value == UINT64_MAX;
}

static bool clipboard_test_counter_addition(void)
{
    uint64_t value = UINT64_MAX - 5;

    clipboard_add_counter(&value, 100);

    return value == UINT64_MAX;
}

static bool clipboard_test_status(void)
{
    return strcmp(
        shoebill_clipboard_status_name(
            SHOEBILL_CLIPBOARD_INVALID_UTF8
        ),
        "INVALID_UTF8"
    ) == 0;
}

int32_t shoebill_clipboard_self_test(void)
{
    int32_t failures = 0;

    failures += !clipboard_test_ascii();
    failures += !clipboard_test_utf8_two_bytes();
    failures += !clipboard_test_utf8_three_bytes();
    failures += !clipboard_test_utf8_four_bytes();

    failures += !clipboard_test_invalid_utf8();
    failures += !clipboard_test_overlong_utf8();
    failures += !clipboard_test_surrogate();
    failures += !clipboard_test_truncated_utf8();
    failures += !clipboard_test_unicode_limit();
    failures += !clipboard_test_empty_utf8();

    failures += !clipboard_test_null_detection();
    failures += !clipboard_test_duplicate();
    failures += !clipboard_test_secure_zero();
    failures += !clipboard_test_targets();

    failures += !clipboard_test_counter();
    failures += !clipboard_test_counter_addition();
    failures += !clipboard_test_status();

    return failures;
}

uint32_t shoebill_clipboard_self_test_count(void)
{
    return 17;
}
