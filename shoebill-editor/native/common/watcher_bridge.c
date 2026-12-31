// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native Time and Clock Bridge
 *
 * Language: ISO C17
 * ABI version: 1
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <limits.h>
#include <math.h>

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#else

#include <unistd.h>
#include <sys/time.h>
#include <sys/resource.h>

#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_TIME_ABI_VERSION 1

#define SHOEBILL_TIME_NS_PER_US INT64_C(1000)
#define SHOEBILL_TIME_NS_PER_MS INT64_C(1000000)
#define SHOEBILL_TIME_NS_PER_SECOND INT64_C(1000000000)
#define SHOEBILL_TIME_NS_PER_MINUTE INT64_C(60000000000)
#define SHOEBILL_TIME_NS_PER_HOUR INT64_C(3600000000000)
#define SHOEBILL_TIME_NS_PER_DAY INT64_C(86400000000000)
#define SHOEBILL_TIME_NS_PER_WEEK INT64_C(604800000000000)

#define SHOEBILL_TIME_US_PER_MS INT64_C(1000)
#define SHOEBILL_TIME_US_PER_SECOND INT64_C(1000000)
#define SHOEBILL_TIME_MS_PER_SECOND INT64_C(1000)

#define SHOEBILL_TIME_SECONDS_PER_MINUTE 60
#define SHOEBILL_TIME_SECONDS_PER_HOUR 3600
#define SHOEBILL_TIME_SECONDS_PER_DAY 86400
#define SHOEBILL_TIME_SECONDS_PER_WEEK 604800

#define SHOEBILL_TIME_MAX_TIMERS 256
#define SHOEBILL_TIME_MAX_STOPWATCHES 256
#define SHOEBILL_TIME_MAX_PROFILES 128
#define SHOEBILL_TIME_MAX_SAMPLES 4096

#define SHOEBILL_TIME_NAME_CAPACITY 128
#define SHOEBILL_TIME_ERROR_CAPACITY 256

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_TIME_OK 0
#define SHOEBILL_TIME_ERROR -1
#define SHOEBILL_TIME_INVALID -2
#define SHOEBILL_TIME_OVERFLOW -3
#define SHOEBILL_TIME_UNSUPPORTED -4
#define SHOEBILL_TIME_NOT_FOUND -5
#define SHOEBILL_TIME_LIMIT -6
#define SHOEBILL_TIME_BUSY -7
#define SHOEBILL_TIME_TIMEOUT -8
#define SHOEBILL_TIME_INTERRUPTED -9
#define SHOEBILL_TIME_BUFFER_TOO_SMALL -10

/* ============================================================
 * Clock identifiers
 * ============================================================ */

#define SHOEBILL_CLOCK_MONOTONIC 1
#define SHOEBILL_CLOCK_REALTIME 2
#define SHOEBILL_CLOCK_PROCESS 3
#define SHOEBILL_CLOCK_THREAD 4
#define SHOEBILL_CLOCK_MONOTONIC_RAW 5
#define SHOEBILL_CLOCK_BOOTTIME 6

/* ============================================================
 * Timer states
 * ============================================================ */

#define SHOEBILL_TIMER_FREE 0
#define SHOEBILL_TIMER_READY 1
#define SHOEBILL_TIMER_RUNNING 2
#define SHOEBILL_TIMER_PAUSED 3
#define SHOEBILL_TIMER_EXPIRED 4
#define SHOEBILL_TIMER_STOPPED 5

/* ============================================================
 * Duration units
 * ============================================================ */

#define SHOEBILL_TIME_UNIT_NS 0
#define SHOEBILL_TIME_UNIT_US 1
#define SHOEBILL_TIME_UNIT_MS 2
#define SHOEBILL_TIME_UNIT_SECOND 3
#define SHOEBILL_TIME_UNIT_MINUTE 4
#define SHOEBILL_TIME_UNIT_HOUR 5
#define SHOEBILL_TIME_UNIT_DAY 6
#define SHOEBILL_TIME_UNIT_WEEK 7

/* ============================================================
 * Public structures
 * ============================================================ */

typedef struct {
    int64_t seconds;
    int32_t nanoseconds;
    int32_t reserved;
} ShoebillTimestamp;

typedef struct {
    int32_t year;
    int32_t month;
    int32_t day;

    int32_t hour;
    int32_t minute;
    int32_t second;

    int32_t nanosecond;
    int32_t weekday;
    int32_t yearday;

    int32_t utc_offset_seconds;
    int32_t daylight_saving;
} ShoebillDateTime;

typedef struct {
    int64_t minimum_ns;
    int64_t maximum_ns;
    int64_t total_ns;
    int64_t mean_ns;

    double variance_ns;
    double standard_deviation_ns;

    uint64_t count;
} ShoebillTimeStatistics;

typedef struct {
    int32_t id;
    int32_t state;

    int64_t duration_ns;
    int64_t elapsed_ns;
    int64_t remaining_ns;
    int64_t deadline_ns;

    uint64_t expiration_count;

    bool repeating;
    bool running;
    bool expired;
} ShoebillTimerInformation;

typedef struct {
    int32_t id;
    int32_t state;

    int64_t elapsed_ns;
    int64_t last_lap_ns;
    int64_t best_lap_ns;
    int64_t worst_lap_ns;

    uint64_t lap_count;

    bool running;
} ShoebillStopwatchInformation;

typedef struct {
    int64_t user_ns;
    int64_t system_ns;
    int64_t total_ns;
} ShoebillCpuTime;

typedef struct {
    int64_t frame_time_ns;
    int64_t minimum_frame_ns;
    int64_t maximum_frame_ns;

    double frames_per_second;
    double average_fps;

    uint64_t frame_count;
} ShoebillFrameStatistics;

/* ============================================================
 * Internal structures
 * ============================================================ */

typedef struct {
    bool occupied;
    bool repeating;

    int32_t id;
    int32_t state;

    int64_t duration_ns;
    int64_t started_ns;
    int64_t deadline_ns;
    int64_t paused_remaining_ns;

    uint64_t expiration_count;
} ShoebillTimer;

typedef struct {
    bool occupied;

    int32_t id;
    int32_t state;

    int64_t started_ns;
    int64_t accumulated_ns;

    int64_t lap_origin_ns;
    int64_t last_lap_ns;
    int64_t best_lap_ns;
    int64_t worst_lap_ns;

    uint64_t lap_count;
} ShoebillStopwatch;

typedef struct {
    bool occupied;
    bool running;

    int32_t id;

    char name[SHOEBILL_TIME_NAME_CAPACITY];

    int64_t started_ns;

    int64_t samples[SHOEBILL_TIME_MAX_SAMPLES];

    uint32_t sample_count;
    uint32_t sample_position;

    uint64_t total_count;

    int64_t minimum_ns;
    int64_t maximum_ns;

    double mean_ns;
    double m2;
} ShoebillTimeProfile;

/* ============================================================
 * Global state
 *
 * Registry operations must be serialized by the caller.
 * ============================================================ */

static bool time_initialized = false;

static int64_t time_origin_ns = 0;

static int32_t time_next_timer_id = 1;
static int32_t time_next_stopwatch_id = 1;
static int32_t time_next_profile_id = 1;

static ShoebillTimer
    time_timers[SHOEBILL_TIME_MAX_TIMERS];

static ShoebillStopwatch
    time_stopwatches[SHOEBILL_TIME_MAX_STOPWATCHES];

static ShoebillTimeProfile
    time_profiles[SHOEBILL_TIME_MAX_PROFILES];

static _Thread_local int32_t time_last_status;

static _Thread_local int32_t time_last_native_error;

static _Thread_local char
    time_last_error[SHOEBILL_TIME_ERROR_CAPACITY];

/* ============================================================
 * Frame timing state
 * ============================================================ */

static int64_t frame_started_ns = -1;
static int64_t frame_previous_ns = -1;
static int64_t frame_duration_ns = 0;

static int64_t frame_minimum_ns = INT64_MAX;
static int64_t frame_maximum_ns = 0;

static uint64_t frame_count = 0;

static double frame_mean_ns = 0.0;

static double frame_target_fps = 60.0;

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t time_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    time_last_status = status;
    time_last_native_error = native_error;

    snprintf(
        time_last_error,
        sizeof(time_last_error),
        "%s",
        message != NULL ? message : ""
    );

    return status;
}

static int32_t time_success(void)
{
    return time_error(
        SHOEBILL_TIME_OK,
        0,
        ""
    );
}

static int32_t time_invalid(const char *message)
{
    return time_error(
        SHOEBILL_TIME_INVALID,
        EINVAL,
        message
    );
}

static int32_t time_native_error(void)
{
#if defined(_WIN32)

    DWORD error = GetLastError();

    return time_error(
        SHOEBILL_TIME_ERROR,
        (int32_t)error,
        "Windows time operation failed"
    );

#else

    int error = errno;

    return time_error(
        SHOEBILL_TIME_ERROR,
        error,
        strerror(error)
    );

#endif
}

int32_t shoebill_time_last_status(void)
{
    return time_last_status;
}

int32_t shoebill_time_last_native_error(void)
{
    return time_last_native_error;
}

const char *shoebill_time_last_error(void)
{
    return time_last_error;
}

void shoebill_time_clear_error(void)
{
    time_success();
}

int64_t shoebill_time_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(time_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_TIME_INVALID;
    }

    if (capacity <= length) {
        return SHOEBILL_TIME_BUFFER_TOO_SMALL;
    }

    memcpy(
        destination,
        time_last_error,
        length + 1
    );

    return (int64_t)length;
}

/* ============================================================
 * Checked arithmetic
 * ============================================================ */

static bool time_add_checked(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (output == NULL) {
        return false;
    }

    if (right > 0 &&
        left > INT64_MAX - right) {

        return false;
    }

    if (right < 0 &&
        left < INT64_MIN - right) {

        return false;
    }

    *output = left + right;

    return true;
}

static bool time_subtract_checked(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (output == NULL) {
        return false;
    }

    if (right > 0 &&
        left < INT64_MIN + right) {

        return false;
    }

    if (right < 0 &&
        left > INT64_MAX + right) {

        return false;
    }

    *output = left - right;

    return true;
}

static bool time_multiply_checked(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (output == NULL) {
        return false;
    }

    if (left == 0 || right == 0) {
        *output = 0;
        return true;
    }

    if (left > 0) {
        if (right > 0) {
            if (left > INT64_MAX / right) {
                return false;
            }
        } else {
            if (right < INT64_MIN / left) {
                return false;
            }
        }
    } else {
        if (right > 0) {
            if (left < INT64_MIN / right) {
                return false;
            }
        } else {
            if (left < INT64_MAX / right) {
                return false;
            }
        }
    }

    *output = left * right;

    return true;
}

/* ============================================================
 * Native timestamp conversion
 * ============================================================ */

static int64_t time_parts_to_ns(
    int64_t seconds,
    int64_t nanoseconds
)
{
    int64_t base;
    int64_t result;

    if (!time_multiply_checked(
            seconds,
            SHOEBILL_TIME_NS_PER_SECOND,
            &base
        )) {

        time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Timestamp overflow"
        );

        return -1;
    }

    if (!time_add_checked(
            base,
            nanoseconds,
            &result
        )) {

        time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Timestamp overflow"
        );

        return -1;
    }

    return result;
}

#if !defined(_WIN32)

static int64_t time_timespec_to_ns(
    const struct timespec *value
)
{
    if (value == NULL) {
        return -1;
    }

    return time_parts_to_ns(
        (int64_t)value->tv_sec,
        (int64_t)value->tv_nsec
    );
}

static int64_t time_timeval_to_ns(
    const struct timeval *value
)
{
    if (value == NULL) {
        return -1;
    }

    return time_parts_to_ns(
        (int64_t)value->tv_sec,
        (int64_t)value->tv_usec * 1000
    );
}

