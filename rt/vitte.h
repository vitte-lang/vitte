/*
 * SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
 * VITTEFOUNDATION PUBLIC LICENSE
 * Version 1.0 — 2026
 * Copyright (C) 2026 VitteFoundation
 * https://vitte-lang.org/
 *
 * Vitte's hosted C runtime interface.
 * Copyright (c) 2026 Vitte contributors.
 */
#ifndef VITTE_RUNTIME_H
#define VITTE_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Increment when a change breaks the public C ABI described in
 * docs/runtime.md. Additive entry points do not change this value. */
#define VITTE_RUNTIME_ABI_VERSION 1u

struct vitte_string {
	const char *data;
	size_t length;
	size_t capacity;
};

struct vitte_slice {
	void *data;
	size_t length;
	size_t capacity;
};

enum vitte_memory_status {
	VITTE_MEMORY_OK = 0,
	VITTE_MEMORY_ERROR = 1,
	VITTE_MEMORY_INVALID_SIZE = 2,
	VITTE_MEMORY_INVALID_ALIGNMENT = 3,
	VITTE_MEMORY_OUT_OF_BOUNDS = 4,
	VITTE_MEMORY_OVERFLOW = 5,
	VITTE_MEMORY_OUT_OF_MEMORY = 6,
	VITTE_MEMORY_NULL_POINTER = 7,
	VITTE_MEMORY_INVALID_ARGUMENT = 8,
	VITTE_MEMORY_INSUFFICIENT_CAPACITY = 9,
	VITTE_MEMORY_OVERLAP = 10,
	VITTE_MEMORY_UNSUPPORTED = 11,
	VITTE_MEMORY_NOT_FOUND = 12,
};

void vitte_write(const char *data, size_t length, int newline);
/* Serialize descriptor-2 writes with structured runtime diagnostics. */
void vitte_runtime_stderr_lock(void);
void vitte_runtime_stderr_unlock(void);
void vitte_assert(bool condition);
void vitte_core_abort(void);
bool vitte_strcmp(const struct vitte_string *left,
	const struct vitte_string *right);
void vitte_abort(const struct vitte_string *source, size_t line,
	size_t column, const struct vitte_string *message);
void vitte_abort_fixed(const struct vitte_string *source, size_t line,
	size_t column, uint64_t reason);
bool vitte_ensure(struct vitte_slice *slice, size_t member_size);
void vitte_unensure(struct vitte_slice *slice, size_t member_size);
void *vitte_malloc(size_t size);
void vitte_free(void *pointer);
void *vitte_memcpy(void *destination, const void *source, size_t size);
void *vitte_memmove(void *destination, const void *source, size_t size);
void *vitte_memset(void *destination, int value, size_t size);

/* Checked memory and allocation primitives. Size units are bytes unless a
 * count and element size are passed separately. When output is non-null, an
 * allocation output is set to NULL before request validation. Other outputs
 * are unchanged on failure. */
int32_t vitte_mem_alloc(size_t byte_count, void **output);
int32_t vitte_mem_alloc_zeroed(size_t count, size_t element_bytes,
	void **output);
int32_t vitte_mem_alloc_aligned(size_t byte_count, size_t alignment,
	void **output);
int32_t vitte_mem_realloc(void **owner, size_t new_byte_count);
int32_t vitte_mem_free(void **owner);
int32_t vitte_mem_free_aligned(void **owner);
int32_t vitte_mem_copy(void *destination, const void *source,
	size_t byte_count);
int32_t vitte_mem_move(void *destination, const void *source,
	size_t byte_count);
int32_t vitte_mem_set(void *destination, uint8_t value, size_t byte_count);
int32_t vitte_mem_zero(void *destination, size_t byte_count);
int32_t vitte_mem_compare(const void *left, const void *right,
	size_t byte_count, int32_t *order);
int32_t vitte_mem_search(const void *data, size_t byte_count,
	uint8_t value, uint64_t *index);
