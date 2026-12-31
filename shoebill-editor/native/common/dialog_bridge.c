// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <SDL3/SDL.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_DIALOG_ABI_VERSION 1

#define SHOEBILL_DIALOG_MAX_REQUESTS 32
#define SHOEBILL_DIALOG_MAX_FILTERS 32
#define SHOEBILL_DIALOG_MAX_RESULTS 4096
#define SHOEBILL_DIALOG_MAX_PATH_LENGTH 65536
#define SHOEBILL_DIALOG_MAX_STRING_LENGTH 65536
#define SHOEBILL_DIALOG_ERROR_CAPACITY 1024
#define SHOEBILL_DIALOG_MAX_BUTTONS 16
#define SHOEBILL_DIALOG_MAX_RESULT_BYTES (64ULL * 1024ULL * 1024ULL)

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_DIALOG_OK             0
#define SHOEBILL_DIALOG_ERROR         -1
#define SHOEBILL_DIALOG_INVALID       -2
#define SHOEBILL_DIALOG_NO_MEMORY     -3
#define SHOEBILL_DIALOG_OVERFLOW      -4
#define SHOEBILL_DIALOG_UNAVAILABLE   -5
#define SHOEBILL_DIALOG_NOT_FOUND     -6
#define SHOEBILL_DIALOG_BUSY          -7
#define SHOEBILL_DIALOG_NOT_READY     -8
#define SHOEBILL_DIALOG_WRONG_THREAD  -9

/* ============================================================
 * Request states
 * ============================================================ */

#define SHOEBILL_DIALOG_STATE_FREE       0
#define SHOEBILL_DIALOG_STATE_CREATED    1
#define SHOEBILL_DIALOG_STATE_PENDING    2
#define SHOEBILL_DIALOG_STATE_COMPLETED  3
#define SHOEBILL_DIALOG_STATE_CANCELLED  4
#define SHOEBILL_DIALOG_STATE_FAILED     5

/* ============================================================
 * Dialog types
 * ============================================================ */

#define SHOEBILL_DIALOG_OPEN_FILE    1
#define SHOEBILL_DIALOG_SAVE_FILE    2
#define SHOEBILL_DIALOG_OPEN_FOLDER  3

/* ============================================================
 * Message types
 * ============================================================ */

#define SHOEBILL_DIALOG_INFORMATION  0
#define SHOEBILL_DIALOG_WARNING      1
#define SHOEBILL_DIALOG_CRITICAL     2

/* ============================================================
 * Button identifiers
 * ============================================================ */

#define SHOEBILL_DIALOG_BUTTON_CANCEL   0
#define SHOEBILL_DIALOG_BUTTON_OK       1
#define SHOEBILL_DIALOG_BUTTON_YES      2
#define SHOEBILL_DIALOG_BUTTON_NO       3
#define SHOEBILL_DIALOG_BUTTON_SAVE     4
#define SHOEBILL_DIALOG_BUTTON_DISCARD  5
#define SHOEBILL_DIALOG_BUTTON_RETRY    6
#define SHOEBILL_DIALOG_BUTTON_ABORT    7
#define SHOEBILL_DIALOG_BUTTON_IGNORE   8

#define SHOEBILL_DIALOG_BUTTON_DEFAULT  1
#define SHOEBILL_DIALOG_BUTTON_ESCAPE   2

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    char *name;
    char *pattern;
} ShoebillDialogFilter;

typedef struct {
    uint64_t identifier;

    int32_t type;
    int32_t state;
    int32_t status;
    int32_t selected_filter;

    bool allow_multiple;
    bool release_requested;

    SDL_Window *parent;

    char *title;
    char *location;
    char *accept_label;
    char *cancel_label;

    ShoebillDialogFilter
        filters[SHOEBILL_DIALOG_MAX_FILTERS];

    SDL_DialogFileFilter
        native_filters[SHOEBILL_DIALOG_MAX_FILTERS];

    uint32_t filter_count;

    char **results;
    uint32_t result_count;
    uint64_t result_bytes;

    uint64_t created_ns;
    uint64_t started_ns;
    uint64_t completed_ns;

    char error[SHOEBILL_DIALOG_ERROR_CAPACITY];

} ShoebillDialogRequest;

typedef struct {
    uint64_t created;
    uint64_t submitted;
    uint64_t completed;
    uint64_t cancelled;
    uint64_t failed;
    uint64_t released;
    uint64_t selected_files;
    uint64_t message_boxes;
    uint64_t total_duration_ns;
} ShoebillDialogStatistics;

typedef struct {
    bool initialized;
    bool shutting_down;

    uint64_t next_identifier;

    int32_t last_status;

    SDL_Window *default_parent;
    SDL_Mutex *mutex;

    char last_error[SHOEBILL_DIALOG_ERROR_CAPACITY];

    ShoebillDialogRequest
        requests[SHOEBILL_DIALOG_MAX_REQUESTS];

    ShoebillDialogStatistics statistics;

} ShoebillDialogContext;

/* ============================================================
 * Global context
 * ============================================================ */

static ShoebillDialogContext dialog_context;

/* ============================================================
 * Numeric utilities
 * ============================================================ */

static uint64_t dialog_saturating_add(
    uint64_t left,
    uint64_t right
)
{
    if (right > UINT64_MAX - left) {
        return UINT64_MAX;
    }

    return left + right;
}

static void dialog_increment(uint64_t *value)
{
    if (value != NULL && *value < UINT64_MAX) {
        ++(*value);
    }
}

/* ============================================================
 * String utilities
 * ============================================================ */

static size_t dialog_bounded_length(
    const char *text,
    size_t maximum
)
{
    if (text == NULL) {
        return 0;
    }

    size_t length = 0;

    while (length < maximum && text[length] != '\0') {
        ++length;
    }

    return length;
}

static char *dialog_duplicate(const char *text)
{
    if (text == NULL) {
        return NULL;
    }

    size_t length = dialog_bounded_length(
        text,
        SHOEBILL_DIALOG_MAX_STRING_LENGTH
    );

    if (length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH) {
        return NULL;
    }

    char *copy = malloc(length + 1);

    if (copy == NULL) {
        return NULL;
    }

    memcpy(copy, text, length);
    copy[length] = '\0';

    return copy;
}

static char *dialog_duplicate_bytes(
    const uint8_t *text,
    uint64_t length
)
{
    if (text == NULL && length != 0) {
        return NULL;
    }

    if (length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH ||
        length > SIZE_MAX - 1) {
        return NULL;
    }

    if (length > 0 &&
        memchr(text, 0, (size_t)length) != NULL) {
        return NULL;
    }

    char *copy = malloc((size_t)length + 1);

    if (copy == NULL) {
        return NULL;
    }

    if (length > 0) {
        memcpy(copy, text, (size_t)length);
    }

    copy[length] = '\0';

    return copy;
}

static void dialog_copy_string(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (destination == NULL || capacity == 0) {
        return;
    }

    if (source == NULL) {
        destination[0] = '\0';
        return;
    }

    size_t length = dialog_bounded_length(
        source,
        capacity - 1
    );

    memcpy(destination, source, length);

    destination[length] = '\0';
}

static int64_t dialog_copy_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (source == NULL) {
        source = "";
    }

    size_t length = strlen(source);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_DIALOG_INVALID;
    }

    if (capacity <= length) {
        if (capacity > 0) {
            destination[0] = 0;
        }

        return SHOEBILL_DIALOG_OVERFLOW;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

static bool dialog_replace_string(
    char **destination,
    const char *source
)
{
    if (destination == NULL) {
        return false;
    }

    char *replacement = NULL;

    if (source != NULL) {
        replacement = dialog_duplicate(source);

        if (replacement == NULL) {
            return false;
        }
    }

    free(*destination);

    *destination = replacement;

    return true;
}

/* ============================================================
 * Thread synchronization
 * ============================================================ */

static void dialog_lock(void)
{
    if (dialog_context.mutex != NULL) {
        SDL_LockMutex(dialog_context.mutex);
    }
}

static void dialog_unlock(void)
{
    if (dialog_context.mutex != NULL) {
        SDL_UnlockMutex(dialog_context.mutex);
    }
}

static bool dialog_is_main_thread(void)
{
    return SDL_IsMainThread();
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t dialog_set_status(
    int32_t status,
    const char *message
)
{
    dialog_context.last_status = status;

    dialog_copy_string(
        dialog_context.last_error,
        sizeof(dialog_context.last_error),
        message
    );

    return status;
}

static int32_t dialog_set_sdl_error(void)
{
    return dialog_set_status(
        SHOEBILL_DIALOG_ERROR,
        SDL_GetError()
    );
}

static void dialog_request_error(
    ShoebillDialogRequest *request,
    int32_t status,
    const char *message
)
{
    if (request == NULL) {
        return;
    }

    request->status = status;

    dialog_copy_string(
        request->error,
        sizeof(request->error),
        message
    );
}

/* ============================================================
 * Validation
 * ============================================================ */

static bool dialog_type_valid(int32_t type)
{
    return type == SHOEBILL_DIALOG_OPEN_FILE ||
           type == SHOEBILL_DIALOG_SAVE_FILE ||
           type == SHOEBILL_DIALOG_OPEN_FOLDER;
}

static bool dialog_message_type_valid(int32_t type)
{
    return type == SHOEBILL_DIALOG_INFORMATION ||
           type == SHOEBILL_DIALOG_WARNING ||
           type == SHOEBILL_DIALOG_CRITICAL;
}

static bool dialog_state_terminal(int32_t state)
{
    return state == SHOEBILL_DIALOG_STATE_COMPLETED ||
           state == SHOEBILL_DIALOG_STATE_CANCELLED ||
           state == SHOEBILL_DIALOG_STATE_FAILED;
}

static bool dialog_video_available(void)
{
    return (SDL_WasInit(SDL_INIT_VIDEO) &
            SDL_INIT_VIDEO) != 0;
}

static int32_t dialog_require_ready(void)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return dialog_set_status(
            SHOEBILL_DIALOG_NOT_READY,
            "Dialog bridge is not initialized"
        );
    }

    if (dialog_context.shutting_down) {
        return dialog_set_status(
            SHOEBILL_DIALOG_BUSY,
            "Dialog bridge is shutting down"
        );
    }

    if (!dialog_video_available()) {
        return dialog_set_status(
            SHOEBILL_DIALOG_UNAVAILABLE,
            "SDL video subsystem is unavailable"
        );
    }

    return SHOEBILL_DIALOG_OK;
}