static int64_t time_posix_clock_ns(clockid_t clock)
{
    struct timespec value;

    if (clock_gettime(clock, &value) != 0) {
        time_native_error();

        return -1;
    }

    int64_t result = time_timespec_to_ns(&value);

    if (result >= 0) {
        time_success();
    }

    return result;
}

#else

static uint64_t time_filetime_value(FILETIME value)
{
    ULARGE_INTEGER result;

    result.LowPart = value.dwLowDateTime;
    result.HighPart = value.dwHighDateTime;

    return result.QuadPart;
}

static int64_t time_filetime_duration_ns(
    FILETIME value
)
{
    uint64_t ticks = time_filetime_value(value);

    if (ticks > (uint64_t)INT64_MAX / 100) {
        time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "FILETIME overflow"
        );

        return -1;
    }

    return (int64_t)(ticks * 100);
}

#endif

/* ============================================================
 * Monotonic clock
 *
 * Required ABI for Shoebill benchmarks.
 * ============================================================ */

int64_t shoebill_monotonic_ns(void)
{
#if defined(_WIN32)

    LARGE_INTEGER counter;
    LARGE_INTEGER frequency;

    if (!QueryPerformanceCounter(&counter) ||
        !QueryPerformanceFrequency(&frequency) ||
        frequency.QuadPart <= 0 ||
        counter.QuadPart < 0) {

        time_native_error();

        return -1;
    }

    int64_t seconds =
        counter.QuadPart / frequency.QuadPart;

    int64_t remainder =
        counter.QuadPart % frequency.QuadPart;

    long double fraction =
        ((long double)remainder *
         1000000000.0L) /
        (long double)frequency.QuadPart;

    int64_t result = time_parts_to_ns(
        seconds,
        (int64_t)fraction
    );

    if (result >= 0) {
        time_success();
    }

    return result;

#else

    return time_posix_clock_ns(
        CLOCK_MONOTONIC
    );

#endif
}

int64_t shoebill_monotonic_us(void)
{
    int64_t value = shoebill_monotonic_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_US;
}

int64_t shoebill_monotonic_ms(void)
{
    int64_t value = shoebill_monotonic_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_MS;
}

double shoebill_monotonic_seconds(void)
{
    int64_t value = shoebill_monotonic_ns();

    return value < 0
        ? -1.0
        : (double)value / 1000000000.0;
}

/* ============================================================
 * Realtime clock
 * ============================================================ */

int64_t shoebill_realtime_ns(void)
{
#if defined(_WIN32)

    FILETIME value;

    GetSystemTimePreciseAsFileTime(&value);

    uint64_t ticks = time_filetime_value(value);

    const uint64_t epoch =
        UINT64_C(116444736000000000);

    if (ticks < epoch) {
        return time_error(
            SHOEBILL_TIME_UNSUPPORTED,
            0,
            "Pre-Unix timestamps are unsupported"
        );
    }

    ticks -= epoch;

    if (ticks > (uint64_t)INT64_MAX / 100) {
        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Realtime timestamp overflow"
        );
    }

    time_success();

    return (int64_t)(ticks * 100);

#else

    return time_posix_clock_ns(
        CLOCK_REALTIME
    );

#endif
}

int64_t shoebill_realtime_us(void)
{
    int64_t value = shoebill_realtime_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_US;
}

int64_t shoebill_realtime_ms(void)
{
    int64_t value = shoebill_realtime_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_MS;
}

int64_t shoebill_unix_timestamp(void)
{
    int64_t value = shoebill_realtime_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_SECOND;
}

/* ============================================================
 * Raw monotonic clock
 * ============================================================ */

int64_t shoebill_monotonic_raw_ns(void)
{
#if defined(CLOCK_MONOTONIC_RAW)

    return time_posix_clock_ns(
        CLOCK_MONOTONIC_RAW
    );

#else

    time_error(
        SHOEBILL_TIME_UNSUPPORTED,
        0,
        "Raw monotonic clock is unavailable"
    );

    return -1;

#endif
}

/* ============================================================
 * Boot clock
 * ============================================================ */

int64_t shoebill_boottime_ns(void)
{
#if defined(_WIN32)

    uint64_t milliseconds = GetTickCount64();

    if (milliseconds >
        (uint64_t)INT64_MAX /
        SHOEBILL_TIME_NS_PER_MS) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Boot clock overflow"
        );
    }

    time_success();

    return (int64_t)milliseconds *
           SHOEBILL_TIME_NS_PER_MS;

#elif defined(CLOCK_BOOTTIME)

    return time_posix_clock_ns(
        CLOCK_BOOTTIME
    );

#else

    time_error(
        SHOEBILL_TIME_UNSUPPORTED,
        0,
        "Boot clock is unavailable"
    );

    return -1;

#endif
}

/* ============================================================
 * Process CPU clock
 * ============================================================ */

int64_t shoebill_process_cpu_ns(void)
{
#if defined(_WIN32)

    FILETIME creation;
    FILETIME exit_time;
    FILETIME kernel;
    FILETIME user;

    if (!GetProcessTimes(
            GetCurrentProcess(),
            &creation,
            &exit_time,
            &kernel,
            &user
        )) {

        time_native_error();

        return -1;
    }

    int64_t kernel_ns =
        time_filetime_duration_ns(kernel);

    int64_t user_ns =
        time_filetime_duration_ns(user);

    int64_t result;

    if (kernel_ns < 0 ||
        user_ns < 0 ||
        !time_add_checked(
            kernel_ns,
            user_ns,
            &result
        )) {

        return -1;
    }

    time_success();

    return result;

#elif defined(CLOCK_PROCESS_CPUTIME_ID)

    return time_posix_clock_ns(
        CLOCK_PROCESS_CPUTIME_ID
    );

#else

    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        time_native_error();

        return -1;
    }

    int64_t user =
        time_timeval_to_ns(&usage.ru_utime);

    int64_t system =
        time_timeval_to_ns(&usage.ru_stime);

    int64_t result;

    if (user < 0 ||
        system < 0 ||
        !time_add_checked(
            user,
            system,
            &result
        )) {

        return -1;
    }

    time_success();

    return result;

#endif
}

/* ============================================================
 * Thread CPU clock
 * ============================================================ */

int64_t shoebill_thread_cpu_ns(void)
{
#if defined(_WIN32)

    FILETIME creation;
    FILETIME exit_time;
    FILETIME kernel;
    FILETIME user;

    if (!GetThreadTimes(
            GetCurrentThread(),
            &creation,
            &exit_time,
            &kernel,
            &user
        )) {

        time_native_error();

        return -1;
    }

    int64_t kernel_ns =
        time_filetime_duration_ns(kernel);

    int64_t user_ns =
        time_filetime_duration_ns(user);

    int64_t result;

    if (kernel_ns < 0 ||
        user_ns < 0 ||
        !time_add_checked(
            kernel_ns,
            user_ns,
            &result
        )) {

        return -1;
    }

    time_success();

    return result;

#elif defined(CLOCK_THREAD_CPUTIME_ID)

    return time_posix_clock_ns(
        CLOCK_THREAD_CPUTIME_ID
    );

#else

    time_error(
        SHOEBILL_TIME_UNSUPPORTED,
        0,
        "Thread CPU clock is unavailable"
    );

    return -1;

#endif
}

/* ============================================================
 * CPU usage information
 * ============================================================ */

int32_t shoebill_process_cpu_time(
    ShoebillCpuTime *output
)
{
    if (output == NULL) {
        return time_invalid(
            "Missing CPU time output"
        );
    }

#if defined(_WIN32)

    FILETIME creation;
    FILETIME exit_time;
    FILETIME kernel;
    FILETIME user;

    if (!GetProcessTimes(
            GetCurrentProcess(),
            &creation,
            &exit_time,
            &kernel,
            &user
        )) {

        return time_native_error();
    }

    output->user_ns =
        time_filetime_duration_ns(user);

    output->system_ns =
        time_filetime_duration_ns(kernel);

#else

    struct rusage usage;

    if (getrusage(RUSAGE_SELF, &usage) != 0) {
        return time_native_error();
    }

    output->user_ns =
        time_timeval_to_ns(&usage.ru_utime);

    output->system_ns =
        time_timeval_to_ns(&usage.ru_stime);

#endif

    if (output->user_ns < 0 ||
        output->system_ns < 0 ||
        !time_add_checked(
            output->user_ns,
            output->system_ns,
            &output->total_ns
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "CPU time overflow"
        );
    }

    return time_success();
}

/* ============================================================
 * Generic clock interface
 * ============================================================ */

int64_t shoebill_clock_now_ns(int32_t clock)
{
    switch (clock) {
        case SHOEBILL_CLOCK_MONOTONIC:
            return shoebill_monotonic_ns();

        case SHOEBILL_CLOCK_REALTIME:
            return shoebill_realtime_ns();

        case SHOEBILL_CLOCK_PROCESS:
            return shoebill_process_cpu_ns();

        case SHOEBILL_CLOCK_THREAD:
            return shoebill_thread_cpu_ns();

        case SHOEBILL_CLOCK_MONOTONIC_RAW:
            return shoebill_monotonic_raw_ns();

        case SHOEBILL_CLOCK_BOOTTIME:
            return shoebill_boottime_ns();

        default:
            time_invalid("Invalid clock identifier");

            return -1;
    }
}

bool shoebill_clock_available(int32_t clock)
{
    return shoebill_clock_now_ns(clock) >= 0;
}

