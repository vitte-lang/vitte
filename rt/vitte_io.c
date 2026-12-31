/*
 * SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
 * VITTEFOUNDATION PUBLIC LICENSE
 * Version 1.0 — 2026
 * Copyright (C) 2026 VitteFoundation
 * https://vitte-lang.org/
 *
 * Vitte descriptor I/O runtime.
 * Copyright (c) 2026 Vitte contributors.
 */
#include "vitte.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <io.h>
#include <process.h>
#include <windows.h>
#include <conio.h>
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
#define vitte_read _read
#define vitte_write_fd _write
#define vitte_close_fd _close
#define vitte_dup_fd _dup
#define vitte_lseek_fd _lseeki64
#define vitte_isatty_fd _isatty
#else
#include <unistd.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#define vitte_read read
#define vitte_write_fd write
#define vitte_close_fd close
#define vitte_dup_fd dup
#define vitte_lseek_fd lseek
#define vitte_isatty_fd isatty
#endif

#if defined(VITTE_IO_BENCHMARK)
static uint64_t vitte_io_benchmark_read_calls;
static uint64_t vitte_io_benchmark_write_calls;

void
vitte_io_benchmark_reset(void)
{
	vitte_io_benchmark_read_calls = 0;
	vitte_io_benchmark_write_calls = 0;
}

uint64_t
vitte_io_benchmark_reads(void)
{
	return vitte_io_benchmark_read_calls;
}

uint64_t
vitte_io_benchmark_writes(void)
{
	return vitte_io_benchmark_write_calls;
}
#define VITTE_IO_COUNT_READ() (++vitte_io_benchmark_read_calls)
#define VITTE_IO_COUNT_WRITE() (++vitte_io_benchmark_write_calls)
#else
#define VITTE_IO_COUNT_READ() ((void)0)
#define VITTE_IO_COUNT_WRITE() ((void)0)
#endif

static char *
vitte_io_copy_path(struct vitte_string path)
{
	if (path.length == SIZE_MAX || (!path.data && path.length != 0)) {
		errno = EINVAL;
		return NULL;
	}
	char *terminated = malloc(path.length + 1);
	if (!terminated) {
		errno = ENOMEM;
		return NULL;
	}
	if (path.length) memcpy(terminated, path.data, path.length);
	terminated[path.length] = '\0';
	return terminated;
}

/* Descriptor I/O intentionally has no hidden stdio buffer. A zero-byte read
 * means EOF, a negative result means errno describes the OS failure. */
#if !defined(_WIN32)
static atomic_flag vitte_sigpipe_initialized = ATOMIC_FLAG_INIT;

static void
vitte_io_ignore_sigpipe(void)
{
	if (!atomic_flag_test_and_set_explicit(&vitte_sigpipe_initialized,
			memory_order_acq_rel)) {
		(void)signal(SIGPIPE, SIG_IGN);
	}
}
#endif

static bool
vitte_io_valid_buffer(const void *buffer, uint64_t length)
{
	if (!buffer && length != 0) {
		errno = EINVAL;
		return false;
	}
	if (length > (uint64_t)SIZE_MAX) {
		errno = EOVERFLOW;
		return false;
	}
	return true;
}

static bool
vitte_io_valid_slice(struct vitte_slice slice)
{
	if (slice.length > slice.capacity) { errno = EINVAL; return false; }
	return vitte_io_valid_buffer(slice.data, (uint64_t)slice.length);
}

static bool
vitte_io_flush_stdio(int32_t descriptor)
{
	if (descriptor == 1) return fflush(stdout) == 0;
	if (descriptor == 2) return fflush(stderr) == 0;
	return true;
}

static char *
vitte_io_number_text(struct vitte_string input)
{
	if (input.length >= SIZE_MAX || (!input.data && input.length != 0)) {
		errno = EINVAL; return NULL;
	}
	if (input.length && memchr(input.data, '\0', input.length)) {
		errno = EINVAL; return NULL;
	}
	char *text = malloc(input.length + 1);
	if (!text) { errno = ENOMEM; return NULL; }
	if (input.length) memcpy(text, input.data, input.length);
	text[input.length] = '\0';
	return text;
}

static char *
vitte_io_skip_space(char *text)
{
	while (*text && isspace((unsigned char)*text)) ++text;
	return text;
}

static bool
vitte_io_only_space(const char *text)
{
	while (*text && isspace((unsigned char)*text)) ++text;
	return *text == '\0';
}

bool
vitte_io_parse_i32(struct vitte_string input, int32_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	char *text = vitte_io_number_text(input);
	if (!text) return false;
	char *start = vitte_io_skip_space(text), *end;
	errno = 0;
	intmax_t value = strtoimax(start, &end, 10);
	bool valid = end != start && vitte_io_only_space(end) && errno != ERANGE
		&& value >= INT32_MIN && value <= INT32_MAX;
	if (valid) *output = (int32_t)value;
	else if (errno == 0) errno = EINVAL;
	free(text);
	return valid;
}

bool
vitte_io_parse_i64(struct vitte_string input, int64_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	char *text = vitte_io_number_text(input);
	if (!text) return false;
	char *start = vitte_io_skip_space(text), *end;
	errno = 0;
	intmax_t value = strtoimax(start, &end, 10);
	bool valid = end != start && vitte_io_only_space(end) && errno != ERANGE
		&& value >= INT64_MIN && value <= INT64_MAX;
	if (valid) *output = (int64_t)value;
	else if (errno == 0) errno = EINVAL;
	free(text);
	return valid;
}

bool
vitte_io_parse_u32(struct vitte_string input, uint32_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	char *text = vitte_io_number_text(input);
	if (!text) return false;
	char *start = vitte_io_skip_space(text), *end;
	bool negative = *start == '-';
	errno = 0;
	uintmax_t value = strtoumax(start, &end, 10);
	bool valid = !negative && end != start && vitte_io_only_space(end)
		&& errno != ERANGE && value <= UINT32_MAX;
	if (valid) *output = (uint32_t)value;
	else if (errno == 0) errno = EINVAL;
	free(text);
	return valid;
}

bool
vitte_io_parse_u64(struct vitte_string input, uint64_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	char *text = vitte_io_number_text(input);
	if (!text) return false;
	char *start = vitte_io_skip_space(text), *end;
	bool negative = *start == '-';
	errno = 0;
	uintmax_t value = strtoumax(start, &end, 10);
	bool valid = !negative && end != start && vitte_io_only_space(end)
		&& errno != ERANGE && value <= UINT64_MAX;
	if (valid) *output = (uint64_t)value;
	else if (errno == 0) errno = EINVAL;
	free(text);
	return valid;
}

bool
vitte_io_parse_f64(struct vitte_string input, double *output)
{
	if (!output) { errno = EINVAL; return false; }
	char *text = vitte_io_number_text(input);
	if (!text) return false;
	char *start = vitte_io_skip_space(text), *end;
	errno = 0;
	double value = strtod(start, &end);
	bool valid = end != start && vitte_io_only_space(end) && errno != ERANGE;
	if (valid) *output = value;
	else if (errno == 0) errno = EINVAL;
	free(text);
	return valid;
}

bool
vitte_io_parse_bool(struct vitte_string input, bool *output)
{
	if (!output || (!input.data && input.length)) { errno = EINVAL; return false; }
	while (input.length && isspace((unsigned char)*input.data)) {
		++input.data; --input.length;
	}
	while (input.length && isspace((unsigned char)input.data[input.length - 1]))
		--input.length;
	bool is_true = input.length == 4
		&& tolower((unsigned char)input.data[0]) == 't'
		&& tolower((unsigned char)input.data[1]) == 'r'
		&& tolower((unsigned char)input.data[2]) == 'u'
		&& tolower((unsigned char)input.data[3]) == 'e';
	bool is_false = input.length == 5
		&& tolower((unsigned char)input.data[0]) == 'f'
		&& tolower((unsigned char)input.data[1]) == 'a'
		&& tolower((unsigned char)input.data[2]) == 'l'
		&& tolower((unsigned char)input.data[3]) == 's'
		&& tolower((unsigned char)input.data[4]) == 'e';
	if ((input.length == 1 && (input.data[0] == '1' || input.data[0] == '0'))
			|| is_true || is_false) {
		*output = input.length == 1 ? input.data[0] == '1'
			: is_true;
		return true;
	}
	errno = EINVAL;
	return false;
}

