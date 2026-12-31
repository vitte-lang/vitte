// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Darwin Platform Backend
 *
 * Language: C17
 * Architectures: ARM64 / x86_64
 * ABI version: 1
 *
 * Copyright Shoebill IDE contributors.
 */

#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE

#if !defined(__APPLE__)
#error "This platform backend requires Darwin"
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <pthread.h>
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <dirent.h>
#include <libproc.h>
#include <TargetConditionals.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#include <sys/resource.h>
#include <sys/mount.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <sys/wait.h>

#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/mach_host.h>
#include <mach/host_info.h>
#include <mach/vm_statistics.h>
#include <mach/task_info.h>
#include <mach-o/dyld.h>

#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>

#if !TARGET_OS_OSX
#error "This backend requires macOS"
#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_PLATFORM_ABI_VERSION 1
#define SB_PLATFORM_MAX_PATH 4096
#define SB_PLATFORM_MAX_ERROR 1024
#define SB_PLATFORM_MAX_NAME 256
#define SB_PLATFORM_MAX_CPUS 256
#define SB_PLATFORM_MAX_MOUNTS 1024

#define SB_NS_PER_SECOND UINT64_C(1000000000)
#define SB_NS_PER_MILLISECOND UINT64_C(1000000)
#define SB_NS_PER_MICROSECOND UINT64_C(1000)

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_PLATFORM_OK = 0,
    SB_PLATFORM_ERROR = -1,
    SB_PLATFORM_INVALID = -2,
    SB_PLATFORM_NOT_FOUND = -3,
    SB_PLATFORM_NO_MEMORY = -4,
    SB_PLATFORM_PERMISSION = -5,
    SB_PLATFORM_UNSUPPORTED = -6,
    SB_PLATFORM_OVERFLOW = -7,
    SB_PLATFORM_NOT_INITIALIZED = -8,
    SB_PLATFORM_BUSY = -9,
    SB_PLATFORM_INTERRUPTED = -10,
    SB_PLATFORM_TIMEOUT = -11,
    SB_PLATFORM_UNAVAILABLE = -12,
    SB_PLATFORM_ALREADY_EXISTS = -13
};

/* ============================================================
 * Architecture identifiers
 * ============================================================ */

enum {
    SB_PLATFORM_ARCH_UNKNOWN = 0,
    SB_PLATFORM_ARCH_X86 = 1,
    SB_PLATFORM_ARCH_X86_64 = 2,
    SB_PLATFORM_ARCH_ARM = 3,
    SB_PLATFORM_ARCH_ARM64 = 4
};

/* ============================================================
 * Memory protection
 * ============================================================ */

enum {
    SB_PLATFORM_PROTECTION_NONE = 0,
    SB_PLATFORM_PROTECTION_READ = 1,
    SB_PLATFORM_PROTECTION_WRITE = 2,
    SB_PLATFORM_PROTECTION_EXECUTE = 4
};

/* ============================================================
 * Resource identifiers
 * ============================================================ */

enum {
    SB_PLATFORM_RESOURCE_CPU = 1,
    SB_PLATFORM_RESOURCE_FILE_SIZE = 2,
    SB_PLATFORM_RESOURCE_DATA = 3,
    SB_PLATFORM_RESOURCE_STACK = 4,
    SB_PLATFORM_RESOURCE_CORE = 5,
    SB_PLATFORM_RESOURCE_OPEN_FILES = 6,
    SB_PLATFORM_RESOURCE_PROCESSES = 7,
    SB_PLATFORM_RESOURCE_ADDRESS_SPACE = 8,
    SB_PLATFORM_RESOURCE_LOCKED_MEMORY = 9
};

/* ============================================================
 * File types
 * ============================================================ */

enum {
    SB_PLATFORM_FILE_UNKNOWN = 0,
    SB_PLATFORM_FILE_REGULAR = 1,
    SB_PLATFORM_FILE_DIRECTORY = 2,
    SB_PLATFORM_FILE_SYMLINK = 3,
    SB_PLATFORM_FILE_SOCKET = 4,
    SB_PLATFORM_FILE_FIFO = 5,
    SB_PLATFORM_FILE_CHARACTER = 6,
    SB_PLATFORM_FILE_BLOCK = 7
};

/* ============================================================
 * Capability flags
 * ============================================================ */

enum {
    SB_PLATFORM_CAP_THREADS = 1ULL << 0,
    SB_PLATFORM_CAP_PROCESSES = 1ULL << 1,
    SB_PLATFORM_CAP_MMAP = 1ULL << 2,
    SB_PLATFORM_CAP_KQUEUE = 1ULL << 3,
    SB_PLATFORM_CAP_FSEVENTS = 1ULL << 4,
    SB_PLATFORM_CAP_PTY = 1ULL << 5,
    SB_PLATFORM_CAP_UNIX_SOCKET = 1ULL << 6,
    SB_PLATFORM_CAP_IPV6 = 1ULL << 7,
    SB_PLATFORM_CAP_DYNAMIC_LIBRARY = 1ULL << 8,
    SB_PLATFORM_CAP_METAL = 1ULL << 9,
    SB_PLATFORM_CAP_HIDPI = 1ULL << 10,
    SB_PLATFORM_CAP_SANDBOX = 1ULL << 11,
    SB_PLATFORM_CAP_KEYCHAIN = 1ULL << 12,
    SB_PLATFORM_CAP_SECURE_RANDOM = 1ULL << 13,
    SB_PLATFORM_CAP_POSIX_SPAWN = 1ULL << 14,
    SB_PLATFORM_CAP_SHARED_MEMORY = 1ULL << 15
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
} ShoebillDarwinVersion;

typedef struct {
    uint64_t total;
    uint64_t free;
    uint64_t active;
    uint64_t inactive;
    uint64_t wired;
    uint64_t compressed;
    uint64_t speculative;
    uint64_t purgeable;

    uint64_t page_size;
    uint64_t page_ins;
    uint64_t page_outs;

    uint64_t swap_total;
    uint64_t swap_used;
    uint64_t swap_available;

    uint64_t available_estimate;
} ShoebillDarwinMemory;

typedef struct {
    uint32_t logical_count;
    uint32_t physical_count;
    uint32_t logical_max;
    uint32_t physical_max;

    uint32_t performance_levels;
    uint32_t performance_cores;
    uint32_t efficiency_cores;

    uint64_t frequency;
    uint64_t cache_line_size;
    uint64_t l1_instruction_cache;
    uint64_t l1_data_cache;
    uint64_t l2_cache;
    uint64_t l3_cache;

    bool apple_silicon;
    bool translated;
    bool little_endian;
    bool neon;
    bool sse2;
    bool sse3;
    bool ssse3;
    bool sse41;
    bool sse42;
    bool avx;
    bool avx2;
    bool aes;
} ShoebillDarwinCPU;

typedef struct {
    uint64_t user;
    uint64_t system;
    uint64_t idle;
    uint64_t nice;
    uint64_t total;
} ShoebillDarwinCPUTicks;

typedef struct {
    uint64_t resident_memory;
    uint64_t virtual_memory;
    uint64_t physical_footprint;

    uint64_t user_time_ns;
    uint64_t system_time_ns;

    uint64_t page_faults;
    uint64_t page_ins;

    uint32_t thread_count;

    int32_t pid;
    int32_t parent_pid;
} ShoebillDarwinProcess;

typedef struct {
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;
    uint64_t used_bytes;

    uint64_t total_nodes;
    uint64_t free_nodes;

    uint64_t block_size;
    uint64_t io_size;

    bool read_only;
    bool local;
    bool removable_unknown;

    char filesystem[64];
    char mount_point[SB_PLATFORM_MAX_PATH];
    char device[SB_PLATFORM_MAX_PATH];
} ShoebillDarwinStorage;

typedef struct {
    uint64_t size;
    uint64_t allocated_size;

    uint64_t device;
    uint64_t inode;
    uint64_t links;

    uint32_t permissions;
    uint32_t owner;
    uint32_t group;

    int32_t type;

    int64_t access_time_ns;
    int64_t modification_time_ns;
    int64_t change_time_ns;
    int64_t creation_time_ns;
} ShoebillDarwinFileInformation;

typedef struct {
    uint64_t current;
    uint64_t maximum;

    bool current_unlimited;
    bool maximum_unlimited;
} ShoebillDarwinResourceLimit;

typedef struct {
    uint64_t allocations;
    uint64_t releases;
    uint64_t allocated_bytes;

    uint64_t memory_queries;
    uint64_t cpu_queries;
    uint64_t storage_queries;
    uint64_t process_queries;

    uint64_t random_requests;
    uint64_t random_bytes;

    uint64_t failures;
} ShoebillDarwinPlatformStatistics;

typedef struct {
    bool initialized;

    uint64_t started_ns;
    uint64_t page_size;

    mach_timebase_info_data_t timebase;

    ShoebillDarwinPlatformStatistics statistics;
} ShoebillDarwinPlatformContext;

/* ============================================================
 * Global state
 * ============================================================ */

static ShoebillDarwinPlatformContext sb_platform;

static pthread_mutex_t sb_platform_mutex =
    PTHREAD_MUTEX_INITIALIZER;

static _Thread_local int32_t
    sb_platform_last_status = SB_PLATFORM_OK;

static _Thread_local int32_t
    sb_platform_last_errno = 0;

static _Thread_local char
    sb_platform_last_error[SB_PLATFORM_MAX_ERROR];

/* ============================================================
 * Statistics synchronization
 * ============================================================ */

static void
sb_platform_stat_add(
    uint64_t *counter,
    uint64_t value
)
{
    pthread_mutex_lock(&sb_platform_mutex);

    if (UINT64_MAX - *counter < value) {
        *counter = UINT64_MAX;
    } else {
        *counter += value;
    }

    pthread_mutex_unlock(&sb_platform_mutex);
}

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_platform_error(
    int32_t status,
    int native_error,
    const char *message
)
{
    sb_platform_last_status = status;
    sb_platform_last_errno = native_error;

    snprintf(
        sb_platform_last_error,
        sizeof(sb_platform_last_error),
        "%s",
        message ? message : ""
    );

    if (status < 0) {
        sb_platform_stat_add(
            &sb_platform.statistics.failures,
            1
        );
    }

    return status;
}

static int32_t
sb_platform_success(void)
{
    return sb_platform_error(
        SB_PLATFORM_OK,
        0,
        ""
    );
}

static int32_t
sb_platform_native_error(int error)
{
    int32_t status;

    switch (error) {
        case EINVAL:
            status = SB_PLATFORM_INVALID;
            break;

        case ENOENT:
        case ESRCH:
            status = SB_PLATFORM_NOT_FOUND;
            break;

        case ENOMEM:
            status = SB_PLATFORM_NO_MEMORY;
            break;

        case EPERM:
        case EACCES:
            status = SB_PLATFORM_PERMISSION;
            break;

        case ENOSYS:
        case ENOTSUP:
            status = SB_PLATFORM_UNSUPPORTED;
            break;

        case EOVERFLOW:
        case ENAMETOOLONG:
            status = SB_PLATFORM_OVERFLOW;
            break;

        case EBUSY:
            status = SB_PLATFORM_BUSY;
            break;

        case EINTR:
            status = SB_PLATFORM_INTERRUPTED;
            break;

        case ETIMEDOUT:
            status = SB_PLATFORM_TIMEOUT;
            break;

        case EEXIST:
            status = SB_PLATFORM_ALREADY_EXISTS;
            break;

        default:
            status = SB_PLATFORM_ERROR;
            break;
    }

    return sb_platform_error(
        status,
        error,
        strerror(error)
    );
}