/* ============================================================
 * Request storage
 * ============================================================ */

static ShoebillDialogRequest *dialog_find_request(
    uint64_t identifier
)
{
    if (identifier == 0) {
        return NULL;
    }

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (request->state != SHOEBILL_DIALOG_STATE_FREE &&
            request->identifier == identifier) {
            return request;
        }
    }

    return NULL;
}

static ShoebillDialogRequest *dialog_find_free_request(void)
{
    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (request->state == SHOEBILL_DIALOG_STATE_FREE) {
            return request;
        }
    }

    return NULL;
}

static ShoebillDialogRequest *dialog_find_editable_request(
    uint64_t identifier
)
{
    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    if (request == NULL ||
        request->state != SHOEBILL_DIALOG_STATE_CREATED) {
        return NULL;
    }

    return request;
}

/* ============================================================
 * Result memory management
 * ============================================================ */

static void dialog_free_results(
    ShoebillDialogRequest *request
)
{
    if (request == NULL) {
        return;
    }

    if (request->results != NULL) {
        for (uint32_t index = 0;
             index < request->result_count;
             ++index) {
            free(request->results[index]);
        }

        free(request->results);
    }

    request->results = NULL;
    request->result_count = 0;
    request->result_bytes = 0;
}

static void dialog_free_filters(
    ShoebillDialogRequest *request
)
{
    if (request == NULL) {
        return;
    }

    for (uint32_t index = 0;
         index < request->filter_count;
         ++index) {

        free(request->filters[index].name);
        free(request->filters[index].pattern);

        request->filters[index].name = NULL;
        request->filters[index].pattern = NULL;

        request->native_filters[index].name = NULL;
        request->native_filters[index].pattern = NULL;
    }

    request->filter_count = 0;
}

static void dialog_release_request(
    ShoebillDialogRequest *request
)
{
    if (request == NULL) {
        return;
    }

    dialog_free_results(request);
    dialog_free_filters(request);

    free(request->title);
    free(request->location);
    free(request->accept_label);
    free(request->cancel_label);

    memset(request, 0, sizeof(*request));

    request->state = SHOEBILL_DIALOG_STATE_FREE;

    dialog_increment(
        &dialog_context.statistics.released
    );
}

/* ============================================================
 * Lifecycle
 * ============================================================ */

int32_t shoebill_dialog_init(void)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (dialog_context.initialized) {
        return dialog_require_ready();
    }

    if (!dialog_video_available()) {
        return dialog_set_status(
            SHOEBILL_DIALOG_UNAVAILABLE,
            "Initialize SDL video before dialog bridge"
        );
    }

    memset(
        &dialog_context,
        0,
        sizeof(dialog_context)
    );

    dialog_context.mutex = SDL_CreateMutex();

    if (dialog_context.mutex == NULL) {
        return dialog_set_sdl_error();
    }

    dialog_context.initialized = true;
    dialog_context.next_identifier = 1;

    return SHOEBILL_DIALOG_OK;
}

bool shoebill_dialog_is_initialized(void)
{
    return dialog_is_main_thread() &&
           dialog_context.initialized;
}

bool shoebill_dialog_is_available(void)
{
    return dialog_is_main_thread() &&
           dialog_context.initialized &&
           !dialog_context.shutting_down &&
           dialog_video_available();
}

uint32_t shoebill_dialog_pending_count(void)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    uint32_t count = 0;

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        if (dialog_context.requests[index].state ==
            SHOEBILL_DIALOG_STATE_PENDING) {
            ++count;
        }
    }

    dialog_unlock();

    return count;
}

int32_t shoebill_dialog_shutdown(void)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_OK;
    }

    dialog_lock();

    dialog_context.shutting_down = true;

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (request->state ==
            SHOEBILL_DIALOG_STATE_PENDING) {

            dialog_unlock();

            return dialog_set_status(
                SHOEBILL_DIALOG_BUSY,
                "Wait for pending native dialogs to finish"
            );
        }
    }

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (request->state != SHOEBILL_DIALOG_STATE_FREE) {
            dialog_release_request(request);
        }
    }

    dialog_unlock();

    SDL_DestroyMutex(dialog_context.mutex);

    memset(
        &dialog_context,
        0,
        sizeof(dialog_context)
    );

    return SHOEBILL_DIALOG_OK;
}

/* ============================================================
 * Parent window
 * ============================================================ */

int32_t shoebill_dialog_set_default_parent(
    SDL_Window *window
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_context.default_parent = window;

    return dialog_set_status(
        SHOEBILL_DIALOG_OK,
        NULL
    );
}

SDL_Window *shoebill_dialog_default_parent(void)
{
    if (!dialog_is_main_thread()) {
        return NULL;
    }

    return dialog_context.default_parent;
}

/* ============================================================
 * Request creation
 * ============================================================ */

uint64_t shoebill_dialog_create(int32_t type)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return 0;
    }

    if (!dialog_type_valid(type)) {
        dialog_set_status(
            SHOEBILL_DIALOG_INVALID,
            "Invalid dialog type"
        );

        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_free_request();

    if (request == NULL) {
        dialog_unlock();

        dialog_set_status(
            SHOEBILL_DIALOG_BUSY,
            "No available dialog request slot"
        );

        return 0;
    }

    if (dialog_context.next_identifier == UINT64_MAX) {
        dialog_unlock();

        dialog_set_status(
            SHOEBILL_DIALOG_OVERFLOW,
            "Dialog identifier space exhausted"
        );

        return 0;
    }

    memset(request, 0, sizeof(*request));

    request->identifier =
        dialog_context.next_identifier++;

    request->type = type;
    request->state = SHOEBILL_DIALOG_STATE_CREATED;
    request->status = SHOEBILL_DIALOG_OK;
    request->selected_filter = -1;
    request->parent = dialog_context.default_parent;
    request->created_ns = SDL_GetTicksNS();

    uint64_t identifier = request->identifier;

    dialog_increment(
        &dialog_context.statistics.created
    );

    dialog_unlock();

    dialog_set_status(SHOEBILL_DIALOG_OK, NULL);

    return identifier;
}

uint64_t shoebill_dialog_create_open_file(void)
{
    return shoebill_dialog_create(
        SHOEBILL_DIALOG_OPEN_FILE
    );
}

uint64_t shoebill_dialog_create_save_file(void)
{
    return shoebill_dialog_create(
        SHOEBILL_DIALOG_SAVE_FILE
    );
}

uint64_t shoebill_dialog_create_open_folder(void)
{
    return shoebill_dialog_create(
        SHOEBILL_DIALOG_OPEN_FOLDER
    );
}

/* ============================================================
 * Request configuration
 * ============================================================ */