bool
vitte_io_parse_i8(struct vitte_string input, int8_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	int64_t value;
	if (!vitte_io_parse_i64(input, &value)) return false;
	if (value < INT8_MIN || value > INT8_MAX) { errno = ERANGE; return false; }
	*output = (int8_t)value;
	return true;
}

bool
vitte_io_parse_i16(struct vitte_string input, int16_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	int64_t value;
	if (!vitte_io_parse_i64(input, &value)) return false;
	if (value < INT16_MIN || value > INT16_MAX) { errno = ERANGE; return false; }
	*output = (int16_t)value;
	return true;
}

bool
vitte_io_parse_u8(struct vitte_string input, uint8_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	uint64_t value;
	if (!vitte_io_parse_u64(input, &value)) return false;
	if (value > UINT8_MAX) { errno = ERANGE; return false; }
	*output = (uint8_t)value;
	return true;
}

bool
vitte_io_parse_u16(struct vitte_string input, uint16_t *output)
{
	if (!output) { errno = EINVAL; return false; }
	uint64_t value;
	if (!vitte_io_parse_u64(input, &value)) return false;
	if (value > UINT16_MAX) { errno = ERANGE; return false; }
	*output = (uint16_t)value;
	return true;
}

bool
vitte_io_parse_f32(struct vitte_string input, float *output)
{
	if (!output) { errno = EINVAL; return false; }
	double value;
	if (!vitte_io_parse_f64(input, &value)) return false;
	if (isfinite(value) && (value > FLT_MAX || value < -FLT_MAX)) {
		errno = ERANGE;
		return false;
	}
	float narrowed = (float)value;
	if (value != 0.0 && narrowed == 0.0f) { errno = ERANGE; return false; }
	*output = narrowed;
	return true;
}

enum vitte_io_parse_kind {
	VITTE_IO_PARSE_I8, VITTE_IO_PARSE_I16, VITTE_IO_PARSE_I32,
	VITTE_IO_PARSE_I64, VITTE_IO_PARSE_U8, VITTE_IO_PARSE_U16,
	VITTE_IO_PARSE_U32, VITTE_IO_PARSE_U64, VITTE_IO_PARSE_F32,
	VITTE_IO_PARSE_F64, VITTE_IO_PARSE_BOOL,
};

static int32_t
vitte_io_read_parse_line(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *read_count, enum vitte_io_parse_kind kind, void *output)
{
	if (!read_count || !output) { errno = EINVAL; return -1; }
	int32_t status = vitte_io_read_line_slice(descriptor, buffer, read_count);
	if (status != 0) return status;
	struct vitte_string text = {
		.data = buffer.data,
		.length = (size_t)*read_count,
		.capacity = buffer.capacity,
	};
	bool valid;
	switch (kind) {
	case VITTE_IO_PARSE_I8: valid = vitte_io_parse_i8(text, output); break;
	case VITTE_IO_PARSE_I16: valid = vitte_io_parse_i16(text, output); break;
	case VITTE_IO_PARSE_I32: valid = vitte_io_parse_i32(text, output); break;
	case VITTE_IO_PARSE_I64: valid = vitte_io_parse_i64(text, output); break;
	case VITTE_IO_PARSE_U8: valid = vitte_io_parse_u8(text, output); break;
	case VITTE_IO_PARSE_U16: valid = vitte_io_parse_u16(text, output); break;
	case VITTE_IO_PARSE_U32: valid = vitte_io_parse_u32(text, output); break;
	case VITTE_IO_PARSE_U64: valid = vitte_io_parse_u64(text, output); break;
	case VITTE_IO_PARSE_F32: valid = vitte_io_parse_f32(text, output); break;
	case VITTE_IO_PARSE_F64: valid = vitte_io_parse_f64(text, output); break;
	case VITTE_IO_PARSE_BOOL: valid = vitte_io_parse_bool(text, output); break;
	default: errno = EINVAL; return -1;
	}
	return valid ? 0 : -2;
}

#define VITTE_IO_READ_PARSE_LINE(name, ctype, kind) \
	int32_t vitte_io_read_parse_line_##name(int32_t descriptor, \
		struct vitte_slice buffer, uint64_t *read_count, ctype *output) \
	{ return vitte_io_read_parse_line(descriptor, buffer, read_count, \
		kind, output); }

VITTE_IO_READ_PARSE_LINE(i8, int8_t, VITTE_IO_PARSE_I8)
VITTE_IO_READ_PARSE_LINE(i16, int16_t, VITTE_IO_PARSE_I16)
VITTE_IO_READ_PARSE_LINE(i32, int32_t, VITTE_IO_PARSE_I32)
VITTE_IO_READ_PARSE_LINE(i64, int64_t, VITTE_IO_PARSE_I64)
VITTE_IO_READ_PARSE_LINE(u8, uint8_t, VITTE_IO_PARSE_U8)
VITTE_IO_READ_PARSE_LINE(u16, uint16_t, VITTE_IO_PARSE_U16)
VITTE_IO_READ_PARSE_LINE(u32, uint32_t, VITTE_IO_PARSE_U32)
VITTE_IO_READ_PARSE_LINE(u64, uint64_t, VITTE_IO_PARSE_U64)
VITTE_IO_READ_PARSE_LINE(f32, float, VITTE_IO_PARSE_F32)
VITTE_IO_READ_PARSE_LINE(f64, double, VITTE_IO_PARSE_F64)
VITTE_IO_READ_PARSE_LINE(bool, bool, VITTE_IO_PARSE_BOOL)

#undef VITTE_IO_READ_PARSE_LINE

static int64_t
vitte_io_format_signed(int64_t value, void *buffer, uint64_t capacity)
{
	if (!buffer || capacity == 0) { errno = EINVAL; return -1; }
	char temporary[32];
	uint64_t magnitude = value < 0 ? (uint64_t)(-(value + 1)) + 1
		: (uint64_t)value;
	char digits[21];
	size_t count = 0;
	do { digits[count++] = (char)('0' + magnitude % 10); magnitude /= 10; }
	while (magnitude != 0);
	size_t length = 0;
	if (value < 0) temporary[length++] = '-';
	while (count) temporary[length++] = digits[--count];
	if (capacity < length) { errno = ENOBUFS; return -1; }
	memcpy(buffer, temporary, length);
	return (int64_t)length;
}

int64_t vitte_io_format_i32(int32_t value, void *buffer, uint64_t capacity)
{ return vitte_io_format_signed(value, buffer, capacity); }
int64_t vitte_io_format_i64(int64_t value, void *buffer, uint64_t capacity)
{ return vitte_io_format_signed(value, buffer, capacity); }

