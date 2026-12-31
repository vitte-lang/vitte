// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Linux platform backend
 *
 * File: native/linux/platform.c
 * Standard: C17
 *
 * Copyright (c) Vitte Foundation
 */

#if defined(__linux__)

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <limits.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <pwd.h>
#include <grp.h>
#include <locale.h>
#include <ctype.h>
#include <stdatomic.h>
#include <dlfcn.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <sys/sysinfo.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/syscall.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <sys/inotify.h>

/* ============================================================
 * Configuration
 * ============================================================ */

#define SB_PLATFORM_ABI_VERSION 1
#define SB_PLATFORM_MAX_PATH 4096
#define SB_PLATFORM_MAX_NAME 256
#define SB_PLATFORM_MAX_ERROR 512
#define SB_PLATFORM_MAX_THREADS 256
#define SB_PLATFORM_MAX_LIBRARIES 128

#define SB_NS_PER_SECOND INT64_C(1000000000)
#define SB_NS_PER_MS INT64_C(1000000)
#define SB_NS_PER_US INT64_C(1000)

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
    SB_PLATFORM_INTERRUPTED = -11,
    SB_PLATFORM_TIMEOUT = -12,
    SB_PLATFORM_LIMIT = -13
};

/* ============================================================
 * Architecture
 * ============================================================ */

enum {
    SB_ARCH_UNKNOWN = 0,
    SB_ARCH_X86_64 = 1,
    SB_ARCH_I386 = 2,
    SB_ARCH_AARCH64 = 3,
    SB_ARCH_ARM = 4,
    SB_ARCH_RISCV64 = 5,
    SB_ARCH_POWERPC64 = 6,
    SB_ARCH_POWERPC = 7,
    SB_ARCH_RISCV32 = 8,
    SB_ARCH_S390X = 9,
    SB_ARCH_MIPS = 10,
    SB_ARCH_MIPS64 = 11,
    SB_ARCH_LOONGARCH64 = 12
};

enum {
    SB_ENDIAN_LITTLE = 0,
    SB_ENDIAN_BIG = 1
};

/* ============================================================
 * Platform capabilities
 * ============================================================ */

#define SB_CAP_POSIX             (UINT64_C(1) << 0)
#define SB_CAP_THREADS           (UINT64_C(1) << 1)
#define SB_CAP_EPOLL             (UINT64_C(1) << 2)
#define SB_CAP_PROCFS            (UINT64_C(1) << 3)
#define SB_CAP_MMAP              (UINT64_C(1) << 4)
#define SB_CAP_PTY               (UINT64_C(1) << 5)
#define SB_CAP_UNIX_SOCKET       (UINT64_C(1) << 6)
#define SB_CAP_IPV4              (UINT64_C(1) << 7)
#define SB_CAP_IPV6              (UINT64_C(1) << 8)
#define SB_CAP_SIGNALS           (UINT64_C(1) << 9)
#define SB_CAP_SHARED_LIBRARY    (UINT64_C(1) << 10)
#define SB_CAP_SECCOMP           (UINT64_C(1) << 11)
#define SB_CAP_NAMESPACES        (UINT64_C(1) << 12)
#define SB_CAP_MONOTONIC         (UINT64_C(1) << 13)
#define SB_CAP_RANDOM            (UINT64_C(1) << 14)
#define SB_CAP_SYSINFO           (UINT64_C(1) << 15)
#define SB_CAP_INOTIFY           (UINT64_C(1) << 16)
#define SB_CAP_EVENTFD           (UINT64_C(1) << 17)
#define SB_CAP_TIMERFD           (UINT64_C(1) << 18)
#define SB_CAP_CPU_AFFINITY      (UINT64_C(1) << 19)
#define SB_CAP_CGROUP            (UINT64_C(1) << 20)
#define SB_CAP_MEMFD             (UINT64_C(1) << 21)
#define SB_CAP_PIDFD             (UINT64_C(1) << 22)
#define SB_CAP_HUGE_PAGES        (UINT64_C(1) << 23)
#define SB_CAP_NUMA              (UINT64_C(1) << 24)
#define SB_CAP_SYSFS             (UINT64_C(1) << 25)
#define SB_CAP_CLOCK_BOOTTIME    (UINT64_C(1) << 26)
#define SB_CAP_GETRANDOM         (UINT64_C(1) << 27)

/* ============================================================
 * Resource limits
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
    SB_RESOURCE_ADDRESS_SPACE = 9,
    SB_RESOURCE_PENDING_SIGNALS = 10,
    SB_RESOURCE_MESSAGE_QUEUE = 11,
    SB_RESOURCE_NICE = 12,
    SB_RESOURCE_REALTIME_PRIORITY = 13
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
 * Standard paths
 * ============================================================ */

enum {
    SB_PATH_HOME = 0,
    SB_PATH_CONFIG = 1,
    SB_PATH_CACHE = 2,
    SB_PATH_DATA = 3,
    SB_PATH_STATE = 4,
    SB_PATH_TEMPORARY = 5,
    SB_PATH_EXECUTABLE = 6,
    SB_PATH_WORKING_DIRECTORY = 7,
    SB_PATH_RUNTIME = 8,
    SB_PATH_LOGS = 9,
    SB_PATH_EXTENSIONS = 10,
    SB_PATH_RECOVERY = 11,
    SB_PATH_THEMES = 12,
    SB_PATH_SNIPPETS = 13
};

/* ============================================================
 * Clock types
 * ============================================================ */

enum {
    SB_CLOCK_REALTIME = 0,
    SB_CLOCK_MONOTONIC = 1,
    SB_CLOCK_MONOTONIC_RAW = 2,
    SB_CLOCK_BOOTTIME = 3,
    SB_CLOCK_PROCESS = 4,
    SB_CLOCK_THREAD = 5
};

/* ============================================================
 * Structures
 * ============================================================ */

typedef struct {
    uint32_t abi_version;

    int32_t architecture;
    int32_t endianness;

    uint32_t pointer_bits;
    uint32_t page_size;

    uint32_t cpu_configured;
    uint32_t cpu_online;
    uint32_t cpu_available;

    uint64_t capabilities;

    char system[128];
    char release[128];
    char version[256];
    char machine[128];
    char hostname[256];

    char distribution[128];
    char distribution_id[64];
    char distribution_version[64];

} SbLinuxPlatformInformation;

typedef struct {
    uint64_t total;
    uint64_t available;
    uint64_t free;
    uint64_t used;

    uint64_t buffers;
    uint64_t cached;

    uint64_t swap_total;
    uint64_t swap_free;
    uint64_t swap_used;

    uint64_t shared;
    uint64_t reclaimable;

    double usage_percent;

} SbLinuxMemoryInformation;

typedef struct {
    uint64_t user;
    uint64_t nice;
    uint64_t system;
    uint64_t idle;
    uint64_t iowait;
    uint64_t irq;
    uint64_t softirq;
    uint64_t steal;

    uint64_t total;

} SbLinuxCpuTimes;

typedef struct {
    uint32_t configured;
    uint32_t online;
    uint32_t available;

    uint64_t frequency_hz;

    double load_1;
    double load_5;
    double load_15;

    char model[256];
    char vendor[128];

} SbLinuxCpuInformation;

typedef struct {
    uint64_t total_bytes;
    uint64_t free_bytes;
    uint64_t available_bytes;
    uint64_t used_bytes;

    uint64_t total_inodes;
    uint64_t free_inodes;

    uint64_t block_size;

    bool read_only;

    double usage_percent;

} SbLinuxStorageInformation;

typedef struct {
    int64_t pid;
    int64_t parent_pid;

    uint64_t virtual_bytes;
    uint64_t resident_bytes;
    uint64_t peak_resident_bytes;

    uint64_t user_time_ns;
    uint64_t system_time_ns;

    uint64_t minor_faults;
    uint64_t major_faults;

    uint64_t voluntary_switches;
    uint64_t involuntary_switches;

    uint32_t threads;

} SbLinuxProcessInformation;

typedef struct {
    uint64_t soft;
    uint64_t hard;

    bool soft_unlimited;
    bool hard_unlimited;

} SbLinuxResourceLimit;

typedef struct {
    uint32_t uid;
    uint32_t effective_uid;

    uint32_t gid;
    uint32_t effective_gid;

    bool root;

    char username[256];
    char group[256];
    char home[SB_PLATFORM_MAX_PATH];
    char shell[SB_PLATFORM_MAX_PATH];

} SbLinuxIdentity;

typedef struct {
    uint64_t system_queries;
    uint64_t memory_queries;
    uint64_t cpu_queries;
    uint64_t storage_queries;
    uint64_t process_queries;

    uint64_t mappings_created;
    uint64_t mappings_destroyed;
    uint64_t mapped_bytes;
    uint64_t unmapped_bytes;

    uint64_t random_bytes;
    uint64_t sleep_calls;

    uint64_t libraries_opened;
    uint64_t libraries_closed;

    uint64_t errors;

} SbLinuxPlatformStatistics;

/* ============================================================
 * Global state
 * ============================================================ */

static atomic_bool sb_initialized = false;

static pthread_mutex_t sb_statistics_mutex =
    PTHREAD_MUTEX_INITIALIZER;

static SbLinuxPlatformStatistics sb_statistics;

static _Thread_local int32_t sb_last_status;
static _Thread_local int32_t sb_last_errno;

static _Thread_local char
    sb_last_error[SB_PLATFORM_MAX_ERROR];

/* ============================================================
 * Statistics
 * ============================================================ */

static void sb_stat_add(
    uint64_t *field,
    uint64_t value
)
{
    pthread_mutex_lock(&sb_statistics_mutex);

    if (UINT64_MAX - *field < value) {
        *field = UINT64_MAX;
    } else {
        *field += value;
    }

    pthread_mutex_unlock(&sb_statistics_mutex);
}

#define SB_STAT_INCREMENT(field) \
    sb_stat_add(&sb_statistics.field, 1)

#define SB_STAT_ADD(field, value) \
    sb_stat_add(&sb_statistics.field, (value))

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t sb_errno_status(int value)
{
    switch (value) {
        case 0:
            return SB_PLATFORM_OK;

        case EINVAL:
            return SB_PLATFORM_INVALID;

        case ENOENT:
        case ESRCH:
            return SB_PLATFORM_NOT_FOUND;

        case EACCES:
        case EPERM:
            return SB_PLATFORM_PERMISSION;

        case ENOMEM:
            return SB_PLATFORM_NO_MEMORY;

        case ENOSYS:
        case ENOTSUP:
            return SB_PLATFORM_UNSUPPORTED;

        case EOVERFLOW:
        case ENAMETOOLONG:
            return SB_PLATFORM_OVERFLOW;

        case ERANGE:
            return SB_PLATFORM_BUFFER_SMALL;

        case EBUSY:
            return SB_PLATFORM_BUSY;

        case EINTR:
            return SB_PLATFORM_INTERRUPTED;

        case ETIMEDOUT:
            return SB_PLATFORM_TIMEOUT;

        case EMFILE:
        case ENFILE:
            return SB_PLATFORM_LIMIT;

        default:
            return SB_PLATFORM_ERROR;
    }
}

static int32_t sb_error(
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

    SB_STAT_INCREMENT(errors);

    return status;
}

static int32_t sb_system_error(const char *operation)
{
    int saved = errno;

    char message[SB_PLATFORM_MAX_ERROR];

    snprintf(
        message,
        sizeof(message),
        "%s: %s",
        operation,
        strerror(saved)
    );

    return sb_error(
        sb_errno_status(saved),
        saved,
        message
    );
}