int32_t vitte_mem_swap(void *left, void *right, size_t byte_count);
bool vitte_mem_pointer_is_aligned(const void *pointer, size_t alignment);
int32_t vitte_mem_alignment_padding(const void *base, uint64_t offset,
	uint64_t alignment, uint64_t *padding);

/* Sequentially consistent atomic operations on naturally aligned scalars. */
int32_t vitte_atomic_i32_load(const int32_t *value, int32_t *output);
int32_t vitte_atomic_i32_store(int32_t *value, int32_t desired);
int32_t vitte_atomic_i32_exchange(int32_t *value, int32_t desired,
	int32_t *previous);
int32_t vitte_atomic_i32_compare_exchange(int32_t *value,
	int32_t *expected, int32_t desired);
int32_t vitte_atomic_i32_fetch_add(int32_t *value, int32_t amount,
	int32_t *previous);
int32_t vitte_atomic_i32_fetch_sub(int32_t *value, int32_t amount,
	int32_t *previous);
int32_t vitte_atomic_i64_load(const int64_t *value, int64_t *output);
int32_t vitte_atomic_i64_store(int64_t *value, int64_t desired);
int32_t vitte_atomic_i64_exchange(int64_t *value, int64_t desired,
	int64_t *previous);
int32_t vitte_atomic_i64_compare_exchange(int64_t *value,
	int64_t *expected, int64_t desired);
int32_t vitte_atomic_i64_fetch_add(int64_t *value, int64_t amount,
	int64_t *previous);
int32_t vitte_atomic_i64_fetch_sub(int64_t *value, int64_t amount,
	int64_t *previous);

#ifdef VITTE_MEMORY_TESTING
void vitte_mem_test_fail_next_allocation(void);
#endif

/* Native operations exposed by the Vitte standard library. */
uint64_t vitte_string_length(struct vitte_string value);
bool vitte_string_starts_with(struct vitte_string value,
	struct vitte_string prefix);
bool vitte_string_contains(struct vitte_string value,
	struct vitte_string needle);
bool vitte_fs_exists(struct vitte_string path);
int64_t vitte_fs_file_size(struct vitte_string path);
bool vitte_fs_write_text(struct vitte_string path,
	struct vitte_string contents);
bool vitte_fs_remove(struct vitte_string path);
uint64_t vitte_os_process_id(void);
bool vitte_os_environment_exists(struct vitte_string name);
void vitte_os_exit(int32_t status);
int64_t vitte_time_unix_seconds(void);
int64_t vitte_time_unix_milliseconds(void);
int64_t vitte_time_monotonic_ms(void);
int64_t vitte_time_monotonic_ns(void);
bool vitte_time_sleep_ms(uint64_t milliseconds);
bool vitte_time_sleep_us(uint64_t microseconds);

/* Descriptor-based I/O. Reads return a byte count, zero at EOF, or -1 on
 * system error. Exact/line helpers use the status codes documented by
 * package/io/error.vitl. */
int64_t vitte_io_read(int32_t descriptor, void *buffer, uint64_t length);
int64_t vitte_io_write(int32_t descriptor, const void *buffer,
	uint64_t length);
int64_t vitte_io_write_all(int32_t descriptor, const void *buffer,
	uint64_t length);
int64_t vitte_io_output_string(int32_t descriptor, const void *data,
	uint64_t length, int32_t newline);
int64_t vitte_io_output_i64(int32_t descriptor, int64_t value,
	int32_t newline);
int64_t vitte_io_output_u64(int32_t descriptor, uint64_t value,
	int32_t newline);
int64_t vitte_io_output_f64(int32_t descriptor, double value,
	int32_t newline);
int64_t vitte_io_output_bool(int32_t descriptor, int32_t value,
	int32_t newline);
int64_t vitte_io_output_rune(int32_t descriptor, uint32_t value,
	int32_t newline);
int64_t vitte_io_write_string(int32_t descriptor,
	struct vitte_string value);