int64_t
vitte_io_format_u64_base(uint64_t value, uint32_t base, void *buffer,
	uint64_t capacity)
{
	if (!buffer || base < 2 || base > 36) { errno = EINVAL; return -1; }
	char digits[65];
	size_t length = 0;
	do {
		uint32_t digit = (uint32_t)(value % base);
		digits[length++] = (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
		value /= base;
	} while (value);
	if (capacity < length) { errno = ENOBUFS; return -1; }
	for (size_t i = 0; i < length; ++i)
		((char *)buffer)[i] = digits[length - i - 1];
	return (int64_t)length;
}

int64_t vitte_io_format_u64(uint64_t value, void *buffer, uint64_t capacity)
{ return vitte_io_format_u64_base(value, 10, buffer, capacity); }
int64_t vitte_io_format_hex_u64(uint64_t value, void *buffer, uint64_t capacity)
{ return vitte_io_format_u64_base(value, 16, buffer, capacity); }

static int64_t
vitte_io_format_float(double value, int32_t precision, bool scientific,
	void *buffer, uint64_t capacity)
{
	if (precision < 0 || precision > 100) { errno = EINVAL; return -1; }
	if (!vitte_io_valid_buffer(buffer, capacity)) return -1;
	if (capacity == 0) { errno = EINVAL; return -1; }
	int length = snprintf(buffer, (size_t)capacity,
		scientific ? "%.*e" : "%.*f", precision, value);
	if (length < 0) { errno = EILSEQ; return -1; }
	if ((uint64_t)length >= capacity) { errno = ENOBUFS; return -1; }
	return length;
}

int64_t vitte_io_format_f64(double value, int32_t precision, void *buffer,
	uint64_t capacity)
{ return vitte_io_format_float(value, precision, false, buffer, capacity); }
int64_t vitte_io_format_f64_scientific(double value, int32_t precision,
	void *buffer, uint64_t capacity)
{ return vitte_io_format_float(value, precision, true, buffer, capacity); }

static int64_t
vitte_io_output_bytes(int32_t descriptor, const void *data, uint64_t length,
	int32_t newline)
{
	if ((descriptor != 1 && descriptor != 2)
			|| (newline != 0 && newline != 1)) {
		errno = EINVAL;
		return -1;
	}
	if (length > (uint64_t)INT64_MAX - (uint64_t)newline) {
		errno = EOVERFLOW;
		return -1;
	}
	if (!vitte_io_valid_buffer(data, length)) return -1;
	if (length && vitte_io_write_all(descriptor, data, length) < 0)
		return -1;
	if (newline) {
		const unsigned char lf = '\n';
		if (vitte_io_write_all(descriptor, &lf, 1) < 0)
			return -1;
	}
	return (int64_t)(length + (uint64_t)newline);
}

int64_t
vitte_io_output_string(int32_t descriptor, const void *data, uint64_t length,
	int32_t newline)
{
	return vitte_io_output_bytes(descriptor, data, length, newline);
}

int64_t
vitte_io_output_i64(int32_t descriptor, int64_t value, int32_t newline)
{
	char text[32];
	int64_t length = vitte_io_format_i64(value, text, sizeof(text));
	return length < 0 ? -1
		: vitte_io_output_bytes(descriptor, text, (uint64_t)length, newline);
}

int64_t
vitte_io_output_u64(int32_t descriptor, uint64_t value, int32_t newline)
{
	char text[32];
	int64_t length = vitte_io_format_u64(value, text, sizeof(text));
	return length < 0 ? -1
		: vitte_io_output_bytes(descriptor, text, (uint64_t)length, newline);
}

int64_t
vitte_io_output_f64(int32_t descriptor, double value, int32_t newline)
{
	char text[64];
	int length = snprintf(text, sizeof(text), "%g", value);
	if (length < 0) { errno = EILSEQ; return -1; }
	if ((size_t)length >= sizeof(text)) { errno = EOVERFLOW; return -1; }
	return vitte_io_output_bytes(descriptor, text, (uint64_t)length, newline);
}

int64_t
vitte_io_output_bool(int32_t descriptor, int32_t value, int32_t newline)
{
	const char *text = value ? "true" : "false";
	return vitte_io_output_bytes(descriptor, text, value ? 4 : 5, newline);
}

int64_t
vitte_io_output_rune(int32_t descriptor, uint32_t value, int32_t newline)
{
	if ((descriptor != 1 && descriptor != 2)
			|| (newline != 0 && newline != 1)) {
		errno = EINVAL;
		return -1;
	}
	int64_t length = vitte_io_write_char(descriptor, value);
	if (length < 0) return -1;
	if (newline) {
		const unsigned char lf = '\n';
		if (vitte_io_write_all(descriptor, &lf, 1) < 0) return -1;
		++length;
	}
	return length;
}

int64_t
vitte_io_write_formatted(int32_t descriptor, const void *buffer, int64_t length)
{
	if (length < 0) { errno = EINVAL; return -1; }
	return vitte_io_write_all(descriptor, buffer, (uint64_t)length);
}

bool
vitte_io_is_little_endian(void)
{
	const uint16_t one = 1;
	return *(const unsigned char *)&one == 1;
}

static void
vitte_io_store_unsigned(unsigned char *bytes, uint64_t value, size_t count,
	bool little_endian)
{
	for (size_t i = 0; i < count; ++i) {
		size_t index = little_endian ? i : count - i - 1;
		bytes[index] = (unsigned char)(value >> (i * 8));
	}
}

static uint64_t
vitte_io_load_unsigned(const unsigned char *bytes, size_t count,
	bool little_endian)
{
	uint64_t value = 0;
	for (size_t i = 0; i < count; ++i) {
		size_t index = little_endian ? count - i - 1 : i;
		value = (value << 8) | bytes[index];
	}
	return value;
}

static int32_t
vitte_io_read_unsigned(int32_t descriptor, uint64_t *value, size_t count,
	bool little_endian)
{
	if (!value || count > sizeof(*value)) { errno = EINVAL; return -1; }
	unsigned char bytes[8];
	int32_t status = vitte_io_read_exact(descriptor, bytes, count);
	if (status == 0) *value = vitte_io_load_unsigned(bytes, count, little_endian);
	return status;
}

static int32_t
vitte_io_write_unsigned(int32_t descriptor, uint64_t value, size_t count,
	bool little_endian)
{
	unsigned char bytes[8];
	vitte_io_store_unsigned(bytes, value, count, little_endian);
	return vitte_io_write_all(descriptor, bytes, count) < 0 ? -1 : 0;
}

int32_t vitte_io_read_u16(int32_t fd, uint16_t *value, bool le)
{ if (!value) { errno = EINVAL; return -1; } uint64_t n; int32_t s = vitte_io_read_unsigned(fd, &n, 2, le); if (!s) *value = (uint16_t)n; return s; }
int32_t vitte_io_read_u32(int32_t fd, uint32_t *value, bool le)
{ if (!value) { errno = EINVAL; return -1; } uint64_t n; int32_t s = vitte_io_read_unsigned(fd, &n, 4, le); if (!s) *value = (uint32_t)n; return s; }
int32_t vitte_io_read_u64(int32_t fd, uint64_t *value, bool le)
{ return vitte_io_read_unsigned(fd, value, 8, le); }
int32_t vitte_io_write_u16(int32_t fd, uint16_t value, bool le)
{ return vitte_io_write_unsigned(fd, value, 2, le); }
int32_t vitte_io_write_u32(int32_t fd, uint32_t value, bool le)
{ return vitte_io_write_unsigned(fd, value, 4, le); }
int32_t vitte_io_write_u64(int32_t fd, uint64_t value, bool le)
{ return vitte_io_write_unsigned(fd, value, 8, le); }

int32_t
vitte_io_read_f32(int32_t descriptor, float *value, bool little_endian)
{
	if (!value || sizeof(float) != 4 || FLT_RADIX != 2
			|| FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128) {
		errno = ENOTSUP; return -1;
	}
	uint32_t bits;
	int32_t status = vitte_io_read_u32(descriptor, &bits, little_endian);
	if (!status) memcpy(value, &bits, sizeof(bits));
	return status;
}

int32_t
vitte_io_read_f64(int32_t descriptor, double *value, bool little_endian)
{
	if (!value || sizeof(double) != 8 || FLT_RADIX != 2
			|| DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024) {
		errno = ENOTSUP; return -1;
	}
	uint64_t bits;
	int32_t status = vitte_io_read_u64(descriptor, &bits, little_endian);
	if (!status) memcpy(value, &bits, sizeof(bits));
	return status;
}

int32_t vitte_io_read_bool(int32_t fd, bool *value)
{
	if (!value) { errno = EINVAL; return -1; }
	uint8_t byte;
	int32_t status = vitte_io_read_exact(fd, &byte, 1);
	if (status) return status;
	if (byte > 1) { errno = EILSEQ; return -2; }
	*value = byte != 0;
	return 0;
}

int32_t vitte_io_write_f32(int32_t fd, float value, bool le)
{
	if (sizeof(float) != 4 || FLT_RADIX != 2
			|| FLT_MANT_DIG != 24 || FLT_MAX_EXP != 128) {
		errno = ENOTSUP; return -1;
	}
	uint32_t bits; memcpy(&bits, &value, sizeof(bits));
	return vitte_io_write_u32(fd, bits, le);
}

int32_t vitte_io_write_f64(int32_t fd, double value, bool le)
{
	if (sizeof(double) != 8 || FLT_RADIX != 2
			|| DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024) {
		errno = ENOTSUP; return -1;
	}
	uint64_t bits; memcpy(&bits, &value, sizeof(bits));
	return vitte_io_write_u64(fd, bits, le);
}

int32_t vitte_io_write_bool(int32_t fd, bool value)
{ return vitte_io_write_byte(fd, value ? 1 : 0) < 0 ? -1 : 0; }

int64_t
vitte_io_read(int32_t descriptor, void *buffer, uint64_t length)
{
	if (!vitte_io_valid_buffer(buffer, length)) {
		return -1;
	}
	if (length > INT64_MAX) { errno = EOVERFLOW; return -1; }
	if (length == 0) {
		return 0;
	}
#if defined(_WIN32)
	unsigned int amount = length > UINT_MAX ? UINT_MAX : (unsigned int)length;
	int result;
	do {
		VITTE_IO_COUNT_READ();
		result = vitte_read(descriptor, buffer, amount);
	} while (result < 0 && errno == EINTR);
	return result;
#else
	size_t amount = length > (uint64_t)SSIZE_MAX ? (size_t)SSIZE_MAX
		: (size_t)length;
	ssize_t result;
	do {
		VITTE_IO_COUNT_READ();
		result = vitte_read(descriptor, buffer, amount);
	} while (result < 0 && errno == EINTR);
	return (int64_t)result;
#endif
}

int64_t
vitte_io_write(int32_t descriptor, const void *buffer, uint64_t length)
{
	if (!vitte_io_valid_buffer(buffer, length)) {
		return -1;
	}
	if (length == 0) {
		return 0;
	}
	bool stderr_locked = descriptor == 2;
	if (stderr_locked) vitte_runtime_stderr_lock();
	int64_t written = -1;
	if (!vitte_io_flush_stdio(descriptor)) {
		if (stderr_locked) vitte_runtime_stderr_unlock();
		return -1;
	}
#if !defined(_WIN32)
	vitte_io_ignore_sigpipe();
#endif
#if defined(_WIN32)
	unsigned int amount = length > UINT_MAX ? UINT_MAX : (unsigned int)length;
	int result;
	do {
		VITTE_IO_COUNT_WRITE();
		result = vitte_write_fd(descriptor, buffer, amount);
	} while (result < 0 && errno == EINTR);
	written = result;
#else
	size_t amount = length > (uint64_t)SSIZE_MAX ? (size_t)SSIZE_MAX
		: (size_t)length;
	ssize_t result;
	do {
		VITTE_IO_COUNT_WRITE();
		result = vitte_write_fd(descriptor, buffer, amount);
	} while (result < 0 && errno == EINTR);
	written = (int64_t)result;
#endif
	if (stderr_locked) vitte_runtime_stderr_unlock();
	return written;
}

int64_t
vitte_io_write_all(int32_t descriptor, const void *buffer, uint64_t length)
{
	if (!vitte_io_valid_buffer(buffer, length)) {
		return -1;
	}
	if (length > (uint64_t)INT64_MAX) {
		errno = EOVERFLOW;
		return -1;
	}
	uint64_t offset = 0;
	while (offset < length) {
		int64_t count = vitte_io_write(descriptor,
			(const unsigned char *)buffer + (size_t)offset,
			length - offset);
		if (count < 0) {
			return -1;
		}
		if (count == 0) {
			errno = EIO;
			return -1;
		}
		offset += (uint64_t)count;
	}
	return (int64_t)offset;
}

int64_t
vitte_io_write_string(int32_t descriptor, struct vitte_string value)
{
	return vitte_io_write_all(descriptor, value.data, (uint64_t)value.length);
}

int64_t
vitte_io_write_byte(int32_t descriptor, uint8_t value)
{
	return vitte_io_write_all(descriptor, &value, 1);
}

int64_t
vitte_io_write_char(int32_t descriptor, uint32_t value)
{
	unsigned char bytes[4];
	size_t length;
	if (value <= 0x7f) {
		bytes[0] = (unsigned char)value;
		length = 1;
	} else if (value <= 0x7ff) {
		bytes[0] = (unsigned char)(0xc0 | (value >> 6));
		bytes[1] = (unsigned char)(0x80 | (value & 0x3f));
		length = 2;
	} else if (value >= 0xd800 && value <= 0xdfff) {
		errno = EILSEQ;
		return -1;
	} else if (value <= 0xffff) {
		bytes[0] = (unsigned char)(0xe0 | (value >> 12));
		bytes[1] = (unsigned char)(0x80 | ((value >> 6) & 0x3f));
		bytes[2] = (unsigned char)(0x80 | (value & 0x3f));
		length = 3;
	} else if (value <= 0x10ffff) {
		bytes[0] = (unsigned char)(0xf0 | (value >> 18));
		bytes[1] = (unsigned char)(0x80 | ((value >> 12) & 0x3f));
		bytes[2] = (unsigned char)(0x80 | ((value >> 6) & 0x3f));
		bytes[3] = (unsigned char)(0x80 | (value & 0x3f));
		length = 4;
	} else {
		errno = EILSEQ;
		return -1;
	}
	return vitte_io_write_all(descriptor, bytes, length);
}

int32_t
vitte_io_read_byte(int32_t descriptor)
{
	uint8_t value;
	int64_t count = vitte_io_read(descriptor, &value, 1);
	return count == 1 ? (int32_t)value : count == 0 ? -1 : -2;
}

int32_t
vitte_io_read_char(int32_t descriptor)
{
	uint8_t first;
	int64_t count = vitte_io_read(descriptor, &first, 1);
	if (count <= 0) {
		return count == 0 ? -1 : -2;
	}
	if (first < 0x80) {
		return first;
	}
	unsigned int more;
	uint32_t value;
	if ((first & 0xe0) == 0xc0) {
		more = 1; value = first & 0x1f;
		if (value < 2) { errno = EILSEQ; return -2; }
	} else if ((first & 0xf0) == 0xe0) {
		more = 2; value = first & 0x0f;
	} else if ((first & 0xf8) == 0xf0) {
		more = 3; value = first & 0x07;
	} else {
		errno = EILSEQ; return -2;
	}
	for (unsigned int i = 0; i < more; ++i) {
		uint8_t next;
		count = vitte_io_read(descriptor, &next, 1);
		if (count != 1) {
			if (count == 0) errno = EILSEQ;
			return -2;
		}
		if ((next & 0xc0) != 0x80) { errno = EILSEQ; return -2; }
		value = (value << 6) | (next & 0x3f);
	}
	if ((more == 2 && value < 0x800)
			|| (more == 3 && value < 0x10000)
			|| (value >= 0xd800 && value <= 0xdfff)
			|| value > 0x10ffff) {
		errno = EILSEQ; return -2;
	}
	return (int32_t)value;
}

/* Exact read status: 0 complete, 1 EOF before any byte, 2 truncated, -1 error. */
int32_t
vitte_io_read_exact(int32_t descriptor, void *buffer, uint64_t length)
{
	if (!vitte_io_valid_buffer(buffer, length)) return -1;
	uint64_t offset = 0;
	while (offset < length) {
		int64_t count = vitte_io_read(descriptor,
			(unsigned char *)buffer + (size_t)offset, length - offset);
		if (count < 0) return -1;
		if (count == 0) return offset == 0 ? 1 : 2;
		offset += (uint64_t)count;
	}
	return 0;
}

static int32_t
vitte_io_read_until_impl(int32_t descriptor, void *buffer, uint64_t capacity,
	int delimiter, bool line, uint64_t *read_count)
{
	if (!read_count) { errno = EINVAL; return -1; }
	if (!vitte_io_valid_buffer(buffer, capacity)) return -1;
	*read_count = 0;
	for (;;) {
		if (*read_count == capacity) {
			return 2; /* Leave the next byte unread for the next operation. */
		}
		uint8_t byte;
		int64_t count = vitte_io_read(descriptor, &byte, 1);
		if (count < 0) return -1;
		if (count == 0) return *read_count == 0 ? 1 : 0;
		if ((int)byte == delimiter) {
			if (line && *read_count > 0
					&& ((unsigned char *)buffer)[*read_count - 1] == '\r') {
				--*read_count;
			}
			return 0;
		}
		((unsigned char *)buffer)[(*read_count)++] = byte;
	}
}

int32_t
vitte_io_read_line(int32_t descriptor, void *buffer, uint64_t capacity,
	uint64_t *read_count)
{
	return vitte_io_read_until_impl(descriptor, buffer, capacity, '\n', true,
		read_count);
}

int32_t
vitte_io_read_until(int32_t descriptor, void *buffer, uint64_t capacity,
	uint8_t delimiter, uint64_t *read_count)
{
	return vitte_io_read_until_impl(descriptor, buffer, capacity, delimiter,
		false, read_count);
}

int32_t
vitte_io_read_token(int32_t descriptor, void *buffer, uint64_t capacity,
	uint64_t *read_count)
{
	if (!read_count) { errno = EINVAL; return -1; }
	if (!vitte_io_valid_buffer(buffer, capacity)) return -1;
	*read_count = 0;
	for (;;) {
		/* As with bounded line reads, leave the next byte untouched when full. */
		if (*read_count == capacity) return 2;
		unsigned char byte;
		int64_t count = vitte_io_read(descriptor, &byte, 1);
		if (count < 0) return -1;
		if (count == 0) return *read_count ? 0 : 1;
		bool whitespace = byte == ' ' || byte == '\t' || byte == '\n'
			|| byte == '\v' || byte == '\f' || byte == '\r';
		if (whitespace) {
			if (*read_count) return 0;
			continue;
		}
		((unsigned char *)buffer)[(*read_count)++] = byte;
	}
}

int32_t
vitte_io_read_token_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *read_count)
{
	if (!vitte_io_valid_slice(buffer)) { errno = EINVAL; return -1; }
	return vitte_io_read_token(descriptor, buffer.data,
		(uint64_t)buffer.length, read_count);
}