const char *shoebill_clock_name(int32_t clock)
{
    switch (clock) {
        case SHOEBILL_CLOCK_MONOTONIC:
            return "monotonic";

        case SHOEBILL_CLOCK_REALTIME:
            return "realtime";

        case SHOEBILL_CLOCK_PROCESS:
            return "process-cpu";

        case SHOEBILL_CLOCK_THREAD:
            return "thread-cpu";

        case SHOEBILL_CLOCK_MONOTONIC_RAW:
            return "monotonic-raw";

        case SHOEBILL_CLOCK_BOOTTIME:
            return "boottime";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Clock resolution
 * ============================================================ */

int64_t shoebill_clock_resolution_ns(
    int32_t clock
)
{
#if defined(_WIN32)

    if (clock == SHOEBILL_CLOCK_MONOTONIC) {
        LARGE_INTEGER frequency;

        if (!QueryPerformanceFrequency(
                &frequency
            ) ||
            frequency.QuadPart <= 0) {

            time_native_error();

            return -1;
        }

        return (int64_t)ceill(
            1000000000.0L /
            (long double)frequency.QuadPart
        );
    }

    /*
     * FILETIME representation has 100 ns units.
     * This does not guarantee 100 ns actual resolution.
     */

    time_error(
        SHOEBILL_TIME_UNSUPPORTED,
        0,
        "Effective clock resolution is unavailable"
    );

    return -1;

#else

    clockid_t native_clock;

    switch (clock) {
        case SHOEBILL_CLOCK_MONOTONIC:
            native_clock = CLOCK_MONOTONIC;
            break;

        case SHOEBILL_CLOCK_REALTIME:
            native_clock = CLOCK_REALTIME;
            break;

#ifdef CLOCK_PROCESS_CPUTIME_ID
        case SHOEBILL_CLOCK_PROCESS:
            native_clock = CLOCK_PROCESS_CPUTIME_ID;
            break;
#endif

#ifdef CLOCK_THREAD_CPUTIME_ID
        case SHOEBILL_CLOCK_THREAD:
            native_clock = CLOCK_THREAD_CPUTIME_ID;
            break;
#endif

#ifdef CLOCK_MONOTONIC_RAW
        case SHOEBILL_CLOCK_MONOTONIC_RAW:
            native_clock = CLOCK_MONOTONIC_RAW;
            break;
#endif

#ifdef CLOCK_BOOTTIME
        case SHOEBILL_CLOCK_BOOTTIME:
            native_clock = CLOCK_BOOTTIME;
            break;
#endif

        default:
            return time_error(
                SHOEBILL_TIME_UNSUPPORTED,
                0,
                "Clock resolution unavailable"
            );
    }

    struct timespec resolution;

    if (clock_getres(
            native_clock,
            &resolution
        ) != 0) {

        time_native_error();

        return -1;
    }

    time_success();

    return time_timespec_to_ns(&resolution);

#endif
}

/* ============================================================
 * Duration conversion
 * ============================================================ */

static int64_t time_unit_factor(int32_t unit)
{
    switch (unit) {
        case SHOEBILL_TIME_UNIT_NS:
            return 1;

        case SHOEBILL_TIME_UNIT_US:
            return SHOEBILL_TIME_NS_PER_US;

        case SHOEBILL_TIME_UNIT_MS:
            return SHOEBILL_TIME_NS_PER_MS;

        case SHOEBILL_TIME_UNIT_SECOND:
            return SHOEBILL_TIME_NS_PER_SECOND;

        case SHOEBILL_TIME_UNIT_MINUTE:
            return SHOEBILL_TIME_NS_PER_MINUTE;

        case SHOEBILL_TIME_UNIT_HOUR:
            return SHOEBILL_TIME_NS_PER_HOUR;

        case SHOEBILL_TIME_UNIT_DAY:
            return SHOEBILL_TIME_NS_PER_DAY;

        case SHOEBILL_TIME_UNIT_WEEK:
            return SHOEBILL_TIME_NS_PER_WEEK;

        default:
            return -1;
    }
}

int32_t shoebill_time_to_ns(
    int64_t value,
    int32_t unit,
    int64_t *output
)
{
    int64_t factor = time_unit_factor(unit);

    if (factor < 0 || output == NULL) {
        return time_invalid(
            "Invalid duration conversion"
        );
    }

    if (!time_multiply_checked(
            value,
            factor,
            output
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Duration conversion overflow"
        );
    }

    return time_success();
}

int32_t shoebill_time_convert(
    int64_t value,
    int32_t source_unit,
    int32_t destination_unit,
    int64_t *output
)
{
    int64_t source =
        time_unit_factor(source_unit);

    int64_t destination =
        time_unit_factor(destination_unit);

    if (source < 0 ||
        destination < 0 ||
        output == NULL) {

        return time_invalid(
            "Invalid time conversion"
        );
    }

    if (source >= destination) {
        if (!time_multiply_checked(
                value,
                source / destination,
                output
            )) {

            return time_error(
                SHOEBILL_TIME_OVERFLOW,
                0,
                "Time conversion overflow"
            );
        }
    } else {
        *output =
            value / (destination / source);
    }

    return time_success();
}

int64_t shoebill_ns_to_us(int64_t value)
{
    return value / SHOEBILL_TIME_NS_PER_US;
}

int64_t shoebill_ns_to_ms(int64_t value)
{
    return value / SHOEBILL_TIME_NS_PER_MS;
}

double shoebill_ns_to_seconds(int64_t value)
{
    return (double)value / 1000000000.0;
}

double shoebill_ns_to_minutes(int64_t value)
{
    return (double)value / 60000000000.0;
}

double shoebill_ns_to_hours(int64_t value)
{
    return (double)value / 3600000000000.0;
}

double shoebill_ns_to_days(int64_t value)
{
    return (double)value / 86400000000000.0;
}

/* ============================================================
 * Duration arithmetic
 * ============================================================ */

int32_t shoebill_duration_add(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (output == NULL) {
        return time_invalid("Missing duration output");
    }

    if (!time_add_checked(left, right, output)) {
        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Duration addition overflow"
        );
    }

    return time_success();
}

int32_t shoebill_duration_subtract(
    int64_t left,
    int64_t right,
    int64_t *output
)
{
    if (output == NULL) {
        return time_invalid("Missing duration output");
    }

    if (!time_subtract_checked(
            left,
            right,
            output
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Duration subtraction overflow"
        );
    }

    return time_success();
}

int32_t shoebill_duration_multiply(
    int64_t duration,
    int64_t factor,
    int64_t *output
)
{
    if (output == NULL) {
        return time_invalid("Missing duration output");
    }

    if (!time_multiply_checked(
            duration,
            factor,
            output
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Duration multiplication overflow"
        );
    }

    return time_success();
}

int32_t shoebill_duration_compare(
    int64_t left,
    int64_t right
)
{
    return (left > right) - (left < right);
}

int64_t shoebill_duration_min(
    int64_t left,
    int64_t right
)
{
    return left < right ? left : right;
}

int64_t shoebill_duration_max(
    int64_t left,
    int64_t right
)
{
    return left > right ? left : right;
}

int64_t shoebill_duration_clamp(
    int64_t value,
    int64_t minimum,
    int64_t maximum
)
{
    if (minimum > maximum) {
        time_invalid("Invalid duration range");

        return -1;
    }

    if (value < minimum) {
        return minimum;
    }

    if (value > maximum) {
        return maximum;
    }

    return value;
}

/* ============================================================
 * Timestamp normalization
 * ============================================================ */

int32_t shoebill_timestamp_from_ns(
    int64_t value,
    ShoebillTimestamp *output
)
{
    if (output == NULL) {
        return time_invalid(
            "Missing timestamp output"
        );
    }

    output->seconds =
        value / SHOEBILL_TIME_NS_PER_SECOND;

    int64_t remainder =
        value % SHOEBILL_TIME_NS_PER_SECOND;

    if (remainder < 0) {
        --output->seconds;

        remainder +=
            SHOEBILL_TIME_NS_PER_SECOND;
    }

    output->nanoseconds =
        (int32_t)remainder;

    output->reserved = 0;

    return time_success();
}

int32_t shoebill_timestamp_to_ns(
    const ShoebillTimestamp *timestamp,
    int64_t *output
)
{
    if (timestamp == NULL ||
        output == NULL ||
        timestamp->nanoseconds < 0 ||
        timestamp->nanoseconds >= 1000000000) {

        return time_invalid("Invalid timestamp");
    }

    int64_t seconds = timestamp->seconds;
    int64_t fraction = timestamp->nanoseconds;

    /*
     * Avoid intermediate underflow for negative timestamps.
     */

    if (seconds < 0 && fraction > 0) {
        ++seconds;

        fraction -=
            SHOEBILL_TIME_NS_PER_SECOND;
    }

    int64_t base;

    if (!time_multiply_checked(
            seconds,
            SHOEBILL_TIME_NS_PER_SECOND,
            &base
        ) ||
        !time_add_checked(
            base,
            fraction,
            output
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Timestamp conversion overflow"
        );
    }

    return time_success();
}

int32_t shoebill_timestamp_now(
    ShoebillTimestamp *output
)
{
    int64_t value = shoebill_realtime_ns();

    if (value < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    return shoebill_timestamp_from_ns(
        value,
        output
    );
}

/* ============================================================
 * Sleeping
 * ============================================================ */

int32_t shoebill_sleep_ns(int64_t duration)
{
    if (duration < 0) {
        return time_invalid(
            "Negative sleep duration"
        );
    }

    if (duration == 0) {
        return time_success();
    }

#if defined(_WIN32)

    HANDLE timer = CreateWaitableTimerW(
        NULL,
        TRUE,
        NULL
    );

    if (timer == NULL) {
        return time_native_error();
    }

    LARGE_INTEGER due;

    int64_t ticks = duration / 100;

    if (duration % 100 != 0) {
        ++ticks;
    }

    due.QuadPart = -ticks;

    if (!SetWaitableTimer(
            timer,
            &due,
            0,
            NULL,
            NULL,
            FALSE
        )) {

        DWORD error = GetLastError();

        CloseHandle(timer);

        SetLastError(error);

        return time_native_error();
    }

    DWORD result =
        WaitForSingleObject(timer, INFINITE);

    DWORD error = GetLastError();

    CloseHandle(timer);

    if (result != WAIT_OBJECT_0) {
        SetLastError(error);

        return time_native_error();
    }

#else

    struct timespec request;

    int64_t seconds =
        duration / SHOEBILL_TIME_NS_PER_SECOND;

    request.tv_sec = (time_t)seconds;

    if ((int64_t)request.tv_sec != seconds) {
        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Sleep duration exceeds time_t"
        );
    }

    request.tv_nsec = (long)(
        duration % SHOEBILL_TIME_NS_PER_SECOND
    );

    while (nanosleep(
               &request,
               &request
           ) != 0) {

        if (errno != EINTR) {
            return time_native_error();
        }
    }

#endif

    return time_success();
}

int32_t shoebill_sleep_us(int64_t duration)
{
    int64_t nanoseconds;

    if (duration < 0 ||
        !time_multiply_checked(
            duration,
            SHOEBILL_TIME_NS_PER_US,
            &nanoseconds
        )) {

        return time_invalid(
            "Invalid microsecond sleep"
        );
    }

    return shoebill_sleep_ns(nanoseconds);
}

int32_t shoebill_sleep_ms(int64_t duration)
{
    int64_t nanoseconds;

    if (duration < 0 ||
        !time_multiply_checked(
            duration,
            SHOEBILL_TIME_NS_PER_MS,
            &nanoseconds
        )) {

        return time_invalid(
            "Invalid millisecond sleep"
        );
    }

    return shoebill_sleep_ns(nanoseconds);
}

int32_t shoebill_sleep_seconds(double duration)
{
    if (!isfinite(duration) ||
        duration < 0.0) {

        return time_invalid(
            "Invalid sleep duration"
        );
    }

    long double nanoseconds =
        (long double)duration *
        1000000000.0L;

    if (nanoseconds >=
        9223372036854775808.0L) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Sleep duration overflow"
        );
    }

    return shoebill_sleep_ns(
        (int64_t)nanoseconds
    );
}

/* ============================================================
 * Absolute deadline sleeping
 * ============================================================ */

int32_t shoebill_sleep_until_ns(
    int64_t deadline
)
{
    if (deadline < 0) {
        return time_invalid("Invalid deadline");
    }

    for (;;) {
        int64_t now = shoebill_monotonic_ns();

        if (now < 0) {
            return SHOEBILL_TIME_ERROR;
        }

        if (now >= deadline) {
            return time_success();
        }

        int32_t status =
            shoebill_sleep_ns(deadline - now);

        if (status != SHOEBILL_TIME_OK) {
            return status;
        }
    }
}

/* ============================================================
 * Deadline operations
 * ============================================================ */

int64_t shoebill_deadline_after_ns(
    int64_t duration
)
{
    if (duration < 0) {
        return time_invalid(
            "Negative deadline duration"
        );
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return -1;
    }

    int64_t deadline;

    if (!time_add_checked(
            now,
            duration,
            &deadline
        )) {

        return time_error(
            SHOEBILL_TIME_OVERFLOW,
            0,
            "Deadline overflow"
        );
    }

    time_success();

    return deadline;
}

int64_t shoebill_deadline_after_ms(
    int64_t duration
)
{
    int64_t nanoseconds;

    if (duration < 0 ||
        !time_multiply_checked(
            duration,
            SHOEBILL_TIME_NS_PER_MS,
            &nanoseconds
        )) {

        return time_invalid(
            "Invalid deadline duration"
        );
    }

    return shoebill_deadline_after_ns(
        nanoseconds
    );
}

bool shoebill_deadline_expired(
    int64_t deadline
)
{
    int64_t now = shoebill_monotonic_ns();

    return deadline >= 0 &&
           now >= 0 &&
           now >= deadline;
}