int64_t vitte_io_write_byte(int32_t descriptor, uint8_t value);
int64_t vitte_io_write_char(int32_t descriptor, uint32_t value);
int32_t vitte_io_read_byte(int32_t descriptor);
int32_t vitte_io_read_char(int32_t descriptor);
int32_t vitte_io_read_exact(int32_t descriptor, void *buffer,
	uint64_t length);
int32_t vitte_io_read_line(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *read_count);
int32_t vitte_io_read_until(int32_t descriptor, void *buffer,
	uint64_t capacity, uint8_t delimiter, uint64_t *read_count);
int32_t vitte_io_read_token(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *read_count);
int32_t vitte_io_read_token_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count);
int32_t vitte_io_read_all(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *read_count);
bool vitte_io_flush(int32_t descriptor);
bool vitte_io_close(int32_t descriptor);
int32_t vitte_io_duplicate(int32_t descriptor);
bool vitte_io_pipe(int32_t *read_descriptor, int32_t *write_descriptor);
int32_t vitte_io_open_read(struct vitte_string path);
int32_t vitte_io_open_write(struct vitte_string path);
int32_t vitte_io_open_append(struct vitte_string path);
int64_t vitte_io_seek(int32_t descriptor, int64_t offset, int32_t origin);
int64_t vitte_io_tell(int32_t descriptor);
bool vitte_io_is_terminal(int32_t descriptor);
bool vitte_io_key_available(int32_t descriptor);
bool vitte_io_terminal_size(int32_t descriptor, uint64_t *rows,
	uint64_t *columns);
/* Compatibility entry points used by package/io/console.vitl. The console
 * line result points at runtime-owned scratch storage valid until the next
 * console line read. Raw mode, echo control, and blocking changes may report
 * unsupported on the current hosted runtime. */
struct vitte_string vitte_console_read_line(void);
int32_t vitte_console_read_byte(void);
int32_t vitte_console_read_key(void);
bool vitte_console_key_available(void);
void vitte_console_flush(void);
void vitte_console_flush_error(void);
void vitte_console_error(struct vitte_string text);
int32_t vitte_console_width(void);
int32_t vitte_console_height(void);
bool vitte_console_is_terminal(void);
bool vitte_console_is_error_terminal(void);
bool vitte_console_set_raw_mode(bool enabled);
bool vitte_console_set_echo(bool enabled);
bool vitte_console_set_blocking(bool enabled);
bool vitte_io_ansi_supported(int32_t descriptor);
bool vitte_io_terminal_clear(int32_t descriptor);
bool vitte_io_terminal_clear_line(int32_t descriptor);
bool vitte_io_terminal_cursor(int32_t descriptor, uint32_t row,
	uint32_t column);
bool vitte_io_terminal_cursor_up(int32_t descriptor, uint32_t count);
bool vitte_io_terminal_cursor_down(int32_t descriptor, uint32_t count);
bool vitte_io_terminal_cursor_left(int32_t descriptor, uint32_t count);
bool vitte_io_terminal_cursor_right(int32_t descriptor, uint32_t count);
bool vitte_io_terminal_cursor_save(int32_t descriptor);
bool vitte_io_terminal_cursor_restore(int32_t descriptor);
bool vitte_io_terminal_cursor_hide(int32_t descriptor);
bool vitte_io_terminal_cursor_show(int32_t descriptor);
bool vitte_io_terminal_color(int32_t descriptor, int32_t foreground,
	int32_t background, bool bold);
bool vitte_io_terminal_foreground(int32_t descriptor, int32_t color);
bool vitte_io_terminal_background(int32_t descriptor, int32_t color);
bool vitte_io_terminal_rgb(int32_t descriptor, uint8_t red, uint8_t green,
	uint8_t blue, bool background);