int32_t
vitte_io_read_all(int32_t descriptor, void *buffer, uint64_t capacity,
	uint64_t *read_count)
{
	if (!read_count) { errno = EINVAL; return -1; }
	if (!vitte_io_valid_buffer(buffer, capacity)) return -1;
	*read_count = 0;
	while (*read_count < capacity) {
		int64_t count = vitte_io_read(descriptor,
			(unsigned char *)buffer + (size_t)*read_count,
			capacity - *read_count);
		if (count < 0) return -1;
		if (count == 0) return 0;
		*read_count += (uint64_t)count;
	}
	return 2;
}

bool
vitte_io_flush(int32_t descriptor)
{
#if defined(_WIN32)
	if (_get_osfhandle(descriptor) == -1) return false;
#else
	if (fcntl(descriptor, F_GETFD) == -1) return false;
#endif
	return vitte_io_flush_stdio(descriptor);
}

bool
vitte_io_close(int32_t descriptor)
{
	if (descriptor < 0) { errno = EBADF; return false; }
	return vitte_close_fd(descriptor) == 0;
}

int32_t
vitte_io_duplicate(int32_t descriptor)
{
	return vitte_dup_fd(descriptor);
}

bool
vitte_io_pipe(int32_t *read_descriptor, int32_t *write_descriptor)
{
	if (!read_descriptor || !write_descriptor
			|| read_descriptor == write_descriptor) {
		errno = EINVAL;
		return false;
	}
#if defined(_WIN32)
	int descriptors[2];
	if (_pipe(descriptors, 4096, _O_BINARY) != 0) return false;
#else
	int descriptors[2];
	if (pipe(descriptors) != 0) return false;
#endif
	*read_descriptor = descriptors[0];
	*write_descriptor = descriptors[1];
	return true;
}