int64_t shoebill_deadline_remaining_ns(
    int64_t deadline
)
{
    if (deadline < 0) {
        return time_invalid("Invalid deadline");
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return -1;
    }

    return now >= deadline
        ? 0
        : deadline - now;
}

int64_t shoebill_deadline_remaining_ms(
    int64_t deadline
)
{
    int64_t remaining =
        shoebill_deadline_remaining_ns(deadline);

    if (remaining < 0) {
        return -1;
    }

    return remaining /
           SHOEBILL_TIME_NS_PER_MS;
}

/* ============================================================
 * Calendar validation
 * ============================================================ */

bool shoebill_time_is_leap_year(int32_t year)
{
    return year % 4 == 0 &&
           (year % 100 != 0 ||
            year % 400 == 0);
}

int32_t shoebill_time_days_in_month(
    int32_t year,
    int32_t month
)
{
    static const int32_t days[] = {
        31, 28, 31, 30,
        31, 30, 31, 31,
        30, 31, 30, 31
    };

    if (month < 1 || month > 12) {
        return SHOEBILL_TIME_INVALID;
    }

    if (month == 2 &&
        shoebill_time_is_leap_year(year)) {

        return 29;
    }

    return days[month - 1];
}

int32_t shoebill_time_days_in_year(
    int32_t year
)
{
    return shoebill_time_is_leap_year(year)
        ? 366
        : 365;
}

bool shoebill_time_valid_date(
    int32_t year,
    int32_t month,
    int32_t day
)
{
    if (year < 1 || year > 9999) {
        return false;
    }

    int32_t maximum =
        shoebill_time_days_in_month(
            year,
            month
        );

    return maximum > 0 &&
           day >= 1 &&
           day <= maximum;
}

bool shoebill_time_valid_clock(
    int32_t hour,
    int32_t minute,
    int32_t second,
    int32_t nanosecond
)
{
    return hour >= 0 &&
           hour < 24 &&
           minute >= 0 &&
           minute < 60 &&
           second >= 0 &&
           second < 60 &&
           nanosecond >= 0 &&
           nanosecond < 1000000000;
}

/* ============================================================
 * Gregorian calendar arithmetic
 * ============================================================ */

static int64_t time_days_from_civil(
    int64_t year,
    int64_t month,
    int64_t day
)
{
    year -= month <= 2;

    int64_t era =
        (year >= 0 ? year : year - 399) / 400;

    int64_t year_of_era =
        year - era * 400;

    int64_t adjusted_month =
        month + (month > 2 ? -3 : 9);

    int64_t day_of_year =
        (153 * adjusted_month + 2) / 5 +
        day - 1;

    int64_t day_of_era =
        year_of_era * 365 +
        year_of_era / 4 -
        year_of_era / 100 +
        day_of_year;

    return era * 146097 +
           day_of_era -
           719468;
}

int32_t shoebill_time_weekday(
    int32_t year,
    int32_t month,
    int32_t day
)
{
    if (!shoebill_time_valid_date(
            year,
            month,
            day
        )) {

        return SHOEBILL_TIME_INVALID;
    }

    int64_t days = time_days_from_civil(
        year,
        month,
        day
    );

    int32_t weekday =
        (int32_t)((days + 4) % 7);

    if (weekday < 0) {
        weekday += 7;
    }

    return weekday;
}

int32_t shoebill_time_day_of_year(
    int32_t year,
    int32_t month,
    int32_t day
)
{
    if (!shoebill_time_valid_date(
            year,
            month,
            day
        )) {

        return SHOEBILL_TIME_INVALID;
    }

    return (int32_t)(
        time_days_from_civil(
            year,
            month,
            day
        ) -
        time_days_from_civil(
            year,
            1,
            1
        ) + 1
    );
}

/* ============================================================
 * UTC conversion
 * ============================================================ */

int32_t shoebill_time_utc_to_unix(
    const ShoebillDateTime *value,
    int64_t *output
)
{
    if (value == NULL ||
        output == NULL ||
        !shoebill_time_valid_date(
            value->year,
            value->month,
            value->day
        ) ||
        !shoebill_time_valid_clock(
            value->hour,
            value->minute,
            value->second,
            value->nanosecond
        )) {

        return time_invalid(
            "Invalid UTC date"
        );
    }

    int64_t days = time_days_from_civil(
        value->year,
        value->month,
        value->day
    );

    *output =
        days * 86400 +
        value->hour * 3600 +
        value->minute * 60 +
        value->second;

    return time_success();
}

/* ============================================================
 * Native calendar conversion
 * ============================================================ */

static bool time_native_tm(
    int64_t seconds,
    bool local,
    struct tm *output
)
{
    time_t native = (time_t)seconds;

    if ((int64_t)native != seconds) {
        return false;
    }

#if defined(_WIN32)

    errno_t result = local
        ? localtime_s(output, &native)
        : gmtime_s(output, &native);

    return result == 0;

#else

    return local
        ? localtime_r(&native, output) != NULL
        : gmtime_r(&native, output) != NULL;

#endif
}

static int32_t time_datetime_from_unix(
    int64_t seconds,
    int32_t nanoseconds,
    bool local,
    ShoebillDateTime *output
)
{
    if (output == NULL ||
        nanoseconds < 0 ||
        nanoseconds >= 1000000000) {

        return time_invalid(
            "Invalid date conversion"
        );
    }

    struct tm value;

    if (!time_native_tm(
            seconds,
            local,
            &value
        )) {

        return time_error(
            SHOEBILL_TIME_UNSUPPORTED,
            0,
            "Native calendar conversion failed"
        );
    }

    memset(output, 0, sizeof(*output));

    output->year = value.tm_year + 1900;
    output->month = value.tm_mon + 1;
    output->day = value.tm_mday;

    output->hour = value.tm_hour;
    output->minute = value.tm_min;
    output->second = value.tm_sec;

    output->nanosecond = nanoseconds;
    output->weekday = value.tm_wday;
    output->yearday = value.tm_yday + 1;

    output->daylight_saving =
        value.tm_isdst;

    if (local) {
        int64_t interpreted;

        if (shoebill_time_utc_to_unix(
                output,
                &interpreted
            ) != SHOEBILL_TIME_OK) {

            return SHOEBILL_TIME_ERROR;
        }

        int64_t offset;

        if (!time_subtract_checked(
                interpreted,
                seconds,
                &offset
            ) ||
            offset < INT32_MIN ||
            offset > INT32_MAX) {

            return SHOEBILL_TIME_OVERFLOW;
        }

        output->utc_offset_seconds =
            (int32_t)offset;
    }

    return time_success();
}

int32_t shoebill_time_unix_to_utc(
    int64_t seconds,
    ShoebillDateTime *output
)
{
    return time_datetime_from_unix(
        seconds,
        0,
        false,
        output
    );
}

int32_t shoebill_time_unix_to_local(
    int64_t seconds,
    ShoebillDateTime *output
)
{
    return time_datetime_from_unix(
        seconds,
        0,
        true,
        output
    );
}

int32_t shoebill_time_utc_now(
    ShoebillDateTime *output
)
{
    ShoebillTimestamp timestamp;

    int32_t status =
        shoebill_timestamp_now(&timestamp);

    if (status != SHOEBILL_TIME_OK) {
        return status;
    }

    return time_datetime_from_unix(
        timestamp.seconds,
        timestamp.nanoseconds,
        false,
        output
    );
}

int32_t shoebill_time_local_now(
    ShoebillDateTime *output
)
{
    ShoebillTimestamp timestamp;

    int32_t status =
        shoebill_timestamp_now(&timestamp);

    if (status != SHOEBILL_TIME_OK) {
        return status;
    }

    return time_datetime_from_unix(
        timestamp.seconds,
        timestamp.nanoseconds,
        true,
        output
    );
}

/* ============================================================
 * Timezone information
 * ============================================================ */

int32_t shoebill_time_utc_offset_seconds(void)
{
    ShoebillDateTime value;

    if (shoebill_time_local_now(&value) !=
        SHOEBILL_TIME_OK) {

        return INT32_MIN;
    }

    return value.utc_offset_seconds;
}

int32_t shoebill_time_utc_offset_minutes(void)
{
    int32_t offset =
        shoebill_time_utc_offset_seconds();

    return offset == INT32_MIN
        ? INT32_MIN
        : offset / 60;
}

bool shoebill_time_daylight_saving(void)
{
    ShoebillDateTime value;

    return shoebill_time_local_now(&value) ==
               SHOEBILL_TIME_OK &&
           value.daylight_saving > 0;
}

/* ============================================================
 * Date formatting
 * ============================================================ */

static int64_t time_format_result(
    int result,
    uint64_t capacity
)
{
    if (result < 0) {
        return time_error(
            SHOEBILL_TIME_ERROR,
            0,
            "Time formatting failed"
        );
    }

    if ((uint64_t)result >= capacity) {
        return time_error(
            SHOEBILL_TIME_BUFFER_TOO_SMALL,
            0,
            "Time formatting buffer is too small"
        );
    }

    time_success();

    return result;
}

int64_t shoebill_time_format_date(
    const ShoebillDateTime *value,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (value == NULL ||
        buffer == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX ||
        !shoebill_time_valid_date(
            value->year,
            value->month,
            value->day
        )) {

        return time_invalid(
            "Invalid date formatting request"
        );
    }

    int result = snprintf(
        (char *)buffer,
        (size_t)capacity,
        "%04d-%02d-%02d",
        value->year,
        value->month,
        value->day
    );

    return time_format_result(
        result,
        capacity
    );
}

int64_t shoebill_time_format_clock(
    const ShoebillDateTime *value,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (value == NULL ||
        buffer == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX ||
        !shoebill_time_valid_clock(
            value->hour,
            value->minute,
            value->second,
            value->nanosecond
        )) {

        return time_invalid(
            "Invalid clock formatting request"
        );
    }

    int result = snprintf(
        (char *)buffer,
        (size_t)capacity,
        "%02d:%02d:%02d",
        value->hour,
        value->minute,
        value->second
    );

    return time_format_result(
        result,
        capacity
    );
}

int64_t shoebill_time_format_iso8601(
    const ShoebillDateTime *value,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (value == NULL ||
        buffer == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX ||
        !shoebill_time_valid_date(
            value->year,
            value->month,
            value->day
        ) ||
        !shoebill_time_valid_clock(
            value->hour,
            value->minute,
            value->second,
            value->nanosecond
        )) {

        return time_invalid(
            "Invalid ISO 8601 request"
        );
    }

    int32_t offset =
        value->utc_offset_seconds;

    if (offset <= -86400 ||
        offset >= 86400 ||
        offset % 60 != 0) {

        return time_invalid(
            "Invalid ISO 8601 UTC offset"
        );
    }

    int result;

    if (offset == 0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%04d-%02d-%02dT"
            "%02d:%02d:%02d.%09dZ",
            value->year,
            value->month,
            value->day,
            value->hour,
            value->minute,
            value->second,
            value->nanosecond
        );
    } else {
        char sign = offset < 0 ? '-' : '+';

        int32_t absolute =
            offset < 0 ? -offset : offset;

        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%04d-%02d-%02dT"
            "%02d:%02d:%02d.%09d"
            "%c%02d:%02d",
            value->year,
            value->month,
            value->day,
            value->hour,
            value->minute,
            value->second,
            value->nanosecond,
            sign,
            absolute / 3600,
            (absolute % 3600) / 60
        );
    }

    return time_format_result(
        result,
        capacity
    );
}

int64_t shoebill_time_format_utc_now(
    uint8_t *buffer,
    uint64_t capacity
)
{
    ShoebillDateTime value;

    int32_t status =
        shoebill_time_utc_now(&value);

    if (status != SHOEBILL_TIME_OK) {
        return status;
    }

    return shoebill_time_format_iso8601(
        &value,
        buffer,
        capacity
    );
}

