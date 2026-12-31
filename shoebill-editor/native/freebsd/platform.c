// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * FreeBSD Native Platform Backend
 *
 * Language: C17
 * ABI version: 1
 *
 * Supported architectures:
 *   x86_64
 *   i386
 *   aarch64
 *   arm
 *   riscv64
 *   powerpc64
 *
 * Dependencies:
 *   FreeBSD libc
 *   POSIX
 *   pthread
 */

#if !defined(__FreeBSD__)
#error "This platform backend requires FreeBSD"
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
#include <pwd.h>
#include <grp.h>
#include <time.h>
#include <signal.h>
#include <pthread.h>
#include <locale.h>
#include <sys/types.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <sys/time.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/capsicum.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_PLATFORM_ABI_VERSION 1
#define SB_PLATFORM_MAX_PATH 4096
#define SB_PLATFORM_MAX_NAME 256
#define SB_PLATFORM_MAX_ERROR 1024
#define SB_PLATFORM_MAX_ENVIRONMENT 65536

#ifndef SHOEBILL_VERSION
#define SHOEBILL_VERSION "1.0"
#endif

/* ============================================================
 * Status codes
 * ============================================================ */

enum {
    SB_PLATFORM_OK = 0,
    SB_PLATFORM_ERROR = -1,
    SB_PLATFORM_INVALID = -2,
    SB_PLATFORM_NOT_FOUND = -3,
    SB_PLATFORM_PERMISSION = -4,
    SB_PLATFORM_NO_MEMORY = -5,
    SB_PLATFORM_UNSUPPORTED = -6,
    SB_PLATFORM_OVERFLOW = -7,
    SB_PLATFORM_BUFFER_SMALL = -8,
    SB_PLATFORM_NOT_READY = -9,
    SB_PLATFORM_BUSY = -10,
    SB_PLATFORM_INTERRUPTED = -11
};

/* ============================================================
 * Architecture identifiers
 * ============================================================ */

enum {
    SB_ARCH_UNKNOWN = 0,
    SB_ARCH_X86_64 = 1,
    SB_ARCH_I386 = 2,
    SB_ARCH_AARCH64 = 3,
    SB_ARCH_ARM = 4,
    SB_ARCH_RISCV64 = 5,
    SB_ARCH_POWERPC64 = 6,
    SB_ARCH_POWERPC = 7
};

/* ============================================================
 * Byte order
 * ============================================================ */

enum {
    SB_ENDIAN_LITTLE = 0,
    SB_ENDIAN_BIG = 1
};

/* ============================================================
 * Platform capabilities
 * ============================================================ */

enum {
    SB_CAP_POSIX          = UINT64_C(1) << 0,
    SB_CAP_THREADS        = UINT64_C(1) << 1,
    SB_CAP_KQUEUE         = UINT64_C(1) << 2,
    SB_CAP_SYSCTL         = UINT64_C(1) << 3,
    SB_CAP_MMAP           = UINT64_C(1) << 4,
    SB_CAP_PTY            = UINT64_C(1) << 5,
    SB_CAP_UNIX_SOCKET    = UINT64_C(1) << 6,
    SB_CAP_IPV4           = UINT64_C(1) << 7,
    SB_CAP_IPV6           = UINT64_C(1) << 8,
    SB_CAP_SIGNALS        = UINT64_C(1) << 9,
    SB_CAP_SHARED_LIBRARY = UINT64_C(1) << 10,
    SB_CAP_CAPSICUM       = UINT64_C(1) << 11,
    SB_CAP_JAIL           = UINT64_C(1) << 12,
    SB_CAP_MONOTONIC      = UINT64_C(1) << 13,
    SB_CAP_RANDOM         = UINT64_C(1) << 14,
    SB_CAP_PROCSTAT       = UINT64_C(1) << 15
};

/* ============================================================
 * Resource identifiers
 * ============================================================ */

enum {
    SB_RESOURCE_CPU = 0,
    SB_RESOURCE_FILE_SIZE = 1,
    SB_RESOURCE_DATA = 2,
    SB_RESOURCE_STACK = 3,
    SB_RESOURCE_CORE = 4,
    SB_RESOURCE_RSS = 5,
    SB_RESOURCE_PROCESSES = 6,
    SB_RESOURCE_OPEN_FILES = 7,
    SB_RESOURCE_MEMORY_LOCK = 8,
    SB_RESOURCE_ADDRESS_SPACE = 9
};

/* ============================================================
 * Memory protection
 * ============================================================ */

enum {
    SB_MEMORY_NONE = 0,
    SB_MEMORY_READ = 1,
    SB_MEMORY_WRITE = 2,
    SB_MEMORY_EXECUTE = 4
};

/* ============================================================
 * Directory identifiers
 * ============================================================ */

enum {
    SB_PATH_HOME = 0,
    SB_PATH_CONFIG = 1,
    SB_PATH_CACHE = 2,
    SB_PATH_DATA = 3,
    SB_PATH_STATE = 4,
    SB_PATH_TEMP = 5,
    SB_PATH_EXECUTABLE = 6,
    SB_PATH_WORKING_DIRECTORY = 7,
    SB_PATH_RUNTIME = 8,
    SB_PATH_LOGS = 9,
    SB_PATH_EXTENSIONS = 10
};

/* ============================================================
 * System information
 * ============================================================ */

typedef struct {
    uint32_t abi_version;
    uint32_t architecture;
    uint32_t pointer_bits;
    uint32_t byte_order;

    uint32_t cpu_count;
    uint32_t online_cpu_count;

    uint64_t page_size;
    uint64_t physical_memory;
    uint64_t capabilities;

    uint32_t os_version;

    bool jailed;
    bool capability_mode;
    bool graphical_session;

    char system[SB_PLATFORM_MAX_NAME];
    char release[SB_PLATFORM_MAX_NAME];
    char version[SB_PLATFORM_MAX_NAME];
    char machine[SB_PLATFORM_MAX_NAME];
    char hostname[SB_PLATFORM_MAX_NAME];
    char cpu_model[SB_PLATFORM_MAX_NAME];

} ShoebillFreeBSDPlatformInformation;

/* ============================================================
 * Memory information
 * ============================================================ */

typedef struct {
    uint64_t total;
    uint64_t free;
    uint64_t active;
    uint64_t inactive;
    uint64_t wired;
    uint64_t laundry;
    uint64_t cache;

    uint64_t available_estimate;
    uint64_t page_size;

    uint64_t page_count;
    uint64_t free_pages;
    uint64_t active_pages;
    uint64_t inactive_pages;
    uint64_t wired_pages;
    uint64_t laundry_pages;

} ShoebillFreeBSDMemoryInformation;

/* ============================================================
 * Filesystem information
 * ============================================================ */

typedef struct {
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;

    uint64_t total_nodes;
    uint64_t free_nodes;

    uint64_t block_size;
    uint64_t io_size;

    bool read_only;
    bool local;
    bool no_execute;

    char filesystem[SB_PLATFORM_MAX_NAME];
    char device[SB_PLATFORM_MAX_PATH];
    char mountpoint[SB_PLATFORM_MAX_PATH];

} ShoebillFreeBSDFilesystemInformation;

/* ============================================================
 * Process information
 * ============================================================ */

typedef struct {
    uint64_t pid;
    uint64_t parent_pid;

    uint32_t uid;
    uint32_t euid;
    uint32_t gid;
    uint32_t egid;

    uint64_t resident_peak_bytes;

    uint64_t user_cpu_ns;
    uint64_t system_cpu_ns;

    uint64_t minor_page_faults;
    uint64_t major_page_faults;

    uint64_t voluntary_context_switches;
    uint64_t involuntary_context_switches;

    uint64_t input_blocks;
    uint64_t output_blocks;

} ShoebillFreeBSDProcessInformation;

/* ============================================================
 * CPU information
 * ============================================================ */

typedef struct {
    uint64_t user;
    uint64_t nice;
    uint64_t system;
    uint64_t interrupt;
    uint64_t idle;
    uint64_t total;

} ShoebillFreeBSDCpuTicks;

/* ============================================================
 * Resource limits
 * ============================================================ */

typedef struct {
    uint64_t soft;
    uint64_t hard;

    bool soft_unlimited;
    bool hard_unlimited;

} ShoebillFreeBSDResourceLimit;

/* ============================================================
 * Platform statistics
 * ============================================================ */

typedef struct {
    uint64_t refresh_count;
    uint64_t system_queries;
    uint64_t memory_queries;
    uint64_t filesystem_queries;
    uint64_t process_queries;
    uint64_t cpu_queries;
    uint64_t environment_queries;
    uint64_t path_queries;
    uint64_t random_bytes;
    uint64_t errors;

    int64_t initialized_ns;

} ShoebillFreeBSDPlatformStatistics;

/* ============================================================
 * Global context
 * ============================================================ */

typedef struct {
    bool initialized;

    ShoebillFreeBSDPlatformInformation information;
    ShoebillFreeBSDPlatformStatistics statistics;

} ShoebillFreeBSDPlatformContext;

static ShoebillFreeBSDPlatformContext sb_platform;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char
    sb_last_error[SB_PLATFORM_MAX_ERROR];

/* ============================================================
 * Clock utilities
 * ============================================================ */

static int64_t
sb_clock_ns(clockid_t clock)
{
    struct timespec value;

    if (clock_gettime(clock, &value) < 0) {
        return -1;
    }

    if (value.tv_sec < 0 ||
        (uint64_t)value.tv_sec >
            (uint64_t)INT64_MAX / UINT64_C(1000000000)) {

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

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t
sb_error(
    int32_t status,
    int native_error,
    const char *message
)
{
    sb_last_status = status;
    sb_last_errno = native_error;

    snprintf(
        sb_last_error,
        sizeof(sb_last_error),
        "%s",
        message ? message : ""
    );

    if (status < 0) {
        ++sb_platform.statistics.errors;
    }

    return status;
}

static int32_t
sb_success(void)
{
    return sb_error(SB_PLATFORM_OK, 0, "");
}

static int32_t
sb_native_error(int error)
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

        case EACCES:
        case EPERM:
            status = SB_PLATFORM_PERMISSION;
            break;

        case ENOMEM:
            status = SB_PLATFORM_NO_MEMORY;
            break;

        case ENOSYS:
        case ENOTSUP:
            status = SB_PLATFORM_UNSUPPORTED;
            break;

        case ENAMETOOLONG:
        case EOVERFLOW:
            status = SB_PLATFORM_OVERFLOW;
            break;

        case EBUSY:
            status = SB_PLATFORM_BUSY;
            break;

        case EINTR:
            status = SB_PLATFORM_INTERRUPTED;
            break;

        default:
            status = SB_PLATFORM_ERROR;
            break;
    }

    return sb_error(status, error, strerror(error));
}