static int
vitte_io_open(struct vitte_string path, int flags)
{
	char *terminated = vitte_io_copy_path(path);
	if (!terminated) return -1;
	if (memchr(terminated, '\0', path.length) != NULL) {
		free(terminated); errno = EINVAL; return -1;
	}
#if defined(_WIN32)
	int descriptor = _open(terminated, flags | O_BINARY | O_CLOEXEC,
		_S_IREAD | _S_IWRITE);
#else
	int descriptor = open(terminated, flags | O_CLOEXEC, 0666);
#endif
	free(terminated);
	return descriptor;
}

int32_t vitte_io_open_read(struct vitte_string path)
{ return vitte_io_open(path, O_RDONLY); }
int32_t vitte_io_open_write(struct vitte_string path)
{ return vitte_io_open(path, O_WRONLY | O_CREAT | O_TRUNC); }
int32_t vitte_io_open_append(struct vitte_string path)
{ return vitte_io_open(path, O_WRONLY | O_CREAT | O_APPEND); }

int64_t
vitte_io_seek(int32_t descriptor, int64_t offset, int32_t origin)
{
	if (origin < 0 || origin > 2) { errno = EINVAL; return -1; }
#if defined(_WIN32)
	return (int64_t)_lseeki64(descriptor, offset, origin);
#else
	if ((int64_t)(off_t)offset != offset) { errno = EOVERFLOW; return -1; }
	off_t result = lseek(descriptor, (off_t)offset, origin);
	if (result < 0) return -1;
	if ((uintmax_t)result > INT64_MAX) { errno = EOVERFLOW; return -1; }
	return (int64_t)result;
#endif
}

int64_t vitte_io_tell(int32_t descriptor)
{ return vitte_io_seek(descriptor, 0, SEEK_CUR); }

bool
vitte_io_is_terminal(int32_t descriptor)
{
	return descriptor >= 0 && vitte_isatty_fd(descriptor) == 1;
}

bool
vitte_io_key_available(int32_t descriptor)
{
	if (descriptor < 0) { errno = EINVAL; return false; }
#if defined(_WIN32)
	intptr_t native = _get_osfhandle(descriptor);
	if (native == -1) { errno = EBADF; return false; }
	DWORD result = WaitForSingleObject((HANDLE)native, 0);
	if (result == WAIT_FAILED) { errno = EIO; return false; }
	return result == WAIT_OBJECT_0;
#else
	struct pollfd event = { .fd = descriptor, .events = POLLIN };
	int result;
	do {
		result = poll(&event, 1, 0);
	} while (result < 0 && errno == EINTR);
	if (result < 0) return false;
	if (event.revents & POLLNVAL) { errno = EBADF; return false; }
	return result > 0 && (event.revents & (POLLIN | POLLHUP | POLLERR));
#endif
}

bool
vitte_io_terminal_size(int32_t descriptor, uint64_t *rows, uint64_t *columns)
{
	if (!rows || !columns || rows == columns) { errno = EINVAL; return false; }
#if defined(_WIN32)
	if (!vitte_io_is_terminal(descriptor)) return false;
	HANDLE handle = (HANDLE)_get_osfhandle(descriptor);
	CONSOLE_SCREEN_BUFFER_INFO info;
	if (handle == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(handle, &info)) return false;
	*columns = (uint64_t)(info.srWindow.Right - info.srWindow.Left + 1);
	*rows = (uint64_t)(info.srWindow.Bottom - info.srWindow.Top + 1);
	return true;
#else
	struct winsize size;
	if (ioctl(descriptor, TIOCGWINSZ, &size) != 0 || size.ws_row == 0 || size.ws_col == 0) return false;
	*rows = size.ws_row;
	*columns = size.ws_col;
	return true;
#endif
}

/* Legacy console facade used by package/io/console.vitl. The line-returning
 * API has no caller-provided storage, so its result uses bounded static
 * scratch space and is overwritten by the next call. */
struct vitte_string
vitte_console_read_line(void)
{
	static char line[4096];
	uint64_t length = 0;
	int32_t status = vitte_io_read_line(0, line, sizeof line, &length);
	if (status != 0) {
		struct vitte_string empty = { .data = NULL, .length = 0, .capacity = 0 };
		return empty;
	}
	struct vitte_string result = {
		.data = line,
		.length = (size_t)length,
		.capacity = sizeof line,
	};
	return result;
}

int32_t vitte_console_read_byte(void) { return vitte_io_read_byte(0); }
int32_t vitte_console_read_key(void) { return vitte_io_read_char(0); }
bool vitte_console_key_available(void) { return vitte_io_key_available(0); }
void vitte_console_flush(void) { (void)vitte_io_flush(1); }
void vitte_console_flush_error(void) { (void)vitte_io_flush(2); }
void vitte_console_error(struct vitte_string text)
{ (void)vitte_io_write_string(2, text); }
bool vitte_console_is_terminal(void) { return vitte_io_is_terminal(0); }
bool vitte_console_is_error_terminal(void) { return vitte_io_is_terminal(2); }