bool vitte_io_terminal_style(int32_t descriptor, int32_t style);
bool vitte_io_terminal_reset_color(int32_t descriptor);
bool vitte_io_terminal_reset(int32_t descriptor);
int32_t vitte_io_buffered_read_byte(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *position, uint64_t *available);
int64_t vitte_io_buffered_write(int32_t descriptor, void *buffer,
	uint64_t capacity, uint64_t *length, const void *data,
	uint64_t data_length);
int32_t vitte_io_buffered_flush(int32_t descriptor, void *buffer,
	uint64_t *length);
int32_t vitte_io_last_error(void);
bool vitte_io_parse_i32(struct vitte_string input, int32_t *output);
bool vitte_io_parse_i64(struct vitte_string input, int64_t *output);
bool vitte_io_parse_i8(struct vitte_string input, int8_t *output);
bool vitte_io_parse_i16(struct vitte_string input, int16_t *output);
bool vitte_io_parse_u8(struct vitte_string input, uint8_t *output);
bool vitte_io_parse_u16(struct vitte_string input, uint16_t *output);
bool vitte_io_parse_u32(struct vitte_string input, uint32_t *output);
bool vitte_io_parse_u64(struct vitte_string input, uint64_t *output);
bool vitte_io_parse_f32(struct vitte_string input, float *output);
bool vitte_io_parse_f64(struct vitte_string input, double *output);
bool vitte_io_parse_bool(struct vitte_string input, bool *output);
int32_t vitte_io_read_parse_line_i8(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, int8_t *output);
int32_t vitte_io_read_parse_line_i16(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, int16_t *output);
int32_t vitte_io_read_parse_line_i32(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, int32_t *output);
int32_t vitte_io_read_parse_line_i64(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, int64_t *output);
int32_t vitte_io_read_parse_line_u8(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, uint8_t *output);
int32_t vitte_io_read_parse_line_u16(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, uint16_t *output);
int32_t vitte_io_read_parse_line_u32(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, uint32_t *output);
int32_t vitte_io_read_parse_line_u64(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, uint64_t *output);
int32_t vitte_io_read_parse_line_f32(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, float *output);
int32_t vitte_io_read_parse_line_f64(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, double *output);
int32_t vitte_io_read_parse_line_bool(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count, bool *output);
int64_t vitte_io_format_i32(int32_t value, void *buffer,
	uint64_t capacity);
int64_t vitte_io_format_i64(int64_t value, void *buffer,
	uint64_t capacity);
int64_t vitte_io_format_u64(uint64_t value, void *buffer,
	uint64_t capacity);
int64_t vitte_io_format_hex_u64(uint64_t value, void *buffer,
	uint64_t capacity);
int64_t vitte_io_format_f64(double value, int32_t precision,
	void *buffer, uint64_t capacity);
bool vitte_io_is_little_endian(void);
int32_t vitte_io_read_u16(int32_t descriptor, uint16_t *value,
	bool little_endian);
int32_t vitte_io_read_i8(int32_t descriptor, int8_t *value);
int32_t vitte_io_read_u8(int32_t descriptor, uint8_t *value);
int32_t vitte_io_read_i16(int32_t descriptor, int16_t *value,
	bool little_endian);
int32_t vitte_io_read_i32(int32_t descriptor, int32_t *value,
	bool little_endian);
int32_t vitte_io_read_i64(int32_t descriptor, int64_t *value,
	bool little_endian);
int32_t vitte_io_read_u32(int32_t descriptor, uint32_t *value,
	bool little_endian);
int32_t vitte_io_read_u64(int32_t descriptor, uint64_t *value,
	bool little_endian);
int32_t vitte_io_read_f32(int32_t descriptor, float *value,
	bool little_endian);
int32_t vitte_io_read_f64(int32_t descriptor, double *value,
	bool little_endian);
int32_t vitte_io_read_bool(int32_t descriptor, bool *value);
int32_t vitte_io_write_u16(int32_t descriptor, uint16_t value,
	bool little_endian);