int32_t
shoebill_freebsd_platform_last_status(void)
{
    return sb_last_status;
}

int32_t
shoebill_freebsd_platform_last_errno(void)
{
    return sb_last_errno;
}

const char *
shoebill_freebsd_platform_last_error(void)
{
    return sb_last_error;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static bool
sb_copy(
    char *destination,
    size_t capacity,
    const char *source
)
{
    if (!destination || !source || capacity == 0) {
        return false;
    }

    size_t length = strlen(source);

    if (length >= capacity) {
        destination[0] = '\0';
        return false;
    }

    memcpy(destination, source, length + 1);

    return true;
}

static int64_t
sb_output(
    const char *source,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!source) {
        return SB_PLATFORM_INVALID;
    }

    size_t length = strlen(source);

    if (!destination && capacity == 0) {
        return (int64_t)length;
    }

    if (!destination || capacity <= length) {
        return SB_PLATFORM_BUFFER_SMALL;
    }

    memcpy(destination, source, length + 1);

    return (int64_t)length;
}

static bool
sb_bytes_to_string(
    const uint8_t *source,
    uint64_t length,
    char *destination,
    size_t capacity
)
{
    if (!destination ||
        length >= capacity ||
        (!source && length != 0)) {

        return false;
    }

    if (length != 0) {
        if (memchr(source, 0, (size_t)length)) {
            return false;
        }

        memcpy(destination, source, (size_t)length);
    }

    destination[length] = '\0';

    return true;
}

int64_t
shoebill_freebsd_platform_copy_last_error(
    uint8_t *output,
    uint64_t capacity
)
{
    return sb_output(sb_last_error, output, capacity);
}

/* ============================================================
 * Checked arithmetic
 * ============================================================ */

static bool
sb_multiply_u64(
    uint64_t left,
    uint64_t right,
    uint64_t *output
)
{
    if (!output) {
        return false;
    }

    if (right != 0 && left > UINT64_MAX / right) {
        return false;
    }

    *output = left * right;

    return true;
}

static uint64_t
sb_saturating_add(uint64_t left, uint64_t right)
{
    if (left > UINT64_MAX - right) {
        return UINT64_MAX;
    }

    return left + right;
}

/* ============================================================
 * Native sysctl utilities
 * ============================================================ */

static bool
sb_sysctl_u64(const char *name, uint64_t *output)
{
    if (!name || !output) {
        return false;
    }

    union {
        uint64_t wide;
        uint32_t narrow;
    } value = {0};

    size_t length = sizeof(value);

    if (sysctlbyname(
            name,
            &value,
            &length,
            NULL,
            0
        ) < 0) {

        return false;
    }

    if (length == sizeof(uint64_t)) {
        *output = value.wide;
        return true;
    }

    if (length == sizeof(uint32_t)) {
        *output = value.narrow;
        return true;
    }

    return false;
}

static bool
sb_sysctl_string(
    const char *name,
    char *output,
    size_t capacity
)
{
    if (!name || !output || capacity == 0) {
        return false;
    }

    size_t length = capacity;

    if (sysctlbyname(
            name,
            output,
            &length,
            NULL,
            0
        ) < 0) {

        output[0] = '\0';

        return false;
    }

    output[capacity - 1] = '\0';

    return true;
}

/* ============================================================
 * Public sysctl API
 * ============================================================ */

int32_t
shoebill_freebsd_platform_sysctl_u64(
    const char *name,
    uint64_t *output
)
{
    if (!name || !output) {
        return SB_PLATFORM_INVALID;
    }

    if (!sb_sysctl_u64(name, output)) {
        return sb_error(
            SB_PLATFORM_ERROR,
            errno,
            "Unable to read numeric sysctl"
        );
    }

    return sb_success();
}