int32_t
vitte_console_width(void)
{
	uint64_t rows, columns;
	if (!vitte_io_terminal_size(1, &rows, &columns) || columns > INT32_MAX)
		return 0;
	return (int32_t)columns;
}

int32_t
vitte_console_height(void)
{
	uint64_t rows, columns;
	if (!vitte_io_terminal_size(1, &rows, &columns) || rows > INT32_MAX)
		return 0;
	return (int32_t)rows;
}

bool vitte_console_set_raw_mode(bool enabled)
{ (void)enabled; return false; }
bool vitte_console_set_echo(bool enabled)
{ (void)enabled; return false; }
bool vitte_console_set_blocking(bool enabled)
{ (void)enabled; return false; }

bool
vitte_io_ansi_supported(int32_t descriptor)
{
	if (!vitte_io_is_terminal(descriptor)) return false;
	const char *term = getenv("TERM");
	if (term && strcmp(term, "dumb") == 0) return false;
#if defined(_WIN32)
	return getenv("WT_SESSION") != NULL || getenv("ANSICON") != NULL
		|| getenv("ConEmuANSI") != NULL || (term && *term);
#else
	return term && *term;
#endif
}

static bool
vitte_io_terminal_sequence(int32_t descriptor, const char *sequence,
	size_t length)
{
	if (!vitte_io_ansi_supported(descriptor)) { errno = ENOTSUP; return false; }
	return vitte_io_write_all(descriptor, sequence, length) == (int64_t)length;
}