int32_t shoebill_dialog_set_parent(
    uint64_t identifier,
    SDL_Window *window
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    request->parent = window;

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

int32_t shoebill_dialog_set_multiple(
    uint64_t identifier,
    bool enabled
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    if (request->type == SHOEBILL_DIALOG_SAVE_FILE &&
        enabled) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    request->allow_multiple = enabled;

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

/* ============================================================
 * String properties
 * ============================================================ */

#define SHOEBILL_DIALOG_PROPERTY_TITLE        1
#define SHOEBILL_DIALOG_PROPERTY_LOCATION     2
#define SHOEBILL_DIALOG_PROPERTY_ACCEPT       3
#define SHOEBILL_DIALOG_PROPERTY_CANCEL       4

static int32_t dialog_set_string_property(
    uint64_t identifier,
    int32_t property,
    const char *value
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    char **destination = NULL;

    switch (property) {
        case SHOEBILL_DIALOG_PROPERTY_TITLE:
            destination = &request->title;
            break;

        case SHOEBILL_DIALOG_PROPERTY_LOCATION:
            destination = &request->location;
            break;

        case SHOEBILL_DIALOG_PROPERTY_ACCEPT:
            destination = &request->accept_label;
            break;

        case SHOEBILL_DIALOG_PROPERTY_CANCEL:
            destination = &request->cancel_label;
            break;

        default:
            dialog_unlock();
            return SHOEBILL_DIALOG_INVALID;
    }

    bool success = dialog_replace_string(
        destination,
        value
    );

    dialog_unlock();

    if (!success) {
        return dialog_set_status(
            SHOEBILL_DIALOG_NO_MEMORY,
            "Unable to allocate dialog property"
        );
    }

    return SHOEBILL_DIALOG_OK;
}

int32_t shoebill_dialog_set_title(
    uint64_t identifier,
    const char *title
)
{
    return dialog_set_string_property(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_TITLE,
        title
    );
}

int32_t shoebill_dialog_set_location(
    uint64_t identifier,
    const char *location
)
{
    return dialog_set_string_property(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_LOCATION,
        location
    );
}

int32_t shoebill_dialog_set_accept_label(
    uint64_t identifier,
    const char *label
)
{
    return dialog_set_string_property(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_ACCEPT,
        label
    );
}

int32_t shoebill_dialog_set_cancel_label(
    uint64_t identifier,
    const char *label
)
{
    return dialog_set_string_property(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_CANCEL,
        label
    );
}

static int32_t dialog_set_property_bytes(
    uint64_t identifier,
    int32_t property,
    const uint8_t *text,
    uint64_t length
)
{
    if (text == NULL && length != 0) {
        return SHOEBILL_DIALOG_INVALID;
    }

    if (length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH) {
        return SHOEBILL_DIALOG_OVERFLOW;
    }

    if (length > 0 &&
        memchr(text, 0, (size_t)length) != NULL) {
        return SHOEBILL_DIALOG_INVALID;
    }

    char *copy = dialog_duplicate_bytes(text, length);

    if (copy == NULL) {
        return SHOEBILL_DIALOG_NO_MEMORY;
    }

    int32_t status = dialog_set_string_property(
        identifier,
        property,
        copy
    );

    free(copy);

    return status;
}

int32_t shoebill_dialog_set_title_bytes(
    uint64_t identifier,
    const uint8_t *text,
    uint64_t length
)
{
    return dialog_set_property_bytes(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_TITLE,
        text,
        length
    );
}

int32_t shoebill_dialog_set_location_bytes(
    uint64_t identifier,
    const uint8_t *text,
    uint64_t length
)
{
    return dialog_set_property_bytes(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_LOCATION,
        text,
        length
    );
}

int32_t shoebill_dialog_set_accept_label_bytes(
    uint64_t identifier,
    const uint8_t *text,
    uint64_t length
)
{
    return dialog_set_property_bytes(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_ACCEPT,
        text,
        length
    );
}

int32_t shoebill_dialog_set_cancel_label_bytes(
    uint64_t identifier,
    const uint8_t *text,
    uint64_t length
)
{
    return dialog_set_property_bytes(
        identifier,
        SHOEBILL_DIALOG_PROPERTY_CANCEL,
        text,
        length
    );
}

/* ============================================================
 * File filters
 * ============================================================ */

static bool dialog_filter_pattern_valid(
    const char *pattern
)
{
    if (pattern == NULL || pattern[0] == '\0') {
        return false;
    }

    if (strcmp(pattern, "*") == 0) {
        return true;
    }

    bool segment_has_character = false;

    for (size_t index = 0;
         index < SHOEBILL_DIALOG_MAX_STRING_LENGTH;
         ++index) {

        unsigned char value =
            (unsigned char)pattern[index];

        if (value == '\0') {
            return segment_has_character;
        }

        if (value == ';') {
            if (!segment_has_character) {
                return false;
            }

            segment_has_character = false;
            continue;
        }

        if (value <= 32 ||
            value == '/' ||
            value == '\\' ||
            value == '*' ||
            value == '?') {
            return false;
        }

        if (!segment_has_character && value == '.') {
            return false;
        }

        segment_has_character = true;
    }

    return false;
}

int32_t shoebill_dialog_add_filter(
    uint64_t identifier,
    const char *name,
    const char *pattern
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    if (name == NULL ||
        name[0] == '\0' ||
        !dialog_filter_pattern_valid(pattern)) {
        return SHOEBILL_DIALOG_INVALID;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL ||
        request->type == SHOEBILL_DIALOG_OPEN_FOLDER) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    if (request->filter_count >=
        SHOEBILL_DIALOG_MAX_FILTERS) {
        dialog_unlock();

        return SHOEBILL_DIALOG_OVERFLOW;
    }

    char *name_copy = dialog_duplicate(name);
    char *pattern_copy = dialog_duplicate(pattern);

    if (name_copy == NULL || pattern_copy == NULL) {
        free(name_copy);
        free(pattern_copy);

        dialog_unlock();

        return SHOEBILL_DIALOG_NO_MEMORY;
    }

    uint32_t index = request->filter_count;

    request->filters[index].name = name_copy;
    request->filters[index].pattern = pattern_copy;

    request->native_filters[index].name = name_copy;
    request->native_filters[index].pattern = pattern_copy;

    ++request->filter_count;

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

int32_t shoebill_dialog_add_filter_bytes(
    uint64_t identifier,
    const uint8_t *name,
    uint64_t name_length,
    const uint8_t *pattern,
    uint64_t pattern_length
)
{
    if (name == NULL || pattern == NULL ||
        name_length == 0 || pattern_length == 0) {
        return SHOEBILL_DIALOG_INVALID;
    }

    if (name_length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH ||
        pattern_length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH) {
        return SHOEBILL_DIALOG_OVERFLOW;
    }

    if (memchr(name, 0, (size_t)name_length) != NULL ||
        memchr(pattern, 0, (size_t)pattern_length) != NULL) {
        return SHOEBILL_DIALOG_INVALID;
    }

    char *name_copy = dialog_duplicate_bytes(
        name,
        name_length
    );

    char *pattern_copy = dialog_duplicate_bytes(
        pattern,
        pattern_length
    );

    if (name_copy == NULL || pattern_copy == NULL) {
        free(name_copy);
        free(pattern_copy);

        return SHOEBILL_DIALOG_NO_MEMORY;
    }

    int32_t status = shoebill_dialog_add_filter(
        identifier,
        name_copy,
        pattern_copy
    );

    free(name_copy);
    free(pattern_copy);

    return status;
}

int32_t shoebill_dialog_clear_filters(
    uint64_t identifier
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    dialog_free_filters(request);

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

uint32_t shoebill_dialog_filter_count(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint32_t count =
        request == NULL ? 0 : request->filter_count;

    dialog_unlock();

    return count;
}

/* ============================================================
 * Standard file filters
 * ============================================================ */

int32_t shoebill_dialog_filter_all(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "All files",
        "*"
    );
}

int32_t shoebill_dialog_filter_vitte(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Vitte source files",
        "vit;vitl"
    );
}

int32_t shoebill_dialog_filter_vitte_source(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Vitte source",
        "vit"
    );
}

int32_t shoebill_dialog_filter_vitte_library(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Vitte library",
        "vitl"
    );
}

int32_t shoebill_dialog_filter_c(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "C source files",
        "c;h"
    );
}

int32_t shoebill_dialog_filter_cpp(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "C++ source files",
        "cpp;cc;cxx;hpp;hh;hxx"
    );
}

int32_t shoebill_dialog_filter_rust(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Rust source files",
        "rs"
    );
}

int32_t shoebill_dialog_filter_assembly(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Assembly source files",
        "s;S;asm"
    );
}

int32_t shoebill_dialog_filter_llvm(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "LLVM IR and bitcode",
        "ll;bc"
    );
}

int32_t shoebill_dialog_filter_text(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Text documents",
        "txt;md;rst;log"
    );
}

int32_t shoebill_dialog_filter_configuration(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Configuration files",
        "json;toml;yaml;yml;ini;conf;ucl"
    );
}

int32_t shoebill_dialog_filter_images(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Image files",
        "png;jpg;jpeg;bmp;gif;svg;webp"
    );
}

int32_t shoebill_dialog_filter_archives(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Archives",
        "zip;tar;gz;xz;bz2;7z"
    );
}

int32_t shoebill_dialog_filter_binary(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Binary files",
        "bin;exe;elf;o;a;so;dll;dylib"
    );
}

int32_t shoebill_dialog_filter_projects(
    uint64_t identifier
)
{
    return shoebill_dialog_add_filter(
        identifier,
        "Project configuration",
        "json;toml;ucl"
    );
}