int64_t
shoebill_freebsd_platform_sysctl_string(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!name ||
        (!output && capacity != 0) ||
        capacity > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    size_t length = (size_t)capacity;

    if (sysctlbyname(
            name,
            output,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length > INT64_MAX) {
        return SB_PLATFORM_OVERFLOW;
    }

    /*
     * Returns the native byte count.
     * For string sysctls this normally includes NUL.
     */

    return (int64_t)length;
}

int64_t
shoebill_freebsd_platform_sysctl_raw(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    return shoebill_freebsd_platform_sysctl_string(
        name,
        output,
        capacity
    );
}

/* ============================================================
 * Architecture
 * ============================================================ */

uint32_t
shoebill_freebsd_platform_architecture_id(void)
{
#if defined(__amd64__) || defined(__x86_64__)
    return SB_ARCH_X86_64;
#elif defined(__i386__)
    return SB_ARCH_I386;
#elif defined(__aarch64__)
    return SB_ARCH_AARCH64;
#elif defined(__arm__)
    return SB_ARCH_ARM;
#elif defined(__riscv) && __riscv_xlen == 64
    return SB_ARCH_RISCV64;
#elif defined(__powerpc64__)
    return SB_ARCH_POWERPC64;
#elif defined(__powerpc__)
    return SB_ARCH_POWERPC;
#else
    return SB_ARCH_UNKNOWN;
#endif
}

const char *
shoebill_freebsd_platform_architecture(void)
{
    switch (shoebill_freebsd_platform_architecture_id()) {
        case SB_ARCH_X86_64:
            return "x86_64";

        case SB_ARCH_I386:
            return "i386";

        case SB_ARCH_AARCH64:
            return "aarch64";

        case SB_ARCH_ARM:
            return "arm";

        case SB_ARCH_RISCV64:
            return "riscv64";

        case SB_ARCH_POWERPC64:
            return "powerpc64";

        case SB_ARCH_POWERPC:
            return "powerpc";

        default:
            return "unknown";
    }
}

uint32_t
shoebill_freebsd_platform_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

uint32_t
shoebill_freebsd_platform_byte_order(void)
{
    const uint16_t value = 1;

    const uint8_t *bytes =
        (const uint8_t *)&value;

    return bytes[0] == 1
        ? SB_ENDIAN_LITTLE
        : SB_ENDIAN_BIG;
}

bool
shoebill_freebsd_platform_is_64bit(void)
{
    return sizeof(void *) == 8;
}

bool
shoebill_freebsd_platform_is_32bit(void)
{
    return sizeof(void *) == 4;
}

bool
shoebill_freebsd_platform_is_little_endian(void)
{
    return shoebill_freebsd_platform_byte_order() ==
           SB_ENDIAN_LITTLE;
}

/* ============================================================
 * CPU information
 * ============================================================ */

uint32_t
shoebill_freebsd_platform_cpu_count(void)
{
    long count = sysconf(_SC_NPROCESSORS_CONF);

    if (count < 1) {
        return 1;
    }

    return count > UINT32_MAX
        ? UINT32_MAX
        : (uint32_t)count;
}

uint32_t
shoebill_freebsd_platform_online_cpu_count(void)
{
    long count = sysconf(_SC_NPROCESSORS_ONLN);

    if (count < 1) {
        return 1;
    }

    return count > UINT32_MAX
        ? UINT32_MAX
        : (uint32_t)count;
}

uint32_t
shoebill_freebsd_platform_worker_count(void)
{
    uint32_t count =
        shoebill_freebsd_platform_online_cpu_count();

    return count > 1 ? count - 1 : 1;
}

int64_t
shoebill_freebsd_platform_cpu_model(
    uint8_t *output,
    uint64_t capacity
)
{
    char model[SB_PLATFORM_MAX_NAME];

    if (!sb_sysctl_string(
            "hw.model",
            model,
            sizeof(model)
        )) {

        return sb_native_error(errno);
    }

    return sb_output(model, output, capacity);
}

uint64_t
shoebill_freebsd_platform_cpu_frequency_mhz(void)
{
    uint64_t frequency = 0;

    if (sb_sysctl_u64(
            "dev.cpu.0.freq",
            &frequency
        )) {

        return frequency;
    }

    if (sb_sysctl_u64("hw.clockrate", &frequency)) {
        return frequency;
    }

    return 0;
}

uint64_t
shoebill_freebsd_platform_page_size(void)
{
    long value = sysconf(_SC_PAGESIZE);

    return value > 0 ? (uint64_t)value : 0;
}

/* ============================================================
 * CPU utilization
 * ============================================================ */

int32_t
shoebill_freebsd_platform_cpu_ticks(
    ShoebillFreeBSDCpuTicks *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    long ticks[5] = {0};

    size_t length = sizeof(ticks);

    if (sysctlbyname(
            "kern.cp_time",
            ticks,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length != sizeof(ticks)) {
        return SB_PLATFORM_UNSUPPORTED;
    }

    output->user = (unsigned long)ticks[0];
    output->nice = (unsigned long)ticks[1];
    output->system = (unsigned long)ticks[2];
    output->interrupt = (unsigned long)ticks[3];
    output->idle = (unsigned long)ticks[4];

    output->total = 0;

    output->total = sb_saturating_add(
        output->total, output->user
    );

    output->total = sb_saturating_add(
        output->total, output->nice
    );

    output->total = sb_saturating_add(
        output->total, output->system
    );

    output->total = sb_saturating_add(
        output->total, output->interrupt
    );

    output->total = sb_saturating_add(
        output->total, output->idle
    );

    ++sb_platform.statistics.cpu_queries;

    return sb_success();
}

double
shoebill_freebsd_platform_cpu_usage(
    const ShoebillFreeBSDCpuTicks *previous,
    const ShoebillFreeBSDCpuTicks *current
)
{
    if (!previous || !current) {
        return -1.0;
    }

    if (current->total <= previous->total ||
        current->idle < previous->idle) {

        return -1.0;
    }

    uint64_t total =
        current->total - previous->total;

    uint64_t idle =
        current->idle - previous->idle;

    if (idle > total) {
        return -1.0;
    }

    return 100.0 *
        (double)(total - idle) /
        (double)total;
}

int32_t
shoebill_freebsd_platform_load_average(
    double *one,
    double *five,
    double *fifteen
)
{
    if (!one || !five || !fifteen) {
        return SB_PLATFORM_INVALID;
    }

    double values[3];

    if (getloadavg(values, 3) != 3) {
        return SB_PLATFORM_ERROR;
    }

    *one = values[0];
    *five = values[1];
    *fifteen = values[2];

    return SB_PLATFORM_OK;
}

/* ============================================================
 * System memory
 * ============================================================ */

uint64_t
shoebill_freebsd_platform_physical_memory(void)
{
    uint64_t value = 0;

    sb_sysctl_u64("hw.physmem", &value);

    return value;
}

static uint64_t
sb_memory_pages(const char *name)
{
    uint64_t value = 0;

    sb_sysctl_u64(name, &value);

    return value;
}

static uint64_t
sb_pages_to_bytes(uint64_t pages, uint64_t page_size)
{
    uint64_t result;

    if (!sb_multiply_u64(pages, page_size, &result)) {
        return UINT64_MAX;
    }

    return result;
}

int32_t
shoebill_freebsd_platform_memory_information(
    ShoebillFreeBSDMemoryInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->page_size =
        shoebill_freebsd_platform_page_size();

    output->total =
        shoebill_freebsd_platform_physical_memory();

    if (output->page_size == 0 ||
        output->total == 0) {

        return SB_PLATFORM_ERROR;
    }

    output->page_count =
        sb_memory_pages("vm.stats.vm.v_page_count");

    output->free_pages =
        sb_memory_pages("vm.stats.vm.v_free_count");

    output->active_pages =
        sb_memory_pages("vm.stats.vm.v_active_count");

    output->inactive_pages =
        sb_memory_pages("vm.stats.vm.v_inactive_count");

    output->wired_pages =
        sb_memory_pages("vm.stats.vm.v_wire_count");

    output->laundry_pages =
        sb_memory_pages("vm.stats.vm.v_laundry_count");

    uint64_t cache_pages =
        sb_memory_pages("vm.stats.vm.v_cache_count");

    output->free = sb_pages_to_bytes(
        output->free_pages,
        output->page_size
    );

    output->active = sb_pages_to_bytes(
        output->active_pages,
        output->page_size
    );

    output->inactive = sb_pages_to_bytes(
        output->inactive_pages,
        output->page_size
    );

    output->wired = sb_pages_to_bytes(
        output->wired_pages,
        output->page_size
    );

    output->laundry = sb_pages_to_bytes(
        output->laundry_pages,
        output->page_size
    );

    output->cache = sb_pages_to_bytes(
        cache_pages,
        output->page_size
    );

    /*
     * Estimate only.
     * FreeBSD does not expose Linux MemAvailable semantics.
     */

    output->available_estimate = sb_saturating_add(
        output->free,
        output->inactive
    );

    output->available_estimate = sb_saturating_add(
        output->available_estimate,
        output->cache
    );

    if (output->available_estimate > output->total) {
        output->available_estimate = output->total;
    }

    ++sb_platform.statistics.memory_queries;

    return sb_success();
}

uint64_t
shoebill_freebsd_platform_available_memory(void)
{
    ShoebillFreeBSDMemoryInformation information;

    if (shoebill_freebsd_platform_memory_information(
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return information.available_estimate;
}

uint64_t
shoebill_freebsd_platform_free_memory(void)
{
    ShoebillFreeBSDMemoryInformation information;

    if (shoebill_freebsd_platform_memory_information(
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return information.free;
}

double
shoebill_freebsd_platform_memory_usage(void)
{
    ShoebillFreeBSDMemoryInformation information;

    if (shoebill_freebsd_platform_memory_information(
            &information
        ) != SB_PLATFORM_OK) {

        return -1.0;
    }

    return 100.0 *
        (double)(
            information.total -
            information.available_estimate
        ) /
        (double)information.total;
}

/* ============================================================
 * Virtual memory
 * ============================================================ */

static int
sb_memory_protection(uint32_t protection)
{
    if (protection & ~UINT32_C(7)) {
        return -1;
    }

    int native = PROT_NONE;

    if (protection & SB_MEMORY_READ)
        native |= PROT_READ;

    if (protection & SB_MEMORY_WRITE)
        native |= PROT_WRITE;

    if (protection & SB_MEMORY_EXECUTE)
        native |= PROT_EXEC;

    return native;
}

void *
shoebill_freebsd_platform_memory_map(
    uint64_t length,
    uint32_t protection
)
{
    int native = sb_memory_protection(protection);

    if (length == 0 ||
        length > SIZE_MAX ||
        native < 0) {

        sb_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Invalid memory mapping"
        );

        return NULL;
    }

    /*
     * Enforce W^X: never create writable executable memory.
     */

    if ((protection & SB_MEMORY_WRITE) &&
        (protection & SB_MEMORY_EXECUTE)) {

        sb_error(
            SB_PLATFORM_PERMISSION,
            EPERM,
            "Writable executable mapping rejected"
        );

        return NULL;
    }

    void *memory = mmap(
        NULL,
        (size_t)length,
        native,
        MAP_PRIVATE | MAP_ANON,
        -1,
        0
    );

    if (memory == MAP_FAILED) {
        sb_native_error(errno);
        return NULL;
    }

    sb_success();

    return memory;
}

int32_t
shoebill_freebsd_platform_memory_unmap(
    void *memory,
    uint64_t length
)
{
    if (!memory ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munmap(memory, (size_t)length) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

int32_t
shoebill_freebsd_platform_memory_protect(
    void *memory,
    uint64_t length,
    uint32_t protection
)
{
    int native = sb_memory_protection(protection);

    if (!memory ||
        length == 0 ||
        length > SIZE_MAX ||
        native < 0) {

        return SB_PLATFORM_INVALID;
    }

    if ((protection & SB_MEMORY_WRITE) &&
        (protection & SB_MEMORY_EXECUTE)) {

        return SB_PLATFORM_PERMISSION;
    }

    if (mprotect(
            memory,
            (size_t)length,
            native
        ) < 0) {

        return sb_native_error(errno);
    }

    return sb_success();
}

int32_t
shoebill_freebsd_platform_memory_lock(
    void *memory,
    uint64_t length
)
{
    if (!memory ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (mlock(memory, (size_t)length) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

int32_t
shoebill_freebsd_platform_memory_unlock(
    void *memory,
    uint64_t length
)
{
    if (!memory ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munlock(memory, (size_t)length) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

/* ============================================================
 * Filesystem information
 * ============================================================ */

int32_t
shoebill_freebsd_platform_filesystem_information(
    const char *path,
    ShoebillFreeBSDFilesystemInformation *output
)
{
    if (!path || !path[0] || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct statfs information;

    if (statfs(path, &information) < 0) {
        return sb_native_error(errno);
    }

    memset(output, 0, sizeof(*output));

    output->block_size = information.f_bsize;
    output->io_size = information.f_iosize;

    uint64_t available_blocks =
        information.f_bavail > 0
            ? (uint64_t)information.f_bavail
            : 0;

    if (!sb_multiply_u64(
            information.f_blocks,
            information.f_bsize,
            &output->total_bytes
        ) ||
        !sb_multiply_u64(
            information.f_bfree,
            information.f_bsize,
            &output->free_bytes
        ) ||
        !sb_multiply_u64(
            available_blocks,
            information.f_bsize,
            &output->available_bytes
        )) {

        return SB_PLATFORM_OVERFLOW;
    }

    output->total_nodes = information.f_files;

    output->free_nodes =
        information.f_ffree > 0
            ? (uint64_t)information.f_ffree
            : 0;

    output->read_only =
        (information.f_flags & MNT_RDONLY) != 0;

    output->local =
        (information.f_flags & MNT_LOCAL) != 0;

    output->no_execute =
        (information.f_flags & MNT_NOEXEC) != 0;

    if (!sb_copy(
            output->filesystem,
            sizeof(output->filesystem),
            information.f_fstypename
        ) ||
        !sb_copy(
            output->device,
            sizeof(output->device),
            information.f_mntfromname
        ) ||
        !sb_copy(
            output->mountpoint,
            sizeof(output->mountpoint),
            information.f_mntonname
        )) {

        return SB_PLATFORM_OVERFLOW;
    }

    ++sb_platform.statistics.filesystem_queries;

    return sb_success();
}

uint64_t
shoebill_freebsd_platform_disk_total(
    const char *path
)
{
    ShoebillFreeBSDFilesystemInformation information;

    if (shoebill_freebsd_platform_filesystem_information(
            path,
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return information.total_bytes;
}

uint64_t
shoebill_freebsd_platform_disk_available(
    const char *path
)
{
    ShoebillFreeBSDFilesystemInformation information;

    if (shoebill_freebsd_platform_filesystem_information(
            path,
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return information.available_bytes;
}

double
shoebill_freebsd_platform_disk_usage(
    const char *path
)
{
    ShoebillFreeBSDFilesystemInformation information;

    if (shoebill_freebsd_platform_filesystem_information(
            path,
            &information
        ) != SB_PLATFORM_OK ||
        information.total_bytes == 0 ||
        information.free_bytes > information.total_bytes) {

        return -1.0;
    }

    return 100.0 *
        (double)(
            information.total_bytes -
            information.free_bytes
        ) /
        (double)information.total_bytes;
}

bool
shoebill_freebsd_platform_filesystem_is_read_only(
    const char *path
)
{
    ShoebillFreeBSDFilesystemInformation information;

    return shoebill_freebsd_platform_filesystem_information(
        path,
        &information
    ) == SB_PLATFORM_OK && information.read_only;
}

/* ============================================================
 * Mount table
 * ============================================================ */

int32_t
shoebill_freebsd_platform_mount_count(void)
{
    int count = getfsstat(NULL, 0, MNT_NOWAIT);

    if (count < 0) {
        return sb_native_error(errno);
    }

    return count;
}

int64_t
shoebill_freebsd_platform_mount_path(
    uint32_t index,
    uint8_t *output,
    uint64_t capacity
)
{
    int count = getfsstat(NULL, 0, MNT_NOWAIT);

    if (count < 0) {
        return sb_native_error(errno);
    }

    if (index >= (uint32_t)count) {
        return SB_PLATFORM_NOT_FOUND;
    }

    if ((size_t)count >
        LONG_MAX / sizeof(struct statfs)) {

        return SB_PLATFORM_OVERFLOW;
    }

    struct statfs *mounts = calloc(
        (size_t)count,
        sizeof(*mounts)
    );

    if (!mounts) {
        return SB_PLATFORM_NO_MEMORY;
    }

    int received = getfsstat(
        mounts,
        (long)((size_t)count * sizeof(*mounts)),
        MNT_NOWAIT
    );

    if (received < 0) {
        int error = errno;

        free(mounts);

        return sb_native_error(error);
    }

    int64_t result = SB_PLATFORM_NOT_FOUND;

    if (index < (uint32_t)received) {
        result = sb_output(
            mounts[index].f_mntonname,
            output,
            capacity
        );
    }

    free(mounts);

    return result;
}

/* ============================================================
 * Process information
 * ============================================================ */

uint64_t
shoebill_freebsd_platform_pid(void)
{
    return (uint64_t)getpid();
}

uint64_t
shoebill_freebsd_platform_parent_pid(void)
{
    return (uint64_t)getppid();
}

uint32_t
shoebill_freebsd_platform_uid(void)
{
    return (uint32_t)getuid();
}

uint32_t
shoebill_freebsd_platform_euid(void)
{
    return (uint32_t)geteuid();
}

uint32_t
shoebill_freebsd_platform_gid(void)
{
    return (uint32_t)getgid();
}

uint32_t
shoebill_freebsd_platform_egid(void)
{
    return (uint32_t)getegid();
}

bool
shoebill_freebsd_platform_is_root(void)
{
    return geteuid() == 0;
}

static uint64_t
sb_timeval_ns(struct timeval value)
{
    if (value.tv_sec < 0 || value.tv_usec < 0) {
        return 0;
    }

    uint64_t seconds;

    if (!sb_multiply_u64(
            (uint64_t)value.tv_sec,
            UINT64_C(1000000000),
            &seconds
        )) {

        return UINT64_MAX;
    }

    return sb_saturating_add(
        seconds,
        (uint64_t)value.tv_usec * UINT64_C(1000)
    );
}

int32_t
shoebill_freebsd_platform_process_information(
    ShoebillFreeBSDProcessInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) < 0) {
        return sb_native_error(errno);
    }

    memset(output, 0, sizeof(*output));

    output->pid = getpid();
    output->parent_pid = getppid();

    output->uid = getuid();
    output->euid = geteuid();
    output->gid = getgid();
    output->egid = getegid();

    output->resident_peak_bytes =
        usage.ru_maxrss > 0
            ? (uint64_t)usage.ru_maxrss * UINT64_C(1024)
            : 0;

    output->user_cpu_ns =
        sb_timeval_ns(usage.ru_utime);

    output->system_cpu_ns =
        sb_timeval_ns(usage.ru_stime);

    output->minor_page_faults = usage.ru_minflt;
    output->major_page_faults = usage.ru_majflt;

    output->voluntary_context_switches =
        usage.ru_nvcsw;

    output->involuntary_context_switches =
        usage.ru_nivcsw;

    output->input_blocks = usage.ru_inblock;
    output->output_blocks = usage.ru_oublock;

    ++sb_platform.statistics.process_queries;

    return sb_success();
}

uint64_t
shoebill_freebsd_platform_process_peak_memory(void)
{
    ShoebillFreeBSDProcessInformation information;

    if (shoebill_freebsd_platform_process_information(
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return information.resident_peak_bytes;
}

uint64_t
shoebill_freebsd_platform_process_cpu_time_ns(void)
{
    ShoebillFreeBSDProcessInformation information;

    if (shoebill_freebsd_platform_process_information(
            &information
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return sb_saturating_add(
        information.user_cpu_ns,
        information.system_cpu_ns
    );
}

/* ============================================================
 * Thread information
 * ============================================================ */

uint64_t
shoebill_freebsd_platform_thread_id(void)
{
    return (uint64_t)pthread_getthreadid_np();
}

int64_t
shoebill_freebsd_platform_thread_cpu_time_ns(void)
{
    return sb_clock_ns(CLOCK_THREAD_CPUTIME_ID);
}

int32_t
shoebill_freebsd_platform_set_thread_name(
    const char *name
)
{
    if (!name || !name[0]) {
        return SB_PLATFORM_INVALID;
    }

    pthread_set_name_np(
        pthread_self(),
        name
    );

    /*
     * The FreeBSD legacy interface returns void.
     * The kernel may truncate long thread names.
     */

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Resource limits
 * ============================================================ */

static int
sb_resource_native(int32_t resource)
{
    switch (resource) {
        case SB_RESOURCE_CPU:
            return RLIMIT_CPU;

        case SB_RESOURCE_FILE_SIZE:
            return RLIMIT_FSIZE;

        case SB_RESOURCE_DATA:
            return RLIMIT_DATA;

        case SB_RESOURCE_STACK:
            return RLIMIT_STACK;

        case SB_RESOURCE_CORE:
            return RLIMIT_CORE;

        case SB_RESOURCE_RSS:
            return RLIMIT_RSS;

        case SB_RESOURCE_PROCESSES:
            return RLIMIT_NPROC;

        case SB_RESOURCE_OPEN_FILES:
            return RLIMIT_NOFILE;

        case SB_RESOURCE_MEMORY_LOCK:
            return RLIMIT_MEMLOCK;

        case SB_RESOURCE_ADDRESS_SPACE:
            return RLIMIT_AS;

        default:
            return -1;
    }
}

int32_t
shoebill_freebsd_platform_resource_limit(
    int32_t resource,
    ShoebillFreeBSDResourceLimit *output
)
{
    int native = sb_resource_native(resource);

    if (native < 0 || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) < 0) {
        return sb_native_error(errno);
    }

    output->soft_unlimited =
        limit.rlim_cur == RLIM_INFINITY;

    output->hard_unlimited =
        limit.rlim_max == RLIM_INFINITY;

    output->soft = output->soft_unlimited
        ? UINT64_MAX
        : (uint64_t)limit.rlim_cur;

    output->hard = output->hard_unlimited
        ? UINT64_MAX
        : (uint64_t)limit.rlim_max;

    return sb_success();
}

int32_t
shoebill_freebsd_platform_set_soft_limit(
    int32_t resource,
    uint64_t value
)
{
    int native = sb_resource_native(resource);

    if (native < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) < 0) {
        return sb_native_error(errno);
    }

    rlim_t requested;

    if (value == UINT64_MAX) {
        requested = RLIM_INFINITY;

    } else {
        requested = (rlim_t)value;

        if ((uint64_t)requested != value ||
            requested == RLIM_INFINITY) {

            return SB_PLATFORM_OVERFLOW;
        }
    }

    if (limit.rlim_max != RLIM_INFINITY &&
        (requested == RLIM_INFINITY ||
         requested > limit.rlim_max)) {

        return SB_PLATFORM_PERMISSION;
    }

    limit.rlim_cur = requested;

    if (setrlimit(native, &limit) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

uint64_t
shoebill_freebsd_platform_open_file_limit(void)
{
    ShoebillFreeBSDResourceLimit limit;

    if (shoebill_freebsd_platform_resource_limit(
            SB_RESOURCE_OPEN_FILES,
            &limit
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return limit.soft;
}

uint64_t
shoebill_freebsd_platform_stack_limit(void)
{
    ShoebillFreeBSDResourceLimit limit;

    if (shoebill_freebsd_platform_resource_limit(
            SB_RESOURCE_STACK,
            &limit
        ) != SB_PLATFORM_OK) {

        return 0;
    }

    return limit.soft;
}

/* ============================================================
 * Environment management
 * ============================================================ */

static bool
sb_environment_name_valid(const char *name)
{
    return name &&
           name[0] &&
           !strchr(name, '=');
}

int64_t
shoebill_freebsd_platform_environment_get(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_environment_name_valid(name)) {
        return SB_PLATFORM_INVALID;
    }

    ++sb_platform.statistics.environment_queries;

    const char *value = getenv(name);

    if (!value) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_output(value, output, capacity);
}

bool
shoebill_freebsd_platform_environment_has(
    const char *name
)
{
    return sb_environment_name_valid(name) &&
           getenv(name) != NULL;
}

int32_t
shoebill_freebsd_platform_environment_set(
    const char *name,
    const char *value,
    bool overwrite
)
{
    if (!sb_environment_name_valid(name) || !value) {
        return SB_PLATFORM_INVALID;
    }

    if (setenv(name, value, overwrite ? 1 : 0) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

int32_t
shoebill_freebsd_platform_environment_unset(
    const char *name
)
{
    if (!sb_environment_name_valid(name)) {
        return SB_PLATFORM_INVALID;
    }

    if (unsetenv(name) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

int64_t
shoebill_freebsd_platform_environment_get_bytes(
    const uint8_t *name,
    uint64_t name_length,
    uint8_t *output,
    uint64_t capacity
)
{
    char buffer[SB_PLATFORM_MAX_NAME];

    if (!sb_bytes_to_string(
            name,
            name_length,
            buffer,
            sizeof(buffer)
        )) {

        return SB_PLATFORM_INVALID;
    }

    return shoebill_freebsd_platform_environment_get(
        buffer,
        output,
        capacity
    );
}

/* ============================================================
 * Path management
 * ============================================================ */

static bool
sb_absolute_path(const char *path)
{
    return path && path[0] == '/';
}

static bool
sb_join_path(
    char *output,
    size_t capacity,
    const char *left,
    const char *right
)
{
    if (!output ||
        !left ||
        !left[0] ||
        !right ||
        !right[0]) {

        return false;
    }

    size_t length = strlen(left);

    while (*right == '/') {
        ++right;
    }

    int result = snprintf(
        output,
        capacity,
        "%s%s%s",
        left,
        left[length - 1] == '/' ? "" : "/",
        right
    );

    return result >= 0 &&
           (size_t)result < capacity;
}

static int32_t
sb_home_directory(char *output, size_t capacity)
{
    const char *home = getenv("HOME");

    if (sb_absolute_path(home)) {
        return sb_copy(output, capacity, home)
            ? SB_PLATFORM_OK
            : SB_PLATFORM_OVERFLOW;
    }

    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int error = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (error != 0) {
        return sb_native_error(error);
    }

    if (!result || !sb_absolute_path(entry.pw_dir)) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_copy(output, capacity, entry.pw_dir)
        ? SB_PLATFORM_OK
        : SB_PLATFORM_OVERFLOW;
}

static int32_t
sb_xdg_directory(
    const char *variable,
    const char *fallback,
    char *output,
    size_t capacity
)
{
    const char *value = getenv(variable);

    if (sb_absolute_path(value)) {
        return sb_copy(output, capacity, value)
            ? SB_PLATFORM_OK
            : SB_PLATFORM_OVERFLOW;
    }

    char home[SB_PLATFORM_MAX_PATH];

    int32_t status = sb_home_directory(
        home,
        sizeof(home)
    );

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    return sb_join_path(
        output,
        capacity,
        home,
        fallback
    )
        ? SB_PLATFORM_OK
        : SB_PLATFORM_OVERFLOW;
}

static int32_t
sb_executable_path(
    char *output,
    size_t capacity
)
{
    int mib[4] = {
        CTL_KERN,
        KERN_PROC,
        KERN_PROC_PATHNAME,
        -1
    };

    size_t length = capacity;

    if (sysctl(
            mib,
            4,
            output,
            &length,
            NULL,
            0
        ) < 0) {

        return sb_native_error(errno);
    }

    if (length == 0 ||
        length > capacity ||
        output[0] == '\0') {

        return SB_PLATFORM_NOT_FOUND;
    }

    output[capacity - 1] = '\0';

    return SB_PLATFORM_OK;
}

static int32_t
sb_runtime_directory(
    char *output,
    size_t capacity
)
{
    const char *path = getenv("XDG_RUNTIME_DIR");

    if (!sb_absolute_path(path)) {
        return SB_PLATFORM_NOT_FOUND;
    }

    struct stat information;

    if (lstat(path, &information) < 0) {
        return sb_native_error(errno);
    }

    if (!S_ISDIR(information.st_mode) ||
        information.st_uid != getuid() ||
        (information.st_mode & 0777) != 0700) {

        return SB_PLATFORM_PERMISSION;
    }

    return sb_copy(output, capacity, path)
        ? SB_PLATFORM_OK
        : SB_PLATFORM_OVERFLOW;
}

static int32_t
sb_application_directory(
    const char *variable,
    const char *fallback,
    const char *suffix,
    char *output,
    size_t capacity
)
{
    char base[SB_PLATFORM_MAX_PATH];

    int32_t status = sb_xdg_directory(
        variable,
        fallback,
        base,
        sizeof(base)
    );

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    return sb_join_path(
        output,
        capacity,
        base,
        suffix
    )
        ? SB_PLATFORM_OK
        : SB_PLATFORM_OVERFLOW;
}

int64_t
shoebill_freebsd_platform_path(
    int32_t identifier,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_PLATFORM_MAX_PATH];

    int32_t status;

    switch (identifier) {
        case SB_PATH_HOME:
            status = sb_home_directory(
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_CONFIG:
            status = sb_application_directory(
                "XDG_CONFIG_HOME",
                ".config",
                "shoebill",
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_CACHE:
            status = sb_application_directory(
                "XDG_CACHE_HOME",
                ".cache",
                "shoebill",
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_DATA:
            status = sb_application_directory(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill",
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_STATE:
            status = sb_application_directory(
                "XDG_STATE_HOME",
                ".local/state",
                "shoebill",
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_TEMP: {
            const char *temporary = getenv("TMPDIR");

            if (!sb_absolute_path(temporary)) {
                temporary = "/tmp";
            }

            status = sb_copy(
                path,
                sizeof(path),
                temporary
            )
                ? SB_PLATFORM_OK
                : SB_PLATFORM_OVERFLOW;

            break;
        }

        case SB_PATH_EXECUTABLE:
            status = sb_executable_path(
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_WORKING_DIRECTORY:
            status = getcwd(path, sizeof(path))
                ? SB_PLATFORM_OK
                : sb_native_error(errno);
            break;

        case SB_PATH_RUNTIME:
            status = sb_runtime_directory(
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_LOGS:
            status = sb_application_directory(
                "XDG_STATE_HOME",
                ".local/state",
                "shoebill/logs",
                path,
                sizeof(path)
            );
            break;

        case SB_PATH_EXTENSIONS:
            status = sb_application_directory(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill/extensions",
                path,
                sizeof(path)
            );
            break;

        default:
            return SB_PLATFORM_INVALID;
    }

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    ++sb_platform.statistics.path_queries;

    return sb_output(path, output, capacity);
}

int64_t
shoebill_freebsd_platform_realpath(
    const char *path,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!path || !path[0]) {
        return SB_PLATFORM_INVALID;
    }

    char *resolved = realpath(path, NULL);

    if (!resolved) {
        return sb_native_error(errno);
    }

    int64_t result = sb_output(
        resolved,
        output,
        capacity
    );

    free(resolved);

    return result;
}

int32_t
shoebill_freebsd_platform_change_directory(
    const char *path
)
{
    if (!path || !path[0]) {
        return SB_PLATFORM_INVALID;
    }

    if (chdir(path) < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

/* ============================================================
 * File access
 * ============================================================ */

bool
shoebill_freebsd_platform_file_exists(
    const char *path
)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0;
}

bool
shoebill_freebsd_platform_is_file(
    const char *path
)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISREG(information.st_mode);
}

bool
shoebill_freebsd_platform_is_directory(
    const char *path
)
{
    struct stat information;

    return path &&
           stat(path, &information) == 0 &&
           S_ISDIR(information.st_mode);
}

bool
shoebill_freebsd_platform_is_symlink(
    const char *path
)
{
    struct stat information;

    return path &&
           lstat(path, &information) == 0 &&
           S_ISLNK(information.st_mode);
}

bool
shoebill_freebsd_platform_is_readable(
    const char *path
)
{
    return path && access(path, R_OK) == 0;
}

bool
shoebill_freebsd_platform_is_writable(
    const char *path
)
{
    return path && access(path, W_OK) == 0;
}

bool
shoebill_freebsd_platform_is_executable(
    const char *path
)
{
    return shoebill_freebsd_platform_is_file(path) &&
           access(path, X_OK) == 0;
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

int64_t
shoebill_freebsd_platform_find_executable(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!name || !name[0]) {
        return SB_PLATFORM_INVALID;
    }

    if (strchr(name, '/')) {
        if (!sb_absolute_path(name) ||
            !shoebill_freebsd_platform_is_executable(name)) {

            return SB_PLATFORM_NOT_FOUND;
        }

        return sb_output(name, output, capacity);
    }

    const char *path = getenv("PATH");

    if (!path) {
        path =
            "/usr/local/bin:"
            "/usr/bin:"
            "/bin:"
            "/usr/local/sbin:"
            "/usr/sbin:"
            "/sbin";
    }

    const char *cursor = path;

    while (*cursor) {
        const char *separator = strchr(cursor, ':');

        size_t length = separator
            ? (size_t)(separator - cursor)
            : strlen(cursor);

        if (length > 0 &&
            length < SB_PLATFORM_MAX_PATH &&
            cursor[0] == '/') {

            char directory[SB_PLATFORM_MAX_PATH];
            char candidate[SB_PLATFORM_MAX_PATH];

            memcpy(directory, cursor, length);
            directory[length] = '\0';

            if (sb_join_path(
                    candidate,
                    sizeof(candidate),
                    directory,
                    name
                ) &&
                shoebill_freebsd_platform_is_executable(
                    candidate
                )) {

                return sb_output(
                    candidate,
                    output,
                    capacity
                );
            }
        }

        if (!separator) {
            break;
        }

        cursor = separator + 1;
    }

    return SB_PLATFORM_NOT_FOUND;
}

bool
shoebill_freebsd_platform_has_command(
    const char *name
)
{
    return shoebill_freebsd_platform_find_executable(
        name,
        NULL,
        0
    ) >= 0;
}

bool
shoebill_freebsd_platform_has_vitte(void)
{
    return shoebill_freebsd_platform_has_command("vitte") ||
           shoebill_freebsd_platform_has_command("vittec");
}

bool
shoebill_freebsd_platform_has_llvm(void)
{
    return shoebill_freebsd_platform_has_command("llvm-config");
}

bool
shoebill_freebsd_platform_has_git(void)
{
    return shoebill_freebsd_platform_has_command("git");
}

bool
shoebill_freebsd_platform_has_clang(void)
{
    return shoebill_freebsd_platform_has_command("clang");
}

bool
shoebill_freebsd_platform_has_gcc(void)
{
    return shoebill_freebsd_platform_has_command("gcc");
}

bool
shoebill_freebsd_platform_has_lldb(void)
{
    return shoebill_freebsd_platform_has_command("lldb");
}

bool
shoebill_freebsd_platform_has_gdb(void)
{
    return shoebill_freebsd_platform_has_command("gdb");
}

bool
shoebill_freebsd_platform_has_make(void)
{
    return shoebill_freebsd_platform_has_command("make");
}

bool
shoebill_freebsd_platform_has_gmake(void)
{
    return shoebill_freebsd_platform_has_command("gmake");
}

bool
shoebill_freebsd_platform_has_pkg(void)
{
    return shoebill_freebsd_platform_has_command("pkg");
}

/* ============================================================
 * User identity
 * ============================================================ */

int64_t
shoebill_freebsd_platform_username(
    uint8_t *output,
    uint64_t capacity
)
{
    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int error = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (error != 0) {
        return sb_native_error(error);
    }

    if (!result || !entry.pw_name) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_output(entry.pw_name, output, capacity);
}

int64_t
shoebill_freebsd_platform_groupname(
    uint8_t *output,
    uint64_t capacity
)
{
    struct group entry;
    struct group *result = NULL;

    char buffer[16384];

    int error = getgrgid_r(
        getgid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (error != 0) {
        return sb_native_error(error);
    }

    if (!result || !entry.gr_name) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_output(entry.gr_name, output, capacity);
}

int64_t
shoebill_freebsd_platform_shell(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *shell = getenv("SHELL");

    if (sb_absolute_path(shell) &&
        shoebill_freebsd_platform_is_executable(shell)) {

        return sb_output(shell, output, capacity);
    }

    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int error = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (error == 0 &&
        result &&
        sb_absolute_path(entry.pw_shell) &&
        shoebill_freebsd_platform_is_executable(
            entry.pw_shell
        )) {

        return sb_output(
            entry.pw_shell,
            output,
            capacity
        );
    }

    return sb_output("/bin/sh", output, capacity);
}

int64_t
shoebill_freebsd_platform_hostname(
    uint8_t *output,
    uint64_t capacity
)
{
    char hostname[SB_PLATFORM_MAX_NAME];

    if (gethostname(
            hostname,
            sizeof(hostname)
        ) < 0) {

        return sb_native_error(errno);
    }

    hostname[sizeof(hostname) - 1] = '\0';

    return sb_output(hostname, output, capacity);
}

/* ============================================================
 * Locale
 * ============================================================ */

int64_t
shoebill_freebsd_platform_locale(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *locale = getenv("LC_ALL");

    if (!locale || !locale[0]) {
        locale = getenv("LC_MESSAGES");
    }

    if (!locale || !locale[0]) {
        locale = getenv("LANG");
    }

    if (!locale || !locale[0]) {
        locale = "C";
    }

    return sb_output(locale, output, capacity);
}

/* ============================================================
 * Kernel information
 * ============================================================ */

uint32_t
shoebill_freebsd_platform_os_version(void)
{
    uint64_t version = 0;

    if (!sb_sysctl_u64("kern.osreldate", &version)) {
        return 0;
    }

    return version <= UINT32_MAX
        ? (uint32_t)version
        : 0;
}

int64_t
shoebill_freebsd_platform_kernel_release(
    uint8_t *output,
    uint64_t capacity
)
{
    struct utsname information;

    if (uname(&information) < 0) {
        return sb_native_error(errno);
    }

    return sb_output(
        information.release,
        output,
        capacity
    );
}

int64_t
shoebill_freebsd_platform_kernel_version(
    uint8_t *output,
    uint64_t capacity
)
{
    struct utsname information;

    if (uname(&information) < 0) {
        return sb_native_error(errno);
    }

    return sb_output(
        information.version,
        output,
        capacity
    );
}

uint32_t
shoebill_freebsd_platform_build_os_version(void)
{
    return __FreeBSD_version;
}

/* ============================================================
 * Jail and Capsicum
 * ============================================================ */

bool
shoebill_freebsd_platform_is_jailed(void)
{
    uint64_t jailed = 0;

    return sb_sysctl_u64(
        "security.jail.jailed",
        &jailed
    ) && jailed != 0;
}

bool
shoebill_freebsd_platform_capability_mode(void)
{
    unsigned int mode = 0;

    return cap_getmode(&mode) == 0 && mode != 0;
}

bool
shoebill_freebsd_platform_supports_capsicum(void)
{
    unsigned int mode = 0;

    return cap_getmode(&mode) == 0;
}

/*
 * Capsicum entry is irreversible for the current process.
 *
 * The application must explicitly prepare all required
 * descriptors and services before calling this function.
 */

int32_t
shoebill_freebsd_platform_enter_capability_mode(void)
{
    if (cap_enter() < 0) {
        return sb_native_error(errno);
    }

    return sb_success();
}

/* ============================================================
 * Session information
 * ============================================================ */

bool
shoebill_freebsd_platform_is_graphical(void)
{
    const char *display = getenv("DISPLAY");
    const char *wayland = getenv("WAYLAND_DISPLAY");

    return (display && display[0]) ||
           (wayland && wayland[0]);
}

bool
shoebill_freebsd_platform_is_remote(void)
{
    const char *connection = getenv("SSH_CONNECTION");
    const char *client = getenv("SSH_CLIENT");
    const char *terminal = getenv("SSH_TTY");

    return (connection && connection[0]) ||
           (client && client[0]) ||
           (terminal && terminal[0]);
}

bool
shoebill_freebsd_platform_is_headless(void)
{
    return !shoebill_freebsd_platform_is_graphical();
}

bool
shoebill_freebsd_platform_stdin_is_terminal(void)
{
    return isatty(STDIN_FILENO) == 1;
}

bool
shoebill_freebsd_platform_stdout_is_terminal(void)
{
    return isatty(STDOUT_FILENO) == 1;
}

bool
shoebill_freebsd_platform_stderr_is_terminal(void)
{
    return isatty(STDERR_FILENO) == 1;
}

/* ============================================================
 * System clocks
 * ============================================================ */

int64_t
shoebill_freebsd_platform_monotonic_ns(void)
{
    return sb_clock_ns(CLOCK_MONOTONIC);
}

int64_t
shoebill_freebsd_platform_realtime_ns(void)
{
    return sb_clock_ns(CLOCK_REALTIME);
}

int64_t
shoebill_freebsd_platform_monotonic_ms(void)
{
    int64_t value = sb_clock_ns(CLOCK_MONOTONIC);

    return value < 0
        ? value
        : value / INT64_C(1000000);
}

int64_t
shoebill_freebsd_platform_realtime_ms(void)
{
    int64_t value = sb_clock_ns(CLOCK_REALTIME);

    return value < 0
        ? value
        : value / INT64_C(1000000);
}

int64_t
shoebill_freebsd_platform_boot_time(void)
{
    struct timeval boot;

    size_t length = sizeof(boot);

    if (sysctlbyname(
            "kern.boottime",
            &boot,
            &length,
            NULL,
            0
        ) < 0) {

        return -1;
    }

    return (int64_t)boot.tv_sec;
}

int64_t
shoebill_freebsd_platform_system_uptime_ns(void)
{
    return sb_clock_ns(CLOCK_UPTIME);
}

int64_t
shoebill_freebsd_platform_system_uptime_seconds(void)
{
    int64_t uptime =
        shoebill_freebsd_platform_system_uptime_ns();

    return uptime < 0
        ? uptime
        : uptime / INT64_C(1000000000);
}

/* ============================================================
 * Sleep
 * ============================================================ */

int32_t
shoebill_freebsd_platform_sleep_ns(uint64_t duration)
{
    uint64_t seconds =
        duration / UINT64_C(1000000000);

    time_t native_seconds = (time_t)seconds;

    if (native_seconds < 0 ||
        (uint64_t)native_seconds != seconds) {

        return SB_PLATFORM_OVERFLOW;
    }

    struct timespec request = {
        .tv_sec = native_seconds,
        .tv_nsec = (long)(
            duration % UINT64_C(1000000000)
        )
    };

    struct timespec remaining;

    while (nanosleep(&request, &remaining) < 0) {
        if (errno != EINTR) {
            return sb_native_error(errno);
        }

        request = remaining;
    }

    return sb_success();
}

int32_t
shoebill_freebsd_platform_sleep_ms(uint64_t duration)
{
    uint64_t nanoseconds;

    if (!sb_multiply_u64(
            duration,
            UINT64_C(1000000),
            &nanoseconds
        )) {

        return SB_PLATFORM_OVERFLOW;
    }

    return shoebill_freebsd_platform_sleep_ns(
        nanoseconds
    );
}

/* ============================================================
 * Cryptographically secure randomness
 * ============================================================ */

int32_t
shoebill_freebsd_platform_random_bytes(
    uint8_t *output,
    uint64_t length
)
{
    if ((!output && length != 0) ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (length != 0) {
        arc4random_buf(output, (size_t)length);
    }

    sb_platform.statistics.random_bytes =
        sb_saturating_add(
            sb_platform.statistics.random_bytes,
            length
        );

    return sb_success();
}

uint32_t
shoebill_freebsd_platform_random_u32(void)
{
    return arc4random();
}

uint64_t
shoebill_freebsd_platform_random_u64(void)
{
    uint64_t value;

    arc4random_buf(&value, sizeof(value));

    return value;
}

uint32_t
shoebill_freebsd_platform_random_uniform(
    uint32_t upper_bound
)
{
    if (upper_bound == 0) {
        sb_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Random upper bound must be positive"
        );

        return 0;
    }

    sb_success();

    return arc4random_uniform(upper_bound);
}

int32_t
shoebill_freebsd_platform_random_hex(
    uint8_t *output,
    uint64_t capacity,
    uint32_t bytes
)
{
    static const char digits[] =
        "0123456789abcdef";

    uint64_t required =
        (uint64_t)bytes * 2 + 1;

    if (!output ||
        capacity < required ||
        required > SIZE_MAX) {

        return SB_PLATFORM_BUFFER_SMALL;
    }

    for (uint32_t i = 0; i < bytes; ++i) {
        uint8_t value;

        arc4random_buf(&value, sizeof(value));

        size_t position = (size_t)i * 2;

        output[position] =
            digits[value >> 4];

        output[position + 1] =
            digits[value & 15];
    }

    output[required - 1] = '\0';

    return SB_PLATFORM_OK;
}

/* ============================================================
 * UUID version 4
 * ============================================================ */

int32_t
shoebill_freebsd_platform_uuid(
    uint8_t *output,
    uint64_t capacity
)
{
    if (!output || capacity < 37) {
        return SB_PLATFORM_BUFFER_SMALL;
    }

    uint8_t bytes[16];

    arc4random_buf(bytes, sizeof(bytes));

    bytes[6] = (bytes[6] & 0x0F) | 0x40;
    bytes[8] = (bytes[8] & 0x3F) | 0x80;

    snprintf(
        (char *)output,
        37,
        "%02x%02x%02x%02x-"
        "%02x%02x-"
        "%02x%02x-"
        "%02x%02x-"
        "%02x%02x%02x%02x%02x%02x",

        (unsigned)bytes[0],
        (unsigned)bytes[1],
        (unsigned)bytes[2],
        (unsigned)bytes[3],
        (unsigned)bytes[4],
        (unsigned)bytes[5],
        (unsigned)bytes[6],
        (unsigned)bytes[7],
        (unsigned)bytes[8],
        (unsigned)bytes[9],
        (unsigned)bytes[10],
        (unsigned)bytes[11],
        (unsigned)bytes[12],
        (unsigned)bytes[13],
        (unsigned)bytes[14],
        (unsigned)bytes[15]
    );

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Platform capabilities
 * ============================================================ */

uint64_t
shoebill_freebsd_platform_capabilities(void)
{
    uint64_t capabilities =
        SB_CAP_POSIX |
        SB_CAP_THREADS |
        SB_CAP_KQUEUE |
        SB_CAP_SYSCTL |
        SB_CAP_MMAP |
        SB_CAP_PTY |
        SB_CAP_UNIX_SOCKET |
        SB_CAP_IPV4 |
        SB_CAP_IPV6 |
        SB_CAP_SIGNALS |
        SB_CAP_SHARED_LIBRARY |
        SB_CAP_JAIL |
        SB_CAP_MONOTONIC |
        SB_CAP_RANDOM |
        SB_CAP_PROCSTAT;

    if (shoebill_freebsd_platform_supports_capsicum()) {
        capabilities |= SB_CAP_CAPSICUM;
    }

    return capabilities;
}

bool
shoebill_freebsd_platform_has_capability(
    uint64_t capability
)
{
    return capability != 0 &&
           (
               shoebill_freebsd_platform_capabilities() &
               capability
           ) == capability;
}

/* ============================================================
 * Platform refresh
 * ============================================================ */

int32_t
shoebill_freebsd_platform_refresh(void)
{
    struct utsname native;

    if (uname(&native) < 0) {
        return sb_native_error(errno);
    }

    ShoebillFreeBSDPlatformInformation information;

    memset(&information, 0, sizeof(information));

    information.abi_version =
        SB_PLATFORM_ABI_VERSION;

    information.architecture =
        shoebill_freebsd_platform_architecture_id();

    information.pointer_bits =
        shoebill_freebsd_platform_pointer_bits();

    information.byte_order =
        shoebill_freebsd_platform_byte_order();

    information.cpu_count =
        shoebill_freebsd_platform_cpu_count();

    information.online_cpu_count =
        shoebill_freebsd_platform_online_cpu_count();

    information.page_size =
        shoebill_freebsd_platform_page_size();

    information.physical_memory =
        shoebill_freebsd_platform_physical_memory();

    information.capabilities =
        shoebill_freebsd_platform_capabilities();

    information.os_version =
        shoebill_freebsd_platform_os_version();

    information.jailed =
        shoebill_freebsd_platform_is_jailed();

    information.capability_mode =
        shoebill_freebsd_platform_capability_mode();

    information.graphical_session =
        shoebill_freebsd_platform_is_graphical();

    if (!sb_copy(
            information.system,
            sizeof(information.system),
            native.sysname
        ) ||
        !sb_copy(
            information.release,
            sizeof(information.release),
            native.release
        ) ||
        !sb_copy(
            information.version,
            sizeof(information.version),
            native.version
        ) ||
        !sb_copy(
            information.machine,
            sizeof(information.machine),
            native.machine
        ) ||
        !sb_copy(
            information.hostname,
            sizeof(information.hostname),
            native.nodename
        )) {

        return SB_PLATFORM_OVERFLOW;
    }

    if (!sb_sysctl_string(
            "hw.model",
            information.cpu_model,
            sizeof(information.cpu_model)
        )) {

        sb_copy(
            information.cpu_model,
            sizeof(information.cpu_model),
            "Unknown"
        );
    }

    sb_platform.information = information;

    ++sb_platform.statistics.refresh_count;

    return sb_success();
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t
shoebill_freebsd_platform_init(void)
{
    if (sb_platform.initialized) {
        return SB_PLATFORM_OK;
    }

    memset(&sb_platform, 0, sizeof(sb_platform));

    sb_platform.statistics.initialized_ns =
        sb_clock_ns(CLOCK_MONOTONIC);

    int32_t status =
        shoebill_freebsd_platform_refresh();

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    sb_platform.initialized = true;

    return sb_success();
}

int32_t
shoebill_freebsd_platform_shutdown(void)
{
    memset(&sb_platform, 0, sizeof(sb_platform));

    return sb_success();
}

bool
shoebill_freebsd_platform_initialized(void)
{
    return sb_platform.initialized;
}

int32_t
shoebill_freebsd_platform_information(
    ShoebillFreeBSDPlatformInformation *output
)
{
    if (!sb_platform.initialized) {
        return SB_PLATFORM_NOT_READY;
    }

    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    *output = sb_platform.information;

    ++sb_platform.statistics.system_queries;

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t
shoebill_freebsd_platform_statistics(
    ShoebillFreeBSDPlatformStatistics *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    *output = sb_platform.statistics;

    return SB_PLATFORM_OK;
}

void
shoebill_freebsd_platform_reset_statistics(void)
{
    int64_t initialized =
        sb_platform.statistics.initialized_ns;

    memset(
        &sb_platform.statistics,
        0,
        sizeof(sb_platform.statistics)
    );

    sb_platform.statistics.initialized_ns =
        initialized;
}

int64_t
shoebill_freebsd_platform_application_uptime_ns(void)
{
    if (!sb_platform.initialized ||
        sb_platform.statistics.initialized_ns < 0) {

        return -1;
    }

    int64_t now = sb_clock_ns(CLOCK_MONOTONIC);

    if (now < sb_platform.statistics.initialized_ns) {
        return -1;
    }

    return now -
        sb_platform.statistics.initialized_ns;
}

/* ============================================================
 * ABI information
 * ============================================================ */

const char *
shoebill_freebsd_platform_name(void)
{
    return "FreeBSD";
}

const char *
shoebill_freebsd_platform_identifier(void)
{
    return "freebsd";
}

const char *
shoebill_freebsd_platform_backend(void)
{
    return "FreeBSD Native POSIX/sysctl";
}

const char *
shoebill_freebsd_platform_version(void)
{
    return SHOEBILL_VERSION;
}

const char *
shoebill_freebsd_platform_library_extension(void)
{
    return ".so";
}

const char *
shoebill_freebsd_platform_executable_extension(void)
{
    return "";
}

const char *
shoebill_freebsd_platform_path_separator(void)
{
    return "/";
}

const char *
shoebill_freebsd_platform_path_list_separator(void)
{
    return ":";
}

const char *
shoebill_freebsd_platform_newline(void)
{
    return "\n";
}

uint32_t
shoebill_freebsd_platform_abi_version(void)
{
    return SB_PLATFORM_ABI_VERSION;
}

uint32_t
shoebill_freebsd_platform_max_path(void)
{
    return SB_PLATFORM_MAX_PATH;
}

uint64_t
shoebill_freebsd_platform_information_size(void)
{
    return sizeof(ShoebillFreeBSDPlatformInformation);
}

uint64_t
shoebill_freebsd_platform_memory_information_size(void)
{
    return sizeof(ShoebillFreeBSDMemoryInformation);
}

uint64_t
shoebill_freebsd_platform_filesystem_information_size(void)
{
    return sizeof(ShoebillFreeBSDFilesystemInformation);
}

uint64_t
shoebill_freebsd_platform_process_information_size(void)
{
    return sizeof(ShoebillFreeBSDProcessInformation);
}

uint64_t
shoebill_freebsd_platform_cpu_ticks_size(void)
{
    return sizeof(ShoebillFreeBSDCpuTicks);
}

uint64_t
shoebill_freebsd_platform_resource_limit_size(void)
{
    return sizeof(ShoebillFreeBSDResourceLimit);
}

uint64_t
shoebill_freebsd_platform_statistics_size(void)
{
    return sizeof(ShoebillFreeBSDPlatformStatistics);
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *
shoebill_freebsd_platform_status_name(int32_t status)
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

        case SB_PLATFORM_PERMISSION:
            return "PERMISSION";

        case SB_PLATFORM_NO_MEMORY:
            return "NO_MEMORY";

        case SB_PLATFORM_UNSUPPORTED:
            return "UNSUPPORTED";

        case SB_PLATFORM_OVERFLOW:
            return "OVERFLOW";

        case SB_PLATFORM_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SB_PLATFORM_NOT_READY:
            return "NOT_READY";

        case SB_PLATFORM_BUSY:
            return "BUSY";

        case SB_PLATFORM_INTERRUPTED:
            return "INTERRUPTED";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool
sb_test_architecture(void)
{
    return shoebill_freebsd_platform_architecture_id() !=
           SB_ARCH_UNKNOWN;
}

static bool
sb_test_pointer_bits(void)
{
    uint32_t bits =
        shoebill_freebsd_platform_pointer_bits();

    return bits == 32 || bits == 64;
}

static bool
sb_test_byte_order(void)
{
    uint32_t order =
        shoebill_freebsd_platform_byte_order();

    return order == SB_ENDIAN_LITTLE ||
           order == SB_ENDIAN_BIG;
}

static bool
sb_test_cpu_count(void)
{
    return shoebill_freebsd_platform_cpu_count() >= 1;
}

static bool
sb_test_page_size(void)
{
    uint64_t size =
        shoebill_freebsd_platform_page_size();

    return size > 0 &&
           (size & (size - 1)) == 0;
}

static bool
sb_test_physical_memory(void)
{
    return shoebill_freebsd_platform_physical_memory() > 0;
}

static bool
sb_test_memory_information(void)
{
    ShoebillFreeBSDMemoryInformation information;

    return shoebill_freebsd_platform_memory_information(
        &information
    ) == SB_PLATFORM_OK &&
    information.total > 0 &&
    information.available_estimate <= information.total;
}

static bool
sb_test_cpu_ticks(void)
{
    ShoebillFreeBSDCpuTicks ticks;

    return shoebill_freebsd_platform_cpu_ticks(
        &ticks
    ) == SB_PLATFORM_OK &&
    ticks.total >= ticks.idle;
}

static bool
sb_test_cpu_usage(void)
{
    ShoebillFreeBSDCpuTicks previous = {
        .total = 100,
        .idle = 50
    };

    ShoebillFreeBSDCpuTicks current = {
        .total = 200,
        .idle = 75
    };

    return shoebill_freebsd_platform_cpu_usage(
        &previous,
        &current
    ) == 75.0;
}

static bool
sb_test_load_average(void)
{
    double one;
    double five;
    double fifteen;

    return shoebill_freebsd_platform_load_average(
        &one,
        &five,
        &fifteen
    ) == SB_PLATFORM_OK &&
    one >= 0.0 &&
    five >= 0.0 &&
    fifteen >= 0.0;
}

static bool
sb_test_process(void)
{
    ShoebillFreeBSDProcessInformation information;

    return shoebill_freebsd_platform_process_information(
        &information
    ) == SB_PLATFORM_OK &&
    information.pid == (uint64_t)getpid();
}

static bool
sb_test_thread(void)
{
    return shoebill_freebsd_platform_thread_id() > 0;
}

static bool
sb_test_filesystem(void)
{
    ShoebillFreeBSDFilesystemInformation information;

    return shoebill_freebsd_platform_filesystem_information(
        "/",
        &information
    ) == SB_PLATFORM_OK &&
    information.total_bytes > 0;
}

static bool
sb_test_mount_count(void)
{
    return shoebill_freebsd_platform_mount_count() > 0;
}

static bool
sb_test_home(void)
{
    uint8_t output[SB_PLATFORM_MAX_PATH];

    return shoebill_freebsd_platform_path(
        SB_PATH_HOME,
        output,
        sizeof(output)
    ) > 0 && output[0] == '/';
}

static bool
sb_test_executable(void)
{
    uint8_t output[SB_PLATFORM_MAX_PATH];

    return shoebill_freebsd_platform_path(
        SB_PATH_EXECUTABLE,
        output,
        sizeof(output)
    ) > 0 && output[0] == '/';
}

static bool
sb_test_working_directory(void)
{
    uint8_t output[SB_PLATFORM_MAX_PATH];

    return shoebill_freebsd_platform_path(
        SB_PATH_WORKING_DIRECTORY,
        output,
        sizeof(output)
    ) > 0 && output[0] == '/';
}

static bool
sb_test_realpath(void)
{
    uint8_t output[32];

    return shoebill_freebsd_platform_realpath(
        "/",
        output,
        sizeof(output)
    ) == 1 && output[0] == '/';
}

static bool
sb_test_file_access(void)
{
    return shoebill_freebsd_platform_is_directory("/") &&
           shoebill_freebsd_platform_is_executable("/bin/sh");
}

static bool
sb_test_find_executable(void)
{
    return shoebill_freebsd_platform_has_command(
        "/bin/sh"
    );
}

static bool
sb_test_invalid_environment(void)
{
    return !sb_environment_name_valid("INVALID=NAME");
}

static bool
sb_test_resource_limit(void)
{
    ShoebillFreeBSDResourceLimit limit;

    return shoebill_freebsd_platform_resource_limit(
        SB_RESOURCE_OPEN_FILES,
        &limit
    ) == SB_PLATFORM_OK &&
    limit.soft > 0;
}

static bool
sb_test_monotonic_clock(void)
{
    int64_t first =
        shoebill_freebsd_platform_monotonic_ns();

    int64_t second =
        shoebill_freebsd_platform_monotonic_ns();

    return first >= 0 && second >= first;
}

static bool
sb_test_realtime_clock(void)
{
    return shoebill_freebsd_platform_realtime_ns() > 0;
}

static bool
sb_test_uptime(void)
{
    return shoebill_freebsd_platform_system_uptime_ns() >= 0;
}

static bool
sb_test_random(void)
{
    uint8_t buffer[32];

    return shoebill_freebsd_platform_random_bytes(
        buffer,
        sizeof(buffer)
    ) == SB_PLATFORM_OK;
}

static bool
sb_test_random_uniform(void)
{
    for (uint32_t i = 0; i < 128; ++i) {
        if (shoebill_freebsd_platform_random_uniform(
                10
            ) >= 10) {

            return false;
        }
    }

    return true;
}

static bool
sb_test_uuid(void)
{
    uint8_t output[37];

    if (shoebill_freebsd_platform_uuid(
            output,
            sizeof(output)
        ) != SB_PLATFORM_OK) {

        return false;
    }

    return strlen((const char *)output) == 36 &&
           output[8] == '-' &&
           output[13] == '-' &&
           output[14] == '4' &&
           output[18] == '-' &&
           output[23] == '-' &&
           strchr("89ab", output[19]) != NULL;
}

static bool
sb_test_random_hex(void)
{
    uint8_t output[33];

    return shoebill_freebsd_platform_random_hex(
        output,
        sizeof(output),
        16
    ) == SB_PLATFORM_OK &&
    strlen((const char *)output) == 32;
}

static bool
sb_test_memory_map(void)
{
    uint64_t length =
        shoebill_freebsd_platform_page_size();

    uint8_t *memory =
        shoebill_freebsd_platform_memory_map(
            length,
            SB_MEMORY_READ | SB_MEMORY_WRITE
        );

    if (!memory) {
        return false;
    }

    memory[0] = 42;

    bool valid = memory[0] == 42;

    int32_t status =
        shoebill_freebsd_platform_memory_unmap(
            memory,
            length
        );

    return valid && status == SB_PLATFORM_OK;
}

static bool
sb_test_memory_protect(void)
{
    uint64_t length =
        shoebill_freebsd_platform_page_size();

    void *memory =
        shoebill_freebsd_platform_memory_map(
            length,
            SB_MEMORY_READ | SB_MEMORY_WRITE
        );

    if (!memory) {
        return false;
    }

    int32_t status =
        shoebill_freebsd_platform_memory_protect(
            memory,
            length,
            SB_MEMORY_READ
        );

    int32_t cleanup =
        shoebill_freebsd_platform_memory_unmap(
            memory,
            length
        );

    return status == SB_PLATFORM_OK &&
           cleanup == SB_PLATFORM_OK;
}

static bool
sb_test_wx_policy(void)
{
    void *memory =
        shoebill_freebsd_platform_memory_map(
            4096,
            SB_MEMORY_WRITE | SB_MEMORY_EXECUTE
        );

    if (memory) {
        shoebill_freebsd_platform_memory_unmap(
            memory,
            4096
        );

        return false;
    }

    return sb_last_status == SB_PLATFORM_PERMISSION;
}

static bool
sb_test_multiply_overflow(void)
{
    uint64_t result;

    return !sb_multiply_u64(
        UINT64_MAX,
        2,
        &result
    );
}

static bool
sb_test_multiply(void)
{
    uint64_t result;

    return sb_multiply_u64(
        1024,
        1024,
        &result
    ) && result == UINT64_C(1048576);
}

static bool
sb_test_path_join(void)
{
    char output[128];

    return sb_join_path(
        output,
        sizeof(output),
        "/usr/local/",
        "/bin"
    ) &&
    strcmp(output, "/usr/local/bin") == 0;
}

static bool
sb_test_size_query(void)
{
    return sb_output(
        "FreeBSD",
        NULL,
        0
    ) == 7;
}

static bool
sb_test_small_buffer(void)
{
    uint8_t output[2];

    return sb_output(
        "Shoebill",
        output,
        sizeof(output)
    ) == SB_PLATFORM_BUFFER_SMALL;
}

static bool
sb_test_capabilities(void)
{
    return shoebill_freebsd_platform_has_capability(
        SB_CAP_POSIX |
        SB_CAP_SYSCTL |
        SB_CAP_KQUEUE
    );
}

static bool
sb_test_abi(void)
{
    return shoebill_freebsd_platform_abi_version() ==
           SB_PLATFORM_ABI_VERSION;
}

static bool
sb_test_kernel_version(void)
{
    return shoebill_freebsd_platform_os_version() > 0;
}

/* ============================================================
 * Test registry
 * ============================================================ */

typedef struct {
    const char *name;
    bool (*function)(void);
} ShoebillPlatformTest;

static const ShoebillPlatformTest sb_tests[] = {
    {"architecture", sb_test_architecture},
    {"pointer_bits", sb_test_pointer_bits},
    {"byte_order", sb_test_byte_order},
    {"cpu_count", sb_test_cpu_count},
    {"page_size", sb_test_page_size},
    {"physical_memory", sb_test_physical_memory},
    {"memory_information", sb_test_memory_information},
    {"cpu_ticks", sb_test_cpu_ticks},
    {"cpu_usage", sb_test_cpu_usage},
    {"load_average", sb_test_load_average},
    {"process", sb_test_process},
    {"thread", sb_test_thread},
    {"filesystem", sb_test_filesystem},
    {"mount_count", sb_test_mount_count},
    {"home", sb_test_home},
    {"executable", sb_test_executable},
    {"working_directory", sb_test_working_directory},
    {"realpath", sb_test_realpath},
    {"file_access", sb_test_file_access},
    {"find_executable", sb_test_find_executable},
    {"invalid_environment", sb_test_invalid_environment},
    {"resource_limit", sb_test_resource_limit},
    {"monotonic_clock", sb_test_monotonic_clock},
    {"realtime_clock", sb_test_realtime_clock},
    {"uptime", sb_test_uptime},
    {"random", sb_test_random},
    {"random_uniform", sb_test_random_uniform},
    {"uuid", sb_test_uuid},
    {"random_hex", sb_test_random_hex},
    {"memory_map", sb_test_memory_map},
    {"memory_protect", sb_test_memory_protect},
    {"wx_policy", sb_test_wx_policy},
    {"multiply_overflow", sb_test_multiply_overflow},
    {"multiply", sb_test_multiply},
    {"path_join", sb_test_path_join},
    {"size_query", sb_test_size_query},
    {"small_buffer", sb_test_small_buffer},
    {"capabilities", sb_test_capabilities},
    {"abi", sb_test_abi},
    {"kernel_version", sb_test_kernel_version}
};

uint32_t
shoebill_freebsd_platform_self_test_count(void)
{
    return sizeof(sb_tests) / sizeof(sb_tests[0]);
}

int32_t
shoebill_freebsd_platform_self_test(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_platform_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        if (!sb_tests[i].function()) {
            ++failures;
        }
    }

    return failures;
}

int32_t
shoebill_freebsd_platform_self_test_verbose(void)
{
    int32_t failures = 0;

    uint32_t count =
        shoebill_freebsd_platform_self_test_count();

    for (uint32_t i = 0; i < count; ++i) {
        bool passed = sb_tests[i].function();

        printf(
            "[%s] %s\n",
            passed ? "PASS" : "FAIL",
            sb_tests[i].name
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

#ifdef SHOEBILL_FREEBSD_PLATFORM_TEST_MAIN

int main(void)
{
    printf("Shoebill FreeBSD Platform Backend\n");
    printf("=================================\n\n");

    if (shoebill_freebsd_platform_init() !=
        SB_PLATFORM_OK) {

        fprintf(
            stderr,
            "Initialization failed: %s\n",
            shoebill_freebsd_platform_last_error()
        );

        return EXIT_FAILURE;
    }

    ShoebillFreeBSDPlatformInformation system;

    if (shoebill_freebsd_platform_information(
            &system
        ) != SB_PLATFORM_OK) {

        return EXIT_FAILURE;
    }

    printf("System:       %s\n", system.system);
    printf("Release:      %s\n", system.release);
    printf("Architecture: %s\n",
        shoebill_freebsd_platform_architecture());

    printf("CPU:          %s\n", system.cpu_model);
    printf("Processors:   %u\n", system.cpu_count);
    printf("Pointer bits: %u\n", system.pointer_bits);

    printf(
        "Memory:       %.2f GiB\n",
        (double)system.physical_memory /
        1073741824.0
    );

    printf(
        "Jailed:       %s\n",
        system.jailed ? "yes" : "no"
    );

    printf(
        "Capsicum:     %s\n",
        shoebill_freebsd_platform_supports_capsicum()
            ? "available"
            : "unavailable"
    );

    printf(
        "Graphical:    %s\n\n",
        system.graphical_session ? "yes" : "no"
    );

    printf(
        "Vitte:        %s\n",
        shoebill_freebsd_platform_has_vitte()
            ? "available"
            : "not found"
    );

    printf(
        "LLVM:          %s\n",
        shoebill_freebsd_platform_has_llvm()
            ? "available"
            : "not found"
    );

    printf(
        "Git:          %s\n",
        shoebill_freebsd_platform_has_git()
            ? "available"
            : "not found"
    );

    printf(
        "LLDB:         %s\n\n",
        shoebill_freebsd_platform_has_lldb()
            ? "available"
            : "not found"
    );

    int32_t failures =
        shoebill_freebsd_platform_self_test_verbose();

    shoebill_freebsd_platform_shutdown();

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif
