/*
 * SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
 * VITTEFOUNDATION PUBLIC LICENSE
 * Version 1.0 — 2026
 * Copyright (C) 2026 VitteFoundation
 * https://vitte-lang.org/
 *
 * Vitte's small hosted C runtime.
 * Copyright (c) 2026 Vitte contributors.
 */

#ifdef _WIN32
#include <windows.h>
#include <time.h>
#include <stdint.h>

static int
vitte_windows_time_utc(struct timespec *now)
{
    FILETIME ft;
    ULARGE_INTEGER ticks;

    GetSystemTimeAsFileTime(&ft);

    ticks.LowPart = ft.dwLowDateTime;
    ticks.HighPart = ft.dwHighDateTime;

    if (ticks.QuadPart < 116444736000000000ULL)
        return 0;

    uint64_t unix_ticks =
        ticks.QuadPart - 116444736000000000ULL;

    now->tv_sec = (time_t)(unix_ticks / 10000000ULL);
    now->tv_nsec = (long)((unix_ticks % 10000000ULL) * 100ULL);

    return 1;
}
#endif

#include "vitte.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <time.h>
#if defined(_WIN32)
#include <process.h>
#include <windows.h>
#include <malloc.h>
#else
#include <unistd.h>
#endif

static void debug_runtime_error_locked(const struct vitte_string *source,
	size_t line, size_t column, const char *code, const char *message,
	size_t message_length);

static atomic_flag debug_runtime_error_lock = ATOMIC_FLAG_INIT;

static void
lock_debug_runtime_error(void)
{
	while (atomic_flag_test_and_set_explicit(&debug_runtime_error_lock,
			memory_order_acquire)) {
	}
}

static void
unlock_debug_runtime_error(void)
{
	atomic_flag_clear_explicit(&debug_runtime_error_lock, memory_order_release);
}

void
vitte_runtime_stderr_lock(void)
{
	lock_debug_runtime_error();
}

void
vitte_runtime_stderr_unlock(void)
{
	unlock_debug_runtime_error();
}

void
vitte_write(const char *data, size_t length, int newline)
{
	if (length != 0 && !data) {
		errno = EINVAL;
		return;
	}
	if (length != 0) {
		if (fwrite(data, 1, length, stdout) != length) return;
	}
	if (newline) {
		(void)fputc('\n', stdout);
	}
}

void
vitte_assert(bool condition)
{
	if (!condition) {
		static const char message[] = "Vitte assertion failed";
		lock_debug_runtime_error();
		debug_runtime_error_locked(NULL, 0, 0, "assertion", message,
			sizeof(message) - 1);
		(void)fputs("Vitte assertion failed\n", stderr);
		(void)fflush(stderr);
		unlock_debug_runtime_error();
		abort();
	}
}

void
vitte_core_abort(void)
{
	static const char message[] = "core abort";
	lock_debug_runtime_error();
	debug_runtime_error_locked(NULL, 0, 0, "core-abort", message,
		sizeof(message) - 1);
	(void)fflush(stderr);
	unlock_debug_runtime_error();
	abort();
}

bool
vitte_strcmp(const struct vitte_string *left,
	const struct vitte_string *right)
{
	if (!left || !right || (left->length && !left->data)
			|| (right->length && !right->data)) {
		errno = EINVAL;
		return false;
	}
	if (left->length != right->length) {
		return false;
	}
	return left->length == 0
		|| memcmp(left->data, right->data, left->length) == 0;
}

static void
print_string(const struct vitte_string *string)
{
	if (string && string->data && string->length) {
		(void)fwrite(string->data, 1, string->length, stderr);
	}
}