int32_t shoebill_dialog_add_developer_filters(
    uint64_t identifier
)
{
    int32_t status;

    status = shoebill_dialog_filter_vitte(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_c(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_cpp(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_rust(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_assembly(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_llvm(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_configuration(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    status = shoebill_dialog_filter_text(identifier);
    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    return shoebill_dialog_filter_all(identifier);
}

/* ============================================================
 * Native callback result processing
 * ============================================================ */

static int32_t dialog_capture_results(
    ShoebillDialogRequest *request,
    const char * const *filelist
)
{
    if (request == NULL || filelist == NULL) {
        return SHOEBILL_DIALOG_INVALID;
    }

    uint32_t count = 0;
    uint64_t total_bytes = 0;

    while (filelist[count] != NULL) {
        if (count >= SHOEBILL_DIALOG_MAX_RESULTS) {
            return SHOEBILL_DIALOG_OVERFLOW;
        }

        size_t length = dialog_bounded_length(
            filelist[count],
            SHOEBILL_DIALOG_MAX_PATH_LENGTH
        );

        if (length == 0 ||
            length >= SHOEBILL_DIALOG_MAX_PATH_LENGTH) {
            return SHOEBILL_DIALOG_OVERFLOW;
        }

        if ((uint64_t)length + 1 >
            SHOEBILL_DIALOG_MAX_RESULT_BYTES - total_bytes) {
            return SHOEBILL_DIALOG_OVERFLOW;
        }

        total_bytes += (uint64_t)length + 1;

        ++count;
    }

    if (count == 0) {
        return SHOEBILL_DIALOG_OK;
    }

    char **results = calloc(count, sizeof(char *));

    if (results == NULL) {
        return SHOEBILL_DIALOG_NO_MEMORY;
    }

    for (uint32_t index = 0; index < count; ++index) {
        results[index] = dialog_duplicate(filelist[index]);

        if (results[index] == NULL) {
            for (uint32_t previous = 0;
                 previous < index;
                 ++previous) {
                free(results[previous]);
            }

            free(results);

            return SHOEBILL_DIALOG_NO_MEMORY;
        }
    }

    dialog_free_results(request);

    request->results = results;
    request->result_count = count;
    request->result_bytes = total_bytes;

    return SHOEBILL_DIALOG_OK;
}

/* ============================================================
 * SDL asynchronous callback
 * ============================================================ */

static void SDLCALL dialog_native_callback(
    void *userdata,
    const char * const *filelist,
    int filter
)
{
    ShoebillDialogRequest *request = userdata;

    if (request == NULL) {
        return;
    }

    /*
     * SDL may execute this callback on a different thread.
     * Copy all callback-owned data before returning.
     */

    dialog_lock();

    if (request->state != SHOEBILL_DIALOG_STATE_PENDING) {
        dialog_unlock();
        return;
    }

    request->completed_ns = SDL_GetTicksNS();
    request->selected_filter = filter;

    if (filelist == NULL) {
        request->state = SHOEBILL_DIALOG_STATE_FAILED;

        dialog_request_error(
            request,
            SHOEBILL_DIALOG_ERROR,
            SDL_GetError()
        );

        dialog_increment(
            &dialog_context.statistics.failed
        );

    } else if (filelist[0] == NULL) {
        request->state = SHOEBILL_DIALOG_STATE_CANCELLED;
        request->status = SHOEBILL_DIALOG_OK;

        dialog_increment(
            &dialog_context.statistics.cancelled
        );

    } else {
        int32_t status = dialog_capture_results(
            request,
            filelist
        );

        if (status != SHOEBILL_DIALOG_OK) {
            request->state = SHOEBILL_DIALOG_STATE_FAILED;

            dialog_request_error(
                request,
                status,
                "Unable to capture native dialog results"
            );

            dialog_increment(
                &dialog_context.statistics.failed
            );

        } else {
            request->state = SHOEBILL_DIALOG_STATE_COMPLETED;
            request->status = SHOEBILL_DIALOG_OK;

            dialog_increment(
                &dialog_context.statistics.completed
            );

            dialog_context.statistics.selected_files =
                dialog_saturating_add(
                    dialog_context.statistics.selected_files,
                    request->result_count
                );
        }
    }

    if (request->completed_ns >= request->started_ns) {
        dialog_context.statistics.total_duration_ns =
            dialog_saturating_add(
                dialog_context.statistics.total_duration_ns,
                request->completed_ns - request->started_ns
            );
    }

    if (request->release_requested) {
        dialog_release_request(request);
    }

    dialog_unlock();
}

/* ============================================================
 * Native dialog properties
 * ============================================================ */

static bool dialog_build_native_properties(
    const ShoebillDialogRequest *request,
    SDL_PropertiesID properties
)
{
    if (request->parent != NULL) {
        if (!SDL_SetPointerProperty(
                properties,
                SDL_PROP_FILE_DIALOG_WINDOW_POINTER,
                request->parent
            )) {
            return false;
        }
    }

    if (request->filter_count > 0) {
        if (!SDL_SetPointerProperty(
                properties,
                SDL_PROP_FILE_DIALOG_FILTERS_POINTER,
                (void *)request->native_filters
            )) {
            return false;
        }

        if (!SDL_SetNumberProperty(
                properties,
                SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER,
                request->filter_count
            )) {
            return false;
        }
    }

    if (!SDL_SetBooleanProperty(
            properties,
            SDL_PROP_FILE_DIALOG_MANY_BOOLEAN,
            request->allow_multiple
        )) {
        return false;
    }

    if (request->location != NULL) {
        if (!SDL_SetStringProperty(
                properties,
                SDL_PROP_FILE_DIALOG_LOCATION_STRING,
                request->location
            )) {
            return false;
        }
    }

    if (request->title != NULL) {
        if (!SDL_SetStringProperty(
                properties,
                SDL_PROP_FILE_DIALOG_TITLE_STRING,
                request->title
            )) {
            return false;
        }
    }

    if (request->accept_label != NULL) {
        if (!SDL_SetStringProperty(
                properties,
                SDL_PROP_FILE_DIALOG_ACCEPT_STRING,
                request->accept_label
            )) {
            return false;
        }
    }

    if (request->cancel_label != NULL) {
        if (!SDL_SetStringProperty(
                properties,
                SDL_PROP_FILE_DIALOG_CANCEL_STRING,
                request->cancel_label
            )) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Dialog submission
 * ============================================================ */

int32_t shoebill_dialog_show(uint64_t identifier)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_editable_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return dialog_set_status(
            SHOEBILL_DIALOG_INVALID,
            "Dialog request is not editable"
        );
    }

    SDL_FileDialogType native_type;

    switch (request->type) {
        case SHOEBILL_DIALOG_OPEN_FILE:
            native_type = SDL_FILEDIALOG_OPENFILE;
            break;

        case SHOEBILL_DIALOG_SAVE_FILE:
            native_type = SDL_FILEDIALOG_SAVEFILE;
            break;

        case SHOEBILL_DIALOG_OPEN_FOLDER:
            native_type = SDL_FILEDIALOG_OPENFOLDER;
            break;

        default:
            dialog_unlock();
            return SHOEBILL_DIALOG_INVALID;
    }

    SDL_PropertiesID properties =
        SDL_CreateProperties();

    if (properties == 0) {
        dialog_unlock();

        return dialog_set_sdl_error();
    }

    if (!dialog_build_native_properties(
            request,
            properties
        )) {
        SDL_DestroyProperties(properties);

        dialog_unlock();

        return dialog_set_sdl_error();
    }

    request->state = SHOEBILL_DIALOG_STATE_PENDING;
    request->started_ns = SDL_GetTicksNS();

    dialog_increment(
        &dialog_context.statistics.submitted
    );

    /*
     * Release the mutex before calling SDL.
     * The callback may execute synchronously.
     */

    dialog_unlock();

    SDL_ShowFileDialogWithProperties(
        native_type,
        dialog_native_callback,
        request,
        properties
    );

    SDL_DestroyProperties(properties);

    return dialog_set_status(
        SHOEBILL_DIALOG_OK,
        NULL
    );
}

/* ============================================================
 * Convenience dialogs
 * ============================================================ */

uint64_t shoebill_dialog_open_file(
    const char *location,
    bool multiple
)
{
    uint64_t identifier =
        shoebill_dialog_create_open_file();

    if (identifier == 0) {
        return 0;
    }

    int32_t status = shoebill_dialog_set_location(
        identifier,
        location
    );

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_set_multiple(
            identifier,
            multiple
        );
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_filter_all(identifier);
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_show(identifier);
    }

    if (status != SHOEBILL_DIALOG_OK) {
        dialog_lock();

        ShoebillDialogRequest *request =
            dialog_find_request(identifier);

        if (request != NULL &&
            request->state == SHOEBILL_DIALOG_STATE_CREATED) {
            dialog_release_request(request);
        }

        dialog_unlock();

        dialog_set_status(status, "Unable to open file dialog");

        return 0;
    }

    return identifier;
}

uint64_t shoebill_dialog_open_vitte_file(
    const char *location,
    bool multiple
)
{
    uint64_t identifier =
        shoebill_dialog_create_open_file();

    if (identifier == 0) {
        return 0;
    }

    int32_t status = shoebill_dialog_set_title(
        identifier,
        "Open Vitte source file"
    );

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_set_location(
            identifier,
            location
        );
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_set_multiple(
            identifier,
            multiple
        );
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_filter_vitte(identifier);
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_filter_all(identifier);
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_show(identifier);
    }

    if (status != SHOEBILL_DIALOG_OK) {
        dialog_lock();

        ShoebillDialogRequest *request =
            dialog_find_request(identifier);

        if (request != NULL &&
            request->state == SHOEBILL_DIALOG_STATE_CREATED) {
            dialog_release_request(request);
        }

        dialog_unlock();

        dialog_set_status(status, "Unable to open Vitte dialog");

        return 0;
    }

    return identifier;
}

uint64_t shoebill_dialog_save_file(
    const char *location
)
{
    uint64_t identifier =
        shoebill_dialog_create_save_file();

    if (identifier == 0) {
        return 0;
    }

    int32_t status = shoebill_dialog_set_location(
        identifier,
        location
    );

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_filter_vitte(identifier);
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_filter_all(identifier);
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_show(identifier);
    }

    if (status != SHOEBILL_DIALOG_OK) {
        dialog_lock();

        ShoebillDialogRequest *request =
            dialog_find_request(identifier);

        if (request != NULL &&
            request->state == SHOEBILL_DIALOG_STATE_CREATED) {
            dialog_release_request(request);
        }

        dialog_unlock();

        dialog_set_status(status, "Unable to open save dialog");

        return 0;
    }

    return identifier;
}

uint64_t shoebill_dialog_open_folder(
    const char *location,
    bool multiple
)
{
    uint64_t identifier =
        shoebill_dialog_create_open_folder();

    if (identifier == 0) {
        return 0;
    }

    int32_t status = shoebill_dialog_set_location(
        identifier,
        location
    );

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_set_multiple(
            identifier,
            multiple
        );
    }

    if (status == SHOEBILL_DIALOG_OK) {
        status = shoebill_dialog_show(identifier);
    }

    if (status != SHOEBILL_DIALOG_OK) {
        dialog_lock();

        ShoebillDialogRequest *request =
            dialog_find_request(identifier);

        if (request != NULL &&
            request->state == SHOEBILL_DIALOG_STATE_CREATED) {
            dialog_release_request(request);
        }

        dialog_unlock();

        dialog_set_status(status, "Unable to open folder dialog");

        return 0;
    }

    return identifier;
}

/* ============================================================
 * Request state
 * ============================================================ */

int32_t shoebill_dialog_state(uint64_t identifier)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_NOT_READY;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    int32_t state =
        request == NULL
        ? SHOEBILL_DIALOG_NOT_FOUND
        : request->state;

    dialog_unlock();

    return state;
}

int32_t shoebill_dialog_status(uint64_t identifier)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_NOT_READY;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    int32_t status =
        request == NULL
        ? SHOEBILL_DIALOG_NOT_FOUND
        : request->status;

    dialog_unlock();

    return status;
}

bool shoebill_dialog_exists(uint64_t identifier)
{
    return shoebill_dialog_state(identifier) > 0;
}

bool shoebill_dialog_is_pending(uint64_t identifier)
{
    return shoebill_dialog_state(identifier) ==
           SHOEBILL_DIALOG_STATE_PENDING;
}

bool shoebill_dialog_is_completed(uint64_t identifier)
{
    return shoebill_dialog_state(identifier) ==
           SHOEBILL_DIALOG_STATE_COMPLETED;
}

bool shoebill_dialog_is_cancelled(uint64_t identifier)
{
    return shoebill_dialog_state(identifier) ==
           SHOEBILL_DIALOG_STATE_CANCELLED;
}

bool shoebill_dialog_is_failed(uint64_t identifier)
{
    return shoebill_dialog_state(identifier) ==
           SHOEBILL_DIALOG_STATE_FAILED;
}

bool shoebill_dialog_is_finished(uint64_t identifier)
{
    return dialog_state_terminal(
        shoebill_dialog_state(identifier)
    );
}

/* ============================================================
 * Result access
 * ============================================================ */

uint32_t shoebill_dialog_result_count(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint32_t count = 0;

    if (request != NULL &&
        request->state == SHOEBILL_DIALOG_STATE_COMPLETED) {
        count = request->result_count;
    }

    dialog_unlock();

    return count;
}

int64_t shoebill_dialog_result_read(
    uint64_t identifier,
    uint32_t index,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_NOT_READY;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_NOT_FOUND;
    }

    if (request->state != SHOEBILL_DIALOG_STATE_COMPLETED) {
        dialog_unlock();

        return SHOEBILL_DIALOG_NOT_READY;
    }

    if (index >= request->result_count) {
        dialog_unlock();

        return SHOEBILL_DIALOG_INVALID;
    }

    int64_t result = dialog_copy_output(
        request->results[index],
        destination,
        capacity
    );

    dialog_unlock();

    return result;
}

