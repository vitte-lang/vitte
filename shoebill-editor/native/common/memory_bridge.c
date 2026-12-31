// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Memory Bridge
 *
 * Standard: ISO C17
 * Platforms: macOS, Linux, FreeBSD, Windows
 *
 * Copyright (c) Vitte Foundation
 */

#if !defined(_WIN32)
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdatomic.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#include <sys/mman.h>
#include <sys/resource.h>
#endif

#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif

#if defined(__FreeBSD__)
#include <sys/sysctl.h>
#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_MEMORY_ABI_VERSION 1

#define SHOEBILL_MEMORY_MAGIC \
    UINT64_C(0x53484F454D454D31)

#define SHOEBILL_MEMORY_DEAD \
    UINT64_C(0xDEADDEADDEADDEAD)

#define SHOEBILL_MEMORY_DEFAULT_ALIGNMENT \
    _Alignof(max_align_t)

#define SHOEBILL_MEMORY_DEFAULT_ARENA_SIZE \
    UINT64_C(65536)

#define SHOEBILL_MEMORY_DEFAULT_BUFFER_SIZE \
    UINT64_C(256)

#define SHOEBILL_MEMORY_MAX_ALIGNMENT \
    UINT64_C(1048576)

#define SHOEBILL_MEMORY_TAG_CAPACITY 64

#define SHOEBILL_MEMORY_MAX_CATEGORIES 16

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SHOEBILL_MEMORY_OK = 0,
    SHOEBILL_MEMORY_ERROR = -1,
    SHOEBILL_MEMORY_INVALID = -2,
    SHOEBILL_MEMORY_NO_MEMORY = -3,
    SHOEBILL_MEMORY_OVERFLOW = -4,
    SHOEBILL_MEMORY_OUT_OF_BOUNDS = -5,
    SHOEBILL_MEMORY_UNSUPPORTED = -6,
    SHOEBILL_MEMORY_NOT_FOUND = -7,
    SHOEBILL_MEMORY_BUSY = -8,
    SHOEBILL_MEMORY_LIMIT = -9,
    SHOEBILL_MEMORY_CORRUPTED = -10
};

/* ============================================================
 * Allocation categories
 * ============================================================ */

enum {
    SHOEBILL_MEMORY_GENERAL = 0,
    SHOEBILL_MEMORY_EDITOR = 1,
    SHOEBILL_MEMORY_BUFFER = 2,
    SHOEBILL_MEMORY_DOCUMENT = 3,
    SHOEBILL_MEMORY_SYNTAX = 4,
    SHOEBILL_MEMORY_SYMBOLS = 5,
    SHOEBILL_MEMORY_GRAPHICS = 6,
    SHOEBILL_MEMORY_FONT = 7,
    SHOEBILL_MEMORY_TERMINAL = 8,
    SHOEBILL_MEMORY_COMPILER = 9,
    SHOEBILL_MEMORY_DEBUGGER = 10,
    SHOEBILL_MEMORY_FILESYSTEM = 11,
    SHOEBILL_MEMORY_NETWORK = 12,
    SHOEBILL_MEMORY_EXTENSIONS = 13,
    SHOEBILL_MEMORY_WORKSPACE = 14,
    SHOEBILL_MEMORY_TEMPORARY = 15
};

/* ============================================================
 * Virtual memory protection
 * ============================================================ */

enum {
    SHOEBILL_MEMORY_PROTECT_NONE = 0,
    SHOEBILL_MEMORY_PROTECT_READ = 1,
    SHOEBILL_MEMORY_PROTECT_WRITE = 2,
    SHOEBILL_MEMORY_PROTECT_READ_WRITE = 3
};

/* ============================================================
 * Allocation metadata
 * ============================================================ */

typedef struct ShoebillAllocationHeader {
    uint64_t magic;

    uint64_t size;
    uint64_t alignment;
    uint64_t identifier;

    uint32_t category;

    void *base;
    void *address;

    char tag[SHOEBILL_MEMORY_TAG_CAPACITY];

    struct ShoebillAllocationHeader *previous;
    struct ShoebillAllocationHeader *next;
} ShoebillAllocationHeader;

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct {
    uint64_t allocated_bytes;
    uint64_t freed_bytes;

    uint64_t current_bytes;
    uint64_t peak_bytes;

    uint64_t allocation_count;
    uint64_t free_count;
    uint64_t reallocation_count;

    uint64_t active_allocations;
    uint64_t failed_allocations;

    uint64_t allocation_limit;
} ShoebillMemoryStatistics;

typedef struct {
    uint64_t current_bytes;
    uint64_t peak_bytes;

    uint64_t allocation_count;
    uint64_t free_count;

    uint64_t active_allocations;
} ShoebillMemoryCategoryStatistics;

typedef struct {
    uint64_t identifier;
    uint64_t size;
    uint64_t alignment;

    uint32_t category;

    char tag[SHOEBILL_MEMORY_TAG_CAPACITY];
} ShoebillMemoryAllocationInformation;

/* ============================================================
 * System memory information
 * ============================================================ */

typedef struct {
    uint64_t physical_total;
    uint64_t physical_available;

    uint64_t process_resident;
    uint64_t process_peak_resident;
    uint64_t process_virtual;

    uint64_t page_size;

    bool physical_total_available;
    bool physical_available_available;

    bool process_resident_available;
    bool process_peak_available;
    bool process_virtual_available;
} ShoebillSystemMemoryInformation;

/* ============================================================
 * Arena structures
 * ============================================================ */

typedef struct ShoebillArenaBlock {
    uint8_t *data;

    uint64_t capacity;
    uint64_t used;

    struct ShoebillArenaBlock *next;
} ShoebillArenaBlock;

typedef struct {
    ShoebillArenaBlock *first;
    ShoebillArenaBlock *current;

    uint64_t block_size;
    uint64_t total_capacity;
    uint64_t total_used;

    uint64_t allocation_count;
    uint64_t block_count;

    uint32_t category;

    bool zero_initialize;
} ShoebillMemoryArena;

/* ============================================================
 * Pool structures
 * ============================================================ */

typedef struct {
    uint8_t *storage;
    uint8_t *occupied;

    uint64_t *free_indices;

    uint64_t object_size;
    uint64_t stride;
    uint64_t alignment;

    uint64_t capacity;
    uint64_t active_count;
    uint64_t free_count;
    uint64_t peak_count;

    uint32_t category;

    bool zero_initialize;
} ShoebillMemoryPool;

/* ============================================================
 * Dynamic buffer structures
 * ============================================================ */

typedef struct {
    uint8_t *data;

    uint64_t length;
    uint64_t capacity;

    uint32_t category;
} ShoebillMemoryBuffer;

/* ============================================================
 * Virtual memory structures
 * ============================================================ */

typedef struct {
    void *address;

    uint64_t size;

    int32_t protection;
} ShoebillVirtualMemory;

/* ============================================================
 * Global state
 * ============================================================ */

static atomic_flag memory_lock = ATOMIC_FLAG_INIT;

static ShoebillAllocationHeader *memory_first = NULL;

static ShoebillMemoryStatistics memory_statistics;

static ShoebillMemoryCategoryStatistics
    memory_categories[SHOEBILL_MEMORY_MAX_CATEGORIES];

static uint64_t memory_next_identifier = 1;

static _Thread_local int32_t memory_last_status =
    SHOEBILL_MEMORY_OK;

static atomic_bool memory_initialized = false;

/* ============================================================
 * Synchronization
 * ============================================================ */

static void memory_acquire_lock(void)
{
    while (atomic_flag_test_and_set_explicit(
        &memory_lock,
        memory_order_acquire
    )) {
#if defined(_WIN32)
        SwitchToThread();
#endif
    }
}