int64_t shoebill_time_format_local_now(
    uint8_t *buffer,
    uint64_t capacity
)
{
    ShoebillDateTime value;

    int32_t status =
        shoebill_time_local_now(&value);

    if (status != SHOEBILL_TIME_OK) {
        return status;
    }

    return shoebill_time_format_iso8601(
        &value,
        buffer,
        capacity
    );
}

/* ============================================================
 * Human-readable duration formatting
 * ============================================================ */

int64_t shoebill_time_format_duration(
    int64_t duration,
    uint8_t *buffer,
    uint64_t capacity
)
{
    if (buffer == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX) {

        return time_invalid(
            "Invalid duration output buffer"
        );
    }

    double absolute = fabs((double)duration);

    int result;

    if (absolute < 1000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.0f ns",
            (double)duration
        );
    } else if (absolute < 1000000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f us",
            (double)duration / 1000.0
        );
    } else if (absolute < 1000000000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f ms",
            (double)duration / 1000000.0
        );
    } else if (absolute < 60000000000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f s",
            (double)duration / 1000000000.0
        );
    } else if (absolute < 3600000000000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f min",
            (double)duration / 60000000000.0
        );
    } else if (absolute < 86400000000000.0) {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f h",
            (double)duration / 3600000000000.0
        );
    } else {
        result = snprintf(
            (char *)buffer,
            (size_t)capacity,
            "%.3f d",
            (double)duration / 86400000000000.0
        );
    }

    return time_format_result(
        result,
        capacity
    );
}

/* ============================================================
 * Library lifecycle
 * ============================================================ */

int32_t shoebill_time_init(void)
{
    if (time_initialized) {
        return time_success();
    }

    int64_t origin = shoebill_monotonic_ns();

    if (origin < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    memset(time_timers, 0, sizeof(time_timers));

    memset(
        time_stopwatches,
        0,
        sizeof(time_stopwatches)
    );

    memset(
        time_profiles,
        0,
        sizeof(time_profiles)
    );

    time_origin_ns = origin;
    time_initialized = true;

    return time_success();
}

void shoebill_time_shutdown(void)
{
    memset(time_timers, 0, sizeof(time_timers));

    memset(
        time_stopwatches,
        0,
        sizeof(time_stopwatches)
    );

    memset(
        time_profiles,
        0,
        sizeof(time_profiles)
    );

    time_initialized = false;
    time_origin_ns = 0;

    frame_started_ns = -1;
    frame_previous_ns = -1;
    frame_duration_ns = 0;

    frame_count = 0;
    frame_mean_ns = 0.0;

    frame_minimum_ns = INT64_MAX;
    frame_maximum_ns = 0;
}

bool shoebill_time_initialized(void)
{
    return time_initialized;
}

/* ============================================================
 * Application uptime
 * ============================================================ */

int64_t shoebill_time_uptime_ns(void)
{
    if (!time_initialized) {
        if (shoebill_time_init() !=
            SHOEBILL_TIME_OK) {

            return -1;
        }
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < time_origin_ns) {
        return -1;
    }

    return now - time_origin_ns;
}

int64_t shoebill_time_uptime_ms(void)
{
    int64_t value = shoebill_time_uptime_ns();

    return value < 0
        ? -1
        : value / SHOEBILL_TIME_NS_PER_MS;
}

double shoebill_time_uptime_seconds(void)
{
    int64_t value = shoebill_time_uptime_ns();

    return value < 0
        ? -1.0
        : (double)value / 1000000000.0;
}

/* ============================================================
 * Timer registry
 * ============================================================ */

static ShoebillTimer *time_timer_find(
    int32_t id
)
{
    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_TIMERS;
         ++index) {

        if (time_timers[index].occupied &&
            time_timers[index].id == id) {

            return &time_timers[index];
        }
    }

    return NULL;
}

static int32_t time_timer_allocate_id(void)
{
    for (size_t attempt = 0;
         attempt <= SHOEBILL_TIME_MAX_TIMERS;
         ++attempt) {

        int32_t candidate =
            time_next_timer_id;

        time_next_timer_id =
            time_next_timer_id == INT32_MAX
                ? 1
                : time_next_timer_id + 1;

        if (time_timer_find(candidate) == NULL) {
            return candidate;
        }
    }

    return SHOEBILL_TIME_LIMIT;
}

/* ============================================================
 * Timer creation
 * ============================================================ */

int32_t shoebill_timer_create(
    int64_t duration,
    bool repeating
)
{
    if (duration <= 0) {
        return time_invalid(
            "Invalid timer duration"
        );
    }

    if (!time_initialized &&
        shoebill_time_init() != SHOEBILL_TIME_OK) {

        return SHOEBILL_TIME_ERROR;
    }

    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_TIMERS;
         ++index) {

        ShoebillTimer *timer =
            &time_timers[index];

        if (timer->occupied) {
            continue;
        }

        int32_t id = time_timer_allocate_id();

        if (id <= 0) {
            return id;
        }

        memset(timer, 0, sizeof(*timer));

        timer->occupied = true;
        timer->id = id;
        timer->state = SHOEBILL_TIMER_READY;

        timer->duration_ns = duration;
        timer->repeating = repeating;

        time_success();

        return id;
    }

    return time_error(
        SHOEBILL_TIME_LIMIT,
        0,
        "Timer registry is full"
    );
}

int32_t shoebill_timer_create_ms(
    int64_t duration,
    bool repeating
)
{
    int64_t nanoseconds;

    if (!time_multiply_checked(
            duration,
            SHOEBILL_TIME_NS_PER_MS,
            &nanoseconds
        )) {

        return SHOEBILL_TIME_OVERFLOW;
    }

    return shoebill_timer_create(
        nanoseconds,
        repeating
    );
}

/* ============================================================
 * Timer start
 * ============================================================ */

int32_t shoebill_timer_start(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t deadline;

    if (!time_add_checked(
            now,
            timer->duration_ns,
            &deadline
        )) {

        return SHOEBILL_TIME_OVERFLOW;
    }

    timer->started_ns = now;
    timer->deadline_ns = deadline;

    timer->paused_remaining_ns = 0;
    timer->expiration_count = 0;

    timer->state = SHOEBILL_TIMER_RUNNING;

    return time_success();
}

/* ============================================================
 * Timer update
 *
 * Repeating timers preserve their original cadence.
 * ============================================================ */

static int32_t time_timer_update_internal(
    ShoebillTimer *timer,
    int64_t now
)
{
    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (timer->state != SHOEBILL_TIMER_RUNNING) {
        return 0;
    }

    if (now < timer->deadline_ns) {
        return 0;
    }

    if (!timer->repeating) {
        timer->state = SHOEBILL_TIMER_EXPIRED;

        if (timer->expiration_count < UINT64_MAX) {
            ++timer->expiration_count;
        }

        return 1;
    }

    int64_t overdue =
        now - timer->deadline_ns;

    uint64_t periods =
        (uint64_t)(
            overdue / timer->duration_ns
        ) + 1;

    if (UINT64_MAX -
        timer->expiration_count < periods) {

        timer->expiration_count = UINT64_MAX;
    } else {
        timer->expiration_count += periods;
    }

    int64_t remainder =
        overdue % timer->duration_ns;

    int64_t remaining =
        timer->duration_ns - remainder;

    if (!time_add_checked(
            now,
            remaining,
            &timer->deadline_ns
        )) {

        timer->state = SHOEBILL_TIMER_STOPPED;

        return SHOEBILL_TIME_OVERFLOW;
    }

    timer->started_ns =
        timer->deadline_ns -
        timer->duration_ns;

    return periods > INT32_MAX
        ? INT32_MAX
        : (int32_t)periods;
}

int32_t shoebill_timer_update(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    return time_timer_update_internal(
        timer,
        now
    );
}

int32_t shoebill_timer_update_all(void)
{
    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t expired = 0;

    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_TIMERS;
         ++index) {

        if (!time_timers[index].occupied) {
            continue;
        }

        int32_t result =
            time_timer_update_internal(
                &time_timers[index],
                now
            );

        if (result < 0) {
            return result;
        }

        expired += result;
    }

    return expired > INT32_MAX
        ? INT32_MAX
        : (int32_t)expired;
}

/* ============================================================
 * Timer pause and resume
 * ============================================================ */

int32_t shoebill_timer_pause(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (timer->state != SHOEBILL_TIMER_RUNNING) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    int32_t updated =
        time_timer_update_internal(timer, now);

    if (updated < 0) {
        return updated;
    }

    if (timer->state != SHOEBILL_TIMER_RUNNING) {
        return SHOEBILL_TIME_INVALID;
    }

    timer->paused_remaining_ns =
        timer->deadline_ns - now;

    timer->state = SHOEBILL_TIMER_PAUSED;

    return time_success();
}

int32_t shoebill_timer_resume(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (timer->state != SHOEBILL_TIMER_PAUSED) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    if (!time_add_checked(
            now,
            timer->paused_remaining_ns,
            &timer->deadline_ns
        )) {

        return SHOEBILL_TIME_OVERFLOW;
    }

    timer->started_ns =
        timer->deadline_ns -
        timer->duration_ns;

    timer->state = SHOEBILL_TIMER_RUNNING;

    return time_success();
}

/* ============================================================
 * Timer stop and reset
 * ============================================================ */

int32_t shoebill_timer_stop(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    timer->state = SHOEBILL_TIMER_STOPPED;

    return time_success();
}

int32_t shoebill_timer_reset(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    timer->state = SHOEBILL_TIMER_READY;

    timer->started_ns = 0;
    timer->deadline_ns = 0;

    timer->paused_remaining_ns = 0;
    timer->expiration_count = 0;

    return time_success();
}

int32_t shoebill_timer_restart(int32_t id)
{
    return shoebill_timer_start(id);
}

int32_t shoebill_timer_destroy(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    memset(timer, 0, sizeof(*timer));

    return time_success();
}

/* ============================================================
 * Timer properties
 * ============================================================ */

bool shoebill_timer_exists(int32_t id)
{
    return time_timer_find(id) != NULL;
}

int32_t shoebill_timer_state(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    int32_t status = shoebill_timer_update(id);

    if (status < 0) {
        return status;
    }

    return timer->state;
}

bool shoebill_timer_running(int32_t id)
{
    return shoebill_timer_state(id) ==
           SHOEBILL_TIMER_RUNNING;
}

bool shoebill_timer_expired(int32_t id)
{
    return shoebill_timer_state(id) ==
           SHOEBILL_TIMER_EXPIRED;
}

int64_t shoebill_timer_duration_ns(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    return timer != NULL
        ? timer->duration_ns
        : SHOEBILL_TIME_NOT_FOUND;
}

int64_t shoebill_timer_remaining_ns(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    int32_t status =
        time_timer_update_internal(timer, now);

    if (status < 0) {
        return status;
    }

    switch (timer->state) {
        case SHOEBILL_TIMER_RUNNING:
            return timer->deadline_ns - now;

        case SHOEBILL_TIMER_PAUSED:
            return timer->paused_remaining_ns;

        case SHOEBILL_TIMER_READY:
            return timer->duration_ns;

        default:
            return 0;
    }
}

int64_t shoebill_timer_elapsed_ns(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (timer->state == SHOEBILL_TIMER_STOPPED) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t remaining =
        shoebill_timer_remaining_ns(id);

    if (remaining < 0) {
        return remaining;
    }

    return timer->duration_ns - remaining;
}

uint64_t shoebill_timer_expiration_count(
    int32_t id
)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return 0;
    }

    shoebill_timer_update(id);

    return timer->expiration_count;
}