static void sb_clear_error(void)
{
    sb_last_status = SB_PLATFORM_OK;
    sb_last_errno = 0;
    sb_last_error[0] = '\0';
}

/* ============================================================
 * Numeric utilities
 * ============================================================ */

static uint64_t sb_multiply_saturated(
    uint64_t left,
    uint64_t right
)
{
    if (left != 0 &&
        right > UINT64_MAX / left) {

        return UINT64_MAX;
    }

    return left * right;
}

static uint64_t sb_add_saturated(
    uint64_t left,
    uint64_t right
)
{
    if (UINT64_MAX - left < right) {
        return UINT64_MAX;
    }

    return left + right;
}

static uint64_t sb_subtract_saturated(
    uint64_t left,
    uint64_t right
)
{
    return left >= right
        ? left - right
        : 0;
}

static double sb_percentage(
    uint64_t used,
    uint64_t total
)
{
    if (total == 0) {
        return 0.0;
    }

    double result =
        (double)used * 100.0 / (double)total;

    return result > 100.0
        ? 100.0
        : result;
}

/* ============================================================
 * String utilities
 * ============================================================ */

static int64_t sb_copy_string(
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

static void sb_trim(char *value)
{
    if (!value) {
        return;
    }

    char *start = value;

    while (*start &&
           isspace((unsigned char)*start)) {

        ++start;
    }

    if (start != value) {
        memmove(
            value,
            start,
            strlen(start) + 1
        );
    }

    size_t length = strlen(value);

    while (length > 0 &&
           isspace((unsigned char)value[length - 1])) {

        value[--length] = '\0';
    }
}

static bool sb_absolute_path(const char *path)
{
    return path &&
        path[0] == '/' &&
        strlen(path) < SB_PLATFORM_MAX_PATH;
}

static int32_t sb_join_path(
    char *output,
    size_t capacity,
    const char *base,
    const char *suffix
)
{
    if (!output ||
        capacity == 0 ||
        !base ||
        !base[0] ||
        !suffix) {

        return SB_PLATFORM_INVALID;
    }

    size_t length = strlen(base);

    int written = snprintf(
        output,
        capacity,
        "%s%s%s",
        base,
        base[length - 1] == '/' ? "" : "/",
        suffix
    );

    if (written < 0 ||
        (size_t)written >= capacity) {

        output[0] = '\0';

        return SB_PLATFORM_OVERFLOW;
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Architecture detection
 * ============================================================ */

int32_t shoebill_linux_platform_architecture(void)
{
#if defined(__x86_64__)
    return SB_ARCH_X86_64;

#elif defined(__i386__)
    return SB_ARCH_I386;

#elif defined(__aarch64__)
    return SB_ARCH_AARCH64;

#elif defined(__arm__)
    return SB_ARCH_ARM;

#elif defined(__riscv) && __riscv_xlen == 64
    return SB_ARCH_RISCV64;

#elif defined(__riscv) && __riscv_xlen == 32
    return SB_ARCH_RISCV32;

#elif defined(__powerpc64__)
    return SB_ARCH_POWERPC64;

#elif defined(__powerpc__)
    return SB_ARCH_POWERPC;

#elif defined(__s390x__)
    return SB_ARCH_S390X;

#elif defined(__mips64)
    return SB_ARCH_MIPS64;

#elif defined(__mips__)
    return SB_ARCH_MIPS;

#elif defined(__loongarch64)
    return SB_ARCH_LOONGARCH64;

#else
    return SB_ARCH_UNKNOWN;
#endif
}

const char *shoebill_linux_platform_architecture_name(
    int32_t architecture
)
{
    switch (architecture) {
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

        case SB_ARCH_RISCV32:
            return "riscv32";

        case SB_ARCH_POWERPC64:
            return "powerpc64";

        case SB_ARCH_POWERPC:
            return "powerpc";

        case SB_ARCH_S390X:
            return "s390x";

        case SB_ARCH_MIPS:
            return "mips";

        case SB_ARCH_MIPS64:
            return "mips64";

        case SB_ARCH_LOONGARCH64:
            return "loongarch64";

        default:
            return "unknown";
    }
}

uint32_t shoebill_linux_platform_pointer_bits(void)
{
    return (uint32_t)(sizeof(void *) * CHAR_BIT);
}

int32_t shoebill_linux_platform_endianness(void)
{
    const uint16_t value = 1;

    const uint8_t *bytes =
        (const uint8_t *)&value;

    return bytes[0] == 1
        ? SB_ENDIAN_LITTLE
        : SB_ENDIAN_BIG;
}

bool shoebill_linux_platform_is_64bit(void)
{
    return sizeof(void *) == 8;
}

bool shoebill_linux_platform_is_32bit(void)
{
    return sizeof(void *) == 4;
}

/* ============================================================
 * CPU topology
 * ============================================================ */

uint32_t shoebill_linux_platform_cpu_configured(void)
{
    long value = sysconf(_SC_NPROCESSORS_CONF);

    return value > 0 &&
           (unsigned long)value <= UINT32_MAX
        ? (uint32_t)value
        : 1;
}

uint32_t shoebill_linux_platform_cpu_online(void)
{
    long value = sysconf(_SC_NPROCESSORS_ONLN);

    return value > 0 &&
           (unsigned long)value <= UINT32_MAX
        ? (uint32_t)value
        : 1;
}

uint32_t shoebill_linux_platform_cpu_available(void)
{
    uint32_t count =
        shoebill_linux_platform_cpu_configured();

    size_t size = CPU_ALLOC_SIZE(count);

    cpu_set_t *set = CPU_ALLOC(count);

    if (!set) {
        return shoebill_linux_platform_cpu_online();
    }

    CPU_ZERO_S(size, set);

    if (sched_getaffinity(0, size, set) != 0) {
        CPU_FREE(set);

        return shoebill_linux_platform_cpu_online();
    }

    int available = CPU_COUNT_S(size, set);

    CPU_FREE(set);

    return available > 0
        ? (uint32_t)available
        : 1;
}

uint32_t shoebill_linux_platform_page_size(void)
{
    long size = sysconf(_SC_PAGESIZE);

    return size > 0 &&
           (unsigned long)size <= UINT32_MAX
        ? (uint32_t)size
        : 0;
}

uint64_t shoebill_linux_platform_clock_ticks(void)
{
    long ticks = sysconf(_SC_CLK_TCK);

    return ticks > 0
        ? (uint64_t)ticks
        : 0;
}

/* ============================================================
 * Capability detection
 * ============================================================ */

static bool sb_socket_available(
    int family,
    int type
)
{
    int fd = socket(
        family,
        type | SOCK_CLOEXEC,
        0
    );

    if (fd < 0) {
        return false;
    }

    close(fd);

    return true;
}

uint64_t shoebill_linux_platform_capabilities(void)
{
    uint64_t capabilities =
        SB_CAP_POSIX |
        SB_CAP_THREADS |
        SB_CAP_MMAP |
        SB_CAP_SIGNALS |
        SB_CAP_SHARED_LIBRARY |
        SB_CAP_MONOTONIC |
        SB_CAP_RANDOM |
        SB_CAP_SYSINFO |
        SB_CAP_CPU_AFFINITY;

    if (access("/proc/self/status", R_OK) == 0) {
        capabilities |= SB_CAP_PROCFS;
    }

    if (access("/sys", R_OK) == 0) {
        capabilities |= SB_CAP_SYSFS;
    }

    if (access("/dev/ptmx", R_OK | W_OK) == 0) {
        capabilities |= SB_CAP_PTY;
    }

    if (access("/proc/self/ns", R_OK) == 0) {
        capabilities |= SB_CAP_NAMESPACES;
    }

    if (access("/sys/fs/cgroup", R_OK) == 0) {
        capabilities |= SB_CAP_CGROUP;
    }

    if (access("/sys/kernel/mm/hugepages", R_OK) == 0) {
        capabilities |= SB_CAP_HUGE_PAGES;
    }

    if (access("/sys/devices/system/node", R_OK) == 0) {
        capabilities |= SB_CAP_NUMA;
    }

    if (prctl(PR_GET_SECCOMP, 0, 0, 0, 0) >= 0) {
        capabilities |= SB_CAP_SECCOMP;
    }

    if (sb_socket_available(AF_UNIX, SOCK_STREAM)) {
        capabilities |= SB_CAP_UNIX_SOCKET;
    }

    if (sb_socket_available(AF_INET, SOCK_STREAM)) {
        capabilities |= SB_CAP_IPV4;
    }

    if (sb_socket_available(AF_INET6, SOCK_STREAM)) {
        capabilities |= SB_CAP_IPV6;
    }

    int fd = epoll_create1(EPOLL_CLOEXEC);

    if (fd >= 0) {
        capabilities |= SB_CAP_EPOLL;
        close(fd);
    }

    fd = inotify_init1(
        IN_CLOEXEC | IN_NONBLOCK
    );

    if (fd >= 0) {
        capabilities |= SB_CAP_INOTIFY;
        close(fd);
    }

    fd = eventfd(
        0,
        EFD_CLOEXEC | EFD_NONBLOCK
    );

    if (fd >= 0) {
        capabilities |= SB_CAP_EVENTFD;
        close(fd);
    }

    fd = timerfd_create(
        CLOCK_MONOTONIC,
        TFD_CLOEXEC | TFD_NONBLOCK
    );

    if (fd >= 0) {
        capabilities |= SB_CAP_TIMERFD;
        close(fd);
    }

#ifdef CLOCK_BOOTTIME
    struct timespec value;

    if (clock_gettime(CLOCK_BOOTTIME, &value) == 0) {
        capabilities |= SB_CAP_CLOCK_BOOTTIME;
    }
#endif

    uint8_t byte;

    if (getrandom(&byte, 1, GRND_NONBLOCK) == 1) {
        capabilities |= SB_CAP_GETRANDOM;
    }

#ifdef SYS_memfd_create
    fd = (int)syscall(
        SYS_memfd_create,
        "shoebill-probe",
        1U
    );

    if (fd >= 0) {
        capabilities |= SB_CAP_MEMFD;
        close(fd);
    }
#endif

#ifdef SYS_pidfd_open
    fd = (int)syscall(
        SYS_pidfd_open,
        getpid(),
        0U
    );

    if (fd >= 0) {
        capabilities |= SB_CAP_PIDFD;
        close(fd);
    }
#endif

    return capabilities;
}

bool shoebill_linux_platform_has_capability(
    uint64_t capability
)
{
    return (
        shoebill_linux_platform_capabilities() &
        capability
    ) == capability;
}

/* ============================================================
 * Distribution information
 * ============================================================ */

static bool sb_decode_os_value(
    const char *input,
    char *output,
    size_t capacity
)
{
    if (!input || !output || capacity == 0) {
        return false;
    }

    char quote = '\0';

    if (*input == '"' || *input == '\'') {
        quote = *input++;
    }

    size_t length = 0;

    while (*input) {
        if (quote && *input == quote) {
            output[length] = '\0';
            return true;
        }

        char value = *input++;

        if (value == '\\' && quote != '\'') {
            if (!*input) {
                return false;
            }

            value = *input++;
        }

        if (value == '\n' || value == '\r') {
            break;
        }

        if (length + 1 >= capacity) {
            return false;
        }

        output[length++] = value;
    }

    output[length] = '\0';

    if (quote) {
        return false;
    }

    sb_trim(output);

    return true;
}

static void sb_distribution(
    SbLinuxPlatformInformation *output
)
{
    FILE *file = fopen("/etc/os-release", "r");

    if (!file) {
        file = fopen("/usr/lib/os-release", "r");
    }

    if (!file) {
        snprintf(
            output->distribution,
            sizeof(output->distribution),
            "Linux"
        );

        return;
    }

    char line[2048];

    while (fgets(line, sizeof(line), file)) {
        char *separator = strchr(line, '=');

        if (!separator) {
            continue;
        }

        *separator++ = '\0';

        sb_trim(line);

        if (strcmp(line, "PRETTY_NAME") == 0) {
            sb_decode_os_value(
                separator,
                output->distribution,
                sizeof(output->distribution)
            );

        } else if (strcmp(line, "ID") == 0) {
            sb_decode_os_value(
                separator,
                output->distribution_id,
                sizeof(output->distribution_id)
            );

        } else if (strcmp(line, "VERSION_ID") == 0) {
            sb_decode_os_value(
                separator,
                output->distribution_version,
                sizeof(output->distribution_version)
            );
        }
    }

    fclose(file);

    if (!output->distribution[0]) {
        snprintf(
            output->distribution,
            sizeof(output->distribution),
            "Linux"
        );
    }
}

/* ============================================================
 * System information
 * ============================================================ */

int32_t shoebill_linux_platform_information(
    SbLinuxPlatformInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    struct utsname information;

    if (uname(&information) != 0) {
        return sb_system_error("uname");
    }

    memset(output, 0, sizeof(*output));

    output->abi_version = SB_PLATFORM_ABI_VERSION;

    output->architecture =
        shoebill_linux_platform_architecture();

    output->endianness =
        shoebill_linux_platform_endianness();

    output->pointer_bits =
        shoebill_linux_platform_pointer_bits();

    output->page_size =
        shoebill_linux_platform_page_size();

    output->cpu_configured =
        shoebill_linux_platform_cpu_configured();

    output->cpu_online =
        shoebill_linux_platform_cpu_online();

    output->cpu_available =
        shoebill_linux_platform_cpu_available();

    output->capabilities =
        shoebill_linux_platform_capabilities();

    snprintf(
        output->system,
        sizeof(output->system),
        "%s",
        information.sysname
    );

    snprintf(
        output->release,
        sizeof(output->release),
        "%s",
        information.release
    );

    snprintf(
        output->version,
        sizeof(output->version),
        "%s",
        information.version
    );

    snprintf(
        output->machine,
        sizeof(output->machine),
        "%s",
        information.machine
    );

    snprintf(
        output->hostname,
        sizeof(output->hostname),
        "%s",
        information.nodename
    );

    sb_distribution(output);

    SB_STAT_INCREMENT(system_queries);

    return SB_PLATFORM_OK;
}

int64_t shoebill_linux_platform_hostname(
    uint8_t *output,
    uint64_t capacity
)
{
    char hostname[256];

    if (gethostname(
            hostname,
            sizeof(hostname)
        ) != 0) {

        return sb_system_error("gethostname");
    }

    hostname[sizeof(hostname) - 1] = '\0';

    return sb_copy_string(
        hostname,
        output,
        capacity
    );
}

int64_t shoebill_linux_platform_kernel_release(
    uint8_t *output,
    uint64_t capacity
)
{
    struct utsname information;

    if (uname(&information) != 0) {
        return sb_system_error("uname");
    }

    return sb_copy_string(
        information.release,
        output,
        capacity
    );
}

int64_t shoebill_linux_platform_distribution(
    uint8_t *output,
    uint64_t capacity
)
{
    SbLinuxPlatformInformation information;

    memset(&information, 0, sizeof(information));

    sb_distribution(&information);

    return sb_copy_string(
        information.distribution,
        output,
        capacity
    );
}

/* ============================================================
 * Kernel version
 * ============================================================ */

int32_t shoebill_linux_platform_kernel_version(
    uint32_t *major,
    uint32_t *minor,
    uint32_t *patch
)
{
    if (!major || !minor || !patch) {
        return SB_PLATFORM_INVALID;
    }

    struct utsname information;

    if (uname(&information) != 0) {
        return sb_system_error("uname");
    }

    unsigned int a = 0;
    unsigned int b = 0;
    unsigned int c = 0;

    int count = sscanf(
        information.release,
        "%u.%u.%u",
        &a,
        &b,
        &c
    );

    if (count < 2) {
        return SB_PLATFORM_ERROR;
    }

    *major = a;
    *minor = b;
    *patch = c;

    return SB_PLATFORM_OK;
}

bool shoebill_linux_platform_kernel_at_least(
    uint32_t major,
    uint32_t minor,
    uint32_t patch
)
{
    uint32_t a;
    uint32_t b;
    uint32_t c;

    if (shoebill_linux_platform_kernel_version(
            &a,
            &b,
            &c
        ) != SB_PLATFORM_OK) {

        return false;
    }

    if (a != major) {
        return a > major;
    }

    if (b != minor) {
        return b > minor;
    }

    return c >= patch;
}

/* ============================================================
 * Memory information
 * ============================================================ */

int32_t shoebill_linux_platform_memory_information(
    SbLinuxMemoryInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    struct sysinfo information;

    if (sysinfo(&information) != 0) {
        return sb_system_error("sysinfo");
    }

    uint64_t unit = information.mem_unit
        ? information.mem_unit
        : 1;

    output->total = sb_multiply_saturated(
        information.totalram,
        unit
    );

    output->free = sb_multiply_saturated(
        information.freeram,
        unit
    );

    output->buffers = sb_multiply_saturated(
        information.bufferram,
        unit
    );

    output->shared = sb_multiply_saturated(
        information.sharedram,
        unit
    );

    output->swap_total = sb_multiply_saturated(
        information.totalswap,
        unit
    );

    output->swap_free = sb_multiply_saturated(
        information.freeswap,
        unit
    );

    FILE *file = fopen("/proc/meminfo", "r");

    bool available_found = false;

    if (file) {
        char line[256];

        while (fgets(line, sizeof(line), file)) {
            char key[64];

            unsigned long long value = 0;

            if (sscanf(
                    line,
                    "%63[^:]: %llu",
                    key,
                    &value
                ) != 2) {

                continue;
            }

            uint64_t bytes = sb_multiply_saturated(
                (uint64_t)value,
                1024
            );

            if (strcmp(key, "MemAvailable") == 0) {
                output->available = bytes;
                available_found = true;

            } else if (strcmp(key, "Cached") == 0) {
                output->cached = bytes;

            } else if (strcmp(key, "SReclaimable") == 0) {
                output->reclaimable = bytes;

            } else if (strcmp(key, "Shmem") == 0) {
                output->shared = bytes;
            }
        }

        fclose(file);
    }

    if (!available_found) {
        output->available = sb_add_saturated(
            output->free,
            output->buffers
        );

        output->available = sb_add_saturated(
            output->available,
            output->cached
        );

        output->available = sb_add_saturated(
            output->available,
            output->reclaimable
        );

        output->available = sb_subtract_saturated(
            output->available,
            output->shared
        );
    }

    if (output->available > output->total) {
        output->available = output->total;
    }

    output->used = sb_subtract_saturated(
        output->total,
        output->available
    );

    output->swap_used = sb_subtract_saturated(
        output->swap_total,
        output->swap_free
    );

    output->usage_percent = sb_percentage(
        output->used,
        output->total
    );

    SB_STAT_INCREMENT(memory_queries);

    return SB_PLATFORM_OK;
}

uint64_t shoebill_linux_platform_memory_total(void)
{
    SbLinuxMemoryInformation information;

    return shoebill_linux_platform_memory_information(
        &information
    ) == SB_PLATFORM_OK
        ? information.total
        : 0;
}

uint64_t shoebill_linux_platform_memory_available(void)
{
    SbLinuxMemoryInformation information;

    return shoebill_linux_platform_memory_information(
        &information
    ) == SB_PLATFORM_OK
        ? information.available
        : 0;
}

uint64_t shoebill_linux_platform_memory_used(void)
{
    SbLinuxMemoryInformation information;

    return shoebill_linux_platform_memory_information(
        &information
    ) == SB_PLATFORM_OK
        ? information.used
        : 0;
}

double shoebill_linux_platform_memory_usage(void)
{
    SbLinuxMemoryInformation information;

    return shoebill_linux_platform_memory_information(
        &information
    ) == SB_PLATFORM_OK
        ? information.usage_percent
        : -1.0;
}

/* ============================================================
 * CPU information
 * ============================================================ */

int32_t shoebill_linux_platform_cpu_information(
    SbLinuxCpuInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->configured =
        shoebill_linux_platform_cpu_configured();

    output->online =
        shoebill_linux_platform_cpu_online();

    output->available =
        shoebill_linux_platform_cpu_available();

    double loads[3] = {0};

    if (getloadavg(loads, 3) == 3) {
        output->load_1 = loads[0];
        output->load_5 = loads[1];
        output->load_15 = loads[2];
    }

    FILE *file = fopen("/proc/cpuinfo", "r");

    if (file) {
        char line[1024];

        while (fgets(line, sizeof(line), file)) {
            char *separator = strchr(line, ':');

            if (!separator) {
                continue;
            }

            *separator++ = '\0';

            sb_trim(line);
            sb_trim(separator);

            if (!output->model[0] &&
                (
                    strcmp(line, "model name") == 0 ||
                    strcmp(line, "Hardware") == 0 ||
                    strcmp(line, "Processor") == 0
                )) {

                snprintf(
                    output->model,
                    sizeof(output->model),
                    "%s",
                    separator
                );

            } else if (!output->vendor[0] &&
                       strcmp(line, "vendor_id") == 0) {

                snprintf(
                    output->vendor,
                    sizeof(output->vendor),
                    "%s",
                    separator
                );

            } else if (output->frequency_hz == 0 &&
                       strcmp(line, "cpu MHz") == 0) {

                double mhz = strtod(
                    separator,
                    NULL
                );

                if (mhz > 0.0 &&
                    mhz < 1000000.0) {

                    output->frequency_hz =
                        (uint64_t)(mhz * 1000000.0);
                }
            }
        }

        fclose(file);
    }

    if (!output->model[0]) {
        snprintf(
            output->model,
            sizeof(output->model),
            "%s",
            shoebill_linux_platform_architecture_name(
                shoebill_linux_platform_architecture()
            )
        );
    }

    SB_STAT_INCREMENT(cpu_queries);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * CPU usage sampling
 * ============================================================ */

int32_t shoebill_linux_platform_cpu_times(
    int32_t cpu,
    SbLinuxCpuTimes *output
)
{
    if (!output || cpu < -1) {
        return SB_PLATFORM_INVALID;
    }

    FILE *file = fopen("/proc/stat", "r");

    if (!file) {
        return sb_system_error("open /proc/stat");
    }

    char target[32];

    if (cpu == -1) {
        snprintf(target, sizeof(target), "cpu");
    } else {
        snprintf(target, sizeof(target), "cpu%d", cpu);
    }

    char line[1024];

    bool found = false;

    memset(output, 0, sizeof(*output));

    while (fgets(line, sizeof(line), file)) {
        char name[32];

        unsigned long long values[8] = {0};

        int count = sscanf(
            line,
            "%31s %llu %llu %llu %llu "
            "%llu %llu %llu %llu",
            name,
            &values[0],
            &values[1],
            &values[2],
            &values[3],
            &values[4],
            &values[5],
            &values[6],
            &values[7]
        );

        if (count < 5 ||
            strcmp(name, target) != 0) {

            continue;
        }

        output->user = values[0];
        output->nice = values[1];
        output->system = values[2];
        output->idle = values[3];
        output->iowait = values[4];
        output->irq = values[5];
        output->softirq = values[6];
        output->steal = values[7];

        for (size_t i = 0; i < 8; ++i) {
            output->total = sb_add_saturated(
                output->total,
                values[i]
            );
        }

        found = true;

        break;
    }

    fclose(file);

    return found
        ? SB_PLATFORM_OK
        : SB_PLATFORM_NOT_FOUND;
}

double shoebill_linux_platform_cpu_usage_between(
    const SbLinuxCpuTimes *before,
    const SbLinuxCpuTimes *after
)
{
    if (!before ||
        !after ||
        after->total <= before->total) {

        return -1.0;
    }

    uint64_t total =
        after->total - before->total;

    uint64_t before_idle = sb_add_saturated(
        before->idle,
        before->iowait
    );

    uint64_t after_idle = sb_add_saturated(
        after->idle,
        after->iowait
    );

    uint64_t idle = sb_subtract_saturated(
        after_idle,
        before_idle
    );

    uint64_t busy = sb_subtract_saturated(
        total,
        idle
    );

    return sb_percentage(busy, total);
}

/* ============================================================
 * CPU affinity
 * ============================================================ */

bool shoebill_linux_platform_cpu_allowed(
    uint32_t cpu
)
{
    uint32_t count =
        shoebill_linux_platform_cpu_configured();

    if (cpu >= count) {
        return false;
    }

    size_t size = CPU_ALLOC_SIZE(count);

    cpu_set_t *set = CPU_ALLOC(count);

    if (!set) {
        return false;
    }

    CPU_ZERO_S(size, set);

    bool allowed =
        sched_getaffinity(0, size, set) == 0 &&
        CPU_ISSET_S(cpu, size, set);

    CPU_FREE(set);

    return allowed;
}

int32_t shoebill_linux_platform_bind_current_thread(
    uint32_t cpu
)
{
    uint32_t count =
        shoebill_linux_platform_cpu_configured();

    if (cpu >= count) {
        return SB_PLATFORM_INVALID;
    }

    size_t size = CPU_ALLOC_SIZE(count);

    cpu_set_t *set = CPU_ALLOC(count);

    if (!set) {
        return SB_PLATFORM_NO_MEMORY;
    }

    CPU_ZERO_S(size, set);
    CPU_SET_S(cpu, size, set);

    int result = pthread_setaffinity_np(
        pthread_self(),
        size,
        set
    );

    CPU_FREE(set);

    if (result != 0) {
        errno = result;

        return sb_system_error(
            "pthread_setaffinity_np"
        );
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_current_cpu(void)
{
    int cpu = sched_getcpu();

    return cpu >= 0
        ? cpu
        : sb_system_error("sched_getcpu");
}

/* ============================================================
 * Storage information
 * ============================================================ */

int32_t shoebill_linux_platform_storage_information(
    const char *path,
    SbLinuxStorageInformation *output
)
{
    if (!path || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct statvfs information;

    if (statvfs(path, &information) != 0) {
        return sb_system_error("statvfs");
    }

    memset(output, 0, sizeof(*output));

    uint64_t block_size = information.f_frsize
        ? information.f_frsize
        : information.f_bsize;

    output->block_size = block_size;

    output->total_bytes = sb_multiply_saturated(
        information.f_blocks,
        block_size
    );

    output->free_bytes = sb_multiply_saturated(
        information.f_bfree,
        block_size
    );

    output->available_bytes = sb_multiply_saturated(
        information.f_bavail,
        block_size
    );

    output->used_bytes = sb_subtract_saturated(
        output->total_bytes,
        output->free_bytes
    );

    output->total_inodes = information.f_files;
    output->free_inodes = information.f_ffree;

    output->read_only =
        (information.f_flag & ST_RDONLY) != 0;

    output->usage_percent = sb_percentage(
        output->used_bytes,
        output->total_bytes
    );

    SB_STAT_INCREMENT(storage_queries);

    return SB_PLATFORM_OK;
}

uint64_t shoebill_linux_platform_storage_total(
    const char *path
)
{
    SbLinuxStorageInformation information;

    return shoebill_linux_platform_storage_information(
        path,
        &information
    ) == SB_PLATFORM_OK
        ? information.total_bytes
        : 0;
}

uint64_t shoebill_linux_platform_storage_available(
    const char *path
)
{
    SbLinuxStorageInformation information;

    return shoebill_linux_platform_storage_information(
        path,
        &information
    ) == SB_PLATFORM_OK
        ? information.available_bytes
        : 0;
}

/* ============================================================
 * Process information
 * ============================================================ */

static uint64_t sb_timeval_ns(
    const struct timeval *value
)
{
    uint64_t seconds = sb_multiply_saturated(
        (uint64_t)value->tv_sec,
        UINT64_C(1000000000)
    );

    uint64_t microseconds = sb_multiply_saturated(
        (uint64_t)value->tv_usec,
        1000
    );

    return sb_add_saturated(
        seconds,
        microseconds
    );
}

int32_t shoebill_linux_platform_process_information(
    SbLinuxProcessInformation *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->pid = getpid();
    output->parent_pid = getppid();

    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return sb_system_error("getrusage");
    }

    output->user_time_ns =
        sb_timeval_ns(&usage.ru_utime);

    output->system_time_ns =
        sb_timeval_ns(&usage.ru_stime);

    output->peak_resident_bytes =
        sb_multiply_saturated(
            (uint64_t)usage.ru_maxrss,
            1024
        );

    output->minor_faults = usage.ru_minflt;
    output->major_faults = usage.ru_majflt;

    output->voluntary_switches = usage.ru_nvcsw;
    output->involuntary_switches = usage.ru_nivcsw;

    FILE *file = fopen("/proc/self/status", "r");

    if (file) {
        char line[256];

        while (fgets(line, sizeof(line), file)) {
            unsigned long long value;

            if (sscanf(
                    line,
                    "VmSize: %llu",
                    &value
                ) == 1) {

                output->virtual_bytes =
                    sb_multiply_saturated(value, 1024);

            } else if (sscanf(
                           line,
                           "VmRSS: %llu",
                           &value
                       ) == 1) {

                output->resident_bytes =
                    sb_multiply_saturated(value, 1024);

            } else if (sscanf(
                           line,
                           "Threads: %llu",
                           &value
                       ) == 1) {

                output->threads =
                    value <= UINT32_MAX
                        ? (uint32_t)value
                        : UINT32_MAX;
            }
        }

        fclose(file);
    }

    SB_STAT_INCREMENT(process_queries);

    return SB_PLATFORM_OK;
}

int64_t shoebill_linux_platform_process_id(void)
{
    return (int64_t)getpid();
}

int64_t shoebill_linux_platform_parent_process_id(void)
{
    return (int64_t)getppid();
}

int64_t shoebill_linux_platform_thread_id(void)
{
#ifdef SYS_gettid
    return (int64_t)syscall(SYS_gettid);
#else
    return SB_PLATFORM_UNSUPPORTED;
#endif
}

uint64_t shoebill_linux_platform_process_memory(void)
{
    SbLinuxProcessInformation information;

    return shoebill_linux_platform_process_information(
        &information
    ) == SB_PLATFORM_OK
        ? information.resident_bytes
        : 0;
}

/* ============================================================
 * Thread management
 * ============================================================ */

typedef void *(*SbLinuxThreadFunction)(void *);

typedef struct {
    pthread_t thread;
    bool joinable;
} SbLinuxThread;

void *shoebill_linux_platform_thread_create(
    SbLinuxThreadFunction function,
    void *argument,
    uint64_t stack_size
)
{
    if (!function || stack_size > SIZE_MAX) {
        sb_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Invalid thread arguments"
        );

        return NULL;
    }

    SbLinuxThread *thread = calloc(
        1,
        sizeof(*thread)
    );

    if (!thread) {
        sb_system_error("calloc");
        return NULL;
    }

    pthread_attr_t attributes;

    int result = pthread_attr_init(&attributes);

    if (result != 0) {
        free(thread);
        errno = result;
        sb_system_error("pthread_attr_init");
        return NULL;
    }

    if (stack_size > 0) {
        result = pthread_attr_setstacksize(
            &attributes,
            (size_t)stack_size
        );
    }

    if (result == 0) {
        result = pthread_create(
            &thread->thread,
            &attributes,
            function,
            argument
        );
    }

    pthread_attr_destroy(&attributes);

    if (result != 0) {
        free(thread);
        errno = result;
        sb_system_error("pthread_create");
        return NULL;
    }

    thread->joinable = true;

    return thread;
}

int32_t shoebill_linux_platform_thread_join(
    void *handle,
    void **output
)
{
    SbLinuxThread *thread = handle;

    if (!thread || !thread->joinable) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_join(
        thread->thread,
        output
    );

    if (result != 0) {
        errno = result;
        return sb_system_error("pthread_join");
    }

    thread->joinable = false;

    free(thread);

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_thread_detach(
    void *handle
)
{
    SbLinuxThread *thread = handle;

    if (!thread || !thread->joinable) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_detach(thread->thread);

    if (result != 0) {
        errno = result;
        return sb_system_error("pthread_detach");
    }

    free(thread);

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_thread_set_name(
    const char *name
)
{
    if (!name || strlen(name) > 15) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_setname_np(
        pthread_self(),
        name
    );

    if (result != 0) {
        errno = result;

        return sb_system_error(
            "pthread_setname_np"
        );
    }

    return SB_PLATFORM_OK;
}

int64_t shoebill_linux_platform_thread_get_name(
    uint8_t *output,
    uint64_t capacity
)
{
    char name[16];

    int result = pthread_getname_np(
        pthread_self(),
        name,
        sizeof(name)
    );

    if (result != 0) {
        errno = result;

        return sb_system_error(
            "pthread_getname_np"
        );
    }

    return sb_copy_string(
        name,
        output,
        capacity
    );
}

void shoebill_linux_platform_thread_yield(void)
{
    sched_yield();
}

/* ============================================================
 * Mutexes
 * ============================================================ */

void *shoebill_linux_platform_mutex_create(void)
{
    pthread_mutex_t *mutex = malloc(sizeof(*mutex));

    if (!mutex) {
        sb_system_error("malloc");
        return NULL;
    }

    int result = pthread_mutex_init(mutex, NULL);

    if (result != 0) {
        free(mutex);
        errno = result;
        sb_system_error("pthread_mutex_init");
        return NULL;
    }

    return mutex;
}

int32_t shoebill_linux_platform_mutex_lock(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_mutex_lock(handle);

    return sb_errno_status(result);
}

int32_t shoebill_linux_platform_mutex_try_lock(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_mutex_trylock(handle);

    return sb_errno_status(result);
}

int32_t shoebill_linux_platform_mutex_unlock(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_mutex_unlock(handle)
    );
}

int32_t shoebill_linux_platform_mutex_destroy(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_mutex_destroy(handle);

    if (result != 0) {
        return sb_errno_status(result);
    }

    free(handle);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Read-write locks
 * ============================================================ */

void *shoebill_linux_platform_rwlock_create(void)
{
    pthread_rwlock_t *lock = malloc(sizeof(*lock));

    if (!lock) {
        return NULL;
    }

    if (pthread_rwlock_init(lock, NULL) != 0) {
        free(lock);
        return NULL;
    }

    return lock;
}

int32_t shoebill_linux_platform_rwlock_read(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_rwlock_rdlock(handle)
    );
}

int32_t shoebill_linux_platform_rwlock_write(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_rwlock_wrlock(handle)
    );
}

int32_t shoebill_linux_platform_rwlock_try_read(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_rwlock_tryrdlock(handle)
    );
}

int32_t shoebill_linux_platform_rwlock_try_write(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_rwlock_trywrlock(handle)
    );
}

int32_t shoebill_linux_platform_rwlock_unlock(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_rwlock_unlock(handle)
    );
}

int32_t shoebill_linux_platform_rwlock_destroy(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_rwlock_destroy(handle);

    if (result != 0) {
        return sb_errno_status(result);
    }

    free(handle);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Condition variables
 * ============================================================ */

void *shoebill_linux_platform_condition_create(void)
{
    pthread_cond_t *condition =
        malloc(sizeof(*condition));

    if (!condition) {
        return NULL;
    }

    pthread_condattr_t attributes;

    int result = pthread_condattr_init(&attributes);

    if (result != 0) {
        free(condition);
        return NULL;
    }

    result = pthread_condattr_setclock(
        &attributes,
        CLOCK_MONOTONIC
    );

    if (result == 0) {
        result = pthread_cond_init(
            condition,
            &attributes
        );
    }

    pthread_condattr_destroy(&attributes);

    if (result != 0) {
        free(condition);
        return NULL;
    }

    return condition;
}

int32_t shoebill_linux_platform_condition_wait(
    void *condition,
    void *mutex
)
{
    if (!condition || !mutex) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_cond_wait(condition, mutex)
    );
}

int32_t shoebill_linux_platform_condition_timed_wait(
    void *condition,
    void *mutex,
    int64_t timeout_ms
)
{
    if (!condition ||
        !mutex ||
        timeout_ms < 0) {

        return SB_PLATFORM_INVALID;
    }

    struct timespec deadline;

    if (clock_gettime(
            CLOCK_MONOTONIC,
            &deadline
        ) != 0) {

        return sb_system_error("clock_gettime");
    }

    int64_t seconds = timeout_ms / 1000;

    int64_t nanoseconds =
        (timeout_ms % 1000) * SB_NS_PER_MS;

    if (seconds > INT32_MAX) {
        return SB_PLATFORM_OVERFLOW;
    }

    int64_t target_seconds =
        (int64_t)deadline.tv_sec + seconds;

    int64_t target_nanoseconds =
        (int64_t)deadline.tv_nsec + nanoseconds;

    target_seconds +=
        target_nanoseconds / SB_NS_PER_SECOND;

    target_nanoseconds %= SB_NS_PER_SECOND;

    deadline.tv_sec = (time_t)target_seconds;

    if ((int64_t)deadline.tv_sec != target_seconds) {
        return SB_PLATFORM_OVERFLOW;
    }

    deadline.tv_nsec = (long)target_nanoseconds;

    return sb_errno_status(
        pthread_cond_timedwait(
            condition,
            mutex,
            &deadline
        )
    );
}

int32_t shoebill_linux_platform_condition_signal(
    void *condition
)
{
    if (!condition) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_cond_signal(condition)
    );
}

int32_t shoebill_linux_platform_condition_broadcast(
    void *condition
)
{
    if (!condition) {
        return SB_PLATFORM_INVALID;
    }

    return sb_errno_status(
        pthread_cond_broadcast(condition)
    );
}

int32_t shoebill_linux_platform_condition_destroy(
    void *condition
)
{
    if (!condition) {
        return SB_PLATFORM_INVALID;
    }

    int result = pthread_cond_destroy(condition);

    if (result != 0) {
        return sb_errno_status(result);
    }

    free(condition);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Virtual memory
 * ============================================================ */

static int sb_memory_protection(int32_t protection)
{
    if ((protection & ~7) != 0) {
        return -1;
    }

    /*
     * Enforce W^X: writable memory must not
     * simultaneously be executable.
     */

    if ((protection & SB_MEMORY_WRITE) &&
        (protection & SB_MEMORY_EXECUTE)) {

        return -1;
    }

    int native = PROT_NONE;

    if (protection & SB_MEMORY_READ) {
        native |= PROT_READ;
    }

    if (protection & SB_MEMORY_WRITE) {
        native |= PROT_WRITE;
    }

    if (protection & SB_MEMORY_EXECUTE) {
        native |= PROT_EXEC;
    }

    return native;
}

void *shoebill_linux_platform_memory_map(
    uint64_t length,
    int32_t protection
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

    void *address = mmap(
        NULL,
        (size_t)length,
        native,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0
    );

    if (address == MAP_FAILED) {
        sb_system_error("mmap");
        return NULL;
    }

    SB_STAT_INCREMENT(mappings_created);
    SB_STAT_ADD(mapped_bytes, length);

    return address;
}

int32_t shoebill_linux_platform_memory_unmap(
    void *address,
    uint64_t length
)
{
    if (!address ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munmap(address, (size_t)length) != 0) {
        return sb_system_error("munmap");
    }

    SB_STAT_INCREMENT(mappings_destroyed);
    SB_STAT_ADD(unmapped_bytes, length);

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_memory_protect(
    void *address,
    uint64_t length,
    int32_t protection
)
{
    int native = sb_memory_protection(protection);

    if (!address ||
        length == 0 ||
        length > SIZE_MAX ||
        native < 0) {

        return SB_PLATFORM_INVALID;
    }

    if (mprotect(
            address,
            (size_t)length,
            native
        ) != 0) {

        return sb_system_error("mprotect");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_memory_discard(
    void *address,
    uint64_t length
)
{
    if (!address ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (madvise(
            address,
            (size_t)length,
            MADV_DONTNEED
        ) != 0) {

        return sb_system_error("madvise");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_memory_prefetch(
    void *address,
    uint64_t length
)
{
    if (!address ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (madvise(
            address,
            (size_t)length,
            MADV_WILLNEED
        ) != 0) {

        return sb_system_error("madvise");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_memory_lock(
    void *address,
    uint64_t length
)
{
    if (!address ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (mlock(address, (size_t)length) != 0) {
        return sb_system_error("mlock");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_memory_unlock(
    void *address,
    uint64_t length
)
{
    if (!address ||
        length == 0 ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    if (munlock(address, (size_t)length) != 0) {
        return sb_system_error("munlock");
    }

    return SB_PLATFORM_OK;
}

uint64_t shoebill_linux_platform_memory_align(
    uint64_t length
)
{
    uint64_t page =
        shoebill_linux_platform_page_size();

    if (page == 0) {
        return 0;
    }

    uint64_t remainder = length % page;

    if (remainder == 0) {
        return length;
    }

    uint64_t addition = page - remainder;

    if (UINT64_MAX - length < addition) {
        return 0;
    }

    return length + addition;
}

/* ============================================================
 * Resource limits
 * ============================================================ */

static int sb_resource_native(int32_t resource)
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

        case SB_RESOURCE_PENDING_SIGNALS:
            return RLIMIT_SIGPENDING;

        case SB_RESOURCE_MESSAGE_QUEUE:
            return RLIMIT_MSGQUEUE;

        case SB_RESOURCE_NICE:
            return RLIMIT_NICE;

        case SB_RESOURCE_REALTIME_PRIORITY:
            return RLIMIT_RTPRIO;

        default:
            return -1;
    }
}

int32_t shoebill_linux_platform_resource_limit(
    int32_t resource,
    SbLinuxResourceLimit *output
)
{
    int native = sb_resource_native(resource);

    if (native < 0 || !output) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) != 0) {
        return sb_system_error("getrlimit");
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

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_set_resource_soft_limit(
    int32_t resource,
    uint64_t value
)
{
    int native = sb_resource_native(resource);

    if (native < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct rlimit limit;

    if (getrlimit(native, &limit) != 0) {
        return sb_system_error("getrlimit");
    }

    rlim_t converted = value == UINT64_MAX
        ? RLIM_INFINITY
        : (rlim_t)value;

    if (value != UINT64_MAX &&
        (
            (uint64_t)converted != value ||
            converted == RLIM_INFINITY
        )) {

        return SB_PLATFORM_OVERFLOW;
    }

    if (limit.rlim_max != RLIM_INFINITY &&
        converted > limit.rlim_max) {

        return SB_PLATFORM_PERMISSION;
    }

    limit.rlim_cur = converted;

    if (setrlimit(native, &limit) != 0) {
        return sb_system_error("setrlimit");
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Identity
 * ============================================================ */

int32_t shoebill_linux_platform_identity(
    SbLinuxIdentity *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    memset(output, 0, sizeof(*output));

    output->uid = getuid();
    output->effective_uid = geteuid();

    output->gid = getgid();
    output->effective_gid = getegid();

    output->root = geteuid() == 0;

    struct passwd entry;
    struct passwd *result = NULL;

    char buffer[16384];

    int status = getpwuid_r(
        getuid(),
        &entry,
        buffer,
        sizeof(buffer),
        &result
    );

    if (status == 0 && result) {
        snprintf(
            output->username,
            sizeof(output->username),
            "%s",
            entry.pw_name
        );

        snprintf(
            output->home,
            sizeof(output->home),
            "%s",
            entry.pw_dir
        );

        snprintf(
            output->shell,
            sizeof(output->shell),
            "%s",
            entry.pw_shell
        );
    }

    struct group group;
    struct group *group_result = NULL;

    status = getgrgid_r(
        getgid(),
        &group,
        buffer,
        sizeof(buffer),
        &group_result
    );

    if (status == 0 && group_result) {
        snprintf(
            output->group,
            sizeof(output->group),
            "%s",
            group.gr_name
        );
    }

    return SB_PLATFORM_OK;
}

uint32_t shoebill_linux_platform_uid(void)
{
    return getuid();
}

uint32_t shoebill_linux_platform_gid(void)
{
    return getgid();
}

bool shoebill_linux_platform_is_root(void)
{
    return geteuid() == 0;
}

/* ============================================================
 * Environment variables
 * ============================================================ */

static bool sb_valid_environment_name(
    const char *name
)
{
    return name &&
        name[0] &&
        strchr(name, '=') == NULL;
}

bool shoebill_linux_platform_environment_exists(
    const char *name
)
{
    return sb_valid_environment_name(name) &&
        getenv(name) != NULL;
}

int64_t shoebill_linux_platform_environment_get(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!sb_valid_environment_name(name)) {
        return SB_PLATFORM_INVALID;
    }

    const char *value = getenv(name);

    if (!value) {
        return SB_PLATFORM_NOT_FOUND;
    }

    return sb_copy_string(
        value,
        output,
        capacity
    );
}

int32_t shoebill_linux_platform_environment_set(
    const char *name,
    const char *value,
    bool overwrite
)
{
    if (!sb_valid_environment_name(name) ||
        !value) {

        return SB_PLATFORM_INVALID;
    }

    if (setenv(name, value, overwrite ? 1 : 0) != 0) {
        return sb_system_error("setenv");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_environment_unset(
    const char *name
)
{
    if (!sb_valid_environment_name(name)) {
        return SB_PLATFORM_INVALID;
    }

    if (unsetenv(name) != 0) {
        return sb_system_error("unsetenv");
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Standard directories
 * ============================================================ */

static int32_t sb_home(
    char *output,
    size_t capacity
)
{
    const char *home = getenv("HOME");

    if (sb_absolute_path(home)) {
        int64_t result = sb_copy_string(
            home,
            (uint8_t *)output,
            capacity
        );

        return result < 0
            ? (int32_t)result
            : SB_PLATFORM_OK;
    }

    SbLinuxIdentity identity;

    if (shoebill_linux_platform_identity(
            &identity
        ) != SB_PLATFORM_OK ||
        !sb_absolute_path(identity.home)) {

        return SB_PLATFORM_NOT_FOUND;
    }

    int64_t result = sb_copy_string(
        identity.home,
        (uint8_t *)output,
        capacity
    );

    return result < 0
        ? (int32_t)result
        : SB_PLATFORM_OK;
}

static int32_t sb_xdg(
    const char *variable,
    const char *fallback,
    const char *suffix,
    char *output,
    size_t capacity
)
{
    char base[SB_PLATFORM_MAX_PATH];

    const char *value = getenv(variable);

    if (sb_absolute_path(value)) {
        snprintf(base, sizeof(base), "%s", value);

    } else {
        char home[SB_PLATFORM_MAX_PATH];

        int32_t status = sb_home(
            home,
            sizeof(home)
        );

        if (status != SB_PLATFORM_OK) {
            return status;
        }

        status = sb_join_path(
            base,
            sizeof(base),
            home,
            fallback
        );

        if (status != SB_PLATFORM_OK) {
            return status;
        }
    }

    return sb_join_path(
        output,
        capacity,
        base,
        suffix
    );
}

static int32_t sb_standard_path(
    int32_t type,
    char *output,
    size_t capacity
)
{
    switch (type) {
        case SB_PATH_HOME:
            return sb_home(output, capacity);

        case SB_PATH_CONFIG:
            return sb_xdg(
                "XDG_CONFIG_HOME",
                ".config",
                "shoebill",
                output,
                capacity
            );

        case SB_PATH_CACHE:
            return sb_xdg(
                "XDG_CACHE_HOME",
                ".cache",
                "shoebill",
                output,
                capacity
            );

        case SB_PATH_DATA:
            return sb_xdg(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill",
                output,
                capacity
            );

        case SB_PATH_STATE:
            return sb_xdg(
                "XDG_STATE_HOME",
                ".local/state",
                "shoebill",
                output,
                capacity
            );

        case SB_PATH_LOGS:
            return sb_xdg(
                "XDG_STATE_HOME",
                ".local/state",
                "shoebill/logs",
                output,
                capacity
            );

        case SB_PATH_EXTENSIONS:
            return sb_xdg(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill/extensions",
                output,
                capacity
            );

        case SB_PATH_RECOVERY:
            return sb_xdg(
                "XDG_STATE_HOME",
                ".local/state",
                "shoebill/recovery",
                output,
                capacity
            );

        case SB_PATH_THEMES:
            return sb_xdg(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill/themes",
                output,
                capacity
            );

        case SB_PATH_SNIPPETS:
            return sb_xdg(
                "XDG_DATA_HOME",
                ".local/share",
                "shoebill/snippets",
                output,
                capacity
            );

        case SB_PATH_TEMPORARY: {
            const char *temporary = getenv("TMPDIR");

            if (!sb_absolute_path(temporary)) {
                temporary = "/tmp";
            }

            int64_t result = sb_copy_string(
                temporary,
                (uint8_t *)output,
                capacity
            );

            return result < 0
                ? (int32_t)result
                : SB_PLATFORM_OK;
        }

        case SB_PATH_EXECUTABLE: {
            if (capacity < 2) {
                return SB_PLATFORM_BUFFER_SMALL;
            }

            ssize_t length = readlink(
                "/proc/self/exe",
                output,
                capacity - 1
            );

            if (length < 0) {
                return sb_system_error("readlink");
            }

            if ((size_t)length >= capacity - 1) {
                return SB_PLATFORM_BUFFER_SMALL;
            }

            output[length] = '\0';

            return SB_PLATFORM_OK;
        }

        case SB_PATH_WORKING_DIRECTORY:
            if (!getcwd(output, capacity)) {
                return sb_system_error("getcwd");
            }

            return SB_PLATFORM_OK;

        case SB_PATH_RUNTIME: {
            const char *runtime =
                getenv("XDG_RUNTIME_DIR");

            if (!sb_absolute_path(runtime)) {
                return SB_PLATFORM_NOT_FOUND;
            }

            struct stat information;

            if (stat(runtime, &information) != 0) {
                return sb_system_error("stat");
            }

            if (!S_ISDIR(information.st_mode) ||
                information.st_uid != getuid() ||
                (information.st_mode & 0777) != 0700) {

                return SB_PLATFORM_PERMISSION;
            }

            int64_t result = sb_copy_string(
                runtime,
                (uint8_t *)output,
                capacity
            );

            return result < 0
                ? (int32_t)result
                : SB_PLATFORM_OK;
        }

        default:
            return SB_PLATFORM_INVALID;
    }
}

int64_t shoebill_linux_platform_path(
    int32_t type,
    uint8_t *output,
    uint64_t capacity
)
{
    char path[SB_PLATFORM_MAX_PATH];

    int32_t status = sb_standard_path(
        type,
        path,
        sizeof(path)
    );

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    return sb_copy_string(
        path,
        output,
        capacity
    );
}

/* ============================================================
 * Executable discovery
 * ============================================================ */

static bool sb_executable(const char *path)
{
    struct stat information;

    return path &&
        stat(path, &information) == 0 &&
        S_ISREG(information.st_mode) &&
        access(path, X_OK) == 0;
}

int64_t shoebill_linux_platform_find_executable(
    const char *name,
    uint8_t *output,
    uint64_t capacity
)
{
    if (!name || !name[0]) {
        return SB_PLATFORM_INVALID;
    }

    if (name[0] == '/') {
        return sb_executable(name)
            ? sb_copy_string(name, output, capacity)
            : SB_PLATFORM_NOT_FOUND;
    }

    if (strchr(name, '/')) {
        return SB_PLATFORM_INVALID;
    }

    const char *path = getenv("PATH");

    if (!path || !path[0]) {
        path = "/usr/local/bin:/usr/bin:/bin";
    }

    const char *cursor = path;

    while (*cursor) {
        const char *end = strchr(cursor, ':');

        size_t length = end
            ? (size_t)(end - cursor)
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
                ) == SB_PLATFORM_OK &&
                sb_executable(candidate)) {

                return sb_copy_string(
                    candidate,
                    output,
                    capacity
                );
            }
        }

        if (!end) {
            break;
        }

        cursor = end + 1;
    }

    return SB_PLATFORM_NOT_FOUND;
}

bool shoebill_linux_platform_command_available(
    const char *name
)
{
    return shoebill_linux_platform_find_executable(
        name,
        NULL,
        0
    ) >= 0;
}

/* ============================================================
 * Dynamic libraries
 * ============================================================ */

void *shoebill_linux_platform_library_open(
    const char *path
)
{
    if (!path || !path[0]) {
        sb_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Invalid library path"
        );

        return NULL;
    }

    dlerror();

    void *handle = dlopen(
        path,
        RTLD_NOW | RTLD_LOCAL
    );

    if (!handle) {
        const char *error = dlerror();

        sb_error(
            SB_PLATFORM_ERROR,
            0,
            error ? error : "dlopen failed"
        );

        return NULL;
    }

    SB_STAT_INCREMENT(libraries_opened);

    return handle;
}

void *shoebill_linux_platform_library_symbol(
    void *handle,
    const char *name
)
{
    if (!handle || !name || !name[0]) {
        sb_error(
            SB_PLATFORM_INVALID,
            EINVAL,
            "Invalid symbol lookup"
        );

        return NULL;
    }

    dlerror();

    void *symbol = dlsym(handle, name);

    const char *error = dlerror();

    if (error) {
        sb_error(
            SB_PLATFORM_NOT_FOUND,
            0,
            error
        );

        return NULL;
    }

    return symbol;
}

int32_t shoebill_linux_platform_library_close(
    void *handle
)
{
    if (!handle) {
        return SB_PLATFORM_INVALID;
    }

    if (dlclose(handle) != 0) {
        const char *error = dlerror();

        return sb_error(
            SB_PLATFORM_ERROR,
            0,
            error ? error : "dlclose failed"
        );
    }

    SB_STAT_INCREMENT(libraries_closed);

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Clock management
 * ============================================================ */

static clockid_t sb_clock_native(int32_t clock)
{
    switch (clock) {
        case SB_CLOCK_REALTIME:
            return CLOCK_REALTIME;

        case SB_CLOCK_MONOTONIC:
            return CLOCK_MONOTONIC;

#ifdef CLOCK_MONOTONIC_RAW
        case SB_CLOCK_MONOTONIC_RAW:
            return CLOCK_MONOTONIC_RAW;
#endif

#ifdef CLOCK_BOOTTIME
        case SB_CLOCK_BOOTTIME:
            return CLOCK_BOOTTIME;
#endif

        case SB_CLOCK_PROCESS:
            return CLOCK_PROCESS_CPUTIME_ID;

        case SB_CLOCK_THREAD:
            return CLOCK_THREAD_CPUTIME_ID;

        default:
            return (clockid_t)-1;
    }
}

int64_t shoebill_linux_platform_clock_ns(
    int32_t clock
)
{
    clockid_t native = sb_clock_native(clock);

    if (native == (clockid_t)-1) {
        return SB_PLATFORM_INVALID;
    }

    struct timespec value;

    if (clock_gettime(native, &value) != 0) {
        return sb_system_error("clock_gettime");
    }

    if (value.tv_sec < 0 ||
        (uint64_t)value.tv_sec >
            (uint64_t)INT64_MAX / SB_NS_PER_SECOND) {

        return SB_PLATFORM_OVERFLOW;
    }

    int64_t seconds =
        (int64_t)value.tv_sec * SB_NS_PER_SECOND;

    if (INT64_MAX - seconds < value.tv_nsec) {
        return SB_PLATFORM_OVERFLOW;
    }

    return seconds + value.tv_nsec;
}

int64_t shoebill_linux_platform_monotonic_ns(void)
{
    return shoebill_linux_platform_clock_ns(
        SB_CLOCK_MONOTONIC
    );
}

int64_t shoebill_linux_platform_realtime_ns(void)
{
    return shoebill_linux_platform_clock_ns(
        SB_CLOCK_REALTIME
    );
}

int64_t shoebill_linux_platform_process_time_ns(void)
{
    return shoebill_linux_platform_clock_ns(
        SB_CLOCK_PROCESS
    );
}

int64_t shoebill_linux_platform_thread_time_ns(void)
{
    return shoebill_linux_platform_clock_ns(
        SB_CLOCK_THREAD
    );
}

int64_t shoebill_linux_platform_clock_resolution_ns(
    int32_t clock
)
{
    clockid_t native = sb_clock_native(clock);

    if (native == (clockid_t)-1) {
        return SB_PLATFORM_INVALID;
    }

    struct timespec resolution;

    if (clock_getres(native, &resolution) != 0) {
        return sb_system_error("clock_getres");
    }

    return (int64_t)resolution.tv_sec *
        SB_NS_PER_SECOND + resolution.tv_nsec;
}

int64_t shoebill_linux_platform_uptime_ns(void)
{
#ifdef CLOCK_BOOTTIME
    int64_t value = shoebill_linux_platform_clock_ns(
        SB_CLOCK_BOOTTIME
    );

    if (value >= 0) {
        return value;
    }
#endif

    struct sysinfo information;

    if (sysinfo(&information) != 0) {
        return sb_system_error("sysinfo");
    }

    if (information.uptime < 0 ||
        (uint64_t)information.uptime >
            (uint64_t)INT64_MAX / SB_NS_PER_SECOND) {

        return SB_PLATFORM_OVERFLOW;
    }

    return (int64_t)information.uptime *
        SB_NS_PER_SECOND;
}

/* ============================================================
 * Sleep
 * ============================================================ */

int32_t shoebill_linux_platform_sleep_ns(
    int64_t duration
)
{
    if (duration < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct timespec requested;

    int64_t seconds = duration / SB_NS_PER_SECOND;

    requested.tv_sec = (time_t)seconds;

    if ((int64_t)requested.tv_sec != seconds) {
        return SB_PLATFORM_OVERFLOW;
    }

    requested.tv_nsec =
        (long)(duration % SB_NS_PER_SECOND);

    while (nanosleep(
               &requested,
               &requested
           ) != 0) {

        if (errno != EINTR) {
            return sb_system_error("nanosleep");
        }
    }

    SB_STAT_INCREMENT(sleep_calls);

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_sleep_ms(
    int64_t duration
)
{
    if (duration < 0 ||
        duration > INT64_MAX / SB_NS_PER_MS) {

        return SB_PLATFORM_INVALID;
    }

    return shoebill_linux_platform_sleep_ns(
        duration * SB_NS_PER_MS
    );
}

int32_t shoebill_linux_platform_sleep_us(
    int64_t duration
)
{
    if (duration < 0 ||
        duration > INT64_MAX / SB_NS_PER_US) {

        return SB_PLATFORM_INVALID;
    }

    return shoebill_linux_platform_sleep_ns(
        duration * SB_NS_PER_US
    );
}

/* ============================================================
 * Secure random generation
 * ============================================================ */

int32_t shoebill_linux_platform_random(
    uint8_t *output,
    uint64_t length
)
{
    if ((!output && length != 0) ||
        length > SIZE_MAX) {

        return SB_PLATFORM_INVALID;
    }

    size_t offset = 0;

    while (offset < (size_t)length) {
        size_t remaining = (size_t)length - offset;

        size_t chunk = remaining > 262144
            ? 262144
            : remaining;

        ssize_t result = getrandom(
            output + offset,
            chunk,
            0
        );

        if (result < 0) {
            if (errno == EINTR) {
                continue;
            }

            if (errno == ENOSYS) {
                break;
            }

            return sb_system_error("getrandom");
        }

        if (result == 0) {
            return SB_PLATFORM_ERROR;
        }

        offset += (size_t)result;
    }

    if (offset < (size_t)length) {
        int fd = open(
            "/dev/urandom",
            O_RDONLY | O_CLOEXEC
        );

        if (fd < 0) {
            return sb_system_error("open /dev/urandom");
        }

        while (offset < (size_t)length) {
            size_t remaining = (size_t)length - offset;

            size_t chunk = remaining > 262144
                ? 262144
                : remaining;

            ssize_t result = read(
                fd,
                output + offset,
                chunk
            );

            if (result < 0) {
                if (errno == EINTR) {
                    continue;
                }

                int saved = errno;

                close(fd);

                errno = saved;

                return sb_system_error("read urandom");
            }

            if (result == 0) {
                close(fd);
                return SB_PLATFORM_ERROR;
            }

            offset += (size_t)result;
        }

        close(fd);
    }

    SB_STAT_ADD(random_bytes, length);

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_random_u64(
    uint64_t *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    return shoebill_linux_platform_random(
        (uint8_t *)output,
        sizeof(*output)
    );
}

int32_t shoebill_linux_platform_random_range(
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
        return shoebill_linux_platform_random_u64(
            output
        );
    }

    uint64_t threshold =
        (UINT64_C(0) - range) % range;

    uint64_t value;

    do {
        int32_t status =
            shoebill_linux_platform_random_u64(
                &value
            );

        if (status != SB_PLATFORM_OK) {
            return status;
        }

    } while (value < threshold);

    *output = minimum + value % range;

    return SB_PLATFORM_OK;
}

/* ============================================================
 * UUID version 4
 * ============================================================ */

int32_t shoebill_linux_platform_uuid4(
    uint8_t *output,
    uint64_t capacity
)
{
    if (!output || capacity < 37) {
        return SB_PLATFORM_BUFFER_SMALL;
    }

    uint8_t bytes[16];

    int32_t status =
        shoebill_linux_platform_random(
            bytes,
            sizeof(bytes)
        );

    if (status != SB_PLATFORM_OK) {
        return status;
    }

    bytes[6] = (bytes[6] & 0x0F) | 0x40;
    bytes[8] = (bytes[8] & 0x3F) | 0x80;

    static const char digits[] =
        "0123456789abcdef";

    size_t position = 0;

    for (size_t i = 0; i < 16; ++i) {
        if (i == 4 ||
            i == 6 ||
            i == 8 ||
            i == 10) {

            output[position++] = '-';
        }

        output[position++] =
            digits[bytes[i] >> 4];

        output[position++] =
            digits[bytes[i] & 15];
    }

    output[position] = '\0';

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Linux container detection
 * ============================================================ */

bool shoebill_linux_platform_is_flatpak(void)
{
    return access("/.flatpak-info", F_OK) == 0 ||
        getenv("FLATPAK_ID") != NULL;
}

bool shoebill_linux_platform_is_snap(void)
{
    return getenv("SNAP") != NULL;
}

bool shoebill_linux_platform_is_container(void)
{
    if (access("/.dockerenv", F_OK) == 0 ||
        access("/run/.containerenv", F_OK) == 0 ||
        getenv("container") != NULL) {

        return true;
    }

    FILE *file = fopen("/proc/1/cgroup", "r");

    if (!file) {
        return false;
    }

    char line[1024];

    bool result = false;

    while (fgets(line, sizeof(line), file)) {
        if (strstr(line, "docker") ||
            strstr(line, "kubepods") ||
            strstr(line, "libpod") ||
            strstr(line, "lxc")) {

            result = true;
            break;
        }
    }

    fclose(file);

    return result;
}

bool shoebill_linux_platform_is_wsl(void)
{
    struct utsname information;

    if (uname(&information) != 0) {
        return false;
    }

    return strcasestr(
        information.release,
        "microsoft"
    ) != NULL;
}

bool shoebill_linux_platform_is_remote(void)
{
    return getenv("SSH_CONNECTION") != NULL ||
        getenv("SSH_CLIENT") != NULL ||
        getenv("SSH_TTY") != NULL;
}

bool shoebill_linux_platform_is_graphical(void)
{
    const char *x11 = getenv("DISPLAY");
    const char *wayland = getenv("WAYLAND_DISPLAY");

    return (x11 && x11[0]) ||
        (wayland && wayland[0]);
}

/* ============================================================
 * Security state
 * ============================================================ */

int32_t shoebill_linux_platform_seccomp_mode(void)
{
    int result = prctl(
        PR_GET_SECCOMP,
        0,
        0,
        0,
        0
    );

    return result >= 0
        ? result
        : sb_system_error("PR_GET_SECCOMP");
}

bool shoebill_linux_platform_no_new_privileges(void)
{
    return prctl(
        PR_GET_NO_NEW_PRIVS,
        0,
        0,
        0,
        0
    ) == 1;
}

int32_t shoebill_linux_platform_enable_no_new_privileges(
    void
)
{
    /*
     * Explicit and irreversible for the calling thread.
     */

    if (prctl(
            PR_SET_NO_NEW_PRIVS,
            1,
            0,
            0,
            0
        ) != 0) {

        return sb_system_error(
            "PR_SET_NO_NEW_PRIVS"
        );
    }

    return SB_PLATFORM_OK;
}

/* ============================================================
 * Locale
 * ============================================================ */

int64_t shoebill_linux_platform_locale(
    uint8_t *output,
    uint64_t capacity
)
{
    const char *value = getenv("LC_ALL");

    if (!value || !value[0]) {
        value = getenv("LC_MESSAGES");
    }

    if (!value || !value[0]) {
        value = getenv("LANG");
    }

    if (!value || !value[0]) {
        value = "C";
    }

    return sb_copy_string(
        value,
        output,
        capacity
    );
}

/* ============================================================
 * Event descriptors
 * ============================================================ */

int32_t shoebill_linux_platform_event_create(void)
{
    int fd = eventfd(
        0,
        EFD_CLOEXEC | EFD_NONBLOCK
    );

    return fd >= 0
        ? fd
        : sb_system_error("eventfd");
}

int32_t shoebill_linux_platform_event_signal(
    int32_t descriptor,
    uint64_t value
)
{
    if (descriptor < 0 ||
        value == UINT64_MAX) {

        return SB_PLATFORM_INVALID;
    }

    int result;

    do {
        result = eventfd_write(
            descriptor,
            value
        );

    } while (result != 0 && errno == EINTR);

    return result == 0
        ? SB_PLATFORM_OK
        : sb_system_error("eventfd_write");
}

int32_t shoebill_linux_platform_event_read(
    int32_t descriptor,
    uint64_t *output
)
{
    if (descriptor < 0 || !output) {
        return SB_PLATFORM_INVALID;
    }

    eventfd_t value;

    int result;

    do {
        result = eventfd_read(
            descriptor,
            &value
        );

    } while (result != 0 && errno == EINTR);

    if (result != 0) {
        return sb_system_error("eventfd_read");
    }

    *output = value;

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_descriptor_close(
    int32_t descriptor
)
{
    if (descriptor < 0) {
        return SB_PLATFORM_INVALID;
    }

    /*
     * On Linux, do not retry close() after EINTR:
     * the descriptor may already have been released.
     */

    return close(descriptor) == 0
        ? SB_PLATFORM_OK
        : sb_system_error("close");
}

/* ============================================================
 * Timer descriptors
 * ============================================================ */

int32_t shoebill_linux_platform_timer_create(void)
{
    int fd = timerfd_create(
        CLOCK_MONOTONIC,
        TFD_CLOEXEC | TFD_NONBLOCK
    );

    return fd >= 0
        ? fd
        : sb_system_error("timerfd_create");
}

static bool sb_duration_timespec(
    int64_t duration,
    struct timespec *output
)
{
    if (duration < 0 || !output) {
        return false;
    }

    int64_t seconds =
        duration / SB_NS_PER_SECOND;

    output->tv_sec = (time_t)seconds;

    if ((int64_t)output->tv_sec != seconds) {
        return false;
    }

    output->tv_nsec =
        (long)(duration % SB_NS_PER_SECOND);

    return true;
}

int32_t shoebill_linux_platform_timer_arm(
    int32_t descriptor,
    int64_t initial_ns,
    int64_t interval_ns
)
{
    if (descriptor < 0) {
        return SB_PLATFORM_INVALID;
    }

    struct itimerspec timer;

    memset(&timer, 0, sizeof(timer));

    if (!sb_duration_timespec(
            initial_ns,
            &timer.it_value
        ) ||
        !sb_duration_timespec(
            interval_ns,
            &timer.it_interval
        )) {

        return SB_PLATFORM_INVALID;
    }

    if (timerfd_settime(
            descriptor,
            0,
            &timer,
            NULL
        ) != 0) {

        return sb_system_error("timerfd_settime");
    }

    return SB_PLATFORM_OK;
}

int32_t shoebill_linux_platform_timer_disarm(
    int32_t descriptor
)
{
    return shoebill_linux_platform_timer_arm(
        descriptor,
        0,
        0
    );
}

int32_t shoebill_linux_platform_timer_read(
    int32_t descriptor,
    uint64_t *expirations
)
{
    if (descriptor < 0 || !expirations) {
        return SB_PLATFORM_INVALID;
    }

    ssize_t result;

    do {
        result = read(
            descriptor,
            expirations,
            sizeof(*expirations)
        );

    } while (result < 0 && errno == EINTR);

    if (result < 0) {
        return sb_system_error("timerfd read");
    }

    return result == sizeof(*expirations)
        ? SB_PLATFORM_OK
        : SB_PLATFORM_ERROR;
}

/* ============================================================
 * Statistics
 * ============================================================ */

int32_t shoebill_linux_platform_statistics(
    SbLinuxPlatformStatistics *output
)
{
    if (!output) {
        return SB_PLATFORM_INVALID;
    }

    pthread_mutex_lock(&sb_statistics_mutex);

    *output = sb_statistics;

    pthread_mutex_unlock(&sb_statistics_mutex);

    return SB_PLATFORM_OK;
}

void shoebill_linux_platform_reset_statistics(void)
{
    pthread_mutex_lock(&sb_statistics_mutex);

    memset(
        &sb_statistics,
        0,
        sizeof(sb_statistics)
    );

    pthread_mutex_unlock(&sb_statistics_mutex);
}

/* ============================================================
 * Lifecycle
 * ============================================================ */

int32_t shoebill_linux_platform_init(void)
{
    bool expected = false;

    if (atomic_compare_exchange_strong(
            &sb_initialized,
            &expected,
            true
        )) {

        shoebill_linux_platform_reset_statistics();
    }

    sb_clear_error();

    return SB_PLATFORM_OK;
}

bool shoebill_linux_platform_initialized(void)
{
    return atomic_load(&sb_initialized);
}

void shoebill_linux_platform_shutdown(void)
{
    /*
     * Resources returned to callers remain owned by
     * callers and must be released explicitly.
     */

    atomic_store(&sb_initialized, false);
}

/* ============================================================
 * Error inspection
 * ============================================================ */

int32_t shoebill_linux_platform_last_status(void)
{
    return sb_last_status;
}

int32_t shoebill_linux_platform_last_errno(void)
{
    return sb_last_errno;
}

const char *shoebill_linux_platform_last_error(void)
{
    return sb_last_error;
}

void shoebill_linux_platform_clear_error(void)
{
    sb_clear_error();
}

const char *shoebill_linux_platform_status_name(
    int32_t status
)
{
    switch (status) {
        case SB_PLATFORM_OK:
            return "ok";

        case SB_PLATFORM_ERROR:
            return "error";

        case SB_PLATFORM_INVALID:
            return "invalid";

        case SB_PLATFORM_NOT_FOUND:
            return "not_found";

        case SB_PLATFORM_PERMISSION:
            return "permission_denied";

        case SB_PLATFORM_NO_MEMORY:
            return "no_memory";

        case SB_PLATFORM_UNSUPPORTED:
            return "unsupported";

        case SB_PLATFORM_OVERFLOW:
            return "overflow";

        case SB_PLATFORM_BUFFER_SMALL:
            return "buffer_too_small";

        case SB_PLATFORM_NOT_READY:
            return "not_ready";

        case SB_PLATFORM_BUSY:
            return "busy";

        case SB_PLATFORM_INTERRUPTED:
            return "interrupted";

        case SB_PLATFORM_TIMEOUT:
            return "timeout";

        case SB_PLATFORM_LIMIT:
            return "limit_reached";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Backend metadata
 * ============================================================ */

const char *shoebill_linux_platform_name(void)
{
    return "linux";
}

const char *shoebill_linux_platform_backend(void)
{
    return "linux-posix";
}

const char *shoebill_linux_platform_binary_format(void)
{
    return "ELF";
}

const char *shoebill_linux_platform_library_extension(void)
{
    return ".so";
}

const char *shoebill_linux_platform_executable_extension(void)
{
    return "";
}

const char *shoebill_linux_platform_path_separator(void)
{
    return "/";
}

const char *shoebill_linux_platform_path_list_separator(void)
{
    return ":";
}

const char *shoebill_linux_platform_newline(void)
{
    return "\n";
}

uint32_t shoebill_linux_platform_abi_version(void)
{
    return SB_PLATFORM_ABI_VERSION;
}

uint32_t shoebill_linux_platform_information_size(void)
{
    return sizeof(SbLinuxPlatformInformation);
}

uint32_t shoebill_linux_platform_memory_information_size(void)
{
    return sizeof(SbLinuxMemoryInformation);
}

uint32_t shoebill_linux_platform_cpu_information_size(void)
{
    return sizeof(SbLinuxCpuInformation);
}

uint32_t shoebill_linux_platform_storage_information_size(void)
{
    return sizeof(SbLinuxStorageInformation);
}

uint32_t shoebill_linux_platform_process_information_size(void)
{
    return sizeof(SbLinuxProcessInformation);
}

uint32_t shoebill_linux_platform_identity_size(void)
{
    return sizeof(SbLinuxIdentity);
}

uint32_t shoebill_linux_platform_statistics_size(void)
{
    return sizeof(SbLinuxPlatformStatistics);
}

uint32_t shoebill_linux_platform_max_path(void)
{
    return SB_PLATFORM_MAX_PATH;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static void *sb_test_thread(void *argument)
{
    int32_t *value = argument;

    if (value) {
        *value = 42;
    }

    return argument;
}

uint32_t shoebill_linux_platform_self_test_count(void)
{
    return 40;
}

int32_t shoebill_linux_platform_self_test(void)
{
    int32_t failures = 0;

#define SB_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    SB_TEST(
        shoebill_linux_platform_pointer_bits() == 32 ||
        shoebill_linux_platform_pointer_bits() == 64
    );

    SB_TEST(
        shoebill_linux_platform_page_size() > 0
    );

    SB_TEST(
        shoebill_linux_platform_cpu_online() > 0
    );

    SB_TEST(
        shoebill_linux_platform_cpu_available() > 0
    );

    SB_TEST(
        shoebill_linux_platform_endianness() == 0 ||
        shoebill_linux_platform_endianness() == 1
    );

    SB_TEST(
        sb_multiply_saturated(10, 20) == 200
    );

    SB_TEST(
        sb_multiply_saturated(UINT64_MAX, 2) ==
            UINT64_MAX
    );

    SB_TEST(
        sb_add_saturated(UINT64_MAX, 1) ==
            UINT64_MAX
    );

    SB_TEST(
        sb_subtract_saturated(10, 20) == 0
    );

    SB_TEST(
        sb_percentage(50, 100) == 50.0
    );

    SB_TEST(
        sb_percentage(10, 0) == 0.0
    );

    SB_TEST(
        sb_memory_protection(
            SB_MEMORY_READ | SB_MEMORY_WRITE
        ) >= 0
    );

    SB_TEST(
        sb_memory_protection(
            SB_MEMORY_WRITE | SB_MEMORY_EXECUTE
        ) < 0
    );

    SB_TEST(
        sb_memory_protection(128) < 0
    );

    SB_TEST(
        shoebill_linux_platform_memory_align(1) ==
            shoebill_linux_platform_page_size()
    );

    SB_TEST(
        shoebill_linux_platform_memory_align(0) == 0
    );

    SB_TEST(
        shoebill_linux_platform_monotonic_ns() > 0
    );

    SB_TEST(
        shoebill_linux_platform_realtime_ns() > 0
    );

    SB_TEST(
        shoebill_linux_platform_uptime_ns() >= 0
    );

    SB_TEST(
        shoebill_linux_platform_sleep_ns(-1) ==
            SB_PLATFORM_INVALID
    );

    SB_TEST(
        shoebill_linux_platform_sleep_ns(0) ==
            SB_PLATFORM_OK
    );

    SbLinuxMemoryInformation memory;

    int32_t memory_status =
        shoebill_linux_platform_memory_information(
            &memory
        );

    SB_TEST(memory_status == SB_PLATFORM_OK);

    SB_TEST(
        memory_status == SB_PLATFORM_OK &&
        memory.total > 0
    );

    SB_TEST(
        memory_status == SB_PLATFORM_OK &&
        memory.available <= memory.total
    );

    SbLinuxStorageInformation storage;

    SB_TEST(
        shoebill_linux_platform_storage_information(
            "/",
            &storage
        ) == SB_PLATFORM_OK
    );

    SbLinuxProcessInformation process;

    SB_TEST(
        shoebill_linux_platform_process_information(
            &process
        ) == SB_PLATFORM_OK
    );

    SB_TEST(
        shoebill_linux_platform_process_id() > 0
    );

    SB_TEST(
        shoebill_linux_platform_thread_id() > 0
    );

    uint8_t uuid[37];

    int32_t uuid_status =
        shoebill_linux_platform_uuid4(
            uuid,
            sizeof(uuid)
        );

    SB_TEST(uuid_status == SB_PLATFORM_OK);

    SB_TEST(
        uuid_status == SB_PLATFORM_OK &&
        strlen((char *)uuid) == 36
    );

    SB_TEST(
        uuid_status == SB_PLATFORM_OK &&
        uuid[14] == '4'
    );

    uint64_t random_value = 0;

    SB_TEST(
        shoebill_linux_platform_random_range(
            10,
            20,
            &random_value
        ) == SB_PLATFORM_OK
    );

    SB_TEST(
        random_value >= 10 &&
        random_value <= 20
    );

    SB_TEST(
        shoebill_linux_platform_random_range(
            20,
            10,
            &random_value
        ) == SB_PLATFORM_INVALID
    );

    uint32_t page =
        shoebill_linux_platform_page_size();

    void *mapping =
        shoebill_linux_platform_memory_map(
            page,
            SB_MEMORY_READ | SB_MEMORY_WRITE
        );

    SB_TEST(mapping != NULL);

    if (mapping) {
        memset(mapping, 42, page);

        SB_TEST(
            shoebill_linux_platform_memory_unmap(
                mapping,
                page
            ) == SB_PLATFORM_OK
        );
    } else {
        ++failures;
    }

    int32_t thread_value = 0;

    void *thread =
        shoebill_linux_platform_thread_create(
            sb_test_thread,
            &thread_value,
            0
        );

    SB_TEST(thread != NULL);

    if (thread) {
        SB_TEST(
            shoebill_linux_platform_thread_join(
                thread,
                NULL
            ) == SB_PLATFORM_OK
        );
    } else {
        ++failures;
    }

    SB_TEST(thread_value == 42);

    SB_TEST(
        shoebill_linux_platform_abi_version() == 1
    );

#undef SB_TEST

    return failures;
}

/* ============================================================
 * Standalone test executable
 * ============================================================ */

#ifdef SHOEBILL_LINUX_PLATFORM_TEST_MAIN

int main(void)
{
    if (shoebill_linux_platform_init() !=
        SB_PLATFORM_OK) {

        return EXIT_FAILURE;
    }

    SbLinuxPlatformInformation information;

    if (shoebill_linux_platform_information(
            &information
        ) != SB_PLATFORM_OK) {

        fprintf(
            stderr,
            "Unable to retrieve platform information\n"
        );

        return EXIT_FAILURE;
    }

    printf(
        "System: %s\n",
        information.system
    );

    printf(
        "Distribution: %s\n",
        information.distribution
    );

    printf(
        "Kernel: %s\n",
        information.release
    );

    printf(
        "Architecture: %s\n",
        shoebill_linux_platform_architecture_name(
            information.architecture
        )
    );

    printf(
        "Pointer size: %u bits\n",
        information.pointer_bits
    );

    printf(
        "Page size: %u bytes\n",
        information.page_size
    );

    printf(
        "CPU configured: %u\n",
        information.cpu_configured
    );

    printf(
        "CPU online: %u\n",
        information.cpu_online
    );

    printf(
        "CPU available: %u\n",
        information.cpu_available
    );

    SbLinuxMemoryInformation memory;

    if (shoebill_linux_platform_memory_information(
            &memory
        ) == SB_PLATFORM_OK) {

        printf(
            "Memory total: %.2f GiB\n",
            (double)memory.total / 1073741824.0
        );

        printf(
            "Memory available: %.2f GiB\n",
            (double)memory.available / 1073741824.0
        );

        printf(
            "Memory usage: %.2f%%\n",
            memory.usage_percent
        );
    }

    int32_t failures =
        shoebill_linux_platform_self_test();

    printf(
        "Shoebill Linux platform: "
        "%u tests, %d failures\n",
        shoebill_linux_platform_self_test_count(),
        failures
    );

    shoebill_linux_platform_shutdown();

    return failures == 0
        ? EXIT_SUCCESS
        : EXIT_FAILURE;
}

#endif

#endif /* __linux__ */