bool vitte_io_terminal_clear(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[2J\033[H", 7); }

bool vitte_io_terminal_clear_line(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[2K", 4); }

bool
vitte_io_terminal_cursor(int32_t descriptor, uint32_t row, uint32_t column)
{
	char sequence[48];
	int length = snprintf(sequence, sizeof(sequence), "\033[%u;%uH",
		row == 0 ? 1u : row, column == 0 ? 1u : column);
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

static bool
vitte_io_terminal_cursor_relative(int32_t descriptor, uint32_t count,
	char direction)
{
	char sequence[32];
	int length = snprintf(sequence, sizeof(sequence), "\033[%u%c",
		count == 0 ? 1u : count, direction);
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

bool vitte_io_terminal_cursor_up(int32_t descriptor, uint32_t count)
{ return vitte_io_terminal_cursor_relative(descriptor, count, 'A'); }
bool vitte_io_terminal_cursor_down(int32_t descriptor, uint32_t count)
{ return vitte_io_terminal_cursor_relative(descriptor, count, 'B'); }
bool vitte_io_terminal_cursor_right(int32_t descriptor, uint32_t count)
{ return vitte_io_terminal_cursor_relative(descriptor, count, 'C'); }
bool vitte_io_terminal_cursor_left(int32_t descriptor, uint32_t count)
{ return vitte_io_terminal_cursor_relative(descriptor, count, 'D'); }

bool vitte_io_terminal_cursor_save(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[s", 3); }
bool vitte_io_terminal_cursor_restore(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[u", 3); }
bool vitte_io_terminal_cursor_hide(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[?25l", 6); }
bool vitte_io_terminal_cursor_show(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[?25h", 6); }

static bool
vitte_io_terminal_color_code(int32_t descriptor, int32_t color,
	bool background)
{
	if (color < 0 || color > 255) { errno = EINVAL; return false; }
	char sequence[32];
	int length;
	if (color < 8) {
		length = snprintf(sequence, sizeof(sequence), "\033[%dm",
			(background ? 40 : 30) + color);
	} else if (color < 16) {
		length = snprintf(sequence, sizeof(sequence), "\033[%dm",
			(background ? 100 : 90) + color - 8);
	} else {
		length = snprintf(sequence, sizeof(sequence), "\033[%d;5;%dm",
			background ? 48 : 38, color);
	}
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

bool vitte_io_terminal_foreground(int32_t descriptor, int32_t color)
{ return vitte_io_terminal_color_code(descriptor, color, false); }
bool vitte_io_terminal_background(int32_t descriptor, int32_t color)
{ return vitte_io_terminal_color_code(descriptor, color, true); }

bool
vitte_io_terminal_rgb(int32_t descriptor, uint8_t red, uint8_t green,
	uint8_t blue, bool background)
{
	char sequence[48];
	int length = snprintf(sequence, sizeof(sequence), "\033[%d;2;%u;%u;%um",
		background ? 48 : 38, (unsigned int)red, (unsigned int)green,
		(unsigned int)blue);
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

bool
vitte_io_terminal_style(int32_t descriptor, int32_t style)
{
	if (style != 1 && style != 2 && style != 3 && style != 4 && style != 7) {
		errno = EINVAL;
		return false;
	}
	char sequence[16];
	int length = snprintf(sequence, sizeof(sequence), "\033[%dm", style);
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

bool vitte_io_terminal_reset_color(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[39;49m", 8); }

bool
vitte_io_terminal_color(int32_t descriptor, int32_t foreground,
	int32_t background, bool bold)
{
	if (foreground < -1 || foreground > 255 || background < -1 || background > 255) {
		errno = EINVAL; return false;
	}
	char sequence[64];
	int length;
	if (foreground >= 0 && foreground <= 7 && background >= 0 && background <= 7) {
		length = snprintf(sequence, sizeof(sequence), "\033[%s%dm",
			bold ? "1;" : "", 30 + foreground);
		if (length > 0 && background >= 0) {
			int extra = snprintf(sequence + length, sizeof(sequence) - (size_t)length,
				"\033[%dm", 40 + background);
			if (extra < 0 || (size_t)extra >= sizeof(sequence) - (size_t)length) return false;
			length += extra;
		}
	} else {
		length = snprintf(sequence, sizeof(sequence), "\033[%s%sm",
			bold ? "1;" : "", foreground >= 0 ? "38;5;" : "39");
		if (foreground >= 0) length = snprintf(sequence, sizeof(sequence),
			"\033[%s38;5;%dm", bold ? "1;" : "", foreground);
		if (length > 0 && background >= 0) {
			int extra = snprintf(sequence + length, sizeof(sequence) - (size_t)length,
				"\033[48;5;%dm", background);
			if (extra < 0 || (size_t)extra >= sizeof(sequence) - (size_t)length) return false;
			length += extra;
		}
	}
	return length > 0 && (size_t)length < sizeof(sequence)
		&& vitte_io_terminal_sequence(descriptor, sequence, (size_t)length);
}

bool vitte_io_terminal_reset(int32_t descriptor)
{ return vitte_io_terminal_sequence(descriptor, "\033[0m", 4); }

int32_t vitte_io_last_error(void) { return errno; }

int64_t
vitte_io_read_slice(int32_t descriptor, struct vitte_slice buffer)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_read(descriptor, buffer.data, (uint64_t)buffer.length);
}

int64_t
vitte_io_write_slice(int32_t descriptor, struct vitte_slice buffer)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_write(descriptor, buffer.data, (uint64_t)buffer.length);
}

int64_t
vitte_io_write_all_slice(int32_t descriptor, struct vitte_slice buffer)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_write_all(descriptor, buffer.data, (uint64_t)buffer.length);
}

int32_t
vitte_io_read_exact_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *read_count)
{
	if (!read_count || !vitte_io_valid_slice(buffer)) { errno = EINVAL; return -1; }
	*read_count = 0;
	while (*read_count < buffer.length) {
		int64_t count = vitte_io_read(descriptor,
			(unsigned char *)buffer.data + (size_t)*read_count,
			(uint64_t)buffer.length - *read_count);
		if (count < 0) return -1;
		if (count == 0) return *read_count == 0 ? 1 : 2;
		*read_count += (uint64_t)count;
	}
	return 0;
}

int32_t
vitte_io_read_line_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *read_count)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_read_line(descriptor, buffer.data, (uint64_t)buffer.length,
		read_count);
}

int32_t
vitte_io_read_until_slice(int32_t descriptor, struct vitte_slice buffer,
	uint8_t delimiter, uint64_t *read_count)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_read_until(descriptor, buffer.data,
		(uint64_t)buffer.length, delimiter, read_count);
}

int32_t
vitte_io_read_all_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *read_count)
{
	if (!vitte_io_valid_slice(buffer)) return -1;
	return vitte_io_read_all(descriptor, buffer.data,
		(uint64_t)buffer.length, read_count);
}

int32_t
vitte_io_buffered_read_byte(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *position, uint64_t *available)
{
	if (!position || !available || *position > *available
			|| *available > capacity || capacity == 0) {
		errno = EINVAL; return -2;
	}
	if (!vitte_io_valid_buffer(buffer, capacity)) return -2;
	if (*position == *available) {
		int64_t count = vitte_io_read(descriptor, buffer, capacity);
		if (count < 0) return -2;
		if (count == 0) { *position = 0; *available = 0; return -1; }
		*position = 0;
		*available = (uint64_t)count;
	}
	return ((unsigned char *)buffer)[(*position)++];
}

int64_t
vitte_io_buffered_write(int32_t descriptor, void *buffer, uint64_t capacity,
	uint64_t *length, const void *data, uint64_t data_length)
{
	if (!length || *length > capacity) {
		errno = EINVAL; return -1;
	}
	if (!vitte_io_valid_buffer(buffer, capacity)
			|| !vitte_io_valid_buffer(data, data_length)) return -1;
	if (data_length > (uint64_t)INT64_MAX) { errno = EOVERFLOW; return -1; }
	if (capacity == 0 && data_length != 0) { errno = ENOBUFS; return -1; }
	uint64_t accepted = 0;
	while (accepted < data_length) {
		if (*length == capacity) {
			if (vitte_io_write_all(descriptor, buffer, *length) < 0) return -1;
			*length = 0;
		}
		uint64_t room = capacity - *length;
		uint64_t count = data_length - accepted < room
			? data_length - accepted : room;
		memmove((unsigned char *)buffer + (size_t)*length,
			(const unsigned char *)data + (size_t)accepted, (size_t)count);
		*length += count;
		accepted += count;
	}
	return (int64_t)accepted;
}

int32_t
vitte_io_buffered_flush(int32_t descriptor, void *buffer, uint64_t *length)
{
	if (!length || (!buffer && *length != 0)) { errno = EINVAL; return -1; }
	if (*length && vitte_io_write_all(descriptor, buffer, *length) < 0) return -1;
	*length = 0;
	return 0;
}

int32_t
vitte_io_buffered_read_byte_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available)
{
	if (!vitte_io_valid_slice(buffer)) { errno = EINVAL; return -2; }
	return vitte_io_buffered_read_byte(descriptor, buffer.data,
		(uint64_t)buffer.length, position, available);
}

int32_t
vitte_io_buffered_peek_byte_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available)
{
	int32_t byte = vitte_io_buffered_read_byte_slice(descriptor, buffer,
		position, available);
	if (byte >= 0) --*position;
	return byte;
}

int64_t
vitte_io_buffered_read_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *position, uint64_t *available, struct vitte_slice destination)
{
	if (!position || !available || *position > *available
			|| *available > buffer.length || !vitte_io_valid_slice(buffer)
			|| !vitte_io_valid_slice(destination)) {
		errno = EINVAL; return -1;
	}
	if (destination.length > INT64_MAX) { errno = EOVERFLOW; return -1; }
	uint64_t copied = 0;
	while (copied < destination.length) {
		if (*position == *available) {
			if (buffer.length == 0) { errno = ENOBUFS; return copied ? (int64_t)copied : -1; }
			int64_t count = vitte_io_read(descriptor, buffer.data, buffer.length);
			if (count < 0) return copied ? (int64_t)copied : -1;
			if (count == 0) break;
			*position = 0;
			*available = (uint64_t)count;
		}
		uint64_t buffered = *available - *position;
		uint64_t remaining = destination.length - copied;
		uint64_t count = buffered < remaining ? buffered : remaining;
		memcpy((unsigned char *)destination.data + (size_t)copied,
			(unsigned char *)buffer.data + (size_t)*position, (size_t)count);
		*position += count;
		copied += count;
	}
	return (int64_t)copied;
}

int32_t
vitte_io_buffered_read_line_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available,
	struct vitte_slice destination, uint64_t *read_count)
{
	if (!read_count || !vitte_io_valid_slice(buffer)
			|| !vitte_io_valid_slice(destination)) {
		errno = EINVAL; return -1;
	}
	*read_count = 0;
	for (;;) {
		if (*read_count == destination.length) return 2;
		int32_t byte = vitte_io_buffered_read_byte_slice(descriptor, buffer,
			position, available);
		if (byte == -2) return -1;
		if (byte == -1) return *read_count == 0 ? 1 : 0;
		if (byte == '\n') {
			if (*read_count && ((unsigned char *)destination.data)[*read_count - 1] == '\r')
				--*read_count;
			return 0;
		}
		((unsigned char *)destination.data)[(*read_count)++] = (unsigned char)byte;
	}
}

int64_t
vitte_io_buffered_write_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *length, struct vitte_slice data)
{
	if (!vitte_io_valid_slice(buffer) || !vitte_io_valid_slice(data)) {
		errno = EINVAL; return -1;
	}
	return vitte_io_buffered_write(descriptor, buffer.data,
		(uint64_t)buffer.length, length, data.data, (uint64_t)data.length);
}

int32_t
vitte_io_buffered_flush_slice(int32_t descriptor, struct vitte_slice buffer,
	uint64_t *length)
{
	if (!vitte_io_valid_slice(buffer) || (length && *length > buffer.length)) {
		errno = EINVAL; return -1;
	}
	return vitte_io_buffered_flush(descriptor, buffer.data, length);
}

bool
vitte_io_copy_slice(struct vitte_slice destination, struct vitte_slice source,
	uint64_t count, bool allow_overlap)
{
	if (count > destination.length || count > source.length
			|| !vitte_io_valid_buffer(destination.data, count)
			|| !vitte_io_valid_buffer(source.data, count)) {
		errno = EINVAL; return false;
	}
	if (count == 0) return true;
	if (allow_overlap) {
		memmove(destination.data, source.data, (size_t)count);
	} else {
		uintptr_t destination_address = (uintptr_t)destination.data;
		uintptr_t source_address = (uintptr_t)source.data;
		bool overlaps = destination_address <= source_address
			? source_address - destination_address < count
			: destination_address - source_address < count;
		if (overlaps) { errno = EINVAL; return false; }
		memcpy(destination.data, source.data, (size_t)count);
	}
	return true;
}

int32_t
vitte_io_read_i8(int32_t descriptor, int8_t *value)
{
	if (!value) { errno = EINVAL; return -1; }
	uint8_t raw;
	int32_t status = vitte_io_read_exact(descriptor, &raw, 1);
	if (status == 0) *value = raw <= INT8_MAX ? (int8_t)raw
		: (int8_t)(-1 - (int16_t)(UINT8_MAX - raw));
	return status;
}

int32_t
vitte_io_read_u8(int32_t descriptor, uint8_t *value)
{
	if (!value) { errno = EINVAL; return -1; }
	return vitte_io_read_exact(descriptor, value, 1);
}

int32_t
vitte_io_read_i16(int32_t descriptor, int16_t *value, bool little_endian)
{
	if (!value) { errno = EINVAL; return -1; }
	uint64_t raw;
	int32_t status = vitte_io_read_unsigned(descriptor, &raw, 2, little_endian);
	if (status == 0) *value = raw <= INT16_MAX ? (int16_t)raw
		: (int16_t)(-1 - (int32_t)(UINT16_MAX - raw));
	return status;
}

int32_t
vitte_io_read_i32(int32_t descriptor, int32_t *value, bool little_endian)
{
	if (!value) { errno = EINVAL; return -1; }
	uint64_t raw;
	int32_t status = vitte_io_read_unsigned(descriptor, &raw, 4, little_endian);
	if (status == 0) *value = raw <= INT32_MAX ? (int32_t)raw
		: (int32_t)(-1 - (int64_t)(UINT32_MAX - raw));
	return status;
}

int32_t
vitte_io_read_i64(int32_t descriptor, int64_t *value, bool little_endian)
{
	if (!value) { errno = EINVAL; return -1; }
	uint64_t raw;
	int32_t status = vitte_io_read_unsigned(descriptor, &raw, 8, little_endian);
	if (status == 0) *value = raw <= INT64_MAX ? (int64_t)raw
		: -1 - (int64_t)(UINT64_MAX - raw);
	return status;
}

int32_t vitte_io_write_i8(int32_t fd, int8_t value)
{ return vitte_io_write_byte(fd, (uint8_t)value) < 0 ? -1 : 0; }
int32_t vitte_io_write_u8(int32_t fd, uint8_t value)
{ return vitte_io_write_byte(fd, value) < 0 ? -1 : 0; }
int32_t vitte_io_write_i16(int32_t fd, int16_t value, bool le)
{ return vitte_io_write_unsigned(fd, (uint16_t)value, 2, le); }
int32_t vitte_io_write_i32(int32_t fd, int32_t value, bool le)
{ return vitte_io_write_unsigned(fd, (uint32_t)value, 4, le); }
int32_t vitte_io_write_i64(int32_t fd, int64_t value, bool le)
{ return vitte_io_write_unsigned(fd, (uint64_t)value, 8, le); }

bool
vitte_io_validate_utf8_slice(struct vitte_slice text)
{
	if (!vitte_io_valid_slice(text)) return false;
	const unsigned char *bytes = text.data;
	size_t length = text.length;
	for (size_t i = 0; i < length;) {
		unsigned char first = bytes[i++];
		if (first < 0x80) continue;
		size_t more;
		uint32_t value;
		if ((first & 0xe0) == 0xc0) { more = 1; value = first & 0x1f; if (value < 2) return false; }
		else if ((first & 0xf0) == 0xe0) { more = 2; value = first & 0x0f; }
		else if ((first & 0xf8) == 0xf0) { more = 3; value = first & 0x07; }
		else return false;
		if (more > length - i) return false;
		for (size_t j = 0; j < more; ++j) {
			unsigned char next = bytes[i++];
			if ((next & 0xc0) != 0x80) return false;
			value = (value << 6) | (next & 0x3f);
		}
		if ((more == 2 && value < 0x800) || (more == 3 && value < 0x10000)
				|| (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff)
			return false;
	}
	return true;
}

bool
vitte_io_is_ascii_slice(struct vitte_slice text)
{
	if (!vitte_io_valid_slice(text)) return false;
	const unsigned char *bytes = text.data;
	for (size_t i = 0; i < text.length; ++i)
		if (bytes[i] >= 0x80) return false;
	return true;
}

int32_t
vitte_io_buffer_append_slice(struct vitte_slice destination,
	size_t current_length, struct vitte_slice source)
{
	if (destination.length > destination.capacity
			|| current_length > destination.capacity
			|| source.length > destination.capacity - current_length
			|| !vitte_io_valid_buffer(destination.data, destination.capacity)
			|| !vitte_io_valid_slice(source)) {
		errno = ENOBUFS; return -1;
	}
	if (source.length)
		memmove((unsigned char *)destination.data + (size_t)current_length,
			source.data, source.length);
	return 0;
}

static bool
vitte_io_buffer_valid(struct vitte_slice buffer)
{
	return buffer.length <= buffer.capacity
		&& vitte_io_valid_buffer(buffer.data, (uint64_t)buffer.capacity);
}

size_t
vitte_io_slice_capacity(struct vitte_slice buffer)
{
	if (!vitte_io_buffer_valid(buffer)) { errno = EINVAL; return 0; }
	return buffer.capacity;
}

bool
vitte_io_buffer_init(struct vitte_slice buffer, size_t *length)
{
	if (!length || !vitte_io_buffer_valid(buffer)) {
		errno = EINVAL;
		return false;
	}
	*length = 0;
	return true;
}

bool
vitte_io_buffer_reserve(struct vitte_slice buffer, size_t required)
{
	if (!vitte_io_buffer_valid(buffer)) { errno = EINVAL; return false; }
	if (required > buffer.capacity) { errno = ENOBUFS; return false; }
	return true;
}

bool
vitte_io_buffer_resize(struct vitte_slice buffer, size_t *length,
	size_t new_length, uint8_t fill)
{
	if (!length || !vitte_io_buffer_valid(buffer) || *length > buffer.capacity) {
		errno = EINVAL;
		return false;
	}
	if (new_length > buffer.capacity) { errno = ENOBUFS; return false; }
	if (new_length > *length)
		memset((unsigned char *)buffer.data + *length, fill,
			new_length - *length);
	*length = new_length;
	return true;
}

int64_t
vitte_io_buffer_find(struct vitte_slice buffer, size_t length,
	struct vitte_slice needle)
{
	if (!vitte_io_buffer_valid(buffer) || length > buffer.capacity
			|| !vitte_io_valid_slice(needle)) { errno = EINVAL; return -1; }
	if (length > (size_t)INT64_MAX) { errno = EOVERFLOW; return -1; }
	if (needle.length == 0) return 0;
	if (needle.length > length) return -1;
	const unsigned char *data = buffer.data;
	const unsigned char *pattern = needle.data;
	for (size_t i = 0; i <= length - needle.length; ++i)
		if (memcmp(data + i, pattern, needle.length) == 0)
			return (int64_t)i;
	return -1;
}

bool
vitte_io_buffer_compare(struct vitte_slice left, size_t left_length,
	struct vitte_slice right, size_t right_length, int32_t *order)
{
	if (!order || !vitte_io_buffer_valid(left)
			|| !vitte_io_buffer_valid(right)
			|| left_length > left.capacity || right_length > right.capacity) {
		errno = EINVAL;
		return false;
	}
	size_t common = left_length < right_length ? left_length : right_length;
	int comparison = common ? memcmp(left.data, right.data, common) : 0;
	if (comparison == 0)
		comparison = left_length < right_length ? -1
			: left_length > right_length ? 1 : 0;
	*order = comparison < 0 ? -1 : comparison > 0 ? 1 : 0;
	return true;
}

static bool
vitte_io_ranges_overlap(const void *left, size_t left_length,
	const void *right, size_t right_length)
{
	if (!left_length || !right_length) return false;
	uintptr_t a = (uintptr_t)left, b = (uintptr_t)right;
	return a <= b ? b - a < left_length : a - b < right_length;
}

int32_t
vitte_io_buffer_insert(struct vitte_slice buffer, size_t *length,
	size_t position, struct vitte_slice source)
{
	if (!length || !vitte_io_buffer_valid(buffer)
			|| *length > buffer.capacity || position > *length
			|| !vitte_io_valid_slice(source)) { errno = EINVAL; return -1; }
	if (source.length > buffer.capacity - *length) { errno = ENOBUFS; return -1; }
	if (vitte_io_ranges_overlap(buffer.data, buffer.capacity,
			source.data, source.length)) { errno = EINVAL; return -1; }
	if (source.length == 0) return 0;
	unsigned char *data = buffer.data;
	memmove(data + position + source.length, data + position,
		*length - position);
	memcpy(data + position, source.data, source.length);
	*length += source.length;
	return 0;
}

int32_t
vitte_io_buffer_remove(struct vitte_slice buffer, size_t *length,
	size_t position, size_t count)
{
	if (!length || !vitte_io_buffer_valid(buffer)
			|| *length > buffer.capacity || position > *length
			|| count > *length - position) { errno = EINVAL; return -1; }
	if (count == 0) return 0;
	unsigned char *data = buffer.data;
	size_t new_length = *length - count;
	memmove(data + position, data + position + count,
		new_length - position);
	memset(data + new_length, 0, count);
	*length = new_length;
	return 0;
}

int64_t
vitte_io_buffer_extract(struct vitte_slice buffer, size_t length,
	size_t position, size_t count, struct vitte_slice destination)
{
	if (!vitte_io_buffer_valid(buffer) || length > buffer.capacity
			|| position > length || count > length - position
			|| !vitte_io_valid_slice(destination)
			|| count > destination.length) { errno = EINVAL; return -1; }
	if (count > (size_t)INT64_MAX) { errno = EOVERFLOW; return -1; }
	if (count) memmove(destination.data,
		(unsigned char *)buffer.data + position, count);
	return (int64_t)count;
}