double shoebill_timer_progress(int32_t id)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL ||
        timer->duration_ns <= 0) {

        return -1.0;
    }

    int64_t elapsed =
        shoebill_timer_elapsed_ns(id);

    if (elapsed < 0) {
        return -1.0;
    }

    return (double)elapsed /
           (double)timer->duration_ns;
}

int32_t shoebill_timer_information(
    int32_t id,
    ShoebillTimerInformation *output
)
{
    ShoebillTimer *timer =
        time_timer_find(id);

    if (timer == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (output == NULL) {
        return time_invalid(
            "Missing timer information output"
        );
    }

    int64_t remaining =
        shoebill_timer_remaining_ns(id);

    if (remaining < 0) {
        return (int32_t)remaining;
    }

    memset(output, 0, sizeof(*output));

    output->id = timer->id;
    output->state = timer->state;

    output->duration_ns = timer->duration_ns;
    output->remaining_ns = remaining;

    output->elapsed_ns =
        timer->state == SHOEBILL_TIMER_STOPPED
            ? -1
            : timer->duration_ns - remaining;

    output->deadline_ns = timer->deadline_ns;

    output->expiration_count =
        timer->expiration_count;

    output->repeating = timer->repeating;

    output->running =
        timer->state == SHOEBILL_TIMER_RUNNING;

    output->expired =
        timer->state == SHOEBILL_TIMER_EXPIRED;

    return time_success();
}

uint32_t shoebill_timer_count(void)
{
    uint32_t count = 0;

    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_TIMERS;
         ++index) {

        count += time_timers[index].occupied;
    }

    return count;
}

/* ============================================================
 * Stopwatch registry
 * ============================================================ */

static ShoebillStopwatch *time_stopwatch_find(
    int32_t id
)
{
    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_STOPWATCHES;
         ++index) {

        if (time_stopwatches[index].occupied &&
            time_stopwatches[index].id == id) {

            return &time_stopwatches[index];
        }
    }

    return NULL;
}

static int32_t time_stopwatch_allocate_id(void)
{
    for (size_t attempt = 0;
         attempt <= SHOEBILL_TIME_MAX_STOPWATCHES;
         ++attempt) {

        int32_t id = time_next_stopwatch_id;

        time_next_stopwatch_id =
            time_next_stopwatch_id == INT32_MAX
                ? 1
                : time_next_stopwatch_id + 1;

        if (time_stopwatch_find(id) == NULL) {
            return id;
        }
    }

    return SHOEBILL_TIME_LIMIT;
}

/* ============================================================
 * Stopwatch creation
 * ============================================================ */

int32_t shoebill_stopwatch_create(void)
{
    if (!time_initialized &&
        shoebill_time_init() != SHOEBILL_TIME_OK) {

        return SHOEBILL_TIME_ERROR;
    }

    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_STOPWATCHES;
         ++index) {

        ShoebillStopwatch *watch =
            &time_stopwatches[index];

        if (watch->occupied) {
            continue;
        }

        int32_t id =
            time_stopwatch_allocate_id();

        if (id <= 0) {
            return id;
        }

        memset(watch, 0, sizeof(*watch));

        watch->occupied = true;
        watch->id = id;

        watch->state = SHOEBILL_TIMER_READY;

        watch->best_lap_ns = INT64_MAX;

        time_success();

        return id;
    }

    return time_error(
        SHOEBILL_TIME_LIMIT,
        0,
        "Stopwatch registry is full"
    );
}

int32_t shoebill_stopwatch_start(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state == SHOEBILL_TIMER_RUNNING) {
        return SHOEBILL_TIME_BUSY;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    watch->started_ns = now;
    watch->state = SHOEBILL_TIMER_RUNNING;

    return time_success();
}

int64_t shoebill_stopwatch_elapsed_ns(
    int32_t id
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state != SHOEBILL_TIMER_RUNNING) {
        return watch->accumulated_ns;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < watch->started_ns) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t result;

    if (!time_add_checked(
            watch->accumulated_ns,
            now - watch->started_ns,
            &result
        )) {

        return SHOEBILL_TIME_OVERFLOW;
    }

    return result;
}

int64_t shoebill_stopwatch_elapsed_ms(
    int32_t id
)
{
    int64_t elapsed =
        shoebill_stopwatch_elapsed_ns(id);

    return elapsed < 0
        ? elapsed
        : elapsed / SHOEBILL_TIME_NS_PER_MS;
}

double shoebill_stopwatch_elapsed_seconds(
    int32_t id
)
{
    int64_t elapsed =
        shoebill_stopwatch_elapsed_ns(id);

    return elapsed < 0
        ? -1.0
        : (double)elapsed / 1000000000.0;
}

int32_t shoebill_stopwatch_pause(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state != SHOEBILL_TIMER_RUNNING) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t elapsed =
        shoebill_stopwatch_elapsed_ns(id);

    if (elapsed < 0) {
        return (int32_t)elapsed;
    }

    watch->accumulated_ns = elapsed;
    watch->state = SHOEBILL_TIMER_PAUSED;

    return time_success();
}

int32_t shoebill_stopwatch_resume(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state != SHOEBILL_TIMER_PAUSED) {
        return SHOEBILL_TIME_INVALID;
    }

    return shoebill_stopwatch_start(id);
}

int32_t shoebill_stopwatch_stop(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state == SHOEBILL_TIMER_RUNNING) {
        int32_t status =
            shoebill_stopwatch_pause(id);

        if (status != SHOEBILL_TIME_OK) {
            return status;
        }
    }

    watch->state = SHOEBILL_TIMER_STOPPED;

    return time_success();
}

int32_t shoebill_stopwatch_reset(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    watch->state = SHOEBILL_TIMER_READY;

    watch->started_ns = 0;
    watch->accumulated_ns = 0;

    watch->lap_origin_ns = 0;
    watch->last_lap_ns = 0;
    watch->best_lap_ns = INT64_MAX;
    watch->worst_lap_ns = 0;

    watch->lap_count = 0;

    return time_success();
}

int32_t shoebill_stopwatch_restart(int32_t id)
{
    int32_t status =
        shoebill_stopwatch_reset(id);

    if (status != SHOEBILL_TIME_OK) {
        return status;
    }

    return shoebill_stopwatch_start(id);
}

int32_t shoebill_stopwatch_destroy(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    memset(watch, 0, sizeof(*watch));

    return time_success();
}

/* ============================================================
 * Stopwatch laps
 * ============================================================ */

int64_t shoebill_stopwatch_lap(int32_t id)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (watch->state != SHOEBILL_TIMER_RUNNING) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t elapsed =
        shoebill_stopwatch_elapsed_ns(id);

    if (elapsed < watch->lap_origin_ns) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t lap =
        elapsed - watch->lap_origin_ns;

    watch->lap_origin_ns = elapsed;
    watch->last_lap_ns = lap;

    if (lap < watch->best_lap_ns) {
        watch->best_lap_ns = lap;
    }

    if (lap > watch->worst_lap_ns) {
        watch->worst_lap_ns = lap;
    }

    if (watch->lap_count < UINT64_MAX) {
        ++watch->lap_count;
    }

    return lap;
}

uint64_t shoebill_stopwatch_lap_count(
    int32_t id
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    return watch != NULL
        ? watch->lap_count
        : 0;
}

int64_t shoebill_stopwatch_last_lap_ns(
    int32_t id
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    return watch != NULL
        ? watch->last_lap_ns
        : SHOEBILL_TIME_NOT_FOUND;
}

int64_t shoebill_stopwatch_best_lap_ns(
    int32_t id
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    return watch->lap_count == 0
        ? 0
        : watch->best_lap_ns;
}

int64_t shoebill_stopwatch_worst_lap_ns(
    int32_t id
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    return watch != NULL
        ? watch->worst_lap_ns
        : SHOEBILL_TIME_NOT_FOUND;
}

int32_t shoebill_stopwatch_information(
    int32_t id,
    ShoebillStopwatchInformation *output
)
{
    ShoebillStopwatch *watch =
        time_stopwatch_find(id);

    if (watch == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (output == NULL) {
        return time_invalid(
            "Missing stopwatch output"
        );
    }

    int64_t elapsed =
        shoebill_stopwatch_elapsed_ns(id);

    if (elapsed < 0) {
        return (int32_t)elapsed;
    }

    memset(output, 0, sizeof(*output));

    output->id = watch->id;
    output->state = watch->state;

    output->elapsed_ns = elapsed;
    output->last_lap_ns = watch->last_lap_ns;

    output->best_lap_ns =
        watch->lap_count == 0
            ? 0
            : watch->best_lap_ns;

    output->worst_lap_ns =
        watch->worst_lap_ns;

    output->lap_count = watch->lap_count;

    output->running =
        watch->state == SHOEBILL_TIMER_RUNNING;

    return time_success();
}

/* ============================================================
 * Profiling registry
 * ============================================================ */

static ShoebillTimeProfile *time_profile_find(
    int32_t id
)
{
    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_PROFILES;
         ++index) {

        if (time_profiles[index].occupied &&
            time_profiles[index].id == id) {

            return &time_profiles[index];
        }
    }

    return NULL;
}

static int32_t time_profile_allocate_id(void)
{
    for (size_t attempt = 0;
         attempt <= SHOEBILL_TIME_MAX_PROFILES;
         ++attempt) {

        int32_t id = time_next_profile_id;

        time_next_profile_id =
            time_next_profile_id == INT32_MAX
                ? 1
                : time_next_profile_id + 1;

        if (time_profile_find(id) == NULL) {
            return id;
        }
    }

    return SHOEBILL_TIME_LIMIT;
}

/* ============================================================
 * Profiling creation
 * ============================================================ */

int32_t shoebill_profile_create(
    const char *name
)
{
    if (name == NULL ||
        name[0] == '\0' ||
        strlen(name) >= SHOEBILL_TIME_NAME_CAPACITY) {

        return time_invalid(
            "Invalid profiling name"
        );
    }

    if (!time_initialized &&
        shoebill_time_init() != SHOEBILL_TIME_OK) {

        return SHOEBILL_TIME_ERROR;
    }

    for (size_t index = 0;
         index < SHOEBILL_TIME_MAX_PROFILES;
         ++index) {

        ShoebillTimeProfile *profile =
            &time_profiles[index];

        if (profile->occupied) {
            continue;
        }

        int32_t id = time_profile_allocate_id();

        if (id <= 0) {
            return id;
        }

        memset(profile, 0, sizeof(*profile));

        profile->occupied = true;
        profile->id = id;

        profile->minimum_ns = INT64_MAX;

        memcpy(
            profile->name,
            name,
            strlen(name) + 1
        );

        time_success();

        return id;
    }

    return time_error(
        SHOEBILL_TIME_LIMIT,
        0,
        "Profiling registry is full"
    );
}

/* ============================================================
 * Profiling samples
 *
 * Lifetime statistics use Welford's algorithm.
 * Percentiles use the most recent 4096 samples.
 * ============================================================ */

int32_t shoebill_profile_record(
    int32_t id,
    int64_t duration
)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (duration < 0) {
        return time_invalid(
            "Negative profiling duration"
        );
    }

    if (profile->total_count == UINT64_MAX) {
        return SHOEBILL_TIME_OVERFLOW;
    }

    profile->samples[
        profile->sample_position
    ] = duration;

    profile->sample_position =
        (profile->sample_position + 1) %
        SHOEBILL_TIME_MAX_SAMPLES;

    if (profile->sample_count <
        SHOEBILL_TIME_MAX_SAMPLES) {

        ++profile->sample_count;
    }

    ++profile->total_count;

    if (duration < profile->minimum_ns) {
        profile->minimum_ns = duration;
    }

    if (duration > profile->maximum_ns) {
        profile->maximum_ns = duration;
    }

    double delta =
        (double)duration - profile->mean_ns;

    profile->mean_ns +=
        delta / (double)profile->total_count;

    double delta_after =
        (double)duration - profile->mean_ns;

    profile->m2 += delta * delta_after;

    return time_success();
}