int32_t vitte_io_write_i8(int32_t descriptor, int8_t value);
int32_t vitte_io_write_u8(int32_t descriptor, uint8_t value);
int32_t vitte_io_write_i16(int32_t descriptor, int16_t value,
	bool little_endian);
int32_t vitte_io_write_i32(int32_t descriptor, int32_t value,
	bool little_endian);
int32_t vitte_io_write_i64(int32_t descriptor, int64_t value,
	bool little_endian);
int32_t vitte_io_write_u32(int32_t descriptor, uint32_t value,
	bool little_endian);
int32_t vitte_io_write_u64(int32_t descriptor, uint64_t value,
	bool little_endian);
int32_t vitte_io_write_f32(int32_t descriptor, float value,
	bool little_endian);
int32_t vitte_io_write_f64(int32_t descriptor, double value,
	bool little_endian);
int32_t vitte_io_write_bool(int32_t descriptor, bool value);
/* Slice forms use the compiler's {data,length,capacity} ABI. */
int64_t vitte_io_read_slice(int32_t descriptor, struct vitte_slice buffer);
int64_t vitte_io_write_slice(int32_t descriptor, struct vitte_slice buffer);
int64_t vitte_io_write_all_slice(int32_t descriptor,
	struct vitte_slice buffer);
int32_t vitte_io_read_exact_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count);
int32_t vitte_io_read_line_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count);
int32_t vitte_io_read_until_slice(int32_t descriptor,
	struct vitte_slice buffer, uint8_t delimiter, uint64_t *read_count);
int32_t vitte_io_read_all_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *read_count);
int32_t vitte_io_buffered_read_byte_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available);
int32_t vitte_io_buffered_peek_byte_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available);
int64_t vitte_io_buffered_read_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available,
	struct vitte_slice destination);
int32_t vitte_io_buffered_read_line_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *position, uint64_t *available,
	struct vitte_slice destination, uint64_t *read_count);
int64_t vitte_io_buffered_write_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *length,
	struct vitte_slice data);
int32_t vitte_io_buffered_flush_slice(int32_t descriptor,
	struct vitte_slice buffer, uint64_t *length);
bool vitte_io_copy_slice(struct vitte_slice destination,
	struct vitte_slice source, uint64_t count, bool allow_overlap);
bool vitte_io_validate_utf8_slice(struct vitte_slice text);
bool vitte_io_is_ascii_slice(struct vitte_slice text);
int32_t vitte_io_buffer_append_slice(struct vitte_slice destination,
	size_t current_length, struct vitte_slice source);
size_t vitte_io_slice_capacity(struct vitte_slice buffer);
bool vitte_io_buffer_init(struct vitte_slice buffer, size_t *length);
bool vitte_io_buffer_reserve(struct vitte_slice buffer, size_t required);
bool vitte_io_buffer_resize(struct vitte_slice buffer, size_t *length,
	size_t new_length, uint8_t fill);
int64_t vitte_io_buffer_find(struct vitte_slice buffer, size_t length,
	struct vitte_slice needle);
bool vitte_io_buffer_compare(struct vitte_slice left, size_t left_length,
	struct vitte_slice right, size_t right_length, int32_t *order);
int32_t vitte_io_buffer_insert(struct vitte_slice buffer, size_t *length,
	size_t position, struct vitte_slice source);
int32_t vitte_io_buffer_remove(struct vitte_slice buffer, size_t *length,
	size_t position, size_t count);
int64_t vitte_io_buffer_extract(struct vitte_slice buffer, size_t length,
	size_t position, size_t count, struct vitte_slice destination);
int64_t vitte_io_format_u64_base(uint64_t value, uint32_t base,
	void *buffer, uint64_t capacity);
int64_t vitte_io_format_f64_scientific(double value, int32_t precision,
	void *buffer, uint64_t capacity);
int64_t vitte_io_write_formatted(int32_t descriptor, const void *buffer,
	int64_t length);

#ifdef __cplusplus
}
#endif

#endif