int64_t shoebill_dialog_result_length(
    uint64_t identifier,
    uint32_t index
)
{
    return shoebill_dialog_result_read(
        identifier,
        index,
        NULL,
        0
    );
}

int64_t shoebill_dialog_first_result(
    uint64_t identifier,
    uint8_t *destination,
    uint64_t capacity
)
{
    return shoebill_dialog_result_read(
        identifier,
        0,
        destination,
        capacity
    );
}

char *shoebill_dialog_result_alloc(
    uint64_t identifier,
    uint32_t index
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return NULL;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    if (request == NULL ||
        request->state != SHOEBILL_DIALOG_STATE_COMPLETED ||
        index >= request->result_count) {

        dialog_unlock();

        return NULL;
    }

    char *result = dialog_duplicate(
        request->results[index]
    );

    dialog_unlock();

    return result;
}

void shoebill_dialog_free(void *pointer)
{
    free(pointer);
}

int32_t shoebill_dialog_selected_filter(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return -1;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    int32_t filter =
        request == NULL ? -1 : request->selected_filter;

    dialog_unlock();

    return filter;
}

/* ============================================================
 * Result path utilities
 * ============================================================ */

static const char *dialog_path_basename(
    const char *path
)
{
    if (path == NULL) {
        return NULL;
    }

    const char *basename = path;

    for (const char *cursor = path;
         *cursor != '\0';
         ++cursor) {

        if (*cursor == '/'
#if defined(_WIN32)
            || *cursor == '\\'
#endif
        ) {
            basename = cursor + 1;
        }
    }

    return basename;
}

static const char *dialog_path_extension(
    const char *path
)
{
    const char *basename =
        dialog_path_basename(path);

    if (basename == NULL) {
        return "";
    }

    const char *extension =
        strrchr(basename, '.');

    if (extension == NULL ||
        extension == basename ||
        extension[1] == '\0') {
        return "";
    }

    return extension + 1;
}

static unsigned char dialog_ascii_lower(
    unsigned char value
)
{
    if (value >= 'A' && value <= 'Z') {
        return (unsigned char)(value + ('a' - 'A'));
    }

    return value;
}

static bool dialog_ascii_equal_ignore_case(
    const char *left,
    const char *right
)
{
    if (left == NULL || right == NULL) {
        return false;
    }

    while (*left != '\0' && *right != '\0') {
        if (dialog_ascii_lower((unsigned char)*left) !=
            dialog_ascii_lower((unsigned char)*right)) {
            return false;
        }

        ++left;
        ++right;
    }

    return *left == *right;
}

int64_t shoebill_dialog_result_basename(
    uint64_t identifier,
    uint32_t index,
    uint8_t *destination,
    uint64_t capacity
)
{
    char *path = shoebill_dialog_result_alloc(
        identifier,
        index
    );

    if (path == NULL) {
        return SHOEBILL_DIALOG_NOT_FOUND;
    }

    int64_t result = dialog_copy_output(
        dialog_path_basename(path),
        destination,
        capacity
    );

    free(path);

    return result;
}

int64_t shoebill_dialog_result_extension(
    uint64_t identifier,
    uint32_t index,
    uint8_t *destination,
    uint64_t capacity
)
{
    char *path = shoebill_dialog_result_alloc(
        identifier,
        index
    );

    if (path == NULL) {
        return SHOEBILL_DIALOG_NOT_FOUND;
    }

    int64_t result = dialog_copy_output(
        dialog_path_extension(path),
        destination,
        capacity
    );

    free(path);

    return result;
}

bool shoebill_dialog_result_has_extension(
    uint64_t identifier,
    uint32_t index,
    const char *extension
)
{
    if (extension == NULL) {
        return false;
    }

    if (extension[0] == '.') {
        ++extension;
    }

    char *path = shoebill_dialog_result_alloc(
        identifier,
        index
    );

    if (path == NULL) {
        return false;
    }

    bool matches = dialog_ascii_equal_ignore_case(
        dialog_path_extension(path),
        extension
    );

    free(path);

    return matches;
}

bool shoebill_dialog_result_is_vitte(
    uint64_t identifier,
    uint32_t index
)
{
    return shoebill_dialog_result_has_extension(
               identifier,
               index,
               "vit"
           ) ||
           shoebill_dialog_result_has_extension(
               identifier,
               index,
               "vitl"
           );
}

/* ============================================================
 * Request timing
 * ============================================================ */

uint64_t shoebill_dialog_created_ns(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint64_t value =
        request == NULL ? 0 : request->created_ns;

    dialog_unlock();

    return value;
}

uint64_t shoebill_dialog_started_ns(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint64_t value =
        request == NULL ? 0 : request->started_ns;

    dialog_unlock();

    return value;
}

uint64_t shoebill_dialog_completed_ns(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint64_t value =
        request == NULL ? 0 : request->completed_ns;

    dialog_unlock();

    return value;
}

uint64_t shoebill_dialog_duration_ns(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    uint64_t duration = 0;

    if (request != NULL &&
        dialog_state_terminal(request->state) &&
        request->completed_ns >= request->started_ns) {

        duration =
            request->completed_ns - request->started_ns;
    }

    dialog_unlock();

    return duration;
}

/* ============================================================
 * Request error access
 * ============================================================ */

int64_t shoebill_dialog_request_error(
    uint64_t identifier,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_NOT_READY;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_NOT_FOUND;
    }

    int64_t result = dialog_copy_output(
        request->error,
        destination,
        capacity
    );

    dialog_unlock();

    return result;
}

/* ============================================================
 * Request release
 * ============================================================ */

int32_t shoebill_dialog_release(
    uint64_t identifier
)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    if (!dialog_context.initialized) {
        return SHOEBILL_DIALOG_NOT_READY;
    }

    dialog_lock();

    ShoebillDialogRequest *request =
        dialog_find_request(identifier);

    if (request == NULL) {
        dialog_unlock();

        return SHOEBILL_DIALOG_NOT_FOUND;
    }

    if (request->state == SHOEBILL_DIALOG_STATE_PENDING) {
        /*
         * SDL3 does not expose a portable API to force
         * an already displayed native file dialog to close.
         *
         * Defer destruction until its callback completes.
         */

        request->release_requested = true;

        dialog_unlock();

        return SHOEBILL_DIALOG_BUSY;
    }

    dialog_release_request(request);

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