static void memory_release_lock(void)
{
    atomic_flag_clear_explicit(
        &memory_lock,
        memory_order_release
    );
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t memory_set_status(int32_t status)
{
    memory_last_status = status;
    return status;
}

int32_t shoebill_memory_last_status(void)
{
    return memory_last_status;
}

void shoebill_memory_clear_error(void)
{
    memory_last_status = SHOEBILL_MEMORY_OK;
}

const char *shoebill_memory_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_MEMORY_OK:
            return "OK";

        case SHOEBILL_MEMORY_ERROR:
            return "ERROR";

        case SHOEBILL_MEMORY_INVALID:
            return "INVALID";

        case SHOEBILL_MEMORY_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_MEMORY_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_MEMORY_OUT_OF_BOUNDS:
            return "OUT_OF_BOUNDS";

        case SHOEBILL_MEMORY_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_MEMORY_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_MEMORY_BUSY:
            return "BUSY";

        case SHOEBILL_MEMORY_LIMIT:
            return "LIMIT";

        case SHOEBILL_MEMORY_CORRUPTED:
            return "CORRUPTED";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Integer safety
 * ============================================================ */

static bool memory_add(
    uint64_t left,
    uint64_t right,
    uint64_t *result
)
{
    if (result == NULL ||
        right > UINT64_MAX - left) {

        return false;
    }

    *result = left + right;

    return true;
}

static bool memory_multiply(
    uint64_t left,
    uint64_t right,
    uint64_t *result
)
{
    if (result == NULL) {
        return false;
    }

    if (left != 0 &&
        right > UINT64_MAX / left) {

        return false;
    }

    *result = left * right;

    return true;
}

static uint64_t memory_saturating_add(
    uint64_t left,
    uint64_t right
)
{
    return right > UINT64_MAX - left
        ? UINT64_MAX
        : left + right;
}

static bool memory_fits_size(uint64_t size)
{
    return size <= SIZE_MAX;
}

static bool memory_power_of_two(uint64_t value)
{
    return value != 0 &&
           (value & (value - 1)) == 0;
}

static bool memory_valid_alignment(uint64_t alignment)
{
    return memory_power_of_two(alignment) &&
           alignment <= SHOEBILL_MEMORY_MAX_ALIGNMENT;
}

static bool memory_align_size(
    uint64_t value,
    uint64_t alignment,
    uint64_t *result
)
{
    if (!memory_valid_alignment(alignment) ||
        result == NULL ||
        value > UINT64_MAX - (alignment - 1)) {

        return false;
    }

    *result =
        (value + alignment - 1) &
        ~(alignment - 1);

    return true;
}

/* ============================================================
 * Public alignment utilities
 * ============================================================ */

bool shoebill_memory_is_power_of_two(uint64_t value)
{
    return memory_power_of_two(value);
}

bool shoebill_memory_is_valid_alignment(uint64_t alignment)
{
    return memory_valid_alignment(alignment);
}

uint64_t shoebill_memory_align_up(
    uint64_t value,
    uint64_t alignment
)
{
    uint64_t result;

    if (!memory_align_size(
            value,
            alignment,
            &result
        )) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return 0;
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return result;
}

uint64_t shoebill_memory_align_down(
    uint64_t value,
    uint64_t alignment
)
{
    if (!memory_valid_alignment(alignment)) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return 0;
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return value & ~(alignment - 1);
}

bool shoebill_memory_is_aligned(
    const void *address,
    uint64_t alignment
)
{
    return address != NULL &&
           memory_valid_alignment(alignment) &&
           ((uintptr_t)address &
            (uintptr_t)(alignment - 1)) == 0;
}

uint64_t shoebill_memory_default_alignment(void)
{
    return SHOEBILL_MEMORY_DEFAULT_ALIGNMENT;
}

/* ============================================================
 * Categories
 * ============================================================ */

static bool memory_valid_category(uint32_t category)
{
    return category <
           SHOEBILL_MEMORY_MAX_CATEGORIES;
}

const char *shoebill_memory_category_name(
    uint32_t category
)
{
    static const char *const names[] = {
        "general",
        "editor",
        "buffer",
        "document",
        "syntax",
        "symbols",
        "graphics",
        "font",
        "terminal",
        "compiler",
        "debugger",
        "filesystem",
        "network",
        "extensions",
        "workspace",
        "temporary"
    };

    if (!memory_valid_category(category)) {
        return "unknown";
    }

    return names[category];
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_memory_init(void)
{
    memory_acquire_lock();

    atomic_store_explicit(
        &memory_initialized,
        true,
        memory_order_release
    );

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

bool shoebill_memory_is_initialized(void)
{
    return atomic_load_explicit(
        &memory_initialized,
        memory_order_acquire
    );
}

int32_t shoebill_memory_shutdown(void)
{
    memory_acquire_lock();

    if (memory_first != NULL) {
        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_BUSY
        );
    }

    atomic_store_explicit(
        &memory_initialized,
        false,
        memory_order_release
    );

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

/* ============================================================
 * Allocation registry
 * ============================================================ */

static ShoebillAllocationHeader *
memory_find_locked(const void *address)
{
    ShoebillAllocationHeader *header =
        memory_first;

    while (header != NULL) {
        if (header->address == address) {
            return header;
        }

        header = header->next;
    }

    return NULL;
}

static void memory_register_locked(
    ShoebillAllocationHeader *header
)
{
    header->previous = NULL;
    header->next = memory_first;

    if (memory_first != NULL) {
        memory_first->previous = header;
    }

    memory_first = header;
}

static void memory_unregister_locked(
    ShoebillAllocationHeader *header
)
{
    if (header->previous != NULL) {
        header->previous->next = header->next;
    } else {
        memory_first = header->next;
    }

    if (header->next != NULL) {
        header->next->previous =
            header->previous;
    }
}

static void memory_record_failure(void)
{
    memory_acquire_lock();

    memory_statistics.failed_allocations =
        memory_saturating_add(
            memory_statistics.failed_allocations,
            1
        );

    memory_release_lock();
}

static void memory_record_allocation_locked(
    uint64_t size,
    uint32_t category
)
{
    memory_statistics.allocated_bytes =
        memory_saturating_add(
            memory_statistics.allocated_bytes,
            size
        );

    memory_statistics.current_bytes += size;

    memory_statistics.allocation_count =
        memory_saturating_add(
            memory_statistics.allocation_count,
            1
        );

    ++memory_statistics.active_allocations;

    if (memory_statistics.current_bytes >
        memory_statistics.peak_bytes) {

        memory_statistics.peak_bytes =
            memory_statistics.current_bytes;
    }

    ShoebillMemoryCategoryStatistics *entry =
        &memory_categories[category];

    entry->current_bytes += size;

    entry->allocation_count =
        memory_saturating_add(
            entry->allocation_count,
            1
        );

    ++entry->active_allocations;

    if (entry->current_bytes > entry->peak_bytes) {
        entry->peak_bytes = entry->current_bytes;
    }
}

static void memory_record_free_locked(
    uint64_t size,
    uint32_t category
)
{
    memory_statistics.freed_bytes =
        memory_saturating_add(
            memory_statistics.freed_bytes,
            size
        );

    memory_statistics.current_bytes -= size;

    memory_statistics.free_count =
        memory_saturating_add(
            memory_statistics.free_count,
            1
        );

    --memory_statistics.active_allocations;

    ShoebillMemoryCategoryStatistics *entry =
        &memory_categories[category];

    entry->current_bytes -= size;

    entry->free_count =
        memory_saturating_add(
            entry->free_count,
            1
        );

    --entry->active_allocations;
}

/* ============================================================
 * Allocation limits
 * ============================================================ */

int32_t shoebill_memory_set_limit(uint64_t limit)
{
    memory_acquire_lock();

    if (limit != 0 &&
        limit < memory_statistics.current_bytes) {

        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_LIMIT
        );
    }

    memory_statistics.allocation_limit = limit;

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

uint64_t shoebill_memory_get_limit(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.allocation_limit;

    memory_release_lock();

    return result;
}

uint64_t shoebill_memory_remaining_limit(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.allocation_limit == 0
            ? UINT64_MAX
            : memory_statistics.allocation_limit -
              memory_statistics.current_bytes;

    memory_release_lock();

    return result;
}

/* ============================================================
 * Core allocator
 * ============================================================ */

void *shoebill_memory_allocate_tagged(
    uint64_t size,
    uint64_t alignment,
    uint32_t category,
    const char *tag
)
{
    if (!memory_valid_alignment(alignment) ||
        !memory_valid_category(category)) {

        memory_record_failure();

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (size == 0) {
        size = 1;
    }

    if (alignment <
        SHOEBILL_MEMORY_DEFAULT_ALIGNMENT) {

        alignment =
            SHOEBILL_MEMORY_DEFAULT_ALIGNMENT;
    }

    uint64_t total;

    if (!memory_add(
            size,
            sizeof(ShoebillAllocationHeader),
            &total
        ) ||
        !memory_add(
            total,
            alignment - 1,
            &total
        ) ||
        !memory_fits_size(total)) {

        memory_record_failure();

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    memory_acquire_lock();

    uint64_t current =
        memory_statistics.current_bytes;

    uint64_t limit =
        memory_statistics.allocation_limit;

    if (size > UINT64_MAX - current ||
        (limit != 0 &&
         size > limit - current) ||
        memory_next_identifier == UINT64_MAX) {

        memory_statistics.failed_allocations =
            memory_saturating_add(
                memory_statistics.failed_allocations,
                1
            );

        memory_release_lock();

        memory_set_status(
            SHOEBILL_MEMORY_LIMIT
        );

        return NULL;
    }

    void *base = malloc((size_t)total);

    if (base == NULL) {
        memory_statistics.failed_allocations =
            memory_saturating_add(
                memory_statistics.failed_allocations,
                1
            );

        memory_release_lock();

        memory_set_status(
            SHOEBILL_MEMORY_NO_MEMORY
        );

        return NULL;
    }

    uintptr_t start =
        (uintptr_t)base +
        sizeof(ShoebillAllocationHeader);

    uintptr_t aligned =
        (start + (uintptr_t)alignment - 1) &
        ~((uintptr_t)alignment - 1);

    ShoebillAllocationHeader *header =
        (ShoebillAllocationHeader *)base;

    memset(header, 0, sizeof(*header));

    header->magic = SHOEBILL_MEMORY_MAGIC;

    header->size = size;
    header->alignment = alignment;
    header->category = category;

    header->base = base;
    header->address = (void *)aligned;

    header->identifier =
        memory_next_identifier++;

    if (tag != NULL) {
        snprintf(
            header->tag,
            sizeof(header->tag),
            "%s",
            tag
        );
    }

    memory_register_locked(header);

    memory_record_allocation_locked(
        size,
        category
    );

    atomic_store_explicit(
        &memory_initialized,
        true,
        memory_order_release
    );

    memory_release_lock();

    memory_set_status(SHOEBILL_MEMORY_OK);

    return header->address;
}

/* ============================================================
 * Allocation interface
 * ============================================================ */

void *shoebill_memory_alloc(uint64_t size)
{
    return shoebill_memory_allocate_tagged(
        size,
        SHOEBILL_MEMORY_DEFAULT_ALIGNMENT,
        SHOEBILL_MEMORY_GENERAL,
        NULL
    );
}

void *shoebill_memory_alloc_category(
    uint64_t size,
    uint32_t category
)
{
    return shoebill_memory_allocate_tagged(
        size,
        SHOEBILL_MEMORY_DEFAULT_ALIGNMENT,
        category,
        NULL
    );
}

void *shoebill_memory_alloc_aligned(
    uint64_t size,
    uint64_t alignment
)
{
    return shoebill_memory_allocate_tagged(
        size,
        alignment,
        SHOEBILL_MEMORY_GENERAL,
        NULL
    );
}

void *shoebill_memory_alloc_zeroed(
    uint64_t size
)
{
    void *result =
        shoebill_memory_alloc(size);

    if (result != NULL) {
        memset(
            result,
            0,
            (size_t)(size == 0 ? 1 : size)
        );
    }

    return result;
}

void *shoebill_memory_calloc(
    uint64_t count,
    uint64_t element_size
)
{
    uint64_t size;

    if (!memory_multiply(
            count,
            element_size,
            &size
        )) {

        memory_record_failure();

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    return shoebill_memory_alloc_zeroed(size);
}

void *shoebill_memory_alloc_array(
    uint64_t count,
    uint64_t element_size
)
{
    uint64_t size;

    if (!memory_multiply(
            count,
            element_size,
            &size
        )) {

        memory_record_failure();

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    return shoebill_memory_alloc(size);
}

/* ============================================================
 * Secure zeroing
 * ============================================================ */

void shoebill_memory_secure_zero(
    void *address,
    uint64_t size
)
{
    if (address == NULL ||
        !memory_fits_size(size)) {

        return;
    }

#if defined(_WIN32)

    SecureZeroMemory(
        address,
        (SIZE_T)size
    );

#else

    volatile uint8_t *bytes =
        (volatile uint8_t *)address;

    while (size != 0) {
        *bytes++ = 0;
        --size;
    }

    atomic_signal_fence(
        memory_order_seq_cst
    );

#endif
}

/* ============================================================
 * Deallocation
 * ============================================================ */

static int32_t memory_free_internal(
    void *address,
    bool secure
)
{
    if (address == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    memory_acquire_lock();

    ShoebillAllocationHeader *header =
        memory_find_locked(address);

    if (header == NULL) {
        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_NOT_FOUND
        );
    }

    if (header->magic != SHOEBILL_MEMORY_MAGIC) {
        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_CORRUPTED
        );
    }

    uint64_t size = header->size;

    void *base = header->base;

    memory_unregister_locked(header);

    memory_record_free_locked(
        size,
        header->category
    );

    header->magic = SHOEBILL_MEMORY_DEAD;

    memory_release_lock();

    if (secure) {
        shoebill_memory_secure_zero(
            address,
            size
        );
    }

    free(base);

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_free(void *address)
{
    return memory_free_internal(
        address,
        false
    );
}

int32_t shoebill_memory_free_secure(
    void *address
)
{
    return memory_free_internal(
        address,
        true
    );
}

int32_t shoebill_memory_free_pointer(
    void **address
)
{
    if (address == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    int32_t status =
        shoebill_memory_free(*address);

    if (status == SHOEBILL_MEMORY_OK) {
        *address = NULL;
    }

    return status;
}

/* ============================================================
 * Allocation inspection
 * ============================================================ */

bool shoebill_memory_owns(const void *address)
{
    if (address == NULL) {
        return false;
    }

    memory_acquire_lock();

    bool result =
        memory_find_locked(address) != NULL;

    memory_release_lock();

    return result;
}

uint64_t shoebill_memory_size(
    const void *address
)
{
    memory_acquire_lock();

    ShoebillAllocationHeader *header =
        memory_find_locked(address);

    uint64_t result =
        header != NULL ? header->size : 0;

    memory_release_lock();

    memory_set_status(
        header != NULL
            ? SHOEBILL_MEMORY_OK
            : SHOEBILL_MEMORY_NOT_FOUND
    );

    return result;
}

uint64_t shoebill_memory_alignment(
    const void *address
)
{
    memory_acquire_lock();

    ShoebillAllocationHeader *header =
        memory_find_locked(address);

    uint64_t result =
        header != NULL
            ? header->alignment
            : 0;

    memory_release_lock();

    return result;
}

int32_t shoebill_memory_information(
    const void *address,
    ShoebillMemoryAllocationInformation *output
)
{
    if (address == NULL || output == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memory_acquire_lock();

    ShoebillAllocationHeader *header =
        memory_find_locked(address);

    if (header == NULL) {
        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_NOT_FOUND
        );
    }

    output->identifier = header->identifier;
    output->size = header->size;
    output->alignment = header->alignment;
    output->category = header->category;

    memcpy(
        output->tag,
        header->tag,
        sizeof(output->tag)
    );

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

/* ============================================================
 * Reallocation
 * ============================================================ */

void *shoebill_memory_realloc(
    void *address,
    uint64_t new_size
)
{
    if (address == NULL) {
        return shoebill_memory_alloc(new_size);
    }

    if (new_size == 0) {
        shoebill_memory_free(address);
        return NULL;
    }

    ShoebillMemoryAllocationInformation information;

    if (shoebill_memory_information(
            address,
            &information
        ) != SHOEBILL_MEMORY_OK) {

        return NULL;
    }

    if (new_size == information.size) {
        return address;
    }

    void *replacement =
        shoebill_memory_allocate_tagged(
            new_size,
            information.alignment,
            information.category,
            information.tag
        );

    if (replacement == NULL) {
        return NULL;
    }

    uint64_t copy_size =
        information.size < new_size
            ? information.size
            : new_size;

    memcpy(
        replacement,
        address,
        (size_t)copy_size
    );

    if (shoebill_memory_free(address) !=
        SHOEBILL_MEMORY_OK) {

        shoebill_memory_free(replacement);

        memory_set_status(
            SHOEBILL_MEMORY_ERROR
        );

        return NULL;
    }

    memory_acquire_lock();

    memory_statistics.reallocation_count =
        memory_saturating_add(
            memory_statistics.reallocation_count,
            1
        );

    memory_release_lock();

    memory_set_status(SHOEBILL_MEMORY_OK);

    return replacement;
}

void *shoebill_memory_realloc_zeroed(
    void *address,
    uint64_t new_size
)
{
    if (address == NULL) {
        return shoebill_memory_alloc_zeroed(
            new_size
        );
    }

    uint64_t old_size =
        shoebill_memory_size(address);

    if (old_size == 0) {
        return NULL;
    }

    void *result =
        shoebill_memory_realloc(
            address,
            new_size
        );

    if (result != NULL &&
        new_size > old_size) {

        memset(
            (uint8_t *)result + old_size,
            0,
            (size_t)(new_size - old_size)
        );
    }

    return result;
}

void *shoebill_memory_realloc_array(
    void *address,
    uint64_t count,
    uint64_t element_size
)
{
    uint64_t size;

    if (!memory_multiply(
            count,
            element_size,
            &size
        )) {

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    return shoebill_memory_realloc(
        address,
        size
    );
}

/* ============================================================
 * Memory operations
 * ============================================================ */

int32_t shoebill_memory_copy(
    void *destination,
    const void *source,
    uint64_t size
)
{
    if (size == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (destination == NULL ||
        source == NULL ||
        !memory_fits_size(size)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memmove(
        destination,
        source,
        (size_t)size
    );

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_move(
    void *destination,
    const void *source,
    uint64_t size
)
{
    return shoebill_memory_copy(
        destination,
        source,
        size
    );
}

int32_t shoebill_memory_fill(
    void *destination,
    uint8_t value,
    uint64_t size
)
{
    if (size == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (destination == NULL ||
        !memory_fits_size(size)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memset(
        destination,
        value,
        (size_t)size
    );

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_zero(
    void *destination,
    uint64_t size
)
{
    return shoebill_memory_fill(
        destination,
        0,
        size
    );
}

int32_t shoebill_memory_compare(
    const void *left,
    const void *right,
    uint64_t size
)
{
    if (size == 0) {
        memory_set_status(
            SHOEBILL_MEMORY_OK
        );

        return 0;
    }

    if (left == NULL ||
        right == NULL ||
        !memory_fits_size(size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return 0;
    }

    int result = memcmp(
        left,
        right,
        (size_t)size
    );

    memory_set_status(SHOEBILL_MEMORY_OK);

    return (result > 0) - (result < 0);
}

bool shoebill_memory_equal(
    const void *left,
    const void *right,
    uint64_t size
)
{
    int32_t result =
        shoebill_memory_compare(
            left,
            right,
            size
        );

    return result == 0 &&
           memory_last_status ==
               SHOEBILL_MEMORY_OK;
}

bool shoebill_memory_equal_constant_time(
    const void *left,
    const void *right,
    uint64_t size
)
{
    if (size == 0) {
        return true;
    }

    if (left == NULL ||
        right == NULL ||
        !memory_fits_size(size)) {

        return false;
    }

    const volatile uint8_t *first = left;
    const volatile uint8_t *second = right;

    uint8_t difference = 0;

    for (uint64_t index = 0;
         index < size;
         ++index) {

        difference |=
            first[index] ^ second[index];
    }

    return difference == 0;
}

bool shoebill_memory_is_zero(
    const void *address,
    uint64_t size
)
{
    if (size == 0) {
        return true;
    }

    if (address == NULL ||
        !memory_fits_size(size)) {

        return false;
    }

    const uint8_t *bytes = address;

    for (uint64_t index = 0;
         index < size;
         ++index) {

        if (bytes[index] != 0) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Checked memory operations
 * ============================================================ */

static bool memory_valid_range(
    uint64_t capacity,
    uint64_t offset,
    uint64_t length
)
{
    return offset <= capacity &&
           length <= capacity - offset;
}

int32_t shoebill_memory_copy_checked(
    void *destination,
    uint64_t destination_capacity,
    uint64_t destination_offset,
    const void *source,
    uint64_t source_capacity,
    uint64_t source_offset,
    uint64_t length
)
{
    if (!memory_valid_range(
            destination_capacity,
            destination_offset,
            length
        ) ||
        !memory_valid_range(
            source_capacity,
            source_offset,
            length
        ) ||
        !memory_fits_size(destination_capacity) ||
        !memory_fits_size(source_capacity)) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    if (length == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (destination == NULL || source == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    return shoebill_memory_copy(
        (uint8_t *)destination +
            destination_offset,

        (const uint8_t *)source +
            source_offset,

        length
    );
}

int32_t shoebill_memory_fill_checked(
    void *destination,
    uint64_t capacity,
    uint64_t offset,
    uint64_t length,
    uint8_t value
)
{
    if (!memory_valid_range(
            capacity,
            offset,
            length
        ) ||
        !memory_fits_size(capacity)) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    if (length == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (destination == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    return shoebill_memory_fill(
        (uint8_t *)destination + offset,
        value,
        length
    );
}

/* ============================================================
 * Memory duplication
 * ============================================================ */

void *shoebill_memory_duplicate(
    const void *source,
    uint64_t size
)
{
    if (source == NULL && size != 0) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    void *destination =
        shoebill_memory_alloc(size);

    if (destination != NULL && size != 0) {
        memcpy(
            destination,
            source,
            (size_t)size
        );
    }

    return destination;
}

char *shoebill_memory_strdup(
    const char *source
)
{
    if (source == NULL) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    size_t length = strlen(source);

    if (length == SIZE_MAX) {
        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    return shoebill_memory_duplicate(
        source,
        (uint64_t)length + 1
    );
}

char *shoebill_memory_strndup(
    const char *source,
    uint64_t maximum
)
{
    if (source == NULL ||
        !memory_fits_size(maximum)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    uint64_t length = 0;

    while (length < maximum &&
           source[length] != '\0') {

        ++length;
    }

    uint64_t allocation_size;

    if (!memory_add(
            length,
            1,
            &allocation_size
        )) {

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    char *result =
        shoebill_memory_alloc(
            allocation_size
        );

    if (result != NULL) {
        memcpy(
            result,
            source,
            (size_t)length
        );

        result[length] = '\0';
    }

    return result;
}

/* ============================================================
 * Memory search
 * ============================================================ */

int64_t shoebill_memory_find_byte(
    const void *address,
    uint64_t size,
    uint8_t value
)
{
    if (size == 0) {
        return -1;
    }

    if (address == NULL ||
        size > INT64_MAX ||
        !memory_fits_size(size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return -1;
    }

    const uint8_t *result = memchr(
        address,
        value,
        (size_t)size
    );

    memory_set_status(SHOEBILL_MEMORY_OK);

    return result != NULL
        ? (int64_t)(
            result - (const uint8_t *)address
          )
        : -1;
}

int64_t shoebill_memory_find(
    const void *address,
    uint64_t size,
    const void *pattern,
    uint64_t pattern_size
)
{
    if (pattern_size == 0) {
        return 0;
    }

    if (address == NULL ||
        pattern == NULL ||
        size > INT64_MAX ||
        !memory_fits_size(size) ||
        !memory_fits_size(pattern_size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return -1;
    }

    if (pattern_size > size) {
        return -1;
    }

    const uint8_t *bytes = address;

    uint64_t limit = size - pattern_size;

    for (uint64_t index = 0;
         index <= limit;
         ++index) {

        if (memcmp(
                bytes + index,
                pattern,
                (size_t)pattern_size
            ) == 0) {

            memory_set_status(
                SHOEBILL_MEMORY_OK
            );

            return (int64_t)index;
        }
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return -1;
}

/* ============================================================
 * Memory transformations
 * ============================================================ */

int32_t shoebill_memory_reverse(
    void *address,
    uint64_t size
)
{
    if (size == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (address == NULL ||
        !memory_fits_size(size)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    uint8_t *bytes = address;

    for (uint64_t index = 0;
         index < size / 2;
         ++index) {

        uint8_t temporary = bytes[index];

        bytes[index] =
            bytes[size - index - 1];

        bytes[size - index - 1] =
            temporary;
    }

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

uint64_t shoebill_memory_hash(
    const void *address,
    uint64_t size
)
{
    if ((address == NULL && size != 0) ||
        !memory_fits_size(size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return 0;
    }

    const uint8_t *bytes = address;

    uint64_t hash =
        UINT64_C(14695981039346656037);

    for (uint64_t index = 0;
         index < size;
         ++index) {

        hash ^= bytes[index];

        hash *= UINT64_C(1099511628211);
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return hash;
}

/* ============================================================
 * Statistics interface
 * ============================================================ */

int32_t shoebill_memory_statistics(
    ShoebillMemoryStatistics *output
)
{
    if (output == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memory_acquire_lock();

    *output = memory_statistics;

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_category_statistics(
    uint32_t category,
    ShoebillMemoryCategoryStatistics *output
)
{
    if (!memory_valid_category(category) ||
        output == NULL) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memory_acquire_lock();

    *output = memory_categories[category];

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

uint64_t shoebill_memory_current_bytes(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.current_bytes;

    memory_release_lock();

    return result;
}

uint64_t shoebill_memory_peak_bytes(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.peak_bytes;

    memory_release_lock();

    return result;
}

uint64_t shoebill_memory_active_allocations(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.active_allocations;

    memory_release_lock();

    return result;
}

uint64_t shoebill_memory_failed_allocations(void)
{
    memory_acquire_lock();

    uint64_t result =
        memory_statistics.failed_allocations;

    memory_release_lock();

    return result;
}

void shoebill_memory_reset_peak(void)
{
    memory_acquire_lock();

    memory_statistics.peak_bytes =
        memory_statistics.current_bytes;

    for (uint32_t category = 0;
         category < SHOEBILL_MEMORY_MAX_CATEGORIES;
         ++category) {

        memory_categories[category].peak_bytes =
            memory_categories[category].current_bytes;
    }

    memory_release_lock();
}

/* ============================================================
 * Leak detection
 * ============================================================ */

uint64_t shoebill_memory_leak_count(void)
{
    return shoebill_memory_active_allocations();
}

uint64_t shoebill_memory_leak_bytes(void)
{
    return shoebill_memory_current_bytes();
}

int32_t shoebill_memory_leak_information(
    uint64_t index,
    ShoebillMemoryAllocationInformation *output
)
{
    if (output == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memory_acquire_lock();

    ShoebillAllocationHeader *header =
        memory_first;

    while (header != NULL && index != 0) {
        header = header->next;
        --index;
    }

    if (header == NULL) {
        memory_release_lock();

        return memory_set_status(
            SHOEBILL_MEMORY_NOT_FOUND
        );
    }

    output->identifier = header->identifier;
    output->size = header->size;
    output->alignment = header->alignment;
    output->category = header->category;

    memcpy(
        output->tag,
        header->tag,
        sizeof(output->tag)
    );

    memory_release_lock();

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

void shoebill_memory_dump_leaks(void)
{
    memory_acquire_lock();

    fprintf(
        stderr,
        "[Shoebill Memory] Active allocations: %llu\n",
        (unsigned long long)
            memory_statistics.active_allocations
    );

    ShoebillAllocationHeader *header =
        memory_first;

    while (header != NULL) {
        fprintf(
            stderr,
            "  id=%llu size=%llu category=%s tag=%s\n",
            (unsigned long long)header->identifier,
            (unsigned long long)header->size,
            shoebill_memory_category_name(
                header->category
            ),
            header->tag
        );

        header = header->next;
    }

    memory_release_lock();
}

bool shoebill_memory_validate_registry(void)
{
    memory_acquire_lock();

    uint64_t count = 0;
    uint64_t bytes = 0;

    ShoebillAllocationHeader *previous = NULL;
    ShoebillAllocationHeader *header =
        memory_first;

    bool valid = true;

    while (header != NULL) {
        if (count >=
                memory_statistics.active_allocations ||
            header->magic != SHOEBILL_MEMORY_MAGIC ||
            header->previous != previous ||
            !memory_valid_category(header->category) ||
            !shoebill_memory_is_aligned(
                header->address,
                header->alignment
            ) ||
            !memory_add(
                bytes,
                header->size,
                &bytes
            )) {

            valid = false;
            break;
        }

        ++count;

        previous = header;
        header = header->next;
    }

    valid = valid &&
        count == memory_statistics.active_allocations &&
        bytes == memory_statistics.current_bytes;

    memory_release_lock();

    return valid;
}

/* ============================================================
 * Arena allocator
 * ============================================================ */

static ShoebillArenaBlock *memory_arena_new_block(
    uint64_t capacity,
    uint32_t category
)
{
    ShoebillArenaBlock *block =
        shoebill_memory_alloc_category(
            sizeof(ShoebillArenaBlock),
            category
        );

    if (block == NULL) {
        return NULL;
    }

    memset(block, 0, sizeof(*block));

    block->data =
        shoebill_memory_alloc_category(
            capacity,
            category
        );

    if (block->data == NULL) {
        int32_t status = memory_last_status;

        shoebill_memory_free(block);

        memory_set_status(status);

        return NULL;
    }

    block->capacity = capacity;

    return block;
}

ShoebillMemoryArena *shoebill_arena_create(
    uint64_t block_size,
    uint32_t category
)
{
    if (!memory_valid_category(category)) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (block_size == 0) {
        block_size =
            SHOEBILL_MEMORY_DEFAULT_ARENA_SIZE;
    }

    ShoebillMemoryArena *arena =
        shoebill_memory_alloc_category(
            sizeof(ShoebillMemoryArena),
            category
        );

    if (arena == NULL) {
        return NULL;
    }

    memset(arena, 0, sizeof(*arena));

    arena->block_size = block_size;
    arena->category = category;

    arena->first =
        memory_arena_new_block(
            block_size,
            category
        );

    if (arena->first == NULL) {
        int32_t status = memory_last_status;

        shoebill_memory_free(arena);

        memory_set_status(status);

        return NULL;
    }

    arena->current = arena->first;

    arena->total_capacity = block_size;
    arena->block_count = 1;

    return arena;
}

static bool memory_arena_position(
    ShoebillArenaBlock *block,
    uint64_t alignment,
    uint64_t size,
    uint64_t *offset
)
{
    uintptr_t position =
        (uintptr_t)(block->data + block->used);

    uint64_t padding =
        (uint64_t)(
            (-(uintptr_t)position) &
            (uintptr_t)(alignment - 1)
        );

    uint64_t start;

    if (!memory_add(
            block->used,
            padding,
            &start
        ) ||
        start > block->capacity ||
        size > block->capacity - start) {

        return false;
    }

    *offset = start;

    return true;
}

void *shoebill_arena_alloc_aligned(
    ShoebillMemoryArena *arena,
    uint64_t size,
    uint64_t alignment
)
{
    if (arena == NULL ||
        !memory_valid_alignment(alignment) ||
        !memory_fits_size(size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (size == 0) {
        size = 1;
    }

    ShoebillArenaBlock *block =
        arena->current;

    uint64_t offset;

    if (!memory_arena_position(
            block,
            alignment,
            size,
            &offset
        )) {

        uint64_t capacity;

        if (!memory_add(
                size,
                alignment - 1,
                &capacity
            )) {

            memory_set_status(
                SHOEBILL_MEMORY_OVERFLOW
            );

            return NULL;
        }

        if (capacity < arena->block_size) {
            capacity = arena->block_size;
        }

        if (capacity >
            UINT64_MAX - arena->total_capacity) {

            memory_set_status(
                SHOEBILL_MEMORY_OVERFLOW
            );

            return NULL;
        }

        ShoebillArenaBlock *replacement =
            memory_arena_new_block(
                capacity,
                arena->category
            );

        if (replacement == NULL) {
            return NULL;
        }

        if (!memory_arena_position(
                replacement,
                alignment,
                size,
                &offset
            )) {

            shoebill_memory_free(
                replacement->data
            );

            shoebill_memory_free(replacement);

            memory_set_status(
                SHOEBILL_MEMORY_ERROR
            );

            return NULL;
        }

        block->next = replacement;

        arena->current = replacement;

        arena->total_capacity += capacity;

        ++arena->block_count;

        block = replacement;
    }

    uint64_t previous_used = block->used;

    block->used = offset + size;

    arena->total_used +=
        block->used - previous_used;

    ++arena->allocation_count;

    void *result = block->data + offset;

    if (arena->zero_initialize) {
        memset(result, 0, (size_t)size);
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return result;
}

void *shoebill_arena_alloc(
    ShoebillMemoryArena *arena,
    uint64_t size
)
{
    return shoebill_arena_alloc_aligned(
        arena,
        size,
        SHOEBILL_MEMORY_DEFAULT_ALIGNMENT
    );
}

void *shoebill_arena_calloc(
    ShoebillMemoryArena *arena,
    uint64_t count,
    uint64_t element_size
)
{
    uint64_t size;

    if (!memory_multiply(
            count,
            element_size,
            &size
        )) {

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    void *result =
        shoebill_arena_alloc(arena, size);

    if (result != NULL) {
        memset(
            result,
            0,
            (size_t)(size == 0 ? 1 : size)
        );
    }

    return result;
}

void *shoebill_arena_duplicate(
    ShoebillMemoryArena *arena,
    const void *source,
    uint64_t size
)
{
    if (source == NULL && size != 0) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    void *result =
        shoebill_arena_alloc(arena, size);

    if (result != NULL && size != 0) {
        memcpy(result, source, (size_t)size);
    }

    return result;
}

char *shoebill_arena_strdup(
    ShoebillMemoryArena *arena,
    const char *source
)
{
    if (source == NULL) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    size_t length = strlen(source);

    if (length == SIZE_MAX) {
        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    return shoebill_arena_duplicate(
        arena,
        source,
        (uint64_t)length + 1
    );
}

void shoebill_arena_set_zero_initialize(
    ShoebillMemoryArena *arena,
    bool enabled
)
{
    if (arena != NULL) {
        arena->zero_initialize = enabled;
    }
}

uint64_t shoebill_arena_used(
    const ShoebillMemoryArena *arena
)
{
    return arena != NULL
        ? arena->total_used
        : 0;
}

uint64_t shoebill_arena_capacity(
    const ShoebillMemoryArena *arena
)
{
    return arena != NULL
        ? arena->total_capacity
        : 0;
}

uint64_t shoebill_arena_remaining(
    const ShoebillMemoryArena *arena
)
{
    return arena != NULL
        ? arena->total_capacity -
          arena->total_used
        : 0;
}

uint64_t shoebill_arena_block_count(
    const ShoebillMemoryArena *arena
)
{
    return arena != NULL
        ? arena->block_count
        : 0;
}

uint64_t shoebill_arena_allocation_count(
    const ShoebillMemoryArena *arena
)
{
    return arena != NULL
        ? arena->allocation_count
        : 0;
}

bool shoebill_arena_contains(
    const ShoebillMemoryArena *arena,
    const void *address
)
{
    if (arena == NULL || address == NULL) {
        return false;
    }

    uintptr_t position = (uintptr_t)address;

    const ShoebillArenaBlock *block =
        arena->first;

    while (block != NULL) {
        uintptr_t start =
            (uintptr_t)block->data;

        if (position >= start &&
            position - start < block->used) {

            return true;
        }

        block = block->next;
    }

    return false;
}

int32_t shoebill_arena_reset(
    ShoebillMemoryArena *arena
)
{
    if (arena == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    ShoebillArenaBlock *block =
        arena->first->next;

    while (block != NULL) {
        ShoebillArenaBlock *next =
            block->next;

        shoebill_memory_free(block->data);
        shoebill_memory_free(block);

        block = next;
    }

    arena->first->next = NULL;
    arena->first->used = 0;

    arena->current = arena->first;

    arena->total_used = 0;

    arena->total_capacity =
        arena->first->capacity;

    arena->allocation_count = 0;
    arena->block_count = 1;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_arena_reset_secure(
    ShoebillMemoryArena *arena
)
{
    if (arena == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    ShoebillArenaBlock *block =
        arena->first;

    while (block != NULL) {
        shoebill_memory_secure_zero(
            block->data,
            block->capacity
        );

        block = block->next;
    }

    return shoebill_arena_reset(arena);
}

void shoebill_arena_destroy(
    ShoebillMemoryArena *arena
)
{
    if (arena == NULL) {
        return;
    }

    ShoebillArenaBlock *block =
        arena->first;

    while (block != NULL) {
        ShoebillArenaBlock *next =
            block->next;

        shoebill_memory_free(block->data);
        shoebill_memory_free(block);

        block = next;
    }

    shoebill_memory_free(arena);
}

/* ============================================================
 * Fixed-size object pool
 * ============================================================ */

ShoebillMemoryPool *shoebill_pool_create(
    uint64_t object_size,
    uint64_t capacity,
    uint64_t alignment,
    uint32_t category
)
{
    if (object_size == 0 ||
        capacity == 0 ||
        !memory_valid_alignment(alignment) ||
        !memory_valid_category(category)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    uint64_t stride;
    uint64_t storage_size;
    uint64_t indices_size;

    if (!memory_align_size(
            object_size,
            alignment,
            &stride
        ) ||
        !memory_multiply(
            stride,
            capacity,
            &storage_size
        ) ||
        !memory_multiply(
            capacity,
            sizeof(uint64_t),
            &indices_size
        ) ||
        !memory_fits_size(storage_size) ||
        !memory_fits_size(indices_size)) {

        memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );

        return NULL;
    }

    ShoebillMemoryPool *pool =
        shoebill_memory_alloc_category(
            sizeof(ShoebillMemoryPool),
            category
        );

    if (pool == NULL) {
        return NULL;
    }

    memset(pool, 0, sizeof(*pool));

    pool->storage =
        shoebill_memory_allocate_tagged(
            storage_size,
            alignment,
            category,
            "pool-storage"
        );

    pool->occupied =
        shoebill_memory_alloc_category(
            capacity,
            category
        );

    pool->free_indices =
        shoebill_memory_alloc_category(
            indices_size,
            category
        );

    if (pool->storage == NULL ||
        pool->occupied == NULL ||
        pool->free_indices == NULL) {

        shoebill_memory_free(pool->storage);
        shoebill_memory_free(pool->occupied);
        shoebill_memory_free(pool->free_indices);
        shoebill_memory_free(pool);

        memory_set_status(
            SHOEBILL_MEMORY_NO_MEMORY
        );

        return NULL;
    }

    memset(
        pool->occupied,
        0,
        (size_t)capacity
    );

    pool->object_size = object_size;
    pool->stride = stride;
    pool->alignment = alignment;

    pool->capacity = capacity;
    pool->free_count = capacity;
    pool->category = category;

    for (uint64_t index = 0;
         index < capacity;
         ++index) {

        pool->free_indices[index] =
            capacity - index - 1;
    }

    return pool;
}

void *shoebill_pool_acquire(
    ShoebillMemoryPool *pool
)
{
    if (pool == NULL) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (pool->free_count == 0) {
        memory_set_status(
            SHOEBILL_MEMORY_LIMIT
        );

        return NULL;
    }

    uint64_t index =
        pool->free_indices[
            --pool->free_count
        ];

    pool->occupied[index] = 1;

    ++pool->active_count;

    if (pool->active_count > pool->peak_count) {
        pool->peak_count =
            pool->active_count;
    }

    void *result =
        pool->storage + index * pool->stride;

    if (pool->zero_initialize) {
        memset(
            result,
            0,
            (size_t)pool->object_size
        );
    }

    memory_set_status(SHOEBILL_MEMORY_OK);

    return result;
}

static bool memory_pool_index(
    const ShoebillMemoryPool *pool,
    const void *address,
    uint64_t *index
)
{
    if (pool == NULL ||
        address == NULL ||
        index == NULL) {

        return false;
    }

    uintptr_t start =
        (uintptr_t)pool->storage;

    uintptr_t position =
        (uintptr_t)address;

    if (position < start) {
        return false;
    }

    uint64_t offset =
        (uint64_t)(position - start);

    if (offset % pool->stride != 0) {
        return false;
    }

    uint64_t result =
        offset / pool->stride;

    if (result >= pool->capacity) {
        return false;
    }

    *index = result;

    return true;
}

bool shoebill_pool_contains(
    const ShoebillMemoryPool *pool,
    const void *address
)
{
    uint64_t index;

    return memory_pool_index(
        pool,
        address,
        &index
    );
}

bool shoebill_pool_is_active(
    const ShoebillMemoryPool *pool,
    const void *address
)
{
    uint64_t index;

    return memory_pool_index(
               pool,
               address,
               &index
           ) &&
           pool->occupied[index] != 0;
}

int32_t shoebill_pool_release(
    ShoebillMemoryPool *pool,
    void *address
)
{
    uint64_t index;

    if (!memory_pool_index(
            pool,
            address,
            &index
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    if (pool->occupied[index] == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_NOT_FOUND
        );
    }

    pool->occupied[index] = 0;

    pool->free_indices[
        pool->free_count++
    ] = index;

    --pool->active_count;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_pool_release_secure(
    ShoebillMemoryPool *pool,
    void *address
)
{
    if (!shoebill_pool_is_active(
            pool,
            address
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    shoebill_memory_secure_zero(
        address,
        pool->stride
    );

    return shoebill_pool_release(
        pool,
        address
    );
}

void shoebill_pool_set_zero_initialize(
    ShoebillMemoryPool *pool,
    bool enabled
)
{
    if (pool != NULL) {
        pool->zero_initialize = enabled;
    }
}

uint64_t shoebill_pool_capacity(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL
        ? pool->capacity
        : 0;
}

uint64_t shoebill_pool_available(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL
        ? pool->free_count
        : 0;
}

uint64_t shoebill_pool_active_count(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL
        ? pool->active_count
        : 0;
}

uint64_t shoebill_pool_peak_count(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL
        ? pool->peak_count
        : 0;
}

uint64_t shoebill_pool_object_size(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL
        ? pool->object_size
        : 0;
}

bool shoebill_pool_is_full(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL &&
           pool->free_count == 0;
}

bool shoebill_pool_is_empty(
    const ShoebillMemoryPool *pool
)
{
    return pool != NULL &&
           pool->active_count == 0;
}

int32_t shoebill_pool_reset(
    ShoebillMemoryPool *pool
)
{
    if (pool == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memset(
        pool->occupied,
        0,
        (size_t)pool->capacity
    );

    for (uint64_t index = 0;
         index < pool->capacity;
         ++index) {

        pool->free_indices[index] =
            pool->capacity - index - 1;
    }

    pool->active_count = 0;
    pool->free_count = pool->capacity;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_pool_destroy(
    ShoebillMemoryPool *pool
)
{
    if (pool == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    if (pool->active_count != 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_BUSY
        );
    }

    shoebill_memory_free(pool->storage);
    shoebill_memory_free(pool->occupied);
    shoebill_memory_free(pool->free_indices);
    shoebill_memory_free(pool);

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

/* ============================================================
 * Dynamic byte buffer
 * ============================================================ */

ShoebillMemoryBuffer *shoebill_memory_buffer_create(
    uint64_t capacity,
    uint32_t category
)
{
    if (!memory_valid_category(category)) {
        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (capacity == 0) {
        capacity =
            SHOEBILL_MEMORY_DEFAULT_BUFFER_SIZE;
    }

    ShoebillMemoryBuffer *buffer =
        shoebill_memory_alloc_category(
            sizeof(ShoebillMemoryBuffer),
            category
        );

    if (buffer == NULL) {
        return NULL;
    }

    memset(buffer, 0, sizeof(*buffer));

    buffer->data =
        shoebill_memory_alloc_category(
            capacity,
            category
        );

    if (buffer->data == NULL) {
        int32_t status = memory_last_status;

        shoebill_memory_free(buffer);

        memory_set_status(status);

        return NULL;
    }

    buffer->capacity = capacity;
    buffer->category = category;

    return buffer;
}

int32_t shoebill_memory_buffer_reserve(
    ShoebillMemoryBuffer *buffer,
    uint64_t capacity
)
{
    if (buffer == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    if (capacity <= buffer->capacity) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    uint64_t target = buffer->capacity;

    while (target < capacity) {
        if (target > UINT64_MAX / 2) {
            target = capacity;
            break;
        }

        target *= 2;
    }

    uint8_t *replacement =
        shoebill_memory_realloc(
            buffer->data,
            target
        );

    if (replacement == NULL) {
        return memory_last_status;
    }

    buffer->data = replacement;
    buffer->capacity = target;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_buffer_resize(
    ShoebillMemoryBuffer *buffer,
    uint64_t length
)
{
    if (buffer == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    int32_t status =
        shoebill_memory_buffer_reserve(
            buffer,
            length
        );

    if (status != SHOEBILL_MEMORY_OK) {
        return status;
    }

    if (length > buffer->length) {
        memset(
            buffer->data + buffer->length,
            0,
            (size_t)(length - buffer->length)
        );
    }

    buffer->length = length;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

static bool memory_buffer_internal_source(
    const ShoebillMemoryBuffer *buffer,
    const void *source,
    uint64_t *offset
)
{
    uintptr_t start =
        (uintptr_t)buffer->data;

    uintptr_t position =
        (uintptr_t)source;

    if (position < start ||
        position - start >= buffer->capacity) {

        return false;
    }

    *offset = (uint64_t)(position - start);

    return true;
}

int32_t shoebill_memory_buffer_append(
    ShoebillMemoryBuffer *buffer,
    const void *source,
    uint64_t length
)
{
    if (buffer == NULL ||
        (source == NULL && length != 0)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    if (length == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    uint64_t target;

    if (!memory_add(
            buffer->length,
            length,
            &target
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );
    }

    uint64_t offset = 0;

    bool internal =
        memory_buffer_internal_source(
            buffer,
            source,
            &offset
        );

    if (internal &&
        !memory_valid_range(
            buffer->length,
            offset,
            length
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    int32_t status =
        shoebill_memory_buffer_reserve(
            buffer,
            target
        );

    if (status != SHOEBILL_MEMORY_OK) {
        return status;
    }

    if (internal) {
        source = buffer->data + offset;
    }

    memmove(
        buffer->data + buffer->length,
        source,
        (size_t)length
    );

    buffer->length = target;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_buffer_append_byte(
    ShoebillMemoryBuffer *buffer,
    uint8_t value
)
{
    return shoebill_memory_buffer_append(
        buffer,
        &value,
        1
    );
}

int32_t shoebill_memory_buffer_append_string(
    ShoebillMemoryBuffer *buffer,
    const char *value
)
{
    if (value == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    return shoebill_memory_buffer_append(
        buffer,
        value,
        strlen(value)
    );
}

int32_t shoebill_memory_buffer_insert(
    ShoebillMemoryBuffer *buffer,
    uint64_t position,
    const void *source,
    uint64_t length
)
{
    if (buffer == NULL ||
        position > buffer->length ||
        (source == NULL && length != 0)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    if (length == 0) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    uint64_t target;

    if (!memory_add(
            buffer->length,
            length,
            &target
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OVERFLOW
        );
    }

    void *temporary = NULL;

    uint64_t offset = 0;

    if (memory_buffer_internal_source(
            buffer,
            source,
            &offset
        )) {

        if (!memory_valid_range(
                buffer->length,
                offset,
                length
            )) {

            return memory_set_status(
                SHOEBILL_MEMORY_OUT_OF_BOUNDS
            );
        }

        temporary =
            shoebill_memory_duplicate(
                source,
                length
            );

        if (temporary == NULL) {
            return memory_last_status;
        }

        source = temporary;
    }

    int32_t status =
        shoebill_memory_buffer_reserve(
            buffer,
            target
        );

    if (status != SHOEBILL_MEMORY_OK) {
        shoebill_memory_free(temporary);

        return memory_set_status(status);
    }

    memmove(
        buffer->data + position + length,
        buffer->data + position,
        (size_t)(buffer->length - position)
    );

    memcpy(
        buffer->data + position,
        source,
        (size_t)length
    );

    buffer->length = target;

    shoebill_memory_free(temporary);

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_buffer_remove(
    ShoebillMemoryBuffer *buffer,
    uint64_t position,
    uint64_t length
)
{
    if (buffer == NULL ||
        !memory_valid_range(
            buffer->length,
            position,
            length
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    memmove(
        buffer->data + position,
        buffer->data + position + length,
        (size_t)(
            buffer->length - position - length
        )
    );

    buffer->length -= length;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

int32_t shoebill_memory_buffer_read(
    const ShoebillMemoryBuffer *buffer,
    uint64_t position,
    void *destination,
    uint64_t length
)
{
    if (buffer == NULL ||
        !memory_valid_range(
            buffer->length,
            position,
            length
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    return shoebill_memory_copy(
        destination,
        buffer->data + position,
        length
    );
}

int32_t shoebill_memory_buffer_write(
    ShoebillMemoryBuffer *buffer,
    uint64_t position,
    const void *source,
    uint64_t length
)
{
    if (buffer == NULL ||
        !memory_valid_range(
            buffer->length,
            position,
            length
        )) {

        return memory_set_status(
            SHOEBILL_MEMORY_OUT_OF_BOUNDS
        );
    }

    return shoebill_memory_copy(
        buffer->data + position,
        source,
        length
    );
}

int32_t shoebill_memory_buffer_shrink_to_fit(
    ShoebillMemoryBuffer *buffer
)
{
    if (buffer == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    uint64_t target =
        buffer->length == 0
            ? 1
            : buffer->length;

    if (target == buffer->capacity) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

    uint8_t *replacement =
        shoebill_memory_realloc(
            buffer->data,
            target
        );

    if (replacement == NULL) {
        return memory_last_status;
    }

    buffer->data = replacement;
    buffer->capacity = target;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

const char *shoebill_memory_buffer_cstring(
    ShoebillMemoryBuffer *buffer
)
{
    if (buffer == NULL ||
        buffer->length == UINT64_MAX) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    if (shoebill_memory_buffer_reserve(
            buffer,
            buffer->length + 1
        ) != SHOEBILL_MEMORY_OK) {

        return NULL;
    }

    buffer->data[buffer->length] = 0;

    return (const char *)buffer->data;
}

uint8_t *shoebill_memory_buffer_data(
    ShoebillMemoryBuffer *buffer
)
{
    return buffer != NULL
        ? buffer->data
        : NULL;
}

uint64_t shoebill_memory_buffer_length(
    const ShoebillMemoryBuffer *buffer
)
{
    return buffer != NULL
        ? buffer->length
        : 0;
}

uint64_t shoebill_memory_buffer_capacity(
    const ShoebillMemoryBuffer *buffer
)
{
    return buffer != NULL
        ? buffer->capacity
        : 0;
}

uint64_t shoebill_memory_buffer_available(
    const ShoebillMemoryBuffer *buffer
)
{
    return buffer != NULL
        ? buffer->capacity - buffer->length
        : 0;
}

bool shoebill_memory_buffer_is_empty(
    const ShoebillMemoryBuffer *buffer
)
{
    return buffer != NULL &&
           buffer->length == 0;
}

void shoebill_memory_buffer_clear(
    ShoebillMemoryBuffer *buffer
)
{
    if (buffer != NULL) {
        buffer->length = 0;
    }
}

void shoebill_memory_buffer_clear_secure(
    ShoebillMemoryBuffer *buffer
)
{
    if (buffer != NULL) {
        shoebill_memory_secure_zero(
            buffer->data,
            buffer->capacity
        );

        buffer->length = 0;
    }
}

void shoebill_memory_buffer_destroy(
    ShoebillMemoryBuffer *buffer
)
{
    if (buffer != NULL) {
        shoebill_memory_free(buffer->data);
        shoebill_memory_free(buffer);
    }
}

/* ============================================================
 * System page size
 * ============================================================ */

uint64_t shoebill_memory_page_size(void)
{
#if defined(_WIN32)

    SYSTEM_INFO information;

    GetSystemInfo(&information);

    return information.dwPageSize;

#else

    long size = sysconf(_SC_PAGESIZE);

    return size > 0
        ? (uint64_t)size
        : 0;

#endif
}

/* ============================================================
 * Virtual memory
 * ============================================================ */

static bool memory_valid_protection(
    int32_t protection
)
{
    return protection >=
               SHOEBILL_MEMORY_PROTECT_NONE &&
           protection <=
               SHOEBILL_MEMORY_PROTECT_READ_WRITE;
}

#if defined(_WIN32)

static DWORD memory_native_protection(
    int32_t protection
)
{
    switch (protection) {
        case SHOEBILL_MEMORY_PROTECT_NONE:
            return PAGE_NOACCESS;

        case SHOEBILL_MEMORY_PROTECT_READ:
            return PAGE_READONLY;

        case SHOEBILL_MEMORY_PROTECT_WRITE:
        case SHOEBILL_MEMORY_PROTECT_READ_WRITE:
            return PAGE_READWRITE;

        default:
            return PAGE_NOACCESS;
    }
}

#else

static int memory_native_protection(
    int32_t protection
)
{
    int result = PROT_NONE;

    if (protection & SHOEBILL_MEMORY_PROTECT_READ) {
        result |= PROT_READ;
    }

    if (protection & SHOEBILL_MEMORY_PROTECT_WRITE) {
        result |= PROT_WRITE;
    }

    return result;
}

#endif

ShoebillVirtualMemory *shoebill_virtual_memory_create(
    uint64_t size,
    int32_t protection
)
{
    uint64_t page_size =
        shoebill_memory_page_size();

    uint64_t aligned_size;

    if (size == 0 ||
        !memory_valid_protection(protection) ||
        !memory_align_size(
            size,
            page_size,
            &aligned_size
        ) ||
        !memory_fits_size(aligned_size)) {

        memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );

        return NULL;
    }

    ShoebillVirtualMemory *region =
        shoebill_memory_alloc(
            sizeof(ShoebillVirtualMemory)
        );

    if (region == NULL) {
        return NULL;
    }

#if defined(_WIN32)

    void *address = VirtualAlloc(
        NULL,
        (SIZE_T)aligned_size,
        MEM_RESERVE | MEM_COMMIT,
        memory_native_protection(protection)
    );

    bool failed = address == NULL;

#else

    void *address = mmap(
        NULL,
        (size_t)aligned_size,
        memory_native_protection(protection),
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0
    );

    bool failed = address == MAP_FAILED;

#endif

    if (failed) {
        shoebill_memory_free(region);

        memory_set_status(
            SHOEBILL_MEMORY_NO_MEMORY
        );

        return NULL;
    }

    region->address = address;
    region->size = aligned_size;
    region->protection = protection;

    memory_set_status(SHOEBILL_MEMORY_OK);

    return region;
}

int32_t shoebill_virtual_memory_protect(
    ShoebillVirtualMemory *region,
    int32_t protection
)
{
    if (region == NULL ||
        !memory_valid_protection(protection)) {

        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

#if defined(_WIN32)

    DWORD previous;

    bool success = VirtualProtect(
        region->address,
        (SIZE_T)region->size,
        memory_native_protection(protection),
        &previous
    ) != 0;

#else

    bool success = mprotect(
        region->address,
        (size_t)region->size,
        memory_native_protection(protection)
    ) == 0;

#endif

    if (!success) {
        return memory_set_status(
            SHOEBILL_MEMORY_ERROR
        );
    }

    region->protection = protection;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

void *shoebill_virtual_memory_address(
    const ShoebillVirtualMemory *region
)
{
    return region != NULL
        ? region->address
        : NULL;
}

uint64_t shoebill_virtual_memory_size(
    const ShoebillVirtualMemory *region
)
{
    return region != NULL
        ? region->size
        : 0;
}

int32_t shoebill_virtual_memory_protection(
    const ShoebillVirtualMemory *region
)
{
    return region != NULL
        ? region->protection
        : SHOEBILL_MEMORY_INVALID;
}

int32_t shoebill_virtual_memory_destroy(
    ShoebillVirtualMemory *region
)
{
    if (region == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_OK
        );
    }

#if defined(_WIN32)

    bool success = VirtualFree(
        region->address,
        0,
        MEM_RELEASE
    ) != 0;

#else

    bool success = munmap(
        region->address,
        (size_t)region->size
    ) == 0;

#endif

    if (!success) {
        return memory_set_status(
            SHOEBILL_MEMORY_ERROR
        );
    }

    return shoebill_memory_free(region);
}

/* ============================================================
 * Physical memory information
 * ============================================================ */

uint64_t shoebill_memory_physical_total(void)
{
#if defined(_WIN32)

    MEMORYSTATUSEX information;

    memset(&information, 0, sizeof(information));

    information.dwLength =
        sizeof(information);

    if (GlobalMemoryStatusEx(&information)) {
        return information.ullTotalPhys;
    }

    return 0;

#elif defined(__APPLE__)

    uint64_t total = 0;

    size_t length = sizeof(total);

    if (sysctlbyname(
            "hw.memsize",
            &total,
            &length,
            NULL,
            0
        ) == 0) {

        return total;
    }

    return 0;

#elif defined(__FreeBSD__)

    unsigned long total = 0;

    size_t length = sizeof(total);

    if (sysctlbyname(
            "hw.physmem",
            &total,
            &length,
            NULL,
            0
        ) == 0) {

        return (uint64_t)total;
    }

    return 0;

#elif defined(_SC_PHYS_PAGES)

    long pages = sysconf(_SC_PHYS_PAGES);

    uint64_t result;

    if (pages > 0 &&
        memory_multiply(
            (uint64_t)pages,
            shoebill_memory_page_size(),
            &result
        )) {

        return result;
    }

    return 0;

#else

    return 0;

#endif
}

uint64_t shoebill_memory_physical_available(void)
{
#if defined(_WIN32)

    MEMORYSTATUSEX information;

    memset(&information, 0, sizeof(information));

    information.dwLength =
        sizeof(information);

    if (GlobalMemoryStatusEx(&information)) {
        return information.ullAvailPhys;
    }

    return 0;

#elif defined(__linux__)

    FILE *file = fopen(
        "/proc/meminfo",
        "r"
    );

    if (file == NULL) {
        return 0;
    }

    char line[256];

    uint64_t result = 0;

    while (fgets(line, sizeof(line), file)) {
        unsigned long long value;

        if (sscanf(
                line,
                "MemAvailable: %llu kB",
                &value
            ) == 1) {

            memory_multiply(
                (uint64_t)value,
                1024,
                &result
            );

            break;
        }
    }

    fclose(file);

    return result;

#elif defined(__APPLE__)

    mach_port_t host = mach_host_self();

    vm_statistics64_data_t information;

    mach_msg_type_number_t count =
        HOST_VM_INFO64_COUNT;

    kern_return_t status = host_statistics64(
        host,
        HOST_VM_INFO64,
        (host_info64_t)&information,
        &count
    );

    mach_port_deallocate(
        mach_task_self(),
        host
    );

    if (status != KERN_SUCCESS) {
        return 0;
    }

    uint64_t pages =
        (uint64_t)information.free_count +
        (uint64_t)information.inactive_count;

    uint64_t result;

    return memory_multiply(
               pages,
               shoebill_memory_page_size(),
               &result
           )
        ? result
        : 0;

#elif defined(__FreeBSD__)

    unsigned int free_pages = 0;
    unsigned int inactive_pages = 0;

    size_t length = sizeof(free_pages);

    if (sysctlbyname(
            "vm.stats.vm.v_free_count",
            &free_pages,
            &length,
            NULL,
            0
        ) != 0) {

        return 0;
    }

    length = sizeof(inactive_pages);

    sysctlbyname(
        "vm.stats.vm.v_inactive_count",
        &inactive_pages,
        &length,
        NULL,
        0
    );

    uint64_t result;

    return memory_multiply(
               (uint64_t)free_pages +
               (uint64_t)inactive_pages,
               shoebill_memory_page_size(),
               &result
           )
        ? result
        : 0;

#else

    return 0;

#endif
}

/* ============================================================
 * Process memory information
 * ============================================================ */

uint64_t shoebill_memory_process_resident(void)
{
#if defined(_WIN32)

    PROCESS_MEMORY_COUNTERS information;

    memset(&information, 0, sizeof(information));

    if (GetProcessMemoryInfo(
            GetCurrentProcess(),
            &information,
            sizeof(information)
        )) {

        return information.WorkingSetSize;
    }

    return 0;

#elif defined(__APPLE__)

    mach_task_basic_info_data_t information;

    mach_msg_type_number_t count =
        MACH_TASK_BASIC_INFO_COUNT;

    if (task_info(
            mach_task_self(),
            MACH_TASK_BASIC_INFO,
            (task_info_t)&information,
            &count
        ) == KERN_SUCCESS) {

        return information.resident_size;
    }

    return 0;

#elif defined(__linux__)

    FILE *file = fopen(
        "/proc/self/statm",
        "r"
    );

    if (file == NULL) {
        return 0;
    }

    unsigned long long virtual_pages;
    unsigned long long resident_pages;

    int fields = fscanf(
        file,
        "%llu %llu",
        &virtual_pages,
        &resident_pages
    );

    fclose(file);

    uint64_t result;

    return fields == 2 &&
           memory_multiply(
               (uint64_t)resident_pages,
               shoebill_memory_page_size(),
               &result
           )
        ? result
        : 0;

#else

    return 0;

#endif
}

uint64_t shoebill_memory_process_peak(void)
{
#if defined(_WIN32)

    PROCESS_MEMORY_COUNTERS information;

    memset(&information, 0, sizeof(information));

    if (GetProcessMemoryInfo(
            GetCurrentProcess(),
            &information,
            sizeof(information)
        )) {

        return information.PeakWorkingSetSize;
    }

    return 0;

#else

    struct rusage information;

    if (getrusage(
            RUSAGE_SELF,
            &information
        ) != 0 ||
        information.ru_maxrss < 0) {

        return 0;
    }

#if defined(__APPLE__)

    return (uint64_t)information.ru_maxrss;

#else

    uint64_t result;

    return memory_multiply(
               (uint64_t)information.ru_maxrss,
               1024,
               &result
           )
        ? result
        : 0;

#endif

#endif
}

uint64_t shoebill_memory_process_virtual(void)
{
#if defined(__APPLE__)

    mach_task_basic_info_data_t information;

    mach_msg_type_number_t count =
        MACH_TASK_BASIC_INFO_COUNT;

    if (task_info(
            mach_task_self(),
            MACH_TASK_BASIC_INFO,
            (task_info_t)&information,
            &count
        ) == KERN_SUCCESS) {

        return information.virtual_size;
    }

    return 0;

#elif defined(__linux__)

    FILE *file = fopen(
        "/proc/self/statm",
        "r"
    );

    if (file == NULL) {
        return 0;
    }

    unsigned long long pages;

    int fields = fscanf(
        file,
        "%llu",
        &pages
    );

    fclose(file);

    uint64_t result;

    return fields == 1 &&
           memory_multiply(
               (uint64_t)pages,
               shoebill_memory_page_size(),
               &result
           )
        ? result
        : 0;

#else

    return 0;

#endif
}

int32_t shoebill_memory_system_information(
    ShoebillSystemMemoryInformation *output
)
{
    if (output == NULL) {
        return memory_set_status(
            SHOEBILL_MEMORY_INVALID
        );
    }

    memset(output, 0, sizeof(*output));

    output->physical_total =
        shoebill_memory_physical_total();

    output->physical_available =
        shoebill_memory_physical_available();

    output->process_resident =
        shoebill_memory_process_resident();

    output->process_peak_resident =
        shoebill_memory_process_peak();

    output->process_virtual =
        shoebill_memory_process_virtual();

    output->page_size =
        shoebill_memory_page_size();

    output->physical_total_available =
        output->physical_total != 0;

    output->physical_available_available =
        output->physical_available != 0;

    output->process_resident_available =
        output->process_resident != 0;

    output->process_peak_available =
        output->process_peak_resident != 0;

    output->process_virtual_available =
        output->process_virtual != 0;

    return memory_set_status(
        SHOEBILL_MEMORY_OK
    );
}

/* ============================================================
 * Memory usage calculations
 * ============================================================ */

double shoebill_memory_system_usage_percent(void)
{
    uint64_t total =
        shoebill_memory_physical_total();

    uint64_t available =
        shoebill_memory_physical_available();

    if (total == 0 ||
        available == 0 ||
        available > total) {

        return -1.0;
    }

    return
        (double)(total - available) /
        (double)total * 100.0;
}

double shoebill_memory_process_usage_percent(void)
{
    uint64_t total =
        shoebill_memory_physical_total();

    uint64_t resident =
        shoebill_memory_process_resident();

    if (total == 0 || resident == 0) {
        return -1.0;
    }

    return
        (double)resident /
        (double)total * 100.0;
}

double shoebill_memory_limit_usage_percent(void)
{
    memory_acquire_lock();

    uint64_t limit =
        memory_statistics.allocation_limit;

    uint64_t current =
        memory_statistics.current_bytes;

    memory_release_lock();

    if (limit == 0) {
        return -1.0;
    }

    return
        (double)current /
        (double)limit * 100.0;
}

double shoebill_memory_bytes_to_kib(
    uint64_t bytes
)
{
    return (double)bytes / 1024.0;
}

double shoebill_memory_bytes_to_mib(
    uint64_t bytes
)
{
    return (double)bytes / 1048576.0;
}

double shoebill_memory_bytes_to_gib(
    uint64_t bytes
)
{
    return (double)bytes / 1073741824.0;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t shoebill_memory_abi_version(void)
{
    return SHOEBILL_MEMORY_ABI_VERSION;
}

uint32_t shoebill_memory_pointer_bits(void)
{
    return (uint32_t)(
        sizeof(void *) * CHAR_BIT
    );
}

uint64_t shoebill_memory_statistics_size(void)
{
    return sizeof(ShoebillMemoryStatistics);
}

uint64_t shoebill_memory_category_statistics_size(void)
{
    return sizeof(
        ShoebillMemoryCategoryStatistics
    );
}

uint64_t shoebill_memory_system_information_size(void)
{
    return sizeof(
        ShoebillSystemMemoryInformation
    );
}

uint64_t shoebill_memory_allocation_information_size(void)
{
    return sizeof(
        ShoebillMemoryAllocationInformation
    );
}

uint32_t shoebill_memory_category_count(void)
{
    return SHOEBILL_MEMORY_MAX_CATEGORIES;
}

const char *shoebill_memory_backend(void)
{
#if defined(_WIN32)
    return "C17 allocator + Windows VirtualAlloc";
#else
    return "C17 allocator + POSIX mmap";
#endif
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool memory_test_allocate(void)
{
    void *address =
        shoebill_memory_alloc(128);

    bool result =
        address != NULL &&
        shoebill_memory_size(address) == 128 &&
        shoebill_memory_owns(address);

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_zeroed(void)
{
    void *address =
        shoebill_memory_calloc(64, 4);

    bool result =
        address != NULL &&
        shoebill_memory_is_zero(
            address,
            256
        );

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_alignment(void)
{
    void *address =
        shoebill_memory_alloc_aligned(
            256,
            64
        );

    bool result =
        address != NULL &&
        shoebill_memory_is_aligned(
            address,
            64
        );

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_invalid_alignment(void)
{
    void *address =
        shoebill_memory_alloc_aligned(
            64,
            3
        );

    bool result =
        address == NULL &&
        memory_last_status ==
            SHOEBILL_MEMORY_INVALID;

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_overflow(void)
{
    void *address =
        shoebill_memory_calloc(
            UINT64_MAX,
            2
        );

    bool result =
        address == NULL &&
        memory_last_status ==
            SHOEBILL_MEMORY_OVERFLOW;

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_reallocation(void)
{
    uint8_t *address =
        shoebill_memory_alloc(32);

    if (address == NULL) {
        return false;
    }

    memset(address, 42, 32);

    uint8_t *replacement =
        shoebill_memory_realloc(
            address,
            128
        );

    if (replacement == NULL) {
        shoebill_memory_free(address);
        return false;
    }

    bool result = true;

    for (uint64_t index = 0;
         index < 32;
         ++index) {

        if (replacement[index] != 42) {
            result = false;
        }
    }

    shoebill_memory_free(replacement);

    return result;
}

static bool memory_test_reallocation_zeroed(void)
{
    uint8_t *address =
        shoebill_memory_alloc(16);

    if (address == NULL) {
        return false;
    }

    memset(address, 7, 16);

    uint8_t *replacement =
        shoebill_memory_realloc_zeroed(
            address,
            64
        );

    if (replacement == NULL) {
        shoebill_memory_free(address);
        return false;
    }

    bool result =
        replacement[0] == 7 &&
        shoebill_memory_is_zero(
            replacement + 16,
            48
        );

    shoebill_memory_free(replacement);

    return result;
}

static bool memory_test_copy(void)
{
    uint8_t source[] = {1, 2, 3, 4};
    uint8_t destination[4] = {0};

    return shoebill_memory_copy(
               destination,
               source,
               4
           ) == SHOEBILL_MEMORY_OK &&
           memcmp(
               source,
               destination,
               4
           ) == 0;
}

static bool memory_test_overlap(void)
{
    uint8_t data[] = {1, 2, 3, 4, 5};

    return shoebill_memory_move(
               data + 1,
               data,
               4
           ) == SHOEBILL_MEMORY_OK &&
           data[1] == 1 &&
           data[4] == 4;
}

static bool memory_test_checked_copy(void)
{
    uint8_t source[4] = {1, 2, 3, 4};
    uint8_t destination[4] = {0};

    return shoebill_memory_copy_checked(
               destination,
               4,
               3,
               source,
               4,
               0,
               2
           ) == SHOEBILL_MEMORY_OUT_OF_BOUNDS;
}

static bool memory_test_fill(void)
{
    uint8_t data[32];

    if (shoebill_memory_fill(
            data,
            255,
            sizeof(data)
        ) != SHOEBILL_MEMORY_OK) {

        return false;
    }

    for (size_t index = 0;
         index < sizeof(data);
         ++index) {

        if (data[index] != 255) {
            return false;
        }
    }

    return true;
}

static bool memory_test_secure_zero(void)
{
    uint8_t data[64];

    memset(data, 255, sizeof(data));

    shoebill_memory_secure_zero(
        data,
        sizeof(data)
    );

    return shoebill_memory_is_zero(
        data,
        sizeof(data)
    );
}

static bool memory_test_duplicate(void)
{
    char *text =
        shoebill_memory_strdup("Shoebill");

    bool result =
        text != NULL &&
        strcmp(text, "Shoebill") == 0;

    shoebill_memory_free(text);

    return result;
}

static bool memory_test_find(void)
{
    const char text[] = "Shoebill IDE";

    return shoebill_memory_find(
        text,
        strlen(text),
        "IDE",
        3
    ) == 9;
}

static bool memory_test_reverse(void)
{
    uint8_t data[] = {1, 2, 3, 4};

    return shoebill_memory_reverse(
               data,
               4
           ) == SHOEBILL_MEMORY_OK &&
           data[0] == 4 &&
           data[3] == 1;
}

static bool memory_test_hash(void)
{
    return shoebill_memory_hash(
               "hello",
               5
           ) ==
           UINT64_C(0xa430d84680aabd0b);
}

static bool memory_test_foreign_pointer(void)
{
    int value = 42;

    return shoebill_memory_free(&value) ==
           SHOEBILL_MEMORY_NOT_FOUND;
}

static bool memory_test_category(void)
{
    void *address =
        shoebill_memory_alloc_category(
            128,
            SHOEBILL_MEMORY_EDITOR
        );

    if (address == NULL) {
        return false;
    }

    ShoebillMemoryAllocationInformation info;

    bool result =
        shoebill_memory_information(
            address,
            &info
        ) == SHOEBILL_MEMORY_OK &&
        info.category == SHOEBILL_MEMORY_EDITOR;

    shoebill_memory_free(address);

    return result;
}

static bool memory_test_arena(void)
{
    ShoebillMemoryArena *arena =
        shoebill_arena_create(
            128,
            SHOEBILL_MEMORY_SYNTAX
        );

    if (arena == NULL) {
        return false;
    }

    void *first =
        shoebill_arena_alloc(arena, 32);

    void *second =
        shoebill_arena_alloc(arena, 256);

    bool result =
        first != NULL &&
        second != NULL &&
        shoebill_arena_contains(arena, first) &&
        shoebill_arena_contains(arena, second) &&
        shoebill_arena_block_count(arena) >= 2;

    shoebill_arena_destroy(arena);

    return result;
}

static bool memory_test_arena_alignment(void)
{
    ShoebillMemoryArena *arena =
        shoebill_arena_create(
            128,
            SHOEBILL_MEMORY_GENERAL
        );

    if (arena == NULL) {
        return false;
    }

    void *address =
        shoebill_arena_alloc_aligned(
            arena,
            32,
            256
        );

    bool result =
        shoebill_memory_is_aligned(
            address,
            256
        );

    shoebill_arena_destroy(arena);

    return result;
}

static bool memory_test_arena_reset(void)
{
    ShoebillMemoryArena *arena =
        shoebill_arena_create(
            128,
            SHOEBILL_MEMORY_GENERAL
        );

    if (arena == NULL) {
        return false;
    }

    bool result =
        shoebill_arena_alloc(
            arena,
            512
        ) != NULL &&
        shoebill_arena_reset(arena) ==
            SHOEBILL_MEMORY_OK &&
        shoebill_arena_used(arena) == 0 &&
        shoebill_arena_block_count(arena) == 1;

    shoebill_arena_destroy(arena);

    return result;
}

static bool memory_test_pool(void)
{
    ShoebillMemoryPool *pool =
        shoebill_pool_create(
            32,
            8,
            16,
            SHOEBILL_MEMORY_EDITOR
        );

    if (pool == NULL) {
        return false;
    }

    void *address =
        shoebill_pool_acquire(pool);

    bool result =
        address != NULL &&
        shoebill_pool_is_active(
            pool,
            address
        ) &&
        shoebill_pool_available(pool) == 7;

    if (address != NULL) {
        result =
            shoebill_pool_release(
                pool,
                address
            ) == SHOEBILL_MEMORY_OK &&
            result;
    }

    result =
        shoebill_pool_destroy(pool) ==
            SHOEBILL_MEMORY_OK &&
        result;

    return result;
}

static bool memory_test_pool_exhaustion(void)
{
    ShoebillMemoryPool *pool =
        shoebill_pool_create(
            16,
            1,
            16,
            SHOEBILL_MEMORY_GENERAL
        );

    if (pool == NULL) {
        return false;
    }

    void *first =
        shoebill_pool_acquire(pool);

    void *second =
        shoebill_pool_acquire(pool);

    bool result =
        first != NULL &&
        second == NULL &&
        shoebill_pool_is_full(pool);

    shoebill_pool_reset(pool);
    shoebill_pool_destroy(pool);

    return result;
}

static bool memory_test_pool_double_release(void)
{
    ShoebillMemoryPool *pool =
        shoebill_pool_create(
            16,
            2,
            16,
            SHOEBILL_MEMORY_GENERAL
        );

    if (pool == NULL) {
        return false;
    }

    void *address =
        shoebill_pool_acquire(pool);

    bool result =
        address != NULL &&
        shoebill_pool_release(
            pool,
            address
        ) == SHOEBILL_MEMORY_OK &&
        shoebill_pool_release(
            pool,
            address
        ) == SHOEBILL_MEMORY_NOT_FOUND;

    shoebill_pool_reset(pool);
    shoebill_pool_destroy(pool);

    return result;
}

static bool memory_test_buffer_append(void)
{
    ShoebillMemoryBuffer *buffer =
        shoebill_memory_buffer_create(
            2,
            SHOEBILL_MEMORY_BUFFER
        );

    if (buffer == NULL) {
        return false;
    }

    bool result =
        shoebill_memory_buffer_append_string(
            buffer,
            "Shoebill"
        ) == SHOEBILL_MEMORY_OK;

    const char *text =
        shoebill_memory_buffer_cstring(
            buffer
        );

    result = result &&
        text != NULL &&
        strcmp(text, "Shoebill") == 0;

    shoebill_memory_buffer_destroy(buffer);

    return result;
}

static bool memory_test_buffer_insert(void)
{
    ShoebillMemoryBuffer *buffer =
        shoebill_memory_buffer_create(
            8,
            SHOEBILL_MEMORY_BUFFER
        );

    if (buffer == NULL) {
        return false;
    }

    bool result =
        shoebill_memory_buffer_append_string(
            buffer,
            "AC"
        ) == SHOEBILL_MEMORY_OK &&
        shoebill_memory_buffer_insert(
            buffer,
            1,
            "B",
            1
        ) == SHOEBILL_MEMORY_OK;

    const char *text =
        shoebill_memory_buffer_cstring(buffer);

    result = result &&
        text != NULL &&
        strcmp(text, "ABC") == 0;

    shoebill_memory_buffer_destroy(buffer);

    return result;
}

static bool memory_test_buffer_remove(void)
{
    ShoebillMemoryBuffer *buffer =
        shoebill_memory_buffer_create(
            16,
            SHOEBILL_MEMORY_BUFFER
        );

    if (buffer == NULL) {
        return false;
    }

    bool result =
        shoebill_memory_buffer_append_string(
            buffer,
            "ABCDE"
        ) == SHOEBILL_MEMORY_OK &&
        shoebill_memory_buffer_remove(
            buffer,
            1,
            3
        ) == SHOEBILL_MEMORY_OK;

    const char *text =
        shoebill_memory_buffer_cstring(buffer);

    result = result &&
        text != NULL &&
        strcmp(text, "AE") == 0;

    shoebill_memory_buffer_destroy(buffer);

    return result;
}

static bool memory_test_buffer_self_append(void)
{
    ShoebillMemoryBuffer *buffer =
        shoebill_memory_buffer_create(
            4,
            SHOEBILL_MEMORY_BUFFER
        );

    if (buffer == NULL) {
        return false;
    }

    bool result =
        shoebill_memory_buffer_append_string(
            buffer,
            "ABCD"
        ) == SHOEBILL_MEMORY_OK &&
        shoebill_memory_buffer_append(
            buffer,
            buffer->data,
            buffer->length
        ) == SHOEBILL_MEMORY_OK;

    const char *text =
        shoebill_memory_buffer_cstring(buffer);

    result = result &&
        text != NULL &&
        strcmp(text, "ABCDABCD") == 0;

    shoebill_memory_buffer_destroy(buffer);

    return result;
}

static bool memory_test_virtual_memory(void)
{
    ShoebillVirtualMemory *region =
        shoebill_virtual_memory_create(
            4096,
            SHOEBILL_MEMORY_PROTECT_READ_WRITE
        );

    if (region == NULL) {
        return false;
    }

    uint8_t *address =
        shoebill_virtual_memory_address(region);

    address[0] = 42;

    bool result =
        address[0] == 42 &&
        shoebill_virtual_memory_protect(
            region,
            SHOEBILL_MEMORY_PROTECT_READ
        ) == SHOEBILL_MEMORY_OK;

    result =
        shoebill_virtual_memory_destroy(region) ==
            SHOEBILL_MEMORY_OK &&
        result;

    return result;
}

static bool memory_test_statistics(void)
{
    uint64_t before =
        shoebill_memory_current_bytes();

    void *address =
        shoebill_memory_alloc(128);

    if (address == NULL) {
        return false;
    }

    bool result =
        shoebill_memory_current_bytes() ==
            before + 128;

    shoebill_memory_free(address);

    return result &&
        shoebill_memory_current_bytes() ==
            before;
}

static bool memory_test_page_size(void)
{
    return memory_power_of_two(
        shoebill_memory_page_size()
    );
}

/* ============================================================
 * Test runner
 * ============================================================ */

int32_t shoebill_memory_self_test(void)
{
    static bool (*const tests[])(void) = {
        memory_test_allocate,
        memory_test_zeroed,
        memory_test_alignment,
        memory_test_invalid_alignment,
        memory_test_overflow,
        memory_test_reallocation,
        memory_test_reallocation_zeroed,
        memory_test_copy,
        memory_test_overlap,
        memory_test_checked_copy,
        memory_test_fill,
        memory_test_secure_zero,
        memory_test_duplicate,
        memory_test_find,
        memory_test_reverse,
        memory_test_hash,
        memory_test_foreign_pointer,
        memory_test_category,
        memory_test_arena,
        memory_test_arena_alignment,
        memory_test_arena_reset,
        memory_test_pool,
        memory_test_pool_exhaustion,
        memory_test_pool_double_release,
        memory_test_buffer_append,
        memory_test_buffer_insert,
        memory_test_buffer_remove,
        memory_test_buffer_self_append,
        memory_test_virtual_memory,
        memory_test_statistics,
        memory_test_page_size
    };

    uint64_t initial_allocations =
        shoebill_memory_active_allocations();

    int32_t failures = 0;

    for (size_t index = 0;
         index < sizeof(tests) / sizeof(tests[0]);
         ++index) {

        if (!tests[index]()) {
            ++failures;
        }
    }

    if (!shoebill_memory_validate_registry()) {
        ++failures;
    }

    if (shoebill_memory_active_allocations() !=
        initial_allocations) {

        ++failures;
    }

    return failures;
}

uint32_t shoebill_memory_self_test_count(void)
{
    return 33;
}

/* ============================================================
 * Optional standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_MEMORY_TEST_MAIN)

int main(void)
{
    shoebill_memory_init();

    int32_t failures =
        shoebill_memory_self_test();

    printf(
        "Shoebill Memory Bridge\n"
        "Backend: %s\n"
        "ABI: %u\n"
        "Tests: %u\n"
        "Failures: %d\n"
        "Active allocations: %llu\n",
        shoebill_memory_backend(),
        shoebill_memory_abi_version(),
        shoebill_memory_self_test_count(),
        failures,
        (unsigned long long)
            shoebill_memory_active_allocations()
    );

    if (shoebill_memory_leak_count() != 0) {
        shoebill_memory_dump_leaks();
    }

    int32_t status =
        shoebill_memory_shutdown();

    return failures == 0 &&
           status == SHOEBILL_MEMORY_OK
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