int32_t shoebill_profile_begin(int32_t id)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (profile->running) {
        return SHOEBILL_TIME_BUSY;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    profile->started_ns = now;
    profile->running = true;

    return time_success();
}

int64_t shoebill_profile_end(int32_t id)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (!profile->running) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < profile->started_ns) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t elapsed =
        now - profile->started_ns;

    profile->running = false;

    int32_t status =
        shoebill_profile_record(
            id,
            elapsed
        );

    return status == SHOEBILL_TIME_OK
        ? elapsed
        : status;
}

/* ============================================================
 * Profiling statistics
 * ============================================================ */

int32_t shoebill_profile_statistics(
    int32_t id,
    ShoebillTimeStatistics *output
)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (output == NULL) {
        return time_invalid(
            "Missing profiling statistics output"
        );
    }

    memset(output, 0, sizeof(*output));

    if (profile->total_count == 0) {
        return time_success();
    }

    output->count = profile->total_count;

    output->minimum_ns = profile->minimum_ns;
    output->maximum_ns = profile->maximum_ns;

    output->mean_ns =
        profile->mean_ns >=
            9223372036854775808.0
                ? INT64_MAX
                : (int64_t)profile->mean_ns;

    long double total =
        (long double)profile->mean_ns *
        (long double)profile->total_count;

    output->total_ns =
        total >= 9223372036854775808.0L
            ? INT64_MAX
            : (int64_t)total;

    output->variance_ns =
        profile->m2 /
        (double)profile->total_count;

    if (output->variance_ns < 0.0) {
        output->variance_ns = 0.0;
    }

    output->standard_deviation_ns =
        sqrt(output->variance_ns);

    return time_success();
}

/* ============================================================
 * Profiling percentiles
 * ============================================================ */

static int time_compare_samples(
    const void *left,
    const void *right
)
{
    int64_t a = *(const int64_t *)left;
    int64_t b = *(const int64_t *)right;

    return (a > b) - (a < b);
}

int64_t shoebill_profile_percentile(
    int32_t id,
    double percentile
)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    if (!isfinite(percentile) ||
        percentile < 0.0 ||
        percentile > 100.0 ||
        profile->sample_count == 0) {

        return SHOEBILL_TIME_INVALID;
    }

    size_t count = profile->sample_count;

    int64_t *samples = malloc(
        count * sizeof(int64_t)
    );

    if (samples == NULL) {
        return SHOEBILL_TIME_ERROR;
    }

    memcpy(
        samples,
        profile->samples,
        count * sizeof(int64_t)
    );

    qsort(
        samples,
        count,
        sizeof(int64_t),
        time_compare_samples
    );

    size_t rank = (size_t)ceil(
        percentile / 100.0 *
        (double)count
    );

    if (rank == 0) {
        rank = 1;
    }

    if (rank > count) {
        rank = count;
    }

    int64_t result = samples[rank - 1];

    free(samples);

    return result;
}

int64_t shoebill_profile_median_ns(int32_t id)
{
    return shoebill_profile_percentile(
        id,
        50.0
    );
}

int64_t shoebill_profile_p90_ns(int32_t id)
{
    return shoebill_profile_percentile(
        id,
        90.0
    );
}

int64_t shoebill_profile_p95_ns(int32_t id)
{
    return shoebill_profile_percentile(
        id,
        95.0
    );
}

int64_t shoebill_profile_p99_ns(int32_t id)
{
    return shoebill_profile_percentile(
        id,
        99.0
    );
}

int32_t shoebill_profile_reset(int32_t id)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    profile->running = false;
    profile->started_ns = 0;

    profile->sample_count = 0;
    profile->sample_position = 0;
    profile->total_count = 0;

    profile->minimum_ns = INT64_MAX;
    profile->maximum_ns = 0;

    profile->mean_ns = 0.0;
    profile->m2 = 0.0;

    return time_success();
}

int32_t shoebill_profile_destroy(int32_t id)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    if (profile == NULL) {
        return SHOEBILL_TIME_NOT_FOUND;
    }

    memset(profile, 0, sizeof(*profile));

    return time_success();
}

const char *shoebill_profile_name(int32_t id)
{
    ShoebillTimeProfile *profile =
        time_profile_find(id);

    return profile != NULL
        ? profile->name
        : NULL;
}

/* ============================================================
 * Benchmark helpers
 * ============================================================ */

int64_t shoebill_benchmark_begin(void)
{
    return shoebill_monotonic_ns();
}

int64_t shoebill_benchmark_end(
    int64_t started
)
{
    if (started < 0) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < started) {
        return SHOEBILL_TIME_ERROR;
    }

    return now - started;
}

double shoebill_benchmark_ns_per_operation(
    int64_t duration,
    uint64_t operations
)
{
    if (duration < 0 || operations == 0) {
        return -1.0;
    }

    return (double)duration /
           (double)operations;
}

double shoebill_benchmark_operations_per_second(
    int64_t duration,
    uint64_t operations
)
{
    if (duration <= 0) {
        return -1.0;
    }

    return (double)operations *
           1000000000.0 /
           (double)duration;
}

double shoebill_benchmark_bytes_per_second(
    int64_t duration,
    uint64_t bytes
)
{
    if (duration <= 0) {
        return -1.0;
    }

    return (double)bytes *
           1000000000.0 /
           (double)duration;
}

double shoebill_benchmark_mib_per_second(
    int64_t duration,
    uint64_t bytes
)
{
    double result =
        shoebill_benchmark_bytes_per_second(
            duration,
            bytes
        );

    return result < 0.0
        ? result
        : result / 1048576.0;
}

/* ============================================================
 * Frame timing
 * ============================================================ */

void shoebill_frame_reset(void)
{
    frame_started_ns = -1;
    frame_previous_ns = -1;
    frame_duration_ns = 0;

    frame_minimum_ns = INT64_MAX;
    frame_maximum_ns = 0;

    frame_count = 0;
    frame_mean_ns = 0.0;
}

int32_t shoebill_frame_begin(void)
{
    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return SHOEBILL_TIME_ERROR;
    }

    frame_started_ns = now;

    return time_success();
}

int64_t shoebill_frame_end(void)
{
    if (frame_started_ns < 0) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < frame_started_ns) {
        return SHOEBILL_TIME_ERROR;
    }

    int64_t render_duration =
        now - frame_started_ns;

    frame_duration_ns =
        frame_previous_ns >= 0
            ? now - frame_previous_ns
            : render_duration;

    frame_previous_ns = now;
    frame_started_ns = -1;

    if (frame_duration_ns < frame_minimum_ns) {
        frame_minimum_ns = frame_duration_ns;
    }

    if (frame_duration_ns > frame_maximum_ns) {
        frame_maximum_ns = frame_duration_ns;
    }

    if (frame_count < UINT64_MAX) {
        ++frame_count;
    }

    frame_mean_ns +=
        ((double)frame_duration_ns -
         frame_mean_ns) /
        (double)frame_count;

    return render_duration;
}

int64_t shoebill_frame_duration_ns(void)
{
    return frame_duration_ns;
}

double shoebill_frame_duration_ms(void)
{
    return (double)frame_duration_ns /
           1000000.0;
}

double shoebill_frame_fps(void)
{
    return frame_duration_ns > 0
        ? 1000000000.0 /
          (double)frame_duration_ns
        : 0.0;
}

double shoebill_frame_average_fps(void)
{
    return frame_mean_ns > 0.0
        ? 1000000000.0 / frame_mean_ns
        : 0.0;
}

uint64_t shoebill_frame_count(void)
{
    return frame_count;
}

int32_t shoebill_frame_statistics(
    ShoebillFrameStatistics *output
)
{
    if (output == NULL) {
        return time_invalid(
            "Missing frame statistics output"
        );
    }

    memset(output, 0, sizeof(*output));

    output->frame_count = frame_count;

    output->frame_time_ns =
        frame_duration_ns;

    output->minimum_frame_ns =
        frame_count == 0
            ? 0
            : frame_minimum_ns;

    output->maximum_frame_ns =
        frame_maximum_ns;

    output->frames_per_second =
        shoebill_frame_fps();

    output->average_fps =
        shoebill_frame_average_fps();

    return time_success();
}

/* ============================================================
 * Frame rate limiting
 * ============================================================ */

int32_t shoebill_frame_set_target_fps(
    double fps
)
{
    if (!isfinite(fps) ||
        fps < 1.0 ||
        fps > 10000.0) {

        return time_invalid(
            "Invalid target frame rate"
        );
    }

    frame_target_fps = fps;

    return time_success();
}

double shoebill_frame_target_fps(void)
{
    return frame_target_fps;
}

int64_t shoebill_frame_target_duration_ns(void)
{
    return (int64_t)ceil(
        1000000000.0 /
        frame_target_fps
    );
}

int32_t shoebill_frame_limit(void)
{
    if (frame_started_ns < 0) {
        return SHOEBILL_TIME_INVALID;
    }

    int64_t deadline;

    if (!time_add_checked(
            frame_started_ns,
            shoebill_frame_target_duration_ns(),
            &deadline
        )) {

        return SHOEBILL_TIME_OVERFLOW;
    }

    return shoebill_sleep_until_ns(
        deadline
    );
}

/* ============================================================
 * Debounce
 * ============================================================ */

int64_t shoebill_debounce_schedule_ns(
    int64_t delay
)
{
    return shoebill_deadline_after_ns(delay);
}

int64_t shoebill_debounce_schedule_ms(
    int64_t delay
)
{
    return shoebill_deadline_after_ms(delay);
}

bool shoebill_debounce_ready(
    int64_t deadline
)
{
    return shoebill_deadline_expired(deadline);
}

/* ============================================================
 * Throttling
 * ============================================================ */

bool shoebill_throttle_ready(
    int64_t previous,
    int64_t interval
)
{
    if (interval < 0) {
        return false;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return false;
    }

    if (previous < 0) {
        return true;
    }

    if (now < previous) {
        return false;
    }

    return now - previous >= interval;
}

bool shoebill_throttle_acquire(
    int64_t *previous,
    int64_t interval
)
{
    if (previous == NULL ||
        interval < 0) {

        return false;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return false;
    }

    if (*previous >= 0) {
        if (now < *previous ||
            now - *previous < interval) {

            return false;
        }
    }

    *previous = now;

    return true;
}

/* ============================================================
 * Animation timing
 * ============================================================ */

double shoebill_animation_progress(
    int64_t started,
    int64_t duration
)
{
    if (started < 0 || duration <= 0) {
        return -1.0;
    }

    int64_t now = shoebill_monotonic_ns();

    if (now < 0) {
        return -1.0;
    }

    if (now <= started) {
        return 0.0;
    }

    int64_t elapsed = now - started;

    if (elapsed >= duration) {
        return 1.0;
    }

    return (double)elapsed /
           (double)duration;
}

bool shoebill_animation_finished(
    int64_t started,
    int64_t duration
)
{
    return shoebill_animation_progress(
        started,
        duration
    ) >= 1.0;
}

/* ============================================================
 * Platform information
 * ============================================================ */

const char *shoebill_time_backend(void)
{
#if defined(_WIN32)
    return "Windows QPC / FILETIME";
#elif defined(__APPLE__)
    return "Darwin POSIX clocks";
#elif defined(__linux__)
    return "Linux POSIX clocks";
#elif defined(__FreeBSD__)
    return "FreeBSD POSIX clocks";
#elif defined(__sun)
    return "Solaris POSIX clocks";
#else
    return "Generic POSIX clocks";
#endif
}

uint32_t shoebill_time_abi_version(void)
{
    return SHOEBILL_TIME_ABI_VERSION;
}