uint32_t shoebill_dialog_collect_finished(void)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    uint32_t collected = 0;

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (dialog_state_terminal(request->state)) {
            dialog_release_request(request);

            ++collected;
        }
    }

    dialog_unlock();

    return collected;
}

/* ============================================================
 * Request enumeration
 * ============================================================ */

uint32_t shoebill_dialog_request_count(void)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    uint32_t count = 0;

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        if (dialog_context.requests[index].state !=
            SHOEBILL_DIALOG_STATE_FREE) {
            ++count;
        }
    }

    dialog_unlock();

    return count;
}

uint64_t shoebill_dialog_request_at(uint32_t position)
{
    if (!dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return 0;
    }

    dialog_lock();

    uint32_t current = 0;

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        ShoebillDialogRequest *request =
            &dialog_context.requests[index];

        if (request->state == SHOEBILL_DIALOG_STATE_FREE) {
            continue;
        }

        if (current == position) {
            uint64_t identifier = request->identifier;

            dialog_unlock();

            return identifier;
        }

        ++current;
    }

    dialog_unlock();

    return 0;
}

/* ============================================================
 * Message box utilities
 * ============================================================ */

static SDL_MessageBoxFlags dialog_message_flags(
    int32_t type
)
{
    switch (type) {
        case SHOEBILL_DIALOG_WARNING:
            return SDL_MESSAGEBOX_WARNING;

        case SHOEBILL_DIALOG_CRITICAL:
            return SDL_MESSAGEBOX_ERROR;

        default:
            return SDL_MESSAGEBOX_INFORMATION;
    }
}

static void dialog_record_message_box(void)
{
    dialog_lock();

    dialog_increment(
        &dialog_context.statistics.message_boxes
    );

    dialog_unlock();
}

/* ============================================================
 * Simple message boxes
 * ============================================================ */

int32_t shoebill_dialog_message(
    int32_t type,
    const char *title,
    const char *message
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    if (!dialog_message_type_valid(type) ||
        title == NULL ||
        message == NULL) {
        return SHOEBILL_DIALOG_INVALID;
    }

    bool success = SDL_ShowSimpleMessageBox(
        dialog_message_flags(type),
        title,
        message,
        dialog_context.default_parent
    );

    if (!success) {
        return dialog_set_sdl_error();
    }

    dialog_record_message_box();

    return dialog_set_status(
        SHOEBILL_DIALOG_OK,
        NULL
    );
}

int32_t shoebill_dialog_information(
    const char *title,
    const char *message
)
{
    return shoebill_dialog_message(
        SHOEBILL_DIALOG_INFORMATION,
        title,
        message
    );
}

int32_t shoebill_dialog_warning(
    const char *title,
    const char *message
)
{
    return shoebill_dialog_message(
        SHOEBILL_DIALOG_WARNING,
        title,
        message
    );
}

int32_t shoebill_dialog_error(
    const char *title,
    const char *message
)
{
    return shoebill_dialog_message(
        SHOEBILL_DIALOG_CRITICAL,
        title,
        message
    );
}

/* ============================================================
 * Vitte-compatible message boxes
 * ============================================================ */

int32_t shoebill_dialog_message_bytes(
    int32_t type,
    const uint8_t *title,
    uint64_t title_length,
    const uint8_t *message,
    uint64_t message_length
)
{
    if ((title == NULL && title_length != 0) ||
        (message == NULL && message_length != 0)) {
        return SHOEBILL_DIALOG_INVALID;
    }

    if (title_length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH ||
        message_length >= SHOEBILL_DIALOG_MAX_STRING_LENGTH) {
        return SHOEBILL_DIALOG_OVERFLOW;
    }

    if ((title_length > 0 &&
         memchr(title, 0, (size_t)title_length) != NULL) ||
        (message_length > 0 &&
         memchr(message, 0, (size_t)message_length) != NULL)) {
        return SHOEBILL_DIALOG_INVALID;
    }

    char *title_copy = dialog_duplicate_bytes(
        title,
        title_length
    );

    char *message_copy = dialog_duplicate_bytes(
        message,
        message_length
    );

    if (title_copy == NULL || message_copy == NULL) {
        free(title_copy);
        free(message_copy);

        return SHOEBILL_DIALOG_NO_MEMORY;
    }

    int32_t status = shoebill_dialog_message(
        type,
        title_copy,
        message_copy
    );

    free(title_copy);
    free(message_copy);

    return status;
}

/* ============================================================
 * Custom message boxes
 * ============================================================ */

static int32_t dialog_show_buttons(
    int32_t type,
    const char *title,
    const char *message,
    const SDL_MessageBoxButtonData *buttons,
    int button_count
)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    if (!dialog_message_type_valid(type) ||
        title == NULL ||
        message == NULL ||
        buttons == NULL ||
        button_count <= 0 ||
        button_count > SHOEBILL_DIALOG_MAX_BUTTONS) {
        return SHOEBILL_DIALOG_INVALID;
    }

    SDL_MessageBoxData data;

    memset(&data, 0, sizeof(data));

    data.flags = dialog_message_flags(type);
    data.window = dialog_context.default_parent;
    data.title = title;
    data.message = message;
    data.numbuttons = button_count;
    data.buttons = buttons;
    data.colorScheme = NULL;

    int selected = -1;

    if (!SDL_ShowMessageBox(&data, &selected)) {
        return dialog_set_sdl_error();
    }

    dialog_record_message_box();

    dialog_set_status(SHOEBILL_DIALOG_OK, NULL);

    if (selected < 0) {
        return SHOEBILL_DIALOG_BUTTON_CANCEL;
    }

    return selected;
}

/* ============================================================
 * Confirmation dialogs
 * ============================================================ */

int32_t shoebill_dialog_confirm(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_CANCEL,
            "Cancel"
        },
        {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_OK,
            "OK"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_INFORMATION,
        title,
        message,
        buttons,
        2
    );
}

int32_t shoebill_dialog_yes_no(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT |
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_NO,
            "No"
        },
        {
            0,
            SHOEBILL_DIALOG_BUTTON_YES,
            "Yes"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_INFORMATION,
        title,
        message,
        buttons,
        2
    );
}

int32_t shoebill_dialog_yes_no_cancel(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_CANCEL,
            "Cancel"
        },
        {
            0,
            SHOEBILL_DIALOG_BUTTON_NO,
            "No"
        },
        {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_YES,
            "Yes"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_INFORMATION,
        title,
        message,
        buttons,
        3
    );
}

int32_t shoebill_dialog_save_discard_cancel(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_CANCEL,
            "Cancel"
        },
        {
            0,
            SHOEBILL_DIALOG_BUTTON_DISCARD,
            "Discard"
        },
        {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_SAVE,
            "Save"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_WARNING,
        title,
        message,
        buttons,
        3
    );
}

int32_t shoebill_dialog_retry_cancel(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_CANCEL,
            "Cancel"
        },
        {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_RETRY,
            "Retry"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_WARNING,
        title,
        message,
        buttons,
        2
    );
}

int32_t shoebill_dialog_abort_retry_ignore(
    const char *title,
    const char *message
)
{
    const SDL_MessageBoxButtonData buttons[] = {
        {
            SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_ABORT,
            "Abort"
        },
        {
            SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,
            SHOEBILL_DIALOG_BUTTON_RETRY,
            "Retry"
        },
        {
            0,
            SHOEBILL_DIALOG_BUTTON_IGNORE,
            "Ignore"
        }
    };

    return dialog_show_buttons(
        SHOEBILL_DIALOG_CRITICAL,
        title,
        message,
        buttons,
        3
    );
}

/* ============================================================
 * Custom button interface
 * ============================================================ */

int32_t shoebill_dialog_custom(
    int32_t type,
    const char *title,
    const char *message,
    const char * const *labels,
    const int32_t *identifiers,
    const uint32_t *flags,
    uint32_t count
)
{
    if (labels == NULL ||
        identifiers == NULL ||
        count == 0 ||
        count > SHOEBILL_DIALOG_MAX_BUTTONS) {
        return SHOEBILL_DIALOG_INVALID;
    }

    SDL_MessageBoxButtonData
        buttons[SHOEBILL_DIALOG_MAX_BUTTONS];

    memset(buttons, 0, sizeof(buttons));

    uint32_t default_count = 0;
    uint32_t escape_count = 0;

    for (uint32_t index = 0; index < count; ++index) {
        if (labels[index] == NULL ||
            labels[index][0] == '\0' ||
            identifiers[index] < 0) {
            return SHOEBILL_DIALOG_INVALID;
        }

        for (uint32_t previous = 0;
             previous < index;
             ++previous) {

            if (identifiers[previous] == identifiers[index]) {
                return SHOEBILL_DIALOG_INVALID;
            }
        }

        buttons[index].buttonid = identifiers[index];
        buttons[index].text = labels[index];

        if (flags != NULL) {
            if (flags[index] & SHOEBILL_DIALOG_BUTTON_DEFAULT) {
                buttons[index].flags |=
                    SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT;

                ++default_count;
            }

            if (flags[index] & SHOEBILL_DIALOG_BUTTON_ESCAPE) {
                buttons[index].flags |=
                    SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;

                ++escape_count;
            }
        }
    }

    if (default_count > 1 || escape_count > 1) {
        return SHOEBILL_DIALOG_INVALID;
    }

    return dialog_show_buttons(
        type,
        title,
        message,
        buttons,
        (int)count
    );
}