static int32_t
sb_platform_mach_error(kern_return_t error)
{
    return sb_platform_error(
        SB_PLATFORM_ERROR,
        error,
        mach_error_string(error)
    );
}

int32_t
shoebill_darwin_platform_last_status(void)
{
    return sb_platform_last_status;
}

int32_t
shoebill_darwin_platform_last_errno(void)
{
    return sb_platform_last_errno;
}

const char *
shoebill_darwin_platform_last_error(void)
{
    return sb_platform_last_error;
}

/* ============================================================
 * Arithmetic utilities
 * ============================================================ */

static uint64_t
sb_platform_saturating_add(
    uint64_t a,
    uint64_t b
)
{
    if (UINT64_MAX - a < b) {
        return UINT64_MAX;
    }

    return a + b;
}

static uint64_t
sb_platform_saturating_multiply(
    uint64_t a,
    uint64_t b
)
{
    if (a != 0 && b > UINT64_MAX / a) {
        return UINT64_MAX;
    }

    return a * b;
}

static uint64_t
sb_platform_min_u64(
    uint64_t a,
    uint64_t b
)
{
    return a < b ? a : b;
}

static bool
sb_platform_power_of_two(uint64_t value)
{
    return value != 0 &&
           (value & (value - 1)) == 0;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static int64_t
sb_platform_copy_string(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_PLATFORM_INVALID;
    }

    size_t length = strlen(source);

    if (length > INT64_MAX) {
        return SB_PLATFORM_OVERFLOW;
    }

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_PLATFORM_OVERFLOW;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

int64_t
shoebill_darwin_platform_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_copy_string(
        sb_platform_last_error,
        destination,
        capacity
    );
}

/* ============================================================
 * Sysctl utilities
 * ============================================================ */

static bool
sb_platform_sysctl_u32(
    const char *name,
    uint32_t *output
)
{
    if (!name || !output) {
        return false;
    }

    uint32_t value = 0;
    size_t size = sizeof(value);

    if (sysctlbyname(
            name,
            &value,
            &size,
            NULL,
            0
        ) != 0 ||
        size != sizeof(value)) {

        return false;
    }

    *output = value;

    return true;
}

static bool
sb_platform_sysctl_u64(
    const char *name,
    uint64_t *output
)
{
    if (!name || !output) {
        return false;
    }

    union {
        uint32_t u32;
        uint64_t u64;
    } value = {0};

    size_t size = sizeof(value);

    if (sysctlbyname(
            name,
            &value,
            &size,
            NULL,
            0
        ) != 0) {

        return false;
    }

    if (size == sizeof(uint32_t)) {
        *output = value.u32;
        return true;
    }

    if (size == sizeof(uint64_t)) {
        *output = value.u64;
        return true;
    }

    return false;
}

static uint32_t
sb_platform_sysctl_u32_default(
    const char *name,
    uint32_t fallback
)
{
    uint32_t value;

    return sb_platform_sysctl_u32(name, &value)
        ? value
        : fallback;
}

static uint64_t
sb_platform_sysctl_u64_default(
    const char *name,
    uint64_t fallback
)
{
    uint64_t value;

    return sb_platform_sysctl_u64(name, &value)
        ? value
        : fallback;
}

static bool
sb_platform_sysctl_bool(const char *name)
{
    return sb_platform_sysctl_u32_default(
        name,
        0
    ) != 0;
}