static void
debug_field(const char *value, size_t length)
{
	static const char hex[] = "0123456789ABCDEF";
	if (!value) return;
	for (size_t i = 0; i < length; ++i) {
		unsigned char byte = (unsigned char)value[i];
		if ((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z')
				|| (byte >= '0' && byte <= '9') || byte == '.' || byte == '_'
				|| byte == '-' || byte == '/' || byte == ':') {
			(void)fputc(byte, stderr);
		} else {
			(void)fputc('%', stderr);
			(void)fputc(hex[byte >> 4], stderr);
			(void)fputc(hex[byte & 15], stderr);
		}
	}
}

static void
debug_runtime_error_locked(const struct vitte_string *source, size_t line,
	size_t column, const char *code, const char *message, size_t message_length)
{
	const char *enabled = getenv("VITTE_DEBUG_EVENTS");
	if (!enabled || strcmp(enabled, "1") != 0) return;
	(void)fputs("\x1eVITTE_RUNTIME_ERROR\t1\t", stderr);
	debug_field(source ? source->data : NULL, source ? source->length : 0);
	(void)fprintf(stderr, "\t%" PRIuMAX "\t%" PRIuMAX "\t", (uintmax_t)line, (uintmax_t)column);
	debug_field(code, strlen(code));
	(void)fputc('\t', stderr);
	debug_field(message, message_length);
	(void)fputc('\n', stderr);
}

void
vitte_abort(const struct vitte_string *source, size_t line,
	size_t column, const struct vitte_string *message)
{
	lock_debug_runtime_error();
	debug_runtime_error_locked(source, line, column, "abort",
		message ? message->data : NULL, message ? message->length : 0);
	print_string(source);
	(void)fprintf(stderr, ":%" PRIuMAX ":%" PRIuMAX ": ", (uintmax_t)line, (uintmax_t)column);
	print_string(message);
	(void)fputc('\n', stderr);
	(void)fflush(stderr);
	unlock_debug_runtime_error();
	exit(EXIT_FAILURE);
}

void
vitte_abort_fixed(const struct vitte_string *source, size_t line,
	size_t column, uint64_t reason)
{
	static const char *const messages[] = {
		"array or string index out of bounds",
		"type assertion failed",
		"unreachable code executed",
		"slice capacity is too small",
		"assertion failed",
		"error propagation failed",
		"null pointer dereference",
		"pointer arithmetic overflow",
	};
	static const char *const codes[] = {
		"bounds",
		"type-assertion",
		"unreachable",
		"slice-capacity",
		"assertion",
		"error-propagation",
		"null-pointer",
		"pointer-overflow",
	};
	const char *message = reason < sizeof(messages) / sizeof(messages[0])
		? messages[reason] : "unknown runtime failure";
	const char *code = reason < sizeof(codes) / sizeof(codes[0])
		? codes[reason] : "unknown";
	lock_debug_runtime_error();
	debug_runtime_error_locked(source, line, column, code, message, strlen(message));
	print_string(source);
	(void)fprintf(stderr, ":%" PRIuMAX ":%" PRIuMAX ": runtime error: ", (uintmax_t)line, (uintmax_t)column);
	(void)fputs(message, stderr);
	(void)fputc('\n', stderr);
	(void)fflush(stderr);
	unlock_debug_runtime_error();
	exit(EXIT_FAILURE);
}

bool
vitte_ensure(struct vitte_slice *slice, size_t member_size)
{
	if (!slice) {
		errno = EINVAL;
		return false;
	}
	if (member_size == 0) {
		errno = EINVAL;
		return false;
	}
	if (member_size && slice->length > SIZE_MAX / member_size) {
		errno = EOVERFLOW;
		return false;
	}
	size_t required = slice->length * member_size;
	if (slice->capacity >= slice->length && slice->data) {
		return true;
	}
	void *data = realloc(slice->data, required ? required : 1);
	if (!data) {
		return false;
	}
	slice->data = data;
	slice->capacity = slice->length;
	return true;
}

void
vitte_unensure(struct vitte_slice *slice, size_t member_size)
{
	if (!slice) {
		errno = EINVAL;
		return;
	}
	if (member_size == 0) {
		errno = EINVAL;
		return;
	}
	if (slice->length == 0) {
		free(slice->data);
		slice->data = NULL;
		slice->capacity = 0;
		return;
	}
	if (member_size && slice->length > SIZE_MAX / member_size) {
		errno = EOVERFLOW;
		return;
	}
	void *data = realloc(slice->data, slice->length * member_size);
	if (data) {
		slice->data = data;
		slice->capacity = slice->length;
	}
}

void *
vitte_malloc(size_t size)
{
	return malloc(size ? size : 1);
}

void
vitte_free(void *pointer)
{
	free(pointer);
}

void *
vitte_memcpy(void *destination, const void *source, size_t size)
{
	if (size == 0) return destination;
	if (!destination || !source) {
		errno = EINVAL;
		return NULL;
	}
	return memcpy(destination, source, size);
}

void *
vitte_memmove(void *destination, const void *source, size_t size)
{
	if (size == 0) return destination;
	if (!destination || !source) {
		errno = EINVAL;
		return NULL;
	}
	return memmove(destination, source, size);
}

void *
vitte_memset(void *destination, int value, size_t size)
{
	if (size == 0) return destination;
	if (!destination) {
		errno = EINVAL;
		return NULL;
	}
	return memset(destination, value, size);
}

#ifdef VITTE_MEMORY_TESTING
static bool vitte_mem_fail_next;

void
vitte_mem_test_fail_next_allocation(void)
{
	vitte_mem_fail_next = true;
}

static bool
vitte_mem_should_fail(void)
{
	if (!vitte_mem_fail_next) {
		return false;
	}
	vitte_mem_fail_next = false;
	errno = ENOMEM;
	return true;
}
#else
static bool
vitte_mem_should_fail(void)
{
	return false;
}
#endif

static bool
vitte_mem_alignment_valid(size_t alignment)
{
	return alignment >= sizeof(void *)
		&& (alignment & (alignment - 1)) == 0;
}

static int32_t
vitte_mem_validate_range(const void *pointer, size_t byte_count)
{
	if (byte_count == 0) {
		return VITTE_MEMORY_OK;
	}
	if (!pointer) {
		return VITTE_MEMORY_NULL_POINTER;
	}
	uintptr_t start = (uintptr_t)pointer;
	if (byte_count > UINTPTR_MAX - start) {
		return VITTE_MEMORY_OVERFLOW;
	}
	return VITTE_MEMORY_OK;
}

static int32_t
vitte_mem_ranges_overlap(const void *left, const void *right,
	size_t byte_count, bool *overlap)
{
	int32_t status = vitte_mem_validate_range(left, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	status = vitte_mem_validate_range(right, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	if (byte_count == 0) {
		*overlap = false;
		return VITTE_MEMORY_OK;
	}
	uintptr_t lstart = (uintptr_t)left;
	uintptr_t rstart = (uintptr_t)right;
	uintptr_t lend = lstart + byte_count;
	uintptr_t rend = rstart + byte_count;
	*overlap = lstart < rend && rstart < lend;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_alloc(size_t byte_count, void **output)
{
	if (!output) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	*output = NULL;
	if (byte_count == 0) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_SIZE;
	}
	if (vitte_mem_should_fail()) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	void *memory = malloc(byte_count);
	if (!memory) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	*output = memory;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_alloc_zeroed(size_t count, size_t element_bytes, void **output)
{
	if (!output) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	*output = NULL;
	if (count == 0 || element_bytes == 0) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_SIZE;
	}
	if (count > SIZE_MAX / element_bytes) {
		errno = EOVERFLOW;
		return VITTE_MEMORY_OVERFLOW;
	}
	if (vitte_mem_should_fail()) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	void *memory = calloc(count, element_bytes);
	if (!memory) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	*output = memory;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_alloc_aligned(size_t byte_count, size_t alignment, void **output)
{
	if (!output) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	*output = NULL;
	if (byte_count == 0) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_SIZE;
	}
	if (!vitte_mem_alignment_valid(alignment)) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ALIGNMENT;
	}
	if (vitte_mem_should_fail()) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
#if defined(_WIN32)
	void *memory = _aligned_malloc(byte_count, alignment);
	if (!memory) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
#else
	void *memory = NULL;
	int error = posix_memalign(&memory, alignment, byte_count);
	if (error != 0) {
		errno = error;
		return error == ENOMEM ? VITTE_MEMORY_OUT_OF_MEMORY
			: VITTE_MEMORY_INVALID_ALIGNMENT;
	}
#endif
	*output = memory;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_realloc(void **owner, size_t new_byte_count)
{
	if (!owner) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	if (new_byte_count == 0) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_SIZE;
	}
	if (vitte_mem_should_fail()) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	void *replacement = realloc(*owner, new_byte_count);
	if (!replacement) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	*owner = replacement;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_free(void **owner)
{
	if (!owner) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	free(*owner);
	*owner = NULL;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_free_aligned(void **owner)
{
	if (!owner) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
#if defined(_WIN32)
	_aligned_free(*owner);
#else
	free(*owner);
#endif
	*owner = NULL;
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_copy(void *destination, const void *source, size_t byte_count)
{
	bool overlap = false;
	int32_t status = vitte_mem_ranges_overlap(destination, source,
		byte_count, &overlap);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	if (overlap) {
		errno = EINVAL;
		return VITTE_MEMORY_OVERLAP;
	}
	if (byte_count != 0) {
		memcpy(destination, source, byte_count);
	}
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_move(void *destination, const void *source, size_t byte_count)
{
	int32_t status = vitte_mem_validate_range(destination, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	status = vitte_mem_validate_range(source, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	if (byte_count != 0) {
		memmove(destination, source, byte_count);
	}
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_set(void *destination, uint8_t value, size_t byte_count)
{
	int32_t status = vitte_mem_validate_range(destination, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	if (byte_count != 0) {
		memset(destination, value, byte_count);
	}
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_zero(void *destination, size_t byte_count)
{
	return vitte_mem_set(destination, 0, byte_count);
}

int32_t
vitte_mem_compare(const void *left, const void *right,
	size_t byte_count, int32_t *order)
{
	if (!order) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	int32_t status = vitte_mem_validate_range(left, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	status = vitte_mem_validate_range(right, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	int result = byte_count == 0 ? 0 : memcmp(left, right, byte_count);
	*order = (result > 0) - (result < 0);
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_search(const void *data, size_t byte_count,
	uint8_t value, uint64_t *index)
{
	if (!index) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	int32_t status = vitte_mem_validate_range(data, byte_count);
	if (status != VITTE_MEMORY_OK) {
		return status;
	}
	const unsigned char *found = byte_count == 0 ? NULL
		: memchr(data, value, byte_count);
	if (!found) {
		return VITTE_MEMORY_NOT_FOUND;
	}
	*index = (uint64_t)(found - (const unsigned char *)data);
	return VITTE_MEMORY_OK;
}

int32_t
vitte_mem_swap(void *left, void *right, size_t byte_count)
{
	bool overlap = false;
	int32_t status = vitte_mem_ranges_overlap(left, right,
		byte_count, &overlap);
	if (status != VITTE_MEMORY_OK || byte_count == 0 || left == right) {
		return status;
	}
	if (overlap) {
		errno = EINVAL;
		return VITTE_MEMORY_OVERLAP;
	}
	if (vitte_mem_should_fail()) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	void *temporary = malloc(byte_count);
	if (!temporary) {
		return VITTE_MEMORY_OUT_OF_MEMORY;
	}
	memcpy(temporary, left, byte_count);
	memcpy(left, right, byte_count);
	memcpy(right, temporary, byte_count);
	free(temporary);
	return VITTE_MEMORY_OK;
}

bool
vitte_mem_pointer_is_aligned(const void *pointer, size_t alignment)
{
	return pointer && alignment != 0
		&& (alignment & (alignment - 1)) == 0
		&& ((uintptr_t)pointer % alignment) == 0;
}

int32_t
vitte_mem_alignment_padding(const void *base, uint64_t offset,
	uint64_t alignment, uint64_t *padding)
{
	if (!padding) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ARGUMENT;
	}
	if (!base) {
		errno = EINVAL;
		return VITTE_MEMORY_NULL_POINTER;
	}
	if (alignment == 0 || (alignment & (alignment - 1)) != 0) {
		errno = EINVAL;
		return VITTE_MEMORY_INVALID_ALIGNMENT;
	}
	if (alignment > UINTPTR_MAX || offset > UINTPTR_MAX) {
		errno = EOVERFLOW;
		return VITTE_MEMORY_OVERFLOW;
	}
	uintptr_t address = (uintptr_t)base;
	if (offset > UINTPTR_MAX - address) {
		errno = EOVERFLOW;
		return VITTE_MEMORY_OVERFLOW;
	}
	uintptr_t current = address + (uintptr_t)offset;
	uintptr_t mask = (uintptr_t)alignment - 1;
	*padding = (uint64_t)((-(uintptr_t)current) & mask);
	return VITTE_MEMORY_OK;
}

uint64_t
vitte_string_length(struct vitte_string value)
{
	return (uint64_t)value.length;
}

bool
vitte_string_starts_with(struct vitte_string value,
	struct vitte_string prefix)
{
	if (prefix.length > value.length
			|| (!value.data && value.length != 0)
			|| (!prefix.data && prefix.length != 0)) {
		return false;
	}
	return prefix.length == 0
		|| memcmp(value.data, prefix.data, prefix.length) == 0;
}

bool
vitte_string_contains(struct vitte_string value,
	struct vitte_string needle)
{
	if ((!value.data && value.length != 0)
			|| (!needle.data && needle.length != 0)) {
		return false;
	}
	if (needle.length == 0) {
		return true;
	}
	if (needle.length > value.length) {
		return false;
	}
	for (size_t i = 0; i <= value.length - needle.length; ++i) {
		if (memcmp(value.data + i, needle.data, needle.length) == 0) {
			return true;
		}
	}
	return false;
}

static char *
copy_path(struct vitte_string path)
{
	if (path.length == SIZE_MAX || (!path.data && path.length != 0)
			|| (path.length && memchr(path.data, '\0', path.length))) {
		errno = EINVAL;
		return NULL;
	}
	char *terminated = malloc(path.length + 1);
	if (!terminated) {
		return NULL;
	}
	if (path.length) {
		memcpy(terminated, path.data, path.length);
	}
	terminated[path.length] = '\0';
	return terminated;
}

bool
vitte_fs_exists(struct vitte_string path)
{
	char *terminated = copy_path(path);
	if (!terminated) {
		return false;
	}
	struct stat status;
	bool exists = stat(terminated, &status) == 0;
	free(terminated);
	return exists;
}

int64_t
vitte_fs_file_size(struct vitte_string path)
{
	char *terminated = copy_path(path);
	if (!terminated) {
		return -1;
	}
	struct stat status;
	int64_t size = -1;
	if (stat(terminated, &status) == 0 && status.st_size >= 0
			&& (uintmax_t)status.st_size <= INT64_MAX) {
		size = (int64_t)status.st_size;
	}
	free(terminated);
	return size;
}

bool
vitte_fs_write_text(struct vitte_string path, struct vitte_string contents)
{
	if (!contents.data && contents.length != 0) {
		return false;
	}
	char *terminated = copy_path(path);
	if (!terminated) {
		return false;
	}
	FILE *file = fopen(terminated, "wb");
	free(terminated);
	if (!file) {
		return false;
	}
	size_t written = contents.length
		? fwrite(contents.data, 1, contents.length, file) : 0;
	int close_status = fclose(file);
	return written == contents.length && close_status == 0;
}

bool
vitte_fs_remove(struct vitte_string path)
{
	char *terminated = copy_path(path);
	if (!terminated) {
		return false;
	}
	bool success = remove(terminated) == 0;
	free(terminated);
	return success;
}

uint64_t
vitte_os_process_id(void)
{
#if defined(_WIN32)
	return (uint64_t)_getpid();
#else
	return (uint64_t)getpid();
#endif
}

bool
vitte_os_environment_exists(struct vitte_string name)
{
	char *terminated = copy_path(name);
	if (!terminated) {
		return false;
	}
	bool exists = getenv(terminated) != NULL;
	free(terminated);
	return exists;
}

void
vitte_os_exit(int32_t status)
{
	exit(status);
}

int64_t
vitte_time_unix_seconds(void)
{
	time_t now = time(NULL);
	return (int64_t)now;
}

int64_t
vitte_time_unix_milliseconds(void)
{
	struct timespec now;
	#ifdef _WIN32
    if (!vitte_windows_time_utc(&now)) {
#else
    if (timespec_get(&now, TIME_UTC) != TIME_UTC) {
#endif
		return -1;
	}
	if (now.tv_sec > INT64_MAX / 1000 || now.tv_sec < INT64_MIN / 1000) {
		errno = EOVERFLOW;
		return -1;
	}
	int64_t milliseconds = (int64_t)now.tv_sec * 1000;
	int64_t fraction = now.tv_nsec / 1000000;
	if (milliseconds > INT64_MAX - fraction) {
		errno = EOVERFLOW;
		return -1;
	}
	return milliseconds + fraction;
}

int64_t
vitte_time_monotonic_ns(void)
{
#if defined(_WIN32)
	LARGE_INTEGER counter;
	LARGE_INTEGER frequency;
	if (!QueryPerformanceCounter(&counter)
			|| !QueryPerformanceFrequency(&frequency)
			|| frequency.QuadPart <= 0) {
		errno = EIO;
		return -1;
	}
	long double nanoseconds = (long double)counter.QuadPart
		* 1000000000.0L / (long double)frequency.QuadPart;
	if (nanoseconds < 0.0L || nanoseconds > (long double)INT64_MAX) {
		errno = EOVERFLOW;
		return -1;
	}
	return (int64_t)nanoseconds;
#else
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
		return -1;
	}
	if (now.tv_sec < 0
			|| (uint64_t)now.tv_sec > (uint64_t)INT64_MAX / 1000000000
			|| ((uint64_t)now.tv_sec == (uint64_t)INT64_MAX / 1000000000
				&& (uint64_t)now.tv_nsec > (uint64_t)INT64_MAX % 1000000000)) {
		errno = EOVERFLOW;
		return -1;
	}
	return (int64_t)now.tv_sec * 1000000000 + now.tv_nsec;
#endif
}

int64_t
vitte_time_monotonic_ms(void)
{
	int64_t nanoseconds = vitte_time_monotonic_ns();
	return nanoseconds < 0 ? -1 : nanoseconds / 1000000;
}

static bool
vitte_time_sleep_chunk(uint64_t microseconds)
{
#if defined(_WIN32)
	DWORD milliseconds = (DWORD)((microseconds + 999) / 1000);
	Sleep(milliseconds);
	return true;
#else
	struct timespec remaining = {
		.tv_sec = (time_t)(microseconds / 1000000),
		.tv_nsec = (long)((microseconds % 1000000) * 1000),
	};
	while (nanosleep(&remaining, &remaining) != 0) {
		if (errno != EINTR) {
			return false;
		}
	}
	return true;
#endif
}

bool
vitte_time_sleep_us(uint64_t microseconds)
{
	while (microseconds > 0) {
		uint64_t chunk = microseconds > 1000000 ? 1000000 : microseconds;
		if (!vitte_time_sleep_chunk(chunk)) {
			return false;
		}
		microseconds -= chunk;
	}
	return true;
}

bool
vitte_time_sleep_ms(uint64_t milliseconds)
{
	while (milliseconds > 0) {
		uint64_t chunk = milliseconds > 1000 ? 1000 : milliseconds;
		if (!vitte_time_sleep_us(chunk * 1000)) {
			return false;
		}
		milliseconds -= chunk;
	}
	return true;
}

#if defined(__GNUC__) || defined(__clang__)
#define VITTE_ATOMIC_VALID(pointer, type) \
	((pointer) != NULL && (uintptr_t)(pointer) % _Alignof(type) == 0)

#define VITTE_ATOMIC_DEFINE(suffix, type) \
int32_t vitte_atomic_##suffix##_load(const type *value, type *output) \
{ \
	if (!value || !output) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type) || !VITTE_ATOMIC_VALID(output, type)) \
		return VITTE_MEMORY_INVALID_ARGUMENT; \
	*output = __atomic_load_n(value, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
} \
int32_t vitte_atomic_##suffix##_store(type *value, type desired) \
{ \
	if (!value) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type)) return VITTE_MEMORY_INVALID_ARGUMENT; \
	__atomic_store_n(value, desired, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
} \
int32_t vitte_atomic_##suffix##_exchange(type *value, type desired, type *previous) \
{ \
	if (!value || !previous) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type) || !VITTE_ATOMIC_VALID(previous, type)) \
		return VITTE_MEMORY_INVALID_ARGUMENT; \
	*previous = __atomic_exchange_n(value, desired, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
} \
int32_t vitte_atomic_##suffix##_compare_exchange(type *value, type *expected, type desired) \
{ \
	if (!value || !expected) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type) || !VITTE_ATOMIC_VALID(expected, type)) \
		return VITTE_MEMORY_INVALID_ARGUMENT; \
	(void)__atomic_compare_exchange_n(value, expected, desired, false, \
		__ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
} \
int32_t vitte_atomic_##suffix##_fetch_add(type *value, type amount, type *previous) \
{ \
	if (!value || !previous) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type) || !VITTE_ATOMIC_VALID(previous, type)) \
		return VITTE_MEMORY_INVALID_ARGUMENT; \
	*previous = __atomic_fetch_add(value, amount, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
} \
int32_t vitte_atomic_##suffix##_fetch_sub(type *value, type amount, type *previous) \
{ \
	if (!value || !previous) return VITTE_MEMORY_NULL_POINTER; \
	if (!VITTE_ATOMIC_VALID(value, type) || !VITTE_ATOMIC_VALID(previous, type)) \
		return VITTE_MEMORY_INVALID_ARGUMENT; \
	*previous = __atomic_fetch_sub(value, amount, __ATOMIC_SEQ_CST); \
	return VITTE_MEMORY_OK; \
}

VITTE_ATOMIC_DEFINE(i32, int32_t)
VITTE_ATOMIC_DEFINE(i64, int64_t)
#undef VITTE_ATOMIC_DEFINE
#undef VITTE_ATOMIC_VALID
#else
#define VITTE_ATOMIC_UNSUPPORTED(suffix, type) \
int32_t vitte_atomic_##suffix##_load(const type *value, type *output) \
{ (void)value; (void)output; return VITTE_MEMORY_UNSUPPORTED; } \
int32_t vitte_atomic_##suffix##_store(type *value, type desired) \
{ (void)value; (void)desired; return VITTE_MEMORY_UNSUPPORTED; } \
int32_t vitte_atomic_##suffix##_exchange(type *value, type desired, type *previous) \
{ (void)value; (void)desired; (void)previous; return VITTE_MEMORY_UNSUPPORTED; } \
int32_t vitte_atomic_##suffix##_compare_exchange(type *value, type *expected, type desired) \
{ (void)value; (void)expected; (void)desired; return VITTE_MEMORY_UNSUPPORTED; } \
int32_t vitte_atomic_##suffix##_fetch_add(type *value, type amount, type *previous) \
{ (void)value; (void)amount; (void)previous; return VITTE_MEMORY_UNSUPPORTED; } \
int32_t vitte_atomic_##suffix##_fetch_sub(type *value, type amount, type *previous) \
{ (void)value; (void)amount; (void)previous; return VITTE_MEMORY_UNSUPPORTED; }
VITTE_ATOMIC_UNSUPPORTED(i32, int32_t)
VITTE_ATOMIC_UNSUPPORTED(i64, int64_t)
#undef VITTE_ATOMIC_UNSUPPORTED
#endif