uint32_t shoebill_time_max_timers(void)
{
    return SHOEBILL_TIME_MAX_TIMERS;
}

uint32_t shoebill_time_max_stopwatches(void)
{
    return SHOEBILL_TIME_MAX_STOPWATCHES;
}

uint32_t shoebill_time_max_profiles(void)
{
    return SHOEBILL_TIME_MAX_PROFILES;
}

uint32_t shoebill_time_max_samples(void)
{
    return SHOEBILL_TIME_MAX_SAMPLES;
}

uint64_t shoebill_time_timestamp_size(void)
{
    return sizeof(ShoebillTimestamp);
}

uint64_t shoebill_time_datetime_size(void)
{
    return sizeof(ShoebillDateTime);
}

uint64_t shoebill_time_statistics_size(void)
{
    return sizeof(ShoebillTimeStatistics);
}

uint64_t shoebill_time_timer_information_size(void)
{
    return sizeof(ShoebillTimerInformation);
}

uint64_t shoebill_time_stopwatch_information_size(void)
{
    return sizeof(ShoebillStopwatchInformation);
}

uint64_t shoebill_time_cpu_time_size(void)
{
    return sizeof(ShoebillCpuTime);
}

uint64_t shoebill_time_frame_statistics_size(void)
{
    return sizeof(ShoebillFrameStatistics);
}

/* ============================================================
 * Status descriptions
 * ============================================================ */

const char *shoebill_time_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_TIME_OK:
            return "OK";

        case SHOEBILL_TIME_ERROR:
            return "ERROR";

        case SHOEBILL_TIME_INVALID:
            return "INVALID";

        case SHOEBILL_TIME_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_TIME_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_TIME_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_TIME_LIMIT:
            return "LIMIT";

        case SHOEBILL_TIME_BUSY:
            return "BUSY";

        case SHOEBILL_TIME_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_TIME_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_TIME_BUFFER_TOO_SMALL:
            return "BUFFER_TOO_SMALL";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool time_test_addition(void)
{
    int64_t result;

    return time_add_checked(10, 20, &result) &&
           result == 30 &&
           !time_add_checked(
               INT64_MAX,
               1,
               &result
           ) &&
           !time_add_checked(
               INT64_MIN,
               -1,
               &result
           );
}

static bool time_test_subtraction(void)
{
    int64_t result;

    return time_subtract_checked(
               20,
               10,
               &result
           ) &&
           result == 10 &&
           !time_subtract_checked(
               INT64_MIN,
               1,
               &result
           );
}

static bool time_test_multiplication(void)
{
    int64_t result;

    return time_multiply_checked(
               1000,
               1000,
               &result
           ) &&
           result == 1000000 &&
           !time_multiply_checked(
               INT64_MAX,
               2,
               &result
           ) &&
           !time_multiply_checked(
               INT64_MIN,
               -1,
               &result
           );
}

static bool time_test_conversion(void)
{
    int64_t result;

    return shoebill_time_convert(
               2,
               SHOEBILL_TIME_UNIT_SECOND,
               SHOEBILL_TIME_UNIT_MS,
               &result
           ) == SHOEBILL_TIME_OK &&
           result == 2000;
}

static bool time_test_timestamp(void)
{
    ShoebillTimestamp timestamp;

    int64_t result;

    return shoebill_timestamp_from_ns(
               -1,
               &timestamp
           ) == SHOEBILL_TIME_OK &&
           timestamp.seconds == -1 &&
           timestamp.nanoseconds == 999999999 &&
           shoebill_timestamp_to_ns(
               &timestamp,
               &result
           ) == SHOEBILL_TIME_OK &&
           result == -1;
}

static bool time_test_timestamp_limits(void)
{
    ShoebillTimestamp timestamp;

    int64_t result;

    return shoebill_timestamp_from_ns(
               INT64_MIN,
               &timestamp
           ) == SHOEBILL_TIME_OK &&
           shoebill_timestamp_to_ns(
               &timestamp,
               &result
           ) == SHOEBILL_TIME_OK &&
           result == INT64_MIN &&
           shoebill_timestamp_from_ns(
               INT64_MAX,
               &timestamp
           ) == SHOEBILL_TIME_OK &&
           shoebill_timestamp_to_ns(
               &timestamp,
               &result
           ) == SHOEBILL_TIME_OK &&
           result == INT64_MAX;
}

static bool time_test_leap_year(void)
{
    return shoebill_time_is_leap_year(2000) &&
           shoebill_time_is_leap_year(2024) &&
           !shoebill_time_is_leap_year(1900) &&
           !shoebill_time_is_leap_year(2025);
}

static bool time_test_month(void)
{
    return shoebill_time_days_in_month(
               2024,
               2
           ) == 29 &&
           shoebill_time_days_in_month(
               2025,
               2
           ) == 28 &&
           shoebill_time_days_in_month(
               2026,
               12
           ) == 31;
}

static bool time_test_date(void)
{
    return shoebill_time_valid_date(
               2024,
               2,
               29
           ) &&
           !shoebill_time_valid_date(
               2025,
               2,
               29
           ) &&
           !shoebill_time_valid_date(
               2026,
               13,
               1
           );
}

static bool time_test_weekday(void)
{
    return shoebill_time_weekday(
               1970,
               1,
               1
           ) == 4 &&
           shoebill_time_weekday(
               2000,
               1,
               1
           ) == 6;
}

static bool time_test_day_of_year(void)
{
    return shoebill_time_day_of_year(
               2024,
               12,
               31
           ) == 366 &&
           shoebill_time_day_of_year(
               2025,
               12,
               31
           ) == 365;
}

static bool time_test_epoch(void)
{
    ShoebillDateTime value = {0};

    value.year = 1970;
    value.month = 1;
    value.day = 1;

    int64_t result;

    return shoebill_time_utc_to_unix(
               &value,
               &result
           ) == SHOEBILL_TIME_OK &&
           result == 0;
}

static bool time_test_iso8601(void)
{
    ShoebillDateTime value = {0};

    value.year = 2026;
    value.month = 12;
    value.day = 19;

    value.hour = 22;
    value.minute = 30;
    value.second = 45;

    value.utc_offset_seconds = 3600;

    uint8_t buffer[128];

    int64_t result =
        shoebill_time_format_iso8601(
            &value,
            buffer,
            sizeof(buffer)
        );

    return result > 0 &&
           strcmp(
               (const char *)buffer,
               "2026-12-19T22:30:45.000000000+01:00"
           ) == 0;
}

static bool time_test_monotonic(void)
{
    int64_t first = shoebill_monotonic_ns();
    int64_t second = shoebill_monotonic_ns();

    return first >= 0 &&
           second >= first;
}

static bool time_test_realtime(void)
{
    return shoebill_realtime_ns() > 0;
}

static bool time_test_sleep(void)
{
    int64_t start = shoebill_monotonic_ns();

    if (start < 0 ||
        shoebill_sleep_ms(2) != SHOEBILL_TIME_OK) {

        return false;
    }

    int64_t end = shoebill_monotonic_ns();

    return end >= start &&
           end - start >= 1000000;
}

static bool time_test_deadline(void)
{
    int64_t deadline =
        shoebill_deadline_after_ms(2);

    if (deadline < 0) {
        return false;
    }

    return shoebill_sleep_until_ns(deadline) ==
               SHOEBILL_TIME_OK &&
           shoebill_deadline_expired(deadline);
}

static bool time_test_timer(void)
{
    int32_t id =
        shoebill_timer_create_ms(
            2,
            false
        );

    if (id <= 0) {
        return false;
    }

    bool result =
        shoebill_timer_start(id) ==
            SHOEBILL_TIME_OK &&
        shoebill_sleep_ms(5) ==
            SHOEBILL_TIME_OK &&
        shoebill_timer_expired(id) &&
        shoebill_timer_expiration_count(id) == 1;

    shoebill_timer_destroy(id);

    return result;
}

static bool time_test_repeating_timer(void)
{
    int32_t id =
        shoebill_timer_create_ms(
            1,
            true
        );

    if (id <= 0) {
        return false;
    }

    bool result =
        shoebill_timer_start(id) ==
            SHOEBILL_TIME_OK &&
        shoebill_sleep_ms(5) ==
            SHOEBILL_TIME_OK &&
        shoebill_timer_update(id) >= 1 &&
        shoebill_timer_running(id);

    shoebill_timer_destroy(id);

    return result;
}

static bool time_test_stopwatch(void)
{
    int32_t id = shoebill_stopwatch_create();

    if (id <= 0) {
        return false;
    }

    bool result =
        shoebill_stopwatch_start(id) ==
            SHOEBILL_TIME_OK &&
        shoebill_sleep_ms(2) ==
            SHOEBILL_TIME_OK &&
        shoebill_stopwatch_stop(id) ==
            SHOEBILL_TIME_OK &&
        shoebill_stopwatch_elapsed_ns(id) > 0;

    shoebill_stopwatch_destroy(id);

    return result;
}

static bool time_test_profile(void)
{
    int32_t id =
        shoebill_profile_create("self-test");

    if (id <= 0) {
        return false;
    }

    ShoebillTimeStatistics statistics;

    bool result =
        shoebill_profile_record(id, 100) ==
            SHOEBILL_TIME_OK &&
        shoebill_profile_record(id, 200) ==
            SHOEBILL_TIME_OK &&
        shoebill_profile_record(id, 300) ==
            SHOEBILL_TIME_OK &&
        shoebill_profile_statistics(
            id,
            &statistics
        ) == SHOEBILL_TIME_OK &&
        statistics.count == 3 &&
        statistics.minimum_ns == 100 &&
        statistics.maximum_ns == 300 &&
        statistics.mean_ns == 200 &&
        shoebill_profile_median_ns(id) == 200;

    shoebill_profile_destroy(id);

    return result;
}

static bool time_test_benchmark(void)
{
    double result =
        shoebill_benchmark_operations_per_second(
            1000000000,
            1000
        );

    return fabs(result - 1000.0) < 0.001;
}

static bool time_test_duration_format(void)
{
    uint8_t buffer[128];

    return shoebill_time_format_duration(
               1500000,
               buffer,
               sizeof(buffer)
           ) > 0 &&
           strstr(
               (const char *)buffer,
               "ms"
           ) != NULL;
}

static bool time_test_throttle(void)
{
    int64_t previous = -1;

    return shoebill_throttle_acquire(
               &previous,
               SHOEBILL_TIME_NS_PER_SECOND
           ) &&
           !shoebill_throttle_acquire(
               &previous,
               SHOEBILL_TIME_NS_PER_SECOND
           );
}

/* ============================================================
 * Complete self-test suite
 *
 * Returns the number of failed tests.
 * ============================================================ */

int32_t shoebill_time_self_test(void)
{
    int32_t failures = 0;

    failures += !time_test_addition();
    failures += !time_test_subtraction();
    failures += !time_test_multiplication();
    failures += !time_test_conversion();

    failures += !time_test_timestamp();
    failures += !time_test_timestamp_limits();

    failures += !time_test_leap_year();
    failures += !time_test_month();
    failures += !time_test_date();
    failures += !time_test_weekday();
    failures += !time_test_day_of_year();

    failures += !time_test_epoch();
    failures += !time_test_iso8601();

    failures += !time_test_monotonic();
    failures += !time_test_realtime();

    failures += !time_test_sleep();
    failures += !time_test_deadline();

    failures += !time_test_timer();
    failures += !time_test_repeating_timer();
    failures += !time_test_stopwatch();

    failures += !time_test_profile();
    failures += !time_test_benchmark();
    failures += !time_test_duration_format();
    failures += !time_test_throttle();

    return failures;
}

uint32_t shoebill_time_self_test_count(void)
{
    return 24;
}