static int64_t
sb_platform_sysctl_string(
    const char *name,
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t size = 0;

    if (!name) {
        return SB_PLATFORM_INVALID;
    }

    if (sysctlbyname(
            name,
            NULL,
            &size,
            NULL,
            0
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    if (size == 0 || size > 1024 * 1024) {
        return SB_PLATFORM_OVERFLOW;
    }

    char *buffer = calloc(size + 1, 1);

    if (!buffer) {
        return SB_PLATFORM_NO_MEMORY;
    }

    if (sysctlbyname(
            name,
            buffer,
            &size,
            NULL,
            0
        ) != 0) {

        int error = errno;

        free(buffer);

        return sb_platform_native_error(error);
    }

    int64_t result = sb_platform_copy_string(
        buffer,
        destination,
        capacity
    );

    free(buffer);

    return result;
}

/* ============================================================
 * Platform identification
 * ============================================================ */

const char *
shoebill_darwin_platform_name(void)
{
    return "Darwin";
}

const char *
shoebill_darwin_platform_os(void)
{
    return "macOS";
}

const char *
shoebill_darwin_platform_family(void)
{
    return "Unix";
}

const char *
shoebill_darwin_platform_backend(void)
{
    return "Darwin Mach/POSIX";
}

const char *
shoebill_darwin_platform_architecture(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return "arm64";
#elif defined(__x86_64__)
    return "x86_64";
#else
    return "unknown";
#endif
}

int32_t
shoebill_darwin_platform_architecture_id(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return SB_PLATFORM_ARCH_ARM64;
#elif defined(__x86_64__)
    return SB_PLATFORM_ARCH_X86_64;
#else
    return SB_PLATFORM_ARCH_UNKNOWN;
#endif
}

uint32_t
shoebill_darwin_platform_pointer_bits(void)
{
    return sizeof(void *) * CHAR_BIT;
}

bool
shoebill_darwin_platform_is_64bit(void)
{
    return sizeof(void *) == 8;
}

bool
shoebill_darwin_platform_is_little_endian(void)
{
    uint16_t value = 1;

    return *((const uint8_t *)&value) == 1;
}

bool
shoebill_darwin_platform_is_big_endian(void)
{
    return !shoebill_darwin_platform_is_little_endian();
}

bool
shoebill_darwin_platform_is_posix(void)
{
    return true;
}

bool
shoebill_darwin_platform_is_apple_silicon(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return true;
#else
    return sb_platform_sysctl_bool(
        "hw.optional.arm64"
    );
#endif
}

bool
shoebill_darwin_platform_is_translated(void)
{
    return sb_platform_sysctl_bool(
        "sysctl.proc_translated"
    );
}

const char *
shoebill_darwin_platform_native_architecture(void)
{
    if (shoebill_darwin_platform_is_apple_silicon()) {
        return "arm64";
    }

    return shoebill_darwin_platform_architecture();
}

uint32_t
shoebill_darwin_platform_abi_version(void)
{
    return SB_PLATFORM_ABI_VERSION;
}

/* ============================================================
 * Operating system information
 * ============================================================ */

int64_t
shoebill_darwin_platform_os_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "kern.osproductversion",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_os_build(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "kern.osversion",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_kernel_version(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "kern.osrelease",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_kernel_description(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "kern.version",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_hardware_model(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "hw.model",
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_hostname(
    uint8_t *destination,
    uint64_t capacity
)
{
    char hostname[SB_PLATFORM_MAX_NAME];

    if (gethostname(
            hostname,
            sizeof(hostname)
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    hostname[sizeof(hostname) - 1] = '\0';

    return sb_platform_copy_string(
        hostname,
        destination,
        capacity
    );
}

int32_t
shoebill_darwin_platform_version_parse(
    const char *text,
    ShoebillDarwinVersion *output
)
{
    if (!text || !output || !text[0]) {
        return SB_PLATFORM_INVALID;
    }

    uint32_t parts[3] = {0, 0, 0};

    const char *cursor = text;

    for (size_t i = 0; i < 3; ++i) {
        if (*cursor < '0' || *cursor > '9') {
            return SB_PLATFORM_INVALID;
        }

        uint64_t value = 0;

        while (*cursor >= '0' && *cursor <= '9') {
            uint32_t digit =
                (uint32_t)(*cursor - '0');

            if (value > (UINT32_MAX - digit) / 10) {
                return SB_PLATFORM_OVERFLOW;
            }

            value = value * 10 + digit;

            ++cursor;
        }

        parts[i] = (uint32_t)value;

        if (*cursor == '\0') {
            break;
        }

        if (*cursor != '.' || i == 2) {
            return SB_PLATFORM_INVALID;
        }

        ++cursor;
    }

    output->major = parts[0];
    output->minor = parts[1];
    output->patch = parts[2];

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_version(
    ShoebillDarwinVersion *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    char version[128];

    int64_t result =
        shoebill_darwin_platform_os_version(
            (uint8_t *)version,
            sizeof(version)
        );

    if (result < 0) {
        return (int32_t)result;
    }

    return shoebill_darwin_platform_version_parse(
        version,
        output
    );
}

int32_t
shoebill_darwin_platform_version_compare(
    const ShoebillDarwinVersion *a,
    const ShoebillDarwinVersion *b
)
{
    if (!a || !b) {
        return SB_PLATFORM_INVALID;
    }

    if (a->major != b->major) {
        return a->major < b->major ? -1 : 1;
    }

    if (a->minor != b->minor) {
        return a->minor < b->minor ? -1 : 1;
    }

    if (a->patch != b->patch) {
        return a->patch < b->patch ? -1 : 1;
    }

    return 0;
}

bool
shoebill_darwin_platform_version_at_least(
    uint32_t major,
    uint32_t minor,
    uint32_t patch
)
{
    ShoebillDarwinVersion current;

    ShoebillDarwinVersion required = {
        major,
        minor,
        patch
    };

    if (shoebill_darwin_platform_version(
            &current
        ) != SB_PLATFORM_OK) {

        return false;
    }

    return shoebill_darwin_platform_version_compare(
        &current,
        &required
    ) >= 0;
}

/* ============================================================
 * Clock management
 * ============================================================ */

static uint64_t
sb_platform_mach_to_ns(uint64_t ticks)
{
    mach_timebase_info_data_t timebase;

    if (mach_timebase_info(&timebase) !=
            KERN_SUCCESS ||
        timebase.denom == 0) {

        return 0;
    }

    uint64_t quotient =
        ticks / timebase.denom;

    uint64_t remainder =
        ticks % timebase.denom;

    uint64_t high =
        sb_platform_saturating_multiply(
            quotient,
            timebase.numer
        );

    uint64_t low =
        remainder * (uint64_t)timebase.numer /
        timebase.denom;

    return sb_platform_saturating_add(
        high,
        low
    );
}

uint64_t
shoebill_darwin_platform_monotonic_ns(void)
{
    return sb_platform_mach_to_ns(
        mach_absolute_time()
    );
}

uint64_t
shoebill_darwin_platform_continuous_ns(void)
{
    return sb_platform_mach_to_ns(
        mach_continuous_time()
    );
}

uint64_t
shoebill_darwin_platform_monotonic_us(void)
{
    return shoebill_darwin_platform_monotonic_ns() /
           SB_NS_PER_MICROSECOND;
}

uint64_t
shoebill_darwin_platform_monotonic_ms(void)
{
    return shoebill_darwin_platform_monotonic_ns() /
           SB_NS_PER_MILLISECOND;
}

static int64_t
sb_platform_timespec_ns(struct timespec value)
{
    if (value.tv_sec > INT64_MAX / INT64_C(1000000000) ||
        value.tv_sec < INT64_MIN / INT64_C(1000000000)) {

        return -1;
    }

    int64_t seconds =
        (int64_t)value.tv_sec *
        INT64_C(1000000000);

    if (seconds > INT64_MAX - value.tv_nsec) {
        return -1;
    }

    return seconds + value.tv_nsec;
}

int64_t
shoebill_darwin_platform_realtime_ns(void)
{
    struct timespec value;

    if (clock_gettime(
            CLOCK_REALTIME,
            &value
        ) != 0) {

        sb_platform_native_error(errno);

        return -1;
    }

    return sb_platform_timespec_ns(value);
}

int64_t
shoebill_darwin_platform_realtime_ms(void)
{
    int64_t value =
        shoebill_darwin_platform_realtime_ns();

    return value < 0
        ? -1
        : value / INT64_C(1000000);
}

int32_t
shoebill_darwin_platform_sleep_ns(
    uint64_t duration
)
{
    struct timespec request = {
        .tv_sec = (time_t)(
            duration / SB_NS_PER_SECOND
        ),
        .tv_nsec = (long)(
            duration % SB_NS_PER_SECOND
        )
    };

    struct timespec remaining;

    while (nanosleep(
               &request,
               &remaining
           ) != 0) {

        if (errno != EINTR) {
            return sb_platform_native_error(errno);
        }

        request = remaining;
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_sleep_us(
    uint64_t duration
)
{
    if (duration >
        UINT64_MAX / SB_NS_PER_MICROSECOND) {

        return SB_PLATFORM_OVERFLOW;
    }

    return shoebill_darwin_platform_sleep_ns(
        duration * SB_NS_PER_MICROSECOND
    );
}

int32_t
shoebill_darwin_platform_sleep_ms(
    uint64_t duration
)
{
    if (duration >
        UINT64_MAX / SB_NS_PER_MILLISECOND) {

        return SB_PLATFORM_OVERFLOW;
    }

    return shoebill_darwin_platform_sleep_ns(
        duration * SB_NS_PER_MILLISECOND
    );
}

int64_t
shoebill_darwin_platform_boot_time(void)
{
    struct timeval boot;

    size_t size = sizeof(boot);

    if (sysctlbyname(
            "kern.boottime",
            &boot,
            &size,
            NULL,
            0
        ) != 0) {

        sb_platform_native_error(errno);

        return -1;
    }

    return (int64_t)boot.tv_sec;
}

uint64_t
shoebill_darwin_platform_uptime_seconds(void)
{
    int64_t boot =
        shoebill_darwin_platform_boot_time();

    time_t now = time(NULL);

    if (boot < 0 || now < boot) {
        return 0;
    }

    return (uint64_t)(now - boot);
}

/* ============================================================
 * CPU information
 * ============================================================ */

uint32_t
shoebill_darwin_platform_cpu_count(void)
{
    return sb_platform_sysctl_u32_default(
        "hw.logicalcpu",
        1
    );
}

uint32_t
shoebill_darwin_platform_physical_cpu_count(void)
{
    return sb_platform_sysctl_u32_default(
        "hw.physicalcpu",
        1
    );
}

uint64_t
shoebill_darwin_platform_cpu_frequency(void)
{
    return sb_platform_sysctl_u64_default(
        "hw.cpufrequency",
        0
    );
}

uint64_t
shoebill_darwin_platform_cache_line_size(void)
{
    return sb_platform_sysctl_u64_default(
        "hw.cachelinesize",
        0
    );
}

int64_t
shoebill_darwin_platform_cpu_name(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_sysctl_string(
        "machdep.cpu.brand_string",
        destination,
        capacity
    );
}

bool
shoebill_darwin_platform_has_neon(void)
{
#if defined(__arm64__) || defined(__aarch64__)
    return true;
#else
    return false;
#endif
}

bool
shoebill_darwin_platform_has_sse2(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.sse2"
    );
}

bool
shoebill_darwin_platform_has_sse3(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.sse3"
    );
}

bool
shoebill_darwin_platform_has_ssse3(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.supplementalsse3"
    );
}

bool
shoebill_darwin_platform_has_sse41(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.sse4_1"
    );
}

bool
shoebill_darwin_platform_has_sse42(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.sse4_2"
    );
}

bool
shoebill_darwin_platform_has_avx(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.avx1_0"
    );
}

bool
shoebill_darwin_platform_has_avx2(void)
{
    return sb_platform_sysctl_bool(
        "hw.optional.avx2_0"
    );
}

bool
shoebill_darwin_platform_has_aes(void)
{
    return sb_platform_sysctl_bool(
               "hw.optional.arm.FEAT_AES"
           ) ||
           sb_platform_sysctl_bool(
               "hw.optional.aes"
           );
}

int32_t
shoebill_darwin_platform_cpu_information(
    ShoebillDarwinCPU *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->logical_count =
        shoebill_darwin_platform_cpu_count();

    output->physical_count =
        shoebill_darwin_platform_physical_cpu_count();

    output->logical_max =
        sb_platform_sysctl_u32_default(
            "hw.logicalcpu_max",
            output->logical_count
        );

    output->physical_max =
        sb_platform_sysctl_u32_default(
            "hw.physicalcpu_max",
            output->physical_count
        );

    output->performance_levels =
        sb_platform_sysctl_u32_default(
            "hw.nperflevels",
            0
        );

    output->performance_cores =
        sb_platform_sysctl_u32_default(
            "hw.perflevel0.physicalcpu",
            0
        );

    output->efficiency_cores =
        sb_platform_sysctl_u32_default(
            "hw.perflevel1.physicalcpu",
            0
        );

    output->frequency =
        shoebill_darwin_platform_cpu_frequency();

    output->cache_line_size =
        shoebill_darwin_platform_cache_line_size();

    output->l1_instruction_cache =
        sb_platform_sysctl_u64_default(
            "hw.l1icachesize",
            0
        );

    output->l1_data_cache =
        sb_platform_sysctl_u64_default(
            "hw.l1dcachesize",
            0
        );

    output->l2_cache =
        sb_platform_sysctl_u64_default(
            "hw.l2cachesize",
            0
        );

    output->l3_cache =
        sb_platform_sysctl_u64_default(
            "hw.l3cachesize",
            0
        );

    output->apple_silicon =
        shoebill_darwin_platform_is_apple_silicon();

    output->translated =
        shoebill_darwin_platform_is_translated();

    output->little_endian =
        shoebill_darwin_platform_is_little_endian();

    output->neon =
        shoebill_darwin_platform_has_neon();

    output->sse2 =
        shoebill_darwin_platform_has_sse2();

    output->sse3 =
        shoebill_darwin_platform_has_sse3();

    output->ssse3 =
        shoebill_darwin_platform_has_ssse3();

    output->sse41 =
        shoebill_darwin_platform_has_sse41();

    output->sse42 =
        shoebill_darwin_platform_has_sse42();

    output->avx =
        shoebill_darwin_platform_has_avx();

    output->avx2 =
        shoebill_darwin_platform_has_avx2();

    output->aes =
        shoebill_darwin_platform_has_aes();

    sb_platform_stat_add(
        &sb_platform.statistics.cpu_queries,
        1
    );

    return SB_PLATFORM_OK;
}

/* ============================================================
 * CPU utilization
 * ============================================================ */

static void
sb_platform_cpu_ticks_fill(
    ShoebillDarwinCPUTicks *output,
    const integer_t *ticks
)
{
    output->user =
        (uint32_t)ticks[CPU_STATE_USER];

    output->system =
        (uint32_t)ticks[CPU_STATE_SYSTEM];

    output->idle =
        (uint32_t)ticks[CPU_STATE_IDLE];

    output->nice =
        (uint32_t)ticks[CPU_STATE_NICE];

    output->total =
        output->user +
        output->system +
        output->idle +
        output->nice;
}

int32_t
shoebill_darwin_platform_cpu_ticks(
    ShoebillDarwinCPUTicks *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    host_cpu_load_info_data_t information;

    mach_msg_type_number_t count =
        HOST_CPU_LOAD_INFO_COUNT;

    host_t host = mach_host_self();

    kern_return_t result = host_statistics(
        host,
        HOST_CPU_LOAD_INFO,
        (host_info_t)&information,
        &count
    );

    mach_port_deallocate(
        mach_task_self(),
        host
    );

    if (result != KERN_SUCCESS) {
        return sb_platform_mach_error(result);
    }

    output->user =
        information.cpu_ticks[CPU_STATE_USER];

    output->system =
        information.cpu_ticks[CPU_STATE_SYSTEM];

    output->idle =
        information.cpu_ticks[CPU_STATE_IDLE];

    output->nice =
        information.cpu_ticks[CPU_STATE_NICE];

    output->total =
        output->user +
        output->system +
        output->idle +
        output->nice;

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_cpu_ticks_per_core(
    ShoebillDarwinCPUTicks *output,
    uint32_t capacity
)
{
    natural_t cpu_count = 0;

    processor_info_array_t information = NULL;

    mach_msg_type_number_t information_count = 0;

    host_t host = mach_host_self();

    kern_return_t result = host_processor_info(
        host,
        PROCESSOR_CPU_LOAD_INFO,
        &cpu_count,
        &information,
        &information_count
    );

    mach_port_deallocate(
        mach_task_self(),
        host
    );

    if (result != KERN_SUCCESS) {
        return sb_platform_mach_error(result);
    }

    int32_t status = (int32_t)cpu_count;

    if (output && capacity >= cpu_count) {
        for (natural_t i = 0; i < cpu_count; ++i) {
            sb_platform_cpu_ticks_fill(
                &output[i],
                information +
                    i * CPU_STATE_MAX
            );
        }
    } else if (output || capacity != 0) {
        status = SB_PLATFORM_OVERFLOW;
    }

    vm_deallocate(
        mach_task_self(),
        (vm_address_t)information,
        (vm_size_t)information_count *
            sizeof(integer_t)
    );

    return status;
}

static uint64_t
sb_platform_tick_delta(
    uint64_t previous,
    uint64_t current
)
{
    return (uint32_t)(
        (uint32_t)current -
        (uint32_t)previous
    );
}

double
shoebill_darwin_platform_cpu_usage_between(
    const ShoebillDarwinCPUTicks *previous,
    const ShoebillDarwinCPUTicks *current
)
{
    if (!previous || !current) {
        return -1.0;
    }

    uint64_t user = sb_platform_tick_delta(
        previous->user,
        current->user
    );

    uint64_t system = sb_platform_tick_delta(
        previous->system,
        current->system
    );

    uint64_t nice = sb_platform_tick_delta(
        previous->nice,
        current->nice
    );

    uint64_t idle = sb_platform_tick_delta(
        previous->idle,
        current->idle
    );

    uint64_t busy = user + system + nice;
    uint64_t total = busy + idle;

    if (total == 0) {
        return 0.0;
    }

    return (double)busy * 100.0 /
           (double)total;
}

double
shoebill_darwin_platform_cpu_usage(
    uint32_t interval_ms
)
{
    if (interval_ms == 0 ||
        interval_ms > 60000) {

        return -1.0;
    }

    ShoebillDarwinCPUTicks previous;
    ShoebillDarwinCPUTicks current;

    if (shoebill_darwin_platform_cpu_ticks(
            &previous
        ) != SB_PLATFORM_OK) {

        return -1.0;
    }

    if (shoebill_darwin_platform_sleep_ms(
            interval_ms
        ) != SB_PLATFORM_OK) {

        return -1.0;
    }

    if (shoebill_darwin_platform_cpu_ticks(
            &current
        ) != SB_PLATFORM_OK) {

        return -1.0;
    }

    return shoebill_darwin_platform_cpu_usage_between(
        &previous,
        &current
    );
}

int32_t
shoebill_darwin_platform_load_average(
    double *one_minute,
    double *five_minutes,
    double *fifteen_minutes
)
{
    if (!one_minute ||
        !five_minutes ||
        !fifteen_minutes) {

        return SB_PLATFORM_INVALID;
    }

    double values[3];

    if (getloadavg(values, 3) != 3) {
        return SB_PLATFORM_UNAVAILABLE;
    }

    *one_minute = values[0];
    *five_minutes = values[1];
    *fifteen_minutes = values[2];

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Physical memory
 * ============================================================ */

uint64_t
shoebill_darwin_platform_page_size(void)
{
    long value = sysconf(_SC_PAGESIZE);

    return value > 0
        ? (uint64_t)value
        : 0;
}

uint64_t
shoebill_darwin_platform_total_memory(void)
{
    return sb_platform_sysctl_u64_default(
        "hw.memsize",
        0
    );
}

int32_t
shoebill_darwin_platform_memory_information(
    ShoebillDarwinMemory *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->total =
        shoebill_darwin_platform_total_memory();

    output->page_size =
        shoebill_darwin_platform_page_size();

    if (output->page_size == 0) {
        return SB_PLATFORM_UNAVAILABLE;
    }

    vm_statistics64_data_t information;

    mach_msg_type_number_t count =
        HOST_VM_INFO64_COUNT;

    host_t host = mach_host_self();

    kern_return_t result = host_statistics64(
        host,
        HOST_VM_INFO64,
        (host_info64_t)&information,
        &count
    );

    mach_port_deallocate(
        mach_task_self(),
        host
    );

    if (result != KERN_SUCCESS) {
        return sb_platform_mach_error(result);
    }

    uint64_t page = output->page_size;

    output->free =
        sb_platform_saturating_multiply(
            information.free_count,
            page
        );

    output->active =
        sb_platform_saturating_multiply(
            information.active_count,
            page
        );

    output->inactive =
        sb_platform_saturating_multiply(
            information.inactive_count,
            page
        );

    output->wired =
        sb_platform_saturating_multiply(
            information.wire_count,
            page
        );

    output->compressed =
        sb_platform_saturating_multiply(
            information.compressor_page_count,
            page
        );

    output->speculative =
        sb_platform_saturating_multiply(
            information.speculative_count,
            page
        );

    output->purgeable =
        sb_platform_saturating_multiply(
            information.purgeable_count,
            page
        );

    output->page_ins =
        information.pageins;

    output->page_outs =
        information.pageouts;

    /*
     * Approximation, not a memory-pressure measurement.
     * Speculative pages are not added separately because
     * they may already be included in free_count.
     */

    output->available_estimate =
        sb_platform_min_u64(
            output->total,
            sb_platform_saturating_add(
                output->free,
                output->inactive
            )
        );

    struct xsw_usage swap;

    size_t swap_size = sizeof(swap);

    if (sysctlbyname(
            "vm.swapusage",
            &swap,
            &swap_size,
            NULL,
            0
        ) == 0) {

        output->swap_total = swap.xsu_total;
        output->swap_used = swap.xsu_used;
        output->swap_available = swap.xsu_avail;
    }

    sb_platform_stat_add(
        &sb_platform.statistics.memory_queries,
        1
    );

    return SB_PLATFORM_OK;
}

uint64_t
shoebill_darwin_platform_free_memory(void)
{
    ShoebillDarwinMemory memory;

    if (shoebill_darwin_platform_memory_information(
            &memory
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return memory.free;
}

uint64_t
shoebill_darwin_platform_available_memory(void)
{
    ShoebillDarwinMemory memory;

    if (shoebill_darwin_platform_memory_information(
            &memory
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return memory.available_estimate;
}

uint64_t
shoebill_darwin_platform_used_memory_estimate(void)
{
    ShoebillDarwinMemory memory;

    if (shoebill_darwin_platform_memory_information(
            &memory
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return memory.total -
           memory.available_estimate;
}

double
shoebill_darwin_platform_memory_usage(void)
{
    ShoebillDarwinMemory memory;

    if (shoebill_darwin_platform_memory_information(
            &memory
        ) != SB_PLATFORM_OK ||
        memory.total == 0) {

        return -1.0;
    }

    return 100.0 *
        (double)(
            memory.total -
            memory.available_estimate
        ) /
        (double)memory.total;
}

/* ============================================================
 * Virtual memory
 * ============================================================ */

static int
sb_platform_native_protection(
    uint32_t protection
)
{
    if (protection & ~UINT32_C(7)) {
        return -1;
    }

    int result = PROT_NONE;

    if (protection & SB_PLATFORM_PROTECTION_READ) {
        result |= PROT_READ;
    }

    if (protection & SB_PLATFORM_PROTECTION_WRITE) {
        result |= PROT_WRITE;
    }

    if (protection & SB_PLATFORM_PROTECTION_EXECUTE) {
        result |= PROT_EXEC;
    }

    return result;
}

void *
shoebill_darwin_platform_memory_map(
    uint64_t size,
    uint32_t protection
)
{
    if (size == 0 || size > SIZE_MAX) {
        sb_platform_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Invalid mapping size"
        );

        return NULL;
    }

    int native =
        sb_platform_native_protection(protection);

    if (native < 0) {
        return NULL;
    }

    /*
     * Preserve W^X: never create writable and executable
     * mappings simultaneously.
     */

    if ((native & PROT_WRITE) &&
        (native & PROT_EXEC)) {

        sb_platform_error(
            SB_PLATFORM_PERMISSION,
            EPERM,
            "Writable executable mapping rejected"
        );

        return NULL;
    }

    void *address = mmap(
        NULL,
        (size_t)size,
        native,
        MAP_PRIVATE | MAP_ANON,
        -1,
        0
    );

    if (address == MAP_FAILED) {
        sb_platform_native_error(errno);

        return NULL;
    }

    sb_platform_stat_add(
        &sb_platform.statistics.allocations,
        1
    );

    sb_platform_stat_add(
        &sb_platform.statistics.allocated_bytes,
        size
    );

    return address;
}

void *
shoebill_darwin_platform_memory_allocate(
    uint64_t size
)
{
    return shoebill_darwin_platform_memory_map(
        size,
        SB_PLATFORM_PROTECTION_READ |
        SB_PLATFORM_PROTECTION_WRITE
    );
}

void *
shoebill_darwin_platform_memory_reserve(
    uint64_t size
)
{
    return shoebill_darwin_platform_memory_map(
        size,
        SB_PLATFORM_PROTECTION_NONE
    );
}

int32_t
shoebill_darwin_platform_memory_protect(
    void *address,
    uint64_t size,
    uint32_t protection
)
{
    if (!address ||
        size == 0 ||
        size > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    int native =
        sb_platform_native_protection(protection);

    if (native < 0) {
        return SB_PLATFORM_INVALID;
    }

    if ((native & PROT_WRITE) &&
        (native & PROT_EXEC)) {

        return SB_PLATFORM_PERMISSION;
    }

    if (mprotect(
            address,
            (size_t)size,
            native
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_memory_release(
    void *address,
    uint64_t size
)
{
    if (!address ||
        size == 0 ||
        size > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munmap(
            address,
            (size_t)size
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    sb_platform_stat_add(
        &sb_platform.statistics.releases,
        1
    );

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_memory_lock(
    void *address,
    uint64_t size
)
{
    if (!address ||
        size == 0 ||
        size > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (mlock(
            address,
            (size_t)size
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_memory_unlock(
    void *address,
    uint64_t size
)
{
    if (!address ||
        size == 0 ||
        size > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munlock(
            address,
            (size_t)size
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_memory_discard(
    void *address,
    uint64_t size
)
{
    if (!address ||
        size == 0 ||
        size > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (madvise(
            address,
            (size_t)size,
            MADV_DONTNEED
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

uint64_t
shoebill_darwin_platform_align_to_page(
    uint64_t size
)
{
    uint64_t page =
        shoebill_darwin_platform_page_size();

    if (page == 0) {
        return 0;
    }

    uint64_t remainder = size % page;

    if (remainder == 0) {
        return size;
    }

    uint64_t addition = page - remainder;

    if (size > UINT64_MAX - addition) {
        return 0;
    }

    return size + addition;
}

/* ============================================================
 * Process information
 * ============================================================ */

int32_t
shoebill_darwin_platform_pid(void)
{
    return (int32_t)getpid();
}

int32_t
shoebill_darwin_platform_parent_pid(void)
{
    return (int32_t)getppid();
}

int32_t
shoebill_darwin_platform_process_group(void)
{
    return (int32_t)getpgrp();
}

bool
shoebill_darwin_platform_process_exists(
    int32_t pid
)
{
    if (pid <= 0) {
        return false;
    }

    if (kill((pid_t)pid, 0) == 0) {
        return true;
    }

    return errno == EPERM;
}

int32_t
shoebill_darwin_platform_process_information(
    ShoebillDarwinProcess *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->pid =
        shoebill_darwin_platform_pid();

    output->parent_pid =
        shoebill_darwin_platform_parent_pid();

    mach_task_basic_info_data_t basic;

    mach_msg_type_number_t count =
        MACH_TASK_BASIC_INFO_COUNT;

    kern_return_t result = task_info(
        mach_task_self(),
        MACH_TASK_BASIC_INFO,
        (task_info_t)&basic,
        &count
    );

    if (result != KERN_SUCCESS) {
        return sb_platform_mach_error(result);
    }

    output->resident_memory =
        basic.resident_size;

    output->virtual_memory =
        basic.virtual_size;

    task_vm_info_data_t vm;

    count = TASK_VM_INFO_COUNT;

    if (task_info(
            mach_task_self(),
            TASK_VM_INFO,
            (task_info_t)&vm,
            &count
        ) == KERN_SUCCESS) {

        output->physical_footprint =
            vm.phys_footprint;
    }

    struct proc_taskinfo task;

    int bytes = proc_pidinfo(
        getpid(),
        PROC_PIDTASKINFO,
        0,
        &task,
        sizeof(task)
    );

    if (bytes == sizeof(task)) {
        output->thread_count =
            task.pti_threadnum;

        output->page_faults =
            task.pti_faults;

        output->page_ins =
            task.pti_pageins;
    }

    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        output->user_time_ns =
            (uint64_t)usage.ru_utime.tv_sec *
                SB_NS_PER_SECOND +
            (uint64_t)usage.ru_utime.tv_usec *
                SB_NS_PER_MICROSECOND;

        output->system_time_ns =
            (uint64_t)usage.ru_stime.tv_sec *
                SB_NS_PER_SECOND +
            (uint64_t)usage.ru_stime.tv_usec *
                SB_NS_PER_MICROSECOND;
    }

    sb_platform_stat_add(
        &sb_platform.statistics.process_queries,
        1
    );

    return SB_PLATFORM_OK;
}

uint64_t
shoebill_darwin_platform_process_memory(void)
{
    ShoebillDarwinProcess process;

    if (shoebill_darwin_platform_process_information(
            &process
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return process.resident_memory;
}

uint64_t
shoebill_darwin_platform_process_footprint(void)
{
    ShoebillDarwinProcess process;

    if (shoebill_darwin_platform_process_information(
            &process
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return process.physical_footprint;
}

uint64_t
shoebill_darwin_platform_process_virtual_memory(void)
{
    ShoebillDarwinProcess process;

    if (shoebill_darwin_platform_process_information(
            &process
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return process.virtual_memory;
}

uint32_t
shoebill_darwin_platform_thread_count(void)
{
    ShoebillDarwinProcess process;

    if (shoebill_darwin_platform_process_information(
            &process
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return process.thread_count;
}

uint64_t
shoebill_darwin_platform_thread_id(void)
{
    uint64_t identifier = 0;

    if (pthread_threadid_np(
            NULL,
            &identifier
        ) != 0) {

        return 0;
    }

    return identifier;
}

bool
shoebill_darwin_platform_is_main_thread(void)
{
    return pthread_main_np() != 0;
}

int32_t
shoebill_darwin_platform_set_thread_name(
    const char *name
)
{
    if (!name || strlen(name) >= 64) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_setname_np(name);

    if (result != 0) {
        return sb_platform_native_error(result);
    }

    return SB_PLATFORM_OK;
}

int64_t
shoebill_darwin_platform_thread_name(
    uint8_t *destination,
    uint64_t capacity
)
{
    char name[64] = {0};

    int result = pthread_getname_np(
        pthread_self(),
        name,
        sizeof(name)
    );

    if (result != 0) {
        return sb_platform_native_error(result);
    }

    return sb_platform_copy_string(
        name,
        destination,
        capacity
    );
}

/* ============================================================
 * Process paths
 * ============================================================ */

int64_t
shoebill_darwin_platform_executable_path(
    uint8_t *destination,
    uint64_t capacity
)
{
    uint32_t size = 0;

    _NSGetExecutablePath(NULL, &size);

    if (size == 0 || size > 1024 * 1024) {
        return SB_PLATFORM_OVERFLOW;
    }

    char *path = malloc(size);

    if (!path) {
        return SB_PLATFORM_NO_MEMORY;
    }

    if (_NSGetExecutablePath(
            path,
            &size
        ) != 0) {

        free(path);

        return SB_PLATFORM_ERROR;
    }

    char *resolved = realpath(path, NULL);

    int64_t result = sb_platform_copy_string(
        resolved ? resolved : path,
        destination,
        capacity
    );

    free(resolved);
    free(path);

    return result;
}

int64_t
shoebill_darwin_platform_process_path(
    int32_t pid,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (pid <= 0) {
        return SB_PLATFORM_INVALID;
    }

    char path[PROC_PIDPATHINFO_MAXSIZE];

    int result = proc_pidpath(
        (pid_t)pid,
        path,
        sizeof(path)
    );

    if (result <= 0) {
        return sb_platform_native_error(errno);
    }

    path[sizeof(path) - 1] = '\0';

    return sb_platform_copy_string(
        path,
        destination,
        capacity
    );
}

/* ============================================================
 * User identity
 * ============================================================ */

uint32_t
shoebill_darwin_platform_uid(void)
{
    return (uint32_t)getuid();
}

uint32_t
shoebill_darwin_platform_effective_uid(void)
{
    return (uint32_t)geteuid();
}

uint32_t
shoebill_darwin_platform_gid(void)
{
    return (uint32_t)getgid();
}

uint32_t
shoebill_darwin_platform_effective_gid(void)
{
    return (uint32_t)getegid();
}

bool
shoebill_darwin_platform_is_root(void)
{
    return geteuid() == 0;
}

static int64_t
sb_platform_user_field(
    int32_t field,
    uint8_t *destination,
    uint64_t capacity
)
{
    long recommended =
        sysconf(_SC_GETPW_R_SIZE_MAX);

    size_t size =
        recommended > 0 &&
        recommended < 1024 * 1024
            ? (size_t)recommended
            : 16384;

    char *buffer = malloc(size);

    if (!buffer) {
        return SB_PLATFORM_NO_MEMORY;
    }

    struct passwd entry;
    struct passwd *result = NULL;

    int status = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        size,
        &result
    );

    if (status != 0 || !result) {
        free(buffer);

        return status != 0
            ? sb_platform_native_error(status)
            : SB_PLATFORM_NOT_FOUND;
    }

    const char *value;

    switch (field) {
        case 0:
            value = entry.pw_name;
            break;

        case 1:
            value = entry.pw_dir;
            break;

        case 2:
            value = entry.pw_shell;
            break;

        case 3:
            value = entry.pw_gecos;
            break;

        default:
            free(buffer);

            return SB_PLATFORM_INVALID;
    }

    int64_t copied = sb_platform_copy_string(
        value,
        destination,
        capacity
    );

    free(buffer);

    return copied;
}

int64_t
shoebill_darwin_platform_username(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_user_field(
        0,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_home_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    const char *home = getenv("HOME");

    if (home && home[0]) {
        return sb_platform_copy_string(
            home,
            destination,
            capacity
        );
    }

    return sb_platform_user_field(
        1,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_user_shell(
    uint8_t *destination,
    uint64_t capacity
)
{
    const char *shell = getenv("SHELL");

    if (shell && shell[0]) {
        return sb_platform_copy_string(
            shell,
            destination,
            capacity
        );
    }

    return sb_platform_user_field(
        2,
        destination,
        capacity
    );
}

int64_t
shoebill_darwin_platform_user_full_name(
    uint8_t *destination,
    uint64_t capacity
)
{
    return sb_platform_user_field(
        3,
        destination,
        capacity
    );
}

/* ============================================================
 * Environment management
 * ============================================================ */

static bool
sb_platform_environment_name_valid(
    const char *name
)
{
    return name &&
           name[0] &&
           strchr(name, '=') == NULL;
}

bool
shoebill_darwin_platform_environment_exists(
    const char *name
)
{
    return sb_platform_environment_name_valid(name) &&
           getenv(name) != NULL;
}

int64_t
shoebill_darwin_platform_environment_get(
    const char *name,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!sb_platform_environment_name_valid(name)) {
        return SB_PLATFORM_INVALID;
    }

    const char *value = getenv(name);

    if (!value) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_platform_copy_string(
        value,
        destination,
        capacity
    );
}

int32_t
shoebill_darwin_platform_environment_set(
    const char *name,
    const char *value,
    bool overwrite
)
{
    if (!sb_platform_environment_name_valid(name) ||
        !value) {

        return SB_PLATFORM_INVALID;
    }

    if (setenv(
            name,
            value,
            overwrite ? 1 : 0
        ) != 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_environment_remove(
    const char *name
)
{
    if (!sb_platform_environment_name_valid(name)) {
        return SB_PLATFORM_INVALID;
    }

    if (unsetenv(name) != 0) {
        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Working directory
 * ============================================================ */

int64_t
shoebill_darwin_platform_working_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    char *directory = getcwd(NULL, 0);

    if (!directory) {
        return sb_platform_native_error(errno);
    }

    int64_t result = sb_platform_copy_string(
        directory,
        destination,
        capacity
    );

    free(directory);

    return result;
}

int32_t
shoebill_darwin_platform_change_directory(
    const char *path
)
{
    if (!path || !path[0]) {
        return SB_PLATFORM_INVALID;
    }

    if (chdir(path) != 0) {
        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int64_t
shoebill_darwin_platform_absolute_path(
    const char *path,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!path || !path[0]) {
        return SB_PLATFORM_INVALID;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_platform_native_error(errno);
    }

    int64_t result = sb_platform_copy_string(
        resolved,
        destination,
        capacity
    );

    free(resolved);

    return result;
}

int64_t
shoebill_darwin_platform_temporary_directory(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t size = confstr(
        _CS_DARWIN_USER_TEMP_DIR,
        NULL,
        0
    );

    if (size > 0 && size <= SB_PLATFORM_MAX_PATH) {
        char path[SB_PLATFORM_MAX_PATH];

        size_t result = confstr(
            _CS_DARWIN_USER_TEMP_DIR,
            path,
            sizeof(path)
        );

        if (result > 0 &&
            result <= sizeof(path)) {

            return sb_platform_copy_string(
                path,
                destination,
                capacity
            );
        }
    }

    const char *temporary = getenv("TMPDIR");

    return sb_platform_copy_string(
        temporary && temporary[0]
            ? temporary
            : "/tmp",
        destination,
        capacity
    );
}

/* ============================================================
 * File information
 * ============================================================ */

static int32_t
sb_platform_file_type(mode_t mode)
{
    if (S_ISREG(mode)) {
        return SB_PLATFORM_FILE_REGULAR;
    }

    if (S_ISDIR(mode)) {
        return SB_PLATFORM_FILE_DIRECTORY;
    }

    if (S_ISLNK(mode)) {
        return SB_PLATFORM_FILE_SYMLINK;
    }

    if (S_ISSOCK(mode)) {
        return SB_PLATFORM_FILE_SOCKET;
    }

    if (S_ISFIFO(mode)) {
        return SB_PLATFORM_FILE_FIFO;
    }

    if (S_ISCHR(mode)) {
        return SB_PLATFORM_FILE_CHARACTER;
    }

    if (S_ISBLK(mode)) {
        return SB_PLATFORM_FILE_BLOCK;
    }

    return SB_PLATFORM_FILE_UNKNOWN;
}

int32_t
shoebill_darwin_platform_file_information(
    const char *path,
    bool follow_symlink,
    ShoebillDarwinFileInformation *output
)
{
    if (!path || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct stat information;

    int result = follow_symlink
        ? stat(path, &information)
        : lstat(path, &information);

    if (result != 0) {
        return sb_platform_native_error(errno);
    }

    memset(output, 0, sizeof(*output));

    output->size =
        information.st_size >= 0
            ? (uint64_t)information.st_size
            : 0;

    output->allocated_size =
        information.st_blocks >= 0
            ? sb_platform_saturating_multiply(
                (uint64_t)information.st_blocks,
                512
            )
            : 0;

    output->device =
        (uint64_t)information.st_dev;

    output->inode =
        (uint64_t)information.st_ino;

    output->links =
        (uint64_t)information.st_nlink;

    output->permissions =
        information.st_mode & 07777;

    output->owner =
        information.st_uid;

    output->group =
        information.st_gid;

    output->type =
        sb_platform_file_type(
            information.st_mode
        );

    output->access_time_ns =
        sb_platform_timespec_ns(
            information.st_atimespec
        );

    output->modification_time_ns =
        sb_platform_timespec_ns(
            information.st_mtimespec
        );

    output->change_time_ns =
        sb_platform_timespec_ns(
            information.st_ctimespec
        );

    output->creation_time_ns =
        sb_platform_timespec_ns(
            information.st_birthtimespec
        );

    return SB_PLATFORM_OK;
}

bool
shoebill_darwin_platform_path_exists(
    const char *path
)
{
    struct stat information;

    return path &&
           lstat(path, &information) == 0;
}

bool
shoebill_darwin_platform_is_file(
    const char *path
)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode);
}

bool
shoebill_darwin_platform_is_directory(
    const char *path
)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISDIR(information.st_mode);
}

bool
shoebill_darwin_platform_is_symlink(
    const char *path
)
{
    struct stat information;

    return path &&
           lstat(path, &information) == 0 &&
           S_ISLNK(information.st_mode);
}

bool
shoebill_darwin_platform_is_readable(
    const char *path
)
{
    return path && access(path, R_OK) == 0;
}

bool
shoebill_darwin_platform_is_writable(
    const char *path
)
{
    return path && access(path, W_OK) == 0;
}

bool
shoebill_darwin_platform_is_executable(
    const char *path
)
{
    return path && access(path, X_OK) == 0;
}

bool
shoebill_darwin_platform_same_file(
    const char *first,
    const char *second
)
{
    if (!first || !second) {
        return false;
    }

    struct stat a;
    struct stat b;

    if (stat(first, &a) != 0 ||
        stat(second, &b) != 0) {

        return false;
    }

    return a.st_dev == b.st_dev &&
           a.st_ino == b.st_ino;
}

/* ============================================================
 * Storage information
 * ============================================================ */

static void
sb_platform_storage_fill(
    const struct statfs *information,
    ShoebillDarwinStorage *output
)
{
    memset(output, 0, sizeof(*output));

    output->block_size =
        information->f_bsize;

    output->io_size =
        information->f_iosize;

    output->total_bytes =
        sb_platform_saturating_multiply(
            information->f_blocks,
            information->f_bsize
        );

    output->free_bytes =
        sb_platform_saturating_multiply(
            information->f_bfree,
            information->f_bsize
        );

    output->available_bytes =
        sb_platform_saturating_multiply(
            information->f_bavail,
            information->f_bsize
        );

    output->used_bytes =
        output->total_bytes >= output->free_bytes
            ? output->total_bytes -
                output->free_bytes
            : 0;

    output->total_nodes =
        information->f_files;

    output->free_nodes =
        information->f_ffree;

    output->read_only =
        (information->f_flags & MNT_RDONLY) != 0;

    output->local =
        (information->f_flags & MNT_LOCAL) != 0;

    output->removable_unknown = true;

    snprintf(
        output->filesystem,
        sizeof(output->filesystem),
        "%s",
        information->f_fstypename
    );

    snprintf(
        output->mount_point,
        sizeof(output->mount_point),
        "%s",
        information->f_mntonname
    );

    snprintf(
        output->device,
        sizeof(output->device),
        "%s",
        information->f_mntfromname
    );
}

int32_t
shoebill_darwin_platform_storage_information(
    const char *path,
    ShoebillDarwinStorage *output
)
{
    if (!path || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct statfs information;

    if (statfs(path, &information) != 0) {
        return sb_platform_native_error(errno);
    }

    sb_platform_storage_fill(
        &information,
        output
    );

    sb_platform_stat_add(
        &sb_platform.statistics.storage_queries,
        1
    );

    return SB_PLATFORM_OK;
}

uint64_t
shoebill_darwin_platform_storage_total(
    const char *path
)
{
    ShoebillDarwinStorage storage;

    if (shoebill_darwin_platform_storage_information(
            path,
            &storage
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return storage.total_bytes;
}

uint64_t
shoebill_darwin_platform_storage_free(
    const char *path
)
{
    ShoebillDarwinStorage storage;

    if (shoebill_darwin_platform_storage_information(
            path,
            &storage
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return storage.available_bytes;
}

double
shoebill_darwin_platform_storage_usage(
    const char *path
)
{
    ShoebillDarwinStorage storage;

    if (shoebill_darwin_platform_storage_information(
            path,
            &storage
        ) != SB_PLATFORM_OK ||
        storage.total_bytes == 0) {

        return -1.0;
    }

    return (double)storage.used_bytes *
           100.0 /
           (double)storage.total_bytes;
}

int32_t
shoebill_darwin_platform_mount_count(void)
{
    int result = getfsstat(
        NULL,
        0,
        MNT_NOWAIT
    );

    if (result < 0) {
        return sb_platform_native_error(errno);
    }

    return result;
}

int32_t
shoebill_darwin_platform_mounts(
    ShoebillDarwinStorage *output,
    uint32_t capacity
)
{
    int32_t count =
        shoebill_darwin_platform_mount_count();

    if (count < 0) {
        return count;
    }

    if (!output && capacity == 0) {
        return count;
    }

    if (!output ||
        capacity < (uint32_t)count ||
        capacity > SB_PLATFORM_MAX_MOUNTS) {

        return SB_PLATFORM_OVERFLOW;
    }

    size_t bytes =
        capacity * sizeof(struct statfs);

    if (bytes > INT_MAX) {
        return SB_PLATFORM_OVERFLOW;
    }

    struct statfs *mounts = malloc(bytes);

    if (!mounts) {
        return SB_PLATFORM_NO_MEMORY;
    }

    int result = getfsstat(
        mounts,
        (int)bytes,
        MNT_NOWAIT
    );

    if (result < 0) {
        int error = errno;

        free(mounts);

        return sb_platform_native_error(error);
    }

    if ((uint32_t)result > capacity) {
        free(mounts);

        return SB_PLATFORM_OVERFLOW;
    }

    for (int i = 0; i < result; ++i) {
        sb_platform_storage_fill(
            &mounts[i],
            &output[i]
        );
    }

    free(mounts);

    return result;
}

/* ============================================================
 * Resource limits
 * ============================================================ */

static int
sb_platform_resource_native(
    int32_t resource
)
{
    switch (resource) {
        case SB_PLATFORM_RESOURCE_CPU:
            return RLIMIT_CPU;

        case SB_PLATFORM_RESOURCE_FILE_SIZE:
            return RLIMIT_FSIZE;

        case SB_PLATFORM_RESOURCE_DATA:
            return RLIMIT_DATA;

        case SB_PLATFORM_RESOURCE_STACK:
            return RLIMIT_STACK;

        case SB_PLATFORM_RESOURCE_CORE:
            return RLIMIT_CORE;

        case SB_PLATFORM_RESOURCE_OPEN_FILES:
            return RLIMIT_NOFILE;

        case SB_PLATFORM_RESOURCE_PROCESSES:
            return RLIMIT_NPROC;

        case SB_PLATFORM_RESOURCE_ADDRESS_SPACE:
            return RLIMIT_AS;

        case SB_PLATFORM_RESOURCE_LOCKED_MEMORY:
            return RLIMIT_MEMLOCK;

        default:
            return -1;
    }
}

int32_t
shoebill_darwin_platform_resource_limit(
    int32_t resource,
    ShoebillDarwinResourceLimit *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    int native =
        sb_platform_resource_native(resource);

    if (native < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) != 0) {
        return sb_platform_native_error(errno);
    }

    output->current_unlimited =
        limit.rlim_cur == RLIM_INFINITY;

    output->maximum_unlimited =
        limit.rlim_max == RLIM_INFINITY;

    output->current =
        output->current_unlimited
            ? UINT64_MAX
            : (uint64_t)limit.rlim_cur;

    output->maximum =
        output->maximum_unlimited
            ? UINT64_MAX
            : (uint64_t)limit.rlim_max;

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_set_soft_limit(
    int32_t resource,
    uint64_t value
)
{
    int native =
        sb_platform_resource_native(resource);

    if (native < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) != 0) {
        return sb_platform_native_error(errno);
    }

    rlim_t requested =
        value == UINT64_MAX
            ? RLIM_INFINITY
            : (rlim_t)value;

    if (limit.rlim_max != RLIM_INFINITY &&
        (requested == RLIM_INFINITY ||
         requested > limit.rlim_max)) {

        return SB_PLATFORM_PERMISSION;
    }

    limit.rlim_cur = requested;

    if (setrlimit(native, &limit) != 0) {
        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

uint64_t
shoebill_darwin_platform_open_file_limit(void)
{
    ShoebillDarwinResourceLimit limit;

    if (shoebill_darwin_platform_resource_limit(
            SB_PLATFORM_RESOURCE_OPEN_FILES,
            &limit
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return limit.current;
}

/* ============================================================
 * Cryptographically secure randomness
 * ============================================================ */

int32_t
shoebill_darwin_platform_random_bytes(
    uint8_t *destination,
    uint64_t length
)
{
    if (length == 0) {
        return SB_PLATFORM_OK;
    }

    if (!destination || length > SIZE_MAX) {
        return SB_PLATFORM_INVALID;
    }

    OSStatus status = SecRandomCopyBytes(
        kSecRandomDefault,
        (size_t)length,
        destination
    );

    if (status != errSecSuccess) {
        return sb_platform_error(
            SB_PLATFORM_ERROR,
            (int)status,
            "SecRandomCopyBytes failed"
        );
    }

    sb_platform_stat_add(
        &sb_platform.statistics.random_requests,
        1
    );

    sb_platform_stat_add(
        &sb_platform.statistics.random_bytes,
        length
    );

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_random_u32(
    uint32_t *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    return shoebill_darwin_platform_random_bytes(
        (uint8_t *)output,
        sizeof(*output)
    );
}

int32_t
shoebill_darwin_platform_random_u64(
    uint64_t *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    return shoebill_darwin_platform_random_bytes(
        (uint8_t *)output,
        sizeof(*output)
    );
}

int32_t
shoebill_darwin_platform_random_range(
    uint64_t minimum,
    uint64_t maximum,
    uint64_t *output
)
{
    if (!output || minimum > maximum) {
        return SB_PLATFORM_INVALID;
    }

    uint64_t range = maximum - minimum + 1;

    if (range == 0) {
        return shoebill_darwin_platform_random_u64(
            output
        );
    }

    uint64_t threshold =
        (UINT64_C(0) - range) % range;

    uint64_t value;

    do {
        int32_t result =
            shoebill_darwin_platform_random_u64(
                &value
            );

        if (result != SB_PLATFORM_OK) {
            return result;
        }
    } while (value < threshold);

    *output = minimum + value % range;

    return SB_PLATFORM_OK;
}

/* ============================================================
 * UUID generation
 * ============================================================ */

int32_t
shoebill_darwin_platform_uuid_bytes(
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!destination || capacity < 16) {
        return SB_PLATFORM_INVALID;
    }

    int32_t result =
        shoebill_darwin_platform_random_bytes(
            destination,
            16
        );

    if (result != SB_PLATFORM_OK) {
        return result;
    }

    destination[6] =
        (destination[6] & 0x0F) | 0x40;

    destination[8] =
        (destination[8] & 0x3F) | 0x80;

    return SB_PLATFORM_OK;
}

int64_t
shoebill_darwin_platform_uuid(
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!destination && capacity == 0) {
        return 36;
    }

    if (!destination || capacity < 37) {
        return SB_PLATFORM_OVERFLOW;
    }

    uint8_t bytes[16];

    int32_t result =
        shoebill_darwin_platform_uuid_bytes(
            bytes,
            sizeof(bytes)
        );

    if (result != SB_PLATFORM_OK) {
        return result;
    }

    static const char hex[] =
        "0123456789abcdef";

    size_t position = 0;

    for (size_t i = 0; i < 16; ++i) {
        if (i == 4 ||
            i == 6 ||
            i == 8 ||
            i == 10) {

            destination[position++] = '-';
        }

        destination[position++] =
            hex[bytes[i] >> 4];

        destination[position++] =
            hex[bytes[i] & 0x0F];
    }

    destination[position] = '\0';

    return (int64_t)position;
}

/* ============================================================
 * Secure memory clearing
 * ============================================================ */

void
shoebill_darwin_platform_secure_zero(
    void *memory,
    uint64_t length
)
{
    if (!memory || length > SIZE_MAX) {
        return;
    }

    volatile uint8_t *bytes =
        (volatile uint8_t *)memory;

    while (length > 0) {
        *bytes++ = 0;

        --length;
    }
}

/* ============================================================
 * Terminal and descriptor information
 * ============================================================ */

bool
shoebill_darwin_platform_is_terminal(
    int32_t descriptor
)
{
    return descriptor >= 0 &&
           isatty(descriptor) != 0;
}

bool
shoebill_darwin_platform_has_stdin(void)
{
    return fcntl(STDIN_FILENO, F_GETFD) != -1;
}

bool
shoebill_darwin_platform_has_stdout(void)
{
    return fcntl(STDOUT_FILENO, F_GETFD) != -1;
}

bool
shoebill_darwin_platform_has_stderr(void)
{
    return fcntl(STDERR_FILENO, F_GETFD) != -1;
}

bool
shoebill_darwin_platform_descriptor_valid(
    int32_t descriptor
)
{
    return descriptor >= 0 &&
           fcntl(descriptor, F_GETFD) != -1;
}

int32_t
shoebill_darwin_platform_descriptor_cloexec(
    int32_t descriptor,
    bool enabled
)
{
    if (descriptor < 0) {
        return SB_PLATFORM_INVALID;
    }

    int flags = fcntl(descriptor, F_GETFD);

    if (flags < 0) {
        return sb_platform_native_error(errno);
    }

    if (enabled) {
        flags |= FD_CLOEXEC;
    } else {
        flags &= ~FD_CLOEXEC;
    }

    if (fcntl(
            descriptor,
            F_SETFD,
            flags
        ) < 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

int32_t
shoebill_darwin_platform_descriptor_nonblocking(
    int32_t descriptor,
    bool enabled
)
{
    if (descriptor < 0) {
        return SB_PLATFORM_INVALID;
    }

    int flags = fcntl(descriptor, F_GETFL);

    if (flags < 0) {
        return sb_platform_native_error(errno);
    }

    if (enabled) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }

    if (fcntl(
            descriptor,
            F_SETFL,
            flags
        ) < 0) {

        return sb_platform_native_error(errno);
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Platform capabilities
 * ============================================================ */

uint64_t
shoebill_darwin_platform_capabilities(void)
{
    return
        SB_PLATFORM_CAP_THREADS |
        SB_PLATFORM_CAP_PROCESSES |
        SB_PLATFORM_CAP_MMAP |
        SB_PLATFORM_CAP_KQUEUE |
        SB_PLATFORM_CAP_FSEVENTS |
        SB_PLATFORM_CAP_PTY |
        SB_PLATFORM_CAP_UNIX_SOCKET |
        SB_PLATFORM_CAP_IPV6 |
        SB_PLATFORM_CAP_DYNAMIC_LIBRARY |
        SB_PLATFORM_CAP_HIDPI |
        SB_PLATFORM_CAP_SANDBOX |
        SB_PLATFORM_CAP_KEYCHAIN |
        SB_PLATFORM_CAP_SECURE_RANDOM |
        SB_PLATFORM_CAP_POSIX_SPAWN |
        SB_PLATFORM_CAP_SHARED_MEMORY;
}

bool
shoebill_darwin_platform_has_capability(
    uint64_t capability
)
{
    return capability != 0 &&
        (shoebill_darwin_platform_capabilities() &
         capability) == capability;
}

bool
shoebill_darwin_platform_supports_threads(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_processes(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_kqueue(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_fsevents(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_pty(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_mmap(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_unix_sockets(void)
{
    return true;
}

bool
shoebill_darwin_platform_supports_secure_random(void)
{
    return true;
}

/* ============================================================
 * Path conventions
 * ============================================================ */

const char *
shoebill_darwin_platform_path_separator(void)
{
    return "/";
}

const char *
shoebill_darwin_platform_path_list_separator(void)
{
    return ":";
}

const char *
shoebill_darwin_platform_line_separator(void)
{
    return "\n";
}

const char *
shoebill_darwin_platform_library_extension(void)
{
    return ".dylib";
}

const char *
shoebill_darwin_platform_static_library_extension(void)
{
    return ".a";
}

const char *
shoebill_darwin_platform_object_extension(void)
{
    return ".o";
}

const char *
shoebill_darwin_platform_executable_extension(void)
{
    return "";
}

const char *
shoebill_darwin_platform_library_prefix(void)
{
    return "lib";
}

uint32_t
shoebill_darwin_platform_max_path(void)
{
    return PATH_MAX;
}

uint32_t
shoebill_darwin_platform_max_filename(void)
{
    return NAME_MAX;
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_darwin_platform_init(void)
{
    pthread_mutex_lock(&sb_platform_mutex);

    if (sb_platform.initialized) {
        pthread_mutex_unlock(&sb_platform_mutex);

        return SB_PLATFORM_OK;
    }

    mach_timebase_info_data_t timebase;

    kern_return_t result =
        mach_timebase_info(&timebase);

    if (result != KERN_SUCCESS ||
        timebase.denom == 0) {

        pthread_mutex_unlock(&sb_platform_mutex);

        return sb_platform_mach_error(result);
    }

    sb_platform.timebase = timebase;

    sb_platform.page_size =
        shoebill_darwin_platform_page_size();

    sb_platform.started_ns =
        shoebill_darwin_platform_monotonic_ns();

    sb_platform.initialized = true;

    pthread_mutex_unlock(&sb_platform_mutex);

    return sb_platform_success();
}

bool
shoebill_darwin_platform_initialized(void)
{
    pthread_mutex_lock(&sb_platform_mutex);

    bool initialized =
        sb_platform.initialized;

    pthread_mutex_unlock(&sb_platform_mutex);

    return initialized;
}

uint64_t
shoebill_darwin_platform_runtime_ns(void)
{
    pthread_mutex_lock(&sb_platform_mutex);

    bool initialized =
        sb_platform.initialized;

    uint64_t started =
        sb_platform.started_ns;

    pthread_mutex_unlock(&sb_platform_mutex);

    if (!initialized) {
        return 0;
    }

    uint64_t now =
        shoebill_darwin_platform_monotonic_ns();

    return now >= started
        ? now - started
        : 0;
}

uint64_t
shoebill_darwin_platform_runtime_ms(void)
{
    return shoebill_darwin_platform_runtime_ns() /
           SB_NS_PER_MILLISECOND;
}

int32_t
shoebill_darwin_platform_shutdown(void)
{
    pthread_mutex_lock(&sb_platform_mutex);

    sb_platform.initialized = false;
    sb_platform.started_ns = 0;

    pthread_mutex_unlock(&sb_platform_mutex);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_darwin_platform_statistics(
    ShoebillDarwinPlatformStatistics *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    pthread_mutex_lock(&sb_platform_mutex);

    *output = sb_platform.statistics;

    pthread_mutex_unlock(&sb_platform_mutex);

    return SB_PLATFORM_OK;
}

void
shoebill_darwin_platform_reset_statistics(void)
{
    pthread_mutex_lock(&sb_platform_mutex);

    memset(
        &sb_platform.statistics,
        0,
        sizeof(sb_platform.statistics)
    );

    pthread_mutex_unlock(&sb_platform_mutex);
}

/* ============================================================
 * ABI structure sizes
 * ============================================================ */

uint64_t
shoebill_darwin_platform_version_size(void)
{
    return sizeof(ShoebillDarwinVersion);
}

uint64_t
shoebill_darwin_platform_memory_size(void)
{
    return sizeof(ShoebillDarwinMemory);
}

uint64_t
shoebill_darwin_platform_cpu_size(void)
{
    return sizeof(ShoebillDarwinCPU);
}

uint64_t
shoebill_darwin_platform_cpu_ticks_size(void)
{
    return sizeof(ShoebillDarwinCPUTicks);
}

uint64_t
shoebill_darwin_platform_process_size(void)
{
    return sizeof(ShoebillDarwinProcess);
}

uint64_t
shoebill_darwin_platform_storage_size(void)
{
    return sizeof(ShoebillDarwinStorage);
}

uint64_t
shoebill_darwin_platform_file_information_size(void)
{
    return sizeof(ShoebillDarwinFileInformation);
}

uint64_t
shoebill_darwin_platform_resource_limit_size(void)
{
    return sizeof(ShoebillDarwinResourceLimit);
}

uint64_t
shoebill_darwin_platform_statistics_size(void)
{
    return sizeof(ShoebillDarwinPlatformStatistics);
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_darwin_platform_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_PLATFORM_OK:
            return "OK";

        case SB_PLATFORM_ERROR:
            return "ERROR";

        case SB_PLATFORM_INVALID:
            return "INVALID";

        case SB_PLATFORM_NOT_FOUND:
            return "NOT_FOUND";

        case SB_PLATFORM_NO_MEMORY:
            return "NO_MEMORY";

        case SB_PLATFORM_PERMISSION:
            return "PERMISSION";

        case SB_PLATFORM_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_PLATFORM_OVERFLOW:
            return "OVERFLOW";

        case SB_PLATFORM_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SB_PLATFORM_BUSY:
            return "BUSY";

        case SB_PLATFORM_INTERRUPTED:
            return "INTERRUPTED";

        case SB_PLATFORM_TIMEOUT:
            return "TIMEOUT";

        case SB_PLATFORM_UNAVAILABLE:
            return "UNAVAILABLE";

        case SB_PLATFORM_ALREADY_EXISTS:
            return "ALREADY_EXISTS";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_platform_test_architecture(void)
{
    int32_t architecture =
        shoebill_darwin_platform_architecture_id();

    return architecture == SB_PLATFORM_ARCH_ARM64 ||
           architecture == SB_PLATFORM_ARCH_X86_64;
}

static bool
sb_platform_test_pointer_size(void)
{
    return shoebill_darwin_platform_pointer_bits()
           == 64;
}

static bool
sb_platform_test_endian(void)
{
    return
        shoebill_darwin_platform_is_little_endian() &&
        !shoebill_darwin_platform_is_big_endian();
}

static bool
sb_platform_test_version_parse(void)
{
    ShoebillDarwinVersion version;

    return
        shoebill_darwin_platform_version_parse(
            "15.2.1",
            &version
        ) == SB_PLATFORM_OK &&
        version.major == 15 &&
        version.minor == 2 &&
        version.patch == 1;
}

static bool
sb_platform_test_version_short(void)
{
    ShoebillDarwinVersion version;

    return
        shoebill_darwin_platform_version_parse(
            "15",
            &version
        ) == SB_PLATFORM_OK &&
        version.major == 15 &&
        version.minor == 0 &&
        version.patch == 0;
}

static bool
sb_platform_test_version_invalid(void)
{
    ShoebillDarwinVersion version;

    return
        shoebill_darwin_platform_version_parse(
            "15..1",
            &version
        ) < 0 &&
        shoebill_darwin_platform_version_parse(
            "15.",
            &version
        ) < 0 &&
        shoebill_darwin_platform_version_parse(
            "macOS",
            &version
        ) < 0;
}

static bool
sb_platform_test_version_overflow(void)
{
    ShoebillDarwinVersion version;

    return
        shoebill_darwin_platform_version_parse(
            "4294967296",
            &version
        ) == SB_PLATFORM_OVERFLOW;
}

static bool
sb_platform_test_version_compare(void)
{
    ShoebillDarwinVersion a = {15, 2, 1};
    ShoebillDarwinVersion b = {15, 2, 0};

    return
        shoebill_darwin_platform_version_compare(
            &a,
            &b
        ) == 1 &&
        shoebill_darwin_platform_version_compare(
            &b,
            &a
        ) == -1 &&
        shoebill_darwin_platform_version_compare(
            &a,
            &a
        ) == 0;
}

static bool
sb_platform_test_clock(void)
{
    uint64_t start =
        shoebill_darwin_platform_monotonic_ns();

    if (shoebill_darwin_platform_sleep_ms(2) !=
        SB_PLATFORM_OK) {

        return false;
    }

    uint64_t end =
        shoebill_darwin_platform_monotonic_ns();

    return end > start;
}

static bool
sb_platform_test_realtime(void)
{
    return
        shoebill_darwin_platform_realtime_ns()
        > 0;
}

static bool
sb_platform_test_page_size(void)
{
    return sb_platform_power_of_two(
        shoebill_darwin_platform_page_size()
    );
}

static bool
sb_platform_test_alignment(void)
{
    uint64_t page =
        shoebill_darwin_platform_page_size();

    return page > 0 &&
        shoebill_darwin_platform_align_to_page(
            page + 1
        ) == page * 2;
}

static bool
sb_platform_test_memory(void)
{
    ShoebillDarwinMemory memory;

    return
        shoebill_darwin_platform_memory_information(
            &memory
        ) == SB_PLATFORM_OK &&
        memory.total > 0 &&
        memory.available_estimate <= memory.total;
}

static bool
sb_platform_test_memory_mapping(void)
{
    uint64_t page =
        shoebill_darwin_platform_page_size();

    uint8_t *memory =
        shoebill_darwin_platform_memory_allocate(
            page
        );

    if (!memory) {
        return false;
    }

    memory[0] = 42;
    memory[page - 1] = 84;

    bool valid =
        memory[0] == 42 &&
        memory[page - 1] == 84;

    int32_t result =
        shoebill_darwin_platform_memory_release(
            memory,
            page
        );

    return valid && result == SB_PLATFORM_OK;
}

static bool
sb_platform_test_memory_reserve(void)
{
    uint64_t page =
        shoebill_darwin_platform_page_size();

    void *memory =
        shoebill_darwin_platform_memory_reserve(
            page
        );

    if (!memory) {
        return false;
    }

    int32_t result =
        shoebill_darwin_platform_memory_protect(
            memory,
            page,
            SB_PLATFORM_PROTECTION_READ |
            SB_PLATFORM_PROTECTION_WRITE
        );

    bool valid = result == SB_PLATFORM_OK;

    if (valid) {
        ((uint8_t *)memory)[0] = 123;

        valid =
            ((uint8_t *)memory)[0] == 123;
    }

    result =
        shoebill_darwin_platform_memory_release(
            memory,
            page
        );

    return valid && result == SB_PLATFORM_OK;
}

static bool
sb_platform_test_wx(void)
{
    void *memory =
        shoebill_darwin_platform_memory_map(
            shoebill_darwin_platform_page_size(),
            SB_PLATFORM_PROTECTION_WRITE |
            SB_PLATFORM_PROTECTION_EXECUTE
        );

    return memory == NULL;
}

static bool
sb_platform_test_cpu(void)
{
    ShoebillDarwinCPU cpu;

    return
        shoebill_darwin_platform_cpu_information(
            &cpu
        ) == SB_PLATFORM_OK &&
        cpu.logical_count > 0 &&
        cpu.physical_count > 0;
}

static bool
sb_platform_test_cpu_usage(void)
{
    ShoebillDarwinCPUTicks a = {
        .user = 100,
        .system = 50,
        .idle = 150,
        .nice = 0,
        .total = 300
    };

    ShoebillDarwinCPUTicks b = {
        .user = 125,
        .system = 75,
        .idle = 200,
        .nice = 0,
        .total = 400
    };

    return
        shoebill_darwin_platform_cpu_usage_between(
            &a,
            &b
        ) == 50.0;
}

static bool
sb_platform_test_process(void)
{
    ShoebillDarwinProcess process;

    return
        shoebill_darwin_platform_process_information(
            &process
        ) == SB_PLATFORM_OK &&
        process.pid > 0 &&
        process.resident_memory > 0;
}

static bool
sb_platform_test_pid(void)
{
    return shoebill_darwin_platform_process_exists(
        shoebill_darwin_platform_pid()
    );
}

static bool
sb_platform_test_thread(void)
{
    return
        shoebill_darwin_platform_thread_id()
        != 0;
}

static bool
sb_platform_test_hostname(void)
{
    uint8_t buffer[256];

    return shoebill_darwin_platform_hostname(
        buffer,
        sizeof(buffer)
    ) > 0;
}

static bool
sb_platform_test_home(void)
{
    uint8_t buffer[SB_PLATFORM_MAX_PATH];

    return
        shoebill_darwin_platform_home_directory(
            buffer,
            sizeof(buffer)
        ) > 0 &&
        buffer[0] == '/';
}

static bool
sb_platform_test_executable(void)
{
    uint8_t buffer[SB_PLATFORM_MAX_PATH];

    return
        shoebill_darwin_platform_executable_path(
            buffer,
            sizeof(buffer)
        ) > 0 &&
        buffer[0] == '/';
}

static bool
sb_platform_test_directory(void)
{
    return shoebill_darwin_platform_is_directory(
        "/"
    );
}

static bool
sb_platform_test_storage(void)
{
    ShoebillDarwinStorage storage;

    return
        shoebill_darwin_platform_storage_information(
            "/",
            &storage
        ) == SB_PLATFORM_OK &&
        storage.total_bytes > 0 &&
        storage.free_bytes <= storage.total_bytes;
}

static bool
sb_platform_test_mounts(void)
{
    return
        shoebill_darwin_platform_mount_count()
        > 0;
}

static bool
sb_platform_test_random(void)
{
    uint8_t buffer[32];

    return
        shoebill_darwin_platform_random_bytes(
            buffer,
            sizeof(buffer)
        ) == SB_PLATFORM_OK;
}

static bool
sb_platform_test_random_range(void)
{
    for (size_t i = 0; i < 128; ++i) {
        uint64_t value;

        if (shoebill_darwin_platform_random_range(
                10,
                20,
                &value
            ) != SB_PLATFORM_OK ||
            value < 10 ||
            value > 20) {

            return false;
        }
    }

    return true;
}

static bool
sb_platform_test_uuid(void)
{
    uint8_t buffer[37];

    if (shoebill_darwin_platform_uuid(
            buffer,
            sizeof(buffer)
        ) != 36) {

        return false;
    }

    return buffer[8] == '-' &&
           buffer[13] == '-' &&
           buffer[14] == '4' &&
           buffer[18] == '-' &&
           buffer[23] == '-' &&
           buffer[36] == '\0' &&
           strchr(
               "89ab",
               buffer[19]
           ) != NULL;
}

static bool
sb_platform_test_secure_zero(void)
{
    uint8_t buffer[64];

    memset(buffer, 255, sizeof(buffer));

    shoebill_darwin_platform_secure_zero(
        buffer,
        sizeof(buffer)
    );

    for (size_t i = 0; i < sizeof(buffer); ++i) {
        if (buffer[i] != 0) {
            return false;
        }
    }

    return true;
}

static bool
sb_platform_test_resource_limit(void)
{
    ShoebillDarwinResourceLimit limit;

    return
        shoebill_darwin_platform_resource_limit(
            SB_PLATFORM_RESOURCE_OPEN_FILES,
            &limit
        ) == SB_PLATFORM_OK &&
        limit.current > 0;
}

static bool
sb_platform_test_saturating_add(void)
{
    return
        sb_platform_saturating_add(10, 20) == 30 &&
        sb_platform_saturating_add(
            UINT64_MAX,
            1
        ) == UINT64_MAX;
}

static bool
sb_platform_test_saturating_multiply(void)
{
    return
        sb_platform_saturating_multiply(10, 20)
            == 200 &&
        sb_platform_saturating_multiply(
            UINT64_MAX,
            2
        ) == UINT64_MAX;
}

static bool
sb_platform_test_capabilities(void)
{
    return shoebill_darwin_platform_has_capability(
        SB_PLATFORM_CAP_THREADS |
        SB_PLATFORM_CAP_MMAP |
        SB_PLATFORM_CAP_SECURE_RANDOM
    );
}

static bool
sb_platform_test_string(void)
{
    uint8_t buffer[16];

    return
        sb_platform_copy_string(
            "Shoebill",
            buffer,
            sizeof(buffer)
        ) == 8 &&
        strcmp(
            (const char *)buffer,
            "Shoebill"
        ) == 0;
}

static bool
sb_platform_test_string_overflow(void)
{
    uint8_t buffer[2];

    return sb_platform_copy_string(
        "Vitte",
        buffer,
        sizeof(buffer)
    ) == SB_PLATFORM_OVERFLOW;
}

static bool
sb_platform_test_abi(void)
{
    return shoebill_darwin_platform_abi_version()
           == SB_PLATFORM_ABI_VERSION;
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillDarwinPlatformTest;

static const ShoebillDarwinPlatformTest
sb_platform_tests[] = {
    {"architecture", sb_platform_test_architecture},
    {"pointer_size", sb_platform_test_pointer_size},
    {"endian", sb_platform_test_endian},
    {"version_parse", sb_platform_test_version_parse},
    {"version_short", sb_platform_test_version_short},
    {"version_invalid", sb_platform_test_version_invalid},
    {"version_overflow", sb_platform_test_version_overflow},
    {"version_compare", sb_platform_test_version_compare},
    {"clock", sb_platform_test_clock},
    {"realtime", sb_platform_test_realtime},
    {"page_size", sb_platform_test_page_size},
    {"alignment", sb_platform_test_alignment},
    {"memory", sb_platform_test_memory},
    {"memory_mapping", sb_platform_test_memory_mapping},
    {"memory_reserve", sb_platform_test_memory_reserve},
    {"write_execute", sb_platform_test_wx},
    {"cpu", sb_platform_test_cpu},
    {"cpu_usage", sb_platform_test_cpu_usage},
    {"process", sb_platform_test_process},
    {"pid", sb_platform_test_pid},
    {"thread", sb_platform_test_thread},
    {"hostname", sb_platform_test_hostname},
    {"home", sb_platform_test_home},
    {"executable", sb_platform_test_executable},
    {"directory", sb_platform_test_directory},
    {"storage", sb_platform_test_storage},
    {"mounts", sb_platform_test_mounts},
    {"random", sb_platform_test_random},
    {"random_range", sb_platform_test_random_range},
    {"uuid", sb_platform_test_uuid},
    {"secure_zero", sb_platform_test_secure_zero},
    {"resource_limit", sb_platform_test_resource_limit},
    {"saturating_add", sb_platform_test_saturating_add},
    {"saturating_multiply", sb_platform_test_saturating_multiply},
    {"capabilities", sb_platform_test_capabilities},
    {"string", sb_platform_test_string},
    {"string_overflow", sb_platform_test_string_overflow},
    {"abi", sb_platform_test_abi}
};

uint32_t
shoebill_darwin_platform_self_test_count(void)
{
    return (uint32_t)(
        sizeof(sb_platform_tests) /
        sizeof(sb_platform_tests[0])
    );
}

int32_t
shoebill_darwin_platform_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_darwin_platform_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_platform_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_darwin_platform_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_darwin_platform_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        bool passed =
            sb_platform_tests[i].function();

        printf(
            "[%s] %s\n",
            passed ? "PASS" : "FAIL",
            sb_platform_tests[i].name
        );

        if (!passed) {
            ++failures;
        }
    }

    printf(
        "\nTests: %u | Passed: %u | Failed: %d\n",
        count,
        count - (uint32_t)failures,
        failures
    );

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#if defined(SHOEBILL_DARWIN_PLATFORM_TEST_MAIN)

int main(void)
{
    if (shoebill_darwin_platform_init() !=
        SB_PLATFORM_OK) {

        fprintf(
            stderr,
            "Platform initialization failed: %s\n",
            shoebill_darwin_platform_last_error()
        );

        return EXIT_FAILURE;
    }

    printf("Shoebill Darwin Platform\n");
    printf("========================\n\n");

    printf(
        "Backend: %s\n",
        shoebill_darwin_platform_backend()
    );

    printf(
        "Architecture: %s\n",
        shoebill_darwin_platform_architecture()
    );

    printf(
        "Native architecture: %s\n",
        shoebill_darwin_platform_native_architecture()
    );

    printf(
        "ABI: %u\n",
        shoebill_darwin_platform_abi_version()
    );

    printf(
        "Pointer size: %u bits\n",
        shoebill_darwin_platform_pointer_bits()
    );

    printf(
        "CPU: %u logical / %u physical\n",
        shoebill_darwin_platform_cpu_count(),
        shoebill_darwin_platform_physical_cpu_count()
    );

    printf(
        "Memory: %.2f GiB\n",
        (double)
        shoebill_darwin_platform_total_memory() /
        (1024.0 * 1024.0 * 1024.0)
    );

    printf(
        "Page size: %llu bytes\n",
        (unsigned long long)
        shoebill_darwin_platform_page_size()
    );

    printf(
        "Rosetta: %s\n",
        shoebill_darwin_platform_is_translated()
            ? "yes"
            : "no"
    );

    printf("\n");

    int32_t failures =
        shoebill_darwin_platform_self_test_verbose();

    shoebill_darwin_platform_shutdown();

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