/* ============================================================
 * Editor-specific confirmation dialogs
 * ============================================================ */

int32_t shoebill_dialog_unsaved_document(void)
{
    return shoebill_dialog_save_discard_cancel(
        "Unsaved document",
        "The document contains unsaved changes. "
        "Save your changes before closing?"
    );
}

int32_t shoebill_dialog_unsaved_workspace(void)
{
    return shoebill_dialog_save_discard_cancel(
        "Unsaved workspace",
        "One or more documents contain unsaved changes. "
        "Save them before closing the workspace?"
    );
}

int32_t shoebill_dialog_confirm_exit(void)
{
    return shoebill_dialog_yes_no(
        "Quit Shoebill IDE",
        "Are you sure you want to quit Shoebill IDE?"
    );
}

int32_t shoebill_dialog_confirm_delete(void)
{
    return shoebill_dialog_yes_no(
        "Delete file",
        "Delete the selected file? "
        "This operation may be irreversible."
    );
}

int32_t shoebill_dialog_confirm_delete_directory(void)
{
    return shoebill_dialog_yes_no(
        "Delete directory",
        "Delete the selected directory and its contents?"
    );
}

int32_t shoebill_dialog_confirm_overwrite(void)
{
    return shoebill_dialog_yes_no(
        "Replace existing file",
        "A file with this name already exists. "
        "Replace its contents?"
    );
}

int32_t shoebill_dialog_confirm_reload(void)
{
    return shoebill_dialog_yes_no(
        "Reload document",
        "The file has changed on disk. "
        "Reload it and discard local changes?"
    );
}

int32_t shoebill_dialog_confirm_discard_changes(void)
{
    return shoebill_dialog_yes_no(
        "Discard changes",
        "Discard all unsaved changes?"
    );
}

int32_t shoebill_dialog_confirm_stop_process(void)
{
    return shoebill_dialog_yes_no(
        "Stop process",
        "Stop the currently running process?"
    );
}

int32_t shoebill_dialog_confirm_stop_debugger(void)
{
    return shoebill_dialog_yes_no(
        "Stop debugger",
        "Terminate the current debugging session?"
    );
}

int32_t shoebill_dialog_confirm_close_terminal(void)
{
    return shoebill_dialog_yes_no(
        "Close terminal",
        "A process may still be running in this terminal. "
        "Close it anyway?"
    );
}

int32_t shoebill_dialog_confirm_clean_build(void)
{
    return shoebill_dialog_yes_no(
        "Clean build",
        "Remove generated build artifacts?"
    );
}

int32_t shoebill_dialog_confirm_reset_settings(void)
{
    return shoebill_dialog_yes_no(
        "Reset settings",
        "Restore all settings to their default values?"
    );
}

int32_t shoebill_dialog_confirm_remove_extension(void)
{
    return shoebill_dialog_yes_no(
        "Remove extension",
        "Uninstall the selected extension?"
    );
}

int32_t shoebill_dialog_confirm_git_discard(void)
{
    return shoebill_dialog_yes_no(
        "Discard Git changes",
        "Discard uncommitted changes in the selected files?"
    );
}

int32_t shoebill_dialog_confirm_git_force_push(void)
{
    return shoebill_dialog_yes_no(
        "Force push",
        "Force pushing may overwrite remote Git history. "
        "Continue?"
    );
}

/* ============================================================
 * Compiler notifications
 * ============================================================ */

int32_t shoebill_dialog_compiler_not_found(void)
{
    return shoebill_dialog_error(
        "Vitte compiler unavailable",
        "The Vitte compiler could not be located. "
        "Configure its executable path in Shoebill settings."
    );
}

int32_t shoebill_dialog_compilation_failed(void)
{
    return shoebill_dialog_error(
        "Compilation failed",
        "The Vitte compiler reported errors. "
        "Inspect the diagnostics and output panels."
    );
}

int32_t shoebill_dialog_compilation_success(void)
{
    return shoebill_dialog_information(
        "Compilation successful",
        "The project was compiled successfully."
    );
}

int32_t shoebill_dialog_llvm_not_found(void)
{
    return shoebill_dialog_error(
        "LLVM toolchain unavailable",
        "llvm-config could not be located."
    );
}

int32_t shoebill_dialog_debugger_not_found(void)
{
    return shoebill_dialog_error(
        "Debugger unavailable",
        "No compatible debugger could be located."
    );
}

int32_t shoebill_dialog_terminal_failed(void)
{
    return shoebill_dialog_error(
        "Terminal initialization failed",
        "Shoebill could not initialize the terminal session."
    );
}

int32_t shoebill_dialog_file_open_failed(void)
{
    return shoebill_dialog_error(
        "Unable to open file",
        "The selected file could not be opened."
    );
}

int32_t shoebill_dialog_file_save_failed(void)
{
    return shoebill_dialog_error(
        "Unable to save file",
        "The document could not be saved. "
        "Check the destination and file permissions."
    );
}

int32_t shoebill_dialog_permission_denied(void)
{
    return shoebill_dialog_error(
        "Permission denied",
        "Shoebill does not have permission "
        "to perform the requested operation."
    );
}

int32_t shoebill_dialog_workspace_failed(void)
{
    return shoebill_dialog_error(
        "Workspace initialization failed",
        "The selected workspace could not be initialized."
    );
}

int32_t shoebill_dialog_extension_failed(void)
{
    return shoebill_dialog_error(
        "Extension initialization failed",
        "The selected extension could not be loaded."
    );
}

/* ============================================================
 * About dialog
 * ============================================================ */

int32_t shoebill_dialog_about(void)
{
    return shoebill_dialog_information(
        "About Shoebill IDE",
        "Shoebill IDE\n"
        "\n"
        "Native integrated development environment\n"
        "for the Vitte programming language.\n"
        "\n"
        "Vitte / C17 / SDL3 / LLVM"
    );
}

/* ============================================================
 * Statistics
 * ============================================================ */

bool shoebill_dialog_get_statistics(
    ShoebillDialogStatistics *output
)
{
    if (output == NULL ||
        !dialog_is_main_thread() ||
        !dialog_context.initialized) {
        return false;
    }

    dialog_lock();

    *output = dialog_context.statistics;

    dialog_unlock();

    return true;
}

uint64_t shoebill_dialog_stat_created(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.created;
}

uint64_t shoebill_dialog_stat_submitted(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.submitted;
}

uint64_t shoebill_dialog_stat_completed(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.completed;
}

uint64_t shoebill_dialog_stat_cancelled(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.cancelled;
}

uint64_t shoebill_dialog_stat_failed(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.failed;
}

uint64_t shoebill_dialog_stat_released(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.released;
}

uint64_t shoebill_dialog_stat_selected_files(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.selected_files;
}

uint64_t shoebill_dialog_stat_message_boxes(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    return statistics.message_boxes;
}

uint64_t shoebill_dialog_stat_average_duration_ns(void)
{
    ShoebillDialogStatistics statistics;

    if (!shoebill_dialog_get_statistics(&statistics)) {
        return 0;
    }

    uint64_t count = dialog_saturating_add(
        statistics.completed,
        statistics.cancelled
    );

    count = dialog_saturating_add(
        count,
        statistics.failed
    );

    if (count == 0) {
        return 0;
    }

    return statistics.total_duration_ns / count;
}

int32_t shoebill_dialog_reset_statistics(void)
{
    int32_t status = dialog_require_ready();

    if (status != SHOEBILL_DIALOG_OK) {
        return status;
    }

    dialog_lock();

    for (uint32_t index = 0;
         index < SHOEBILL_DIALOG_MAX_REQUESTS;
         ++index) {

        if (dialog_context.requests[index].state ==
            SHOEBILL_DIALOG_STATE_PENDING) {
            dialog_unlock();

            return SHOEBILL_DIALOG_BUSY;
        }
    }

    memset(
        &dialog_context.statistics,
        0,
        sizeof(dialog_context.statistics)
    );

    dialog_unlock();

    return SHOEBILL_DIALOG_OK;
}

/* ============================================================
 * Global error access
 * ============================================================ */

int32_t shoebill_dialog_last_status(void)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    return dialog_context.last_status;
}

const char *shoebill_dialog_last_error(void)
{
    if (!dialog_is_main_thread()) {
        return "Wrong thread";
    }

    return dialog_context.last_error;
}

int64_t shoebill_dialog_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!dialog_is_main_thread()) {
        return SHOEBILL_DIALOG_WRONG_THREAD;
    }

    return dialog_copy_output(
        dialog_context.last_error,
        destination,
        capacity
    );
}

void shoebill_dialog_clear_error(void)
{
    if (dialog_is_main_thread()) {
        dialog_set_status(
            SHOEBILL_DIALOG_OK,
            NULL
        );
    }
}

/* ============================================================
 * Status names
 * ============================================================ */

const char *shoebill_dialog_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_DIALOG_OK:
            return "OK";

        case SHOEBILL_DIALOG_ERROR:
            return "ERROR";

        case SHOEBILL_DIALOG_INVALID:
            return "INVALID";

        case SHOEBILL_DIALOG_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_DIALOG_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_DIALOG_UNAVAILABLE:
            return "UNAVAILABLE";

        case SHOEBILL_DIALOG_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_DIALOG_BUSY:
            return "BUSY";

        case SHOEBILL_DIALOG_NOT_READY:
            return "NOT_READY";

        case SHOEBILL_DIALOG_WRONG_THREAD:
            return "WRONG_THREAD";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_dialog_state_name(
    int32_t state
)
{
    switch (state) {
        case SHOEBILL_DIALOG_STATE_FREE:
            return "FREE";

        case SHOEBILL_DIALOG_STATE_CREATED:
            return "CREATED";

        case SHOEBILL_DIALOG_STATE_PENDING:
            return "PENDING";

        case SHOEBILL_DIALOG_STATE_COMPLETED:
            return "COMPLETED";

        case SHOEBILL_DIALOG_STATE_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_DIALOG_STATE_FAILED:
            return "FAILED";

        default:
            return "UNKNOWN";
    }
}

const char *shoebill_dialog_type_name(
    int32_t type
)
{
    switch (type) {
        case SHOEBILL_DIALOG_OPEN_FILE:
            return "OPEN_FILE";

        case SHOEBILL_DIALOG_SAVE_FILE:
            return "SAVE_FILE";

        case SHOEBILL_DIALOG_OPEN_FOLDER:
            return "OPEN_FOLDER";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_dialog_backend(void)
{
    return "SDL3";
}

const char *shoebill_dialog_platform(void)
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

const char *shoebill_dialog_video_driver(void)
{
    if (!shoebill_dialog_is_available()) {
        return "unavailable";
    }

    const char *driver =
        SDL_GetCurrentVideoDriver();

    return driver == NULL ? "unknown" : driver;
}

uint32_t shoebill_dialog_abi_version(void)
{
    return SHOEBILL_DIALOG_ABI_VERSION;
}

uint32_t shoebill_dialog_max_requests(void)
{
    return SHOEBILL_DIALOG_MAX_REQUESTS;
}

uint32_t shoebill_dialog_max_filters(void)
{
    return SHOEBILL_DIALOG_MAX_FILTERS;
}

uint32_t shoebill_dialog_max_results(void)
{
    return SHOEBILL_DIALOG_MAX_RESULTS;
}

uint32_t shoebill_dialog_max_buttons(void)
{
    return SHOEBILL_DIALOG_MAX_BUTTONS;
}

uint64_t shoebill_dialog_max_result_bytes(void)
{
    return SHOEBILL_DIALOG_MAX_RESULT_BYTES;
}

/* ============================================================
 * Internal validation tests
 * ============================================================ */

static bool dialog_test_duplicate(void)
{
    char *copy = dialog_duplicate("Shoebill");

    if (copy == NULL) {
        return false;
    }

    bool valid = strcmp(copy, "Shoebill") == 0;

    free(copy);

    return valid;
}

static bool dialog_test_duplicate_bytes(void)
{
    const uint8_t source[] = {
        'V', 'i', 't', 't', 'e'
    };

    char *copy = dialog_duplicate_bytes(
        source,
        sizeof(source)
    );

    if (copy == NULL) {
        return false;
    }

    bool valid = strcmp(copy, "Vitte") == 0;

    free(copy);

    return valid;
}

static bool dialog_test_embedded_null(void)
{
    const uint8_t source[] = {
        'A', 0, 'B'
    };

    char *copy = dialog_duplicate_bytes(
        source,
        sizeof(source)
    );

    bool valid = copy == NULL;

    free(copy);

    return valid;
}

static bool dialog_test_copy_output(void)
{
    uint8_t buffer[32];

    int64_t length = dialog_copy_output(
        "Shoebill",
        buffer,
        sizeof(buffer)
    );

    return length == 8 &&
           strcmp((const char *)buffer, "Shoebill") == 0;
}

static bool dialog_test_copy_overflow(void)
{
    uint8_t buffer[2];

    return dialog_copy_output(
        "Shoebill",
        buffer,
        sizeof(buffer)
    ) == SHOEBILL_DIALOG_OVERFLOW;
}

static bool dialog_test_size_query(void)
{
    return dialog_copy_output(
        "Shoebill",
        NULL,
        0
    ) == 8;
}

static bool dialog_test_valid_types(void)
{
    return dialog_type_valid(SHOEBILL_DIALOG_OPEN_FILE) &&
           dialog_type_valid(SHOEBILL_DIALOG_SAVE_FILE) &&
           dialog_type_valid(SHOEBILL_DIALOG_OPEN_FOLDER) &&
           !dialog_type_valid(-1) &&
           !dialog_type_valid(100);
}

static bool dialog_test_terminal_states(void)
{
    return dialog_state_terminal(
               SHOEBILL_DIALOG_STATE_COMPLETED
           ) &&
           dialog_state_terminal(
               SHOEBILL_DIALOG_STATE_CANCELLED
           ) &&
           dialog_state_terminal(
               SHOEBILL_DIALOG_STATE_FAILED
           ) &&
           !dialog_state_terminal(
               SHOEBILL_DIALOG_STATE_PENDING
           );
}

static bool dialog_test_filter_all(void)
{
    return dialog_filter_pattern_valid("*");
}

static bool dialog_test_filter_vitte(void)
{
    return dialog_filter_pattern_valid("vit;vitl");
}

static bool dialog_test_filter_invalid(void)
{
    return !dialog_filter_pattern_valid("") &&
           !dialog_filter_pattern_valid(".vit") &&
           !dialog_filter_pattern_valid("*.vit") &&
           !dialog_filter_pattern_valid("vit;") &&
           !dialog_filter_pattern_valid(";vit") &&
           !dialog_filter_pattern_valid("vit;;vitl");
}

static bool dialog_test_basename(void)
{
    return strcmp(
        dialog_path_basename("/tmp/project/main.vit"),
        "main.vit"
    ) == 0;
}

static bool dialog_test_extension(void)
{
    return strcmp(
        dialog_path_extension("/tmp/main.vit"),
        "vit"
    ) == 0;
}

static bool dialog_test_hidden_file(void)
{
    return strcmp(
        dialog_path_extension("/tmp/.gitignore"),
        ""
    ) == 0;
}

static bool dialog_test_no_extension(void)
{
    return strcmp(
        dialog_path_extension("/tmp/Makefile"),
        ""
    ) == 0;
}

static bool dialog_test_multiple_extensions(void)
{
    return strcmp(
        dialog_path_extension("/tmp/archive.tar.gz"),
        "gz"
    ) == 0;
}

static bool dialog_test_case_comparison(void)
{
    return dialog_ascii_equal_ignore_case("VIT", "vit") &&
           dialog_ascii_equal_ignore_case("VITL", "vitl") &&
           !dialog_ascii_equal_ignore_case("vit", "cpp");
}

static bool dialog_test_saturating_add(void)
{
    return dialog_saturating_add(100, 200) == 300 &&
           dialog_saturating_add(UINT64_MAX, 1) == UINT64_MAX;
}

static bool dialog_test_result_capture(void)
{
    ShoebillDialogRequest request;

    memset(&request, 0, sizeof(request));

    const char *files[] = {
        "/tmp/main.vit",
        "/tmp/core.vitl",
        NULL
    };

    int32_t status = dialog_capture_results(
        &request,
        files
    );

    bool valid =
        status == SHOEBILL_DIALOG_OK &&
        request.result_count == 2 &&
        request.results != NULL &&
        strcmp(request.results[0], "/tmp/main.vit") == 0 &&
        strcmp(request.results[1], "/tmp/core.vitl") == 0;

    dialog_free_results(&request);

    return valid;
}

static bool dialog_test_empty_result(void)
{
    ShoebillDialogRequest request;

    memset(&request, 0, sizeof(request));

    const char *files[] = {
        NULL
    };

    int32_t status = dialog_capture_results(
        &request,
        files
    );

    return status == SHOEBILL_DIALOG_OK &&
           request.result_count == 0;
}

/* ============================================================
 * Self-test entry point
 * ============================================================ */

int32_t shoebill_dialog_self_test(void)
{
    int32_t failures = 0;

    if (!dialog_test_duplicate()) {
        ++failures;
    }

    if (!dialog_test_duplicate_bytes()) {
        ++failures;
    }

    if (!dialog_test_embedded_null()) {
        ++failures;
    }

    if (!dialog_test_copy_output()) {
        ++failures;
    }

    if (!dialog_test_copy_overflow()) {
        ++failures;
    }

    if (!dialog_test_size_query()) {
        ++failures;
    }

    if (!dialog_test_valid_types()) {
        ++failures;
    }

    if (!dialog_test_terminal_states()) {
        ++failures;
    }

    if (!dialog_test_filter_all()) {
        ++failures;
    }

    if (!dialog_test_filter_vitte()) {
        ++failures;
    }

    if (!dialog_test_filter_invalid()) {
        ++failures;
    }

    if (!dialog_test_basename()) {
        ++failures;
    }

    if (!dialog_test_extension()) {
        ++failures;
    }

    if (!dialog_test_hidden_file()) {
        ++failures;
    }

    if (!dialog_test_no_extension()) {
        ++failures;
    }

    if (!dialog_test_multiple_extensions()) {
        ++failures;
    }

    if (!dialog_test_case_comparison()) {
        ++failures;
    }

    if (!dialog_test_saturating_add()) {
        ++failures;
    }

    if (!dialog_test_result_capture()) {
        ++failures;
    }

    if (!dialog_test_empty_result()) {
        ++failures;
    }

    return failures;
}

uint32_t shoebill_dialog_self_test_count(void)
{
    return 20;
}
