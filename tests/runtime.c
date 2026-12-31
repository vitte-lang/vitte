// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#if !defined(_WIN32)
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <stdatomic.h>
#endif
#include "../rt/vitte.h"

#define expect(condition) do { \
	if (!(condition)) { \
		fprintf(stderr, "runtime test failed at line %d: %s\n", \
			__LINE__, #condition); \
		return EXIT_FAILURE; \
	} \
} while (0)

static struct vitte_string
make_string(const char *data, size_t length)
{
	return (struct vitte_string){
		.data = data,
		.length = length,
		.capacity = length,
	};
}

static bool
assert_failure_is_fatal(void)
{
#if defined(_WIN32)
	return true;
#else
	pid_t child = fork();
	if (child < 0) {
		return false;
	}
	if (child == 0) {
		struct rlimit limit = { .rlim_cur = 0, .rlim_max = 0 };
		(void)setrlimit(RLIMIT_CORE, &limit);
		(void)freopen("/dev/null", "w", stderr);
		vitte_assert(false);
		_exit(EXIT_SUCCESS);
	}
	int status = 0;
	return waitpid(child, &status, 0) == child
		&& WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
#endif
}

#if !defined(_WIN32)
struct stderr_writer_context {
	atomic_bool started;
	atomic_bool finished;
	int64_t result;
};

static void *
write_stderr_from_thread(void *argument)
{
	struct stderr_writer_context *context = argument;
	atomic_store_explicit(&context->started, true, memory_order_release);
	context->result = vitte_io_write(2, "raw\n", 4);
	atomic_store_explicit(&context->finished, true, memory_order_release);
	return NULL;
}

static bool
test_stderr_write_serialization(void)
{
	int descriptors[2];
	if (pipe(descriptors) != 0) return false;
	int saved_stderr = dup(STDERR_FILENO);
	if (saved_stderr < 0 || dup2(descriptors[1], STDERR_FILENO) < 0) {
		if (saved_stderr >= 0) (void)close(saved_stderr);
		(void)close(descriptors[0]);
		(void)close(descriptors[1]);
		return false;
	}
	(void)close(descriptors[1]);
	struct stderr_writer_context context = {
		.started = ATOMIC_VAR_INIT(false),
		.finished = ATOMIC_VAR_INIT(false),
		.result = -1,
	};
	pthread_t thread;
	vitte_runtime_stderr_lock();
	if (pthread_create(&thread, NULL, write_stderr_from_thread, &context) != 0) {
		vitte_runtime_stderr_unlock();
		(void)dup2(saved_stderr, STDERR_FILENO);
		(void)close(saved_stderr);
		(void)close(descriptors[0]);
		return false;
	}
	while (!atomic_load_explicit(&context.started, memory_order_acquire)) {
		(void)sched_yield();
	}
	struct timespec delay = {.tv_sec = 0, .tv_nsec = 10000000};
	(void)nanosleep(&delay, NULL);
	bool stayed_blocked = !atomic_load_explicit(&context.finished,
		memory_order_acquire);
	(void)fputs("event\n", stderr);
	bool flushed = fflush(stderr) == 0;
	vitte_runtime_stderr_unlock();
	bool joined = pthread_join(thread, NULL) == 0;
	bool restored = dup2(saved_stderr, STDERR_FILENO) >= 0;
	(void)close(saved_stderr);
	char output[16] = {0};
	size_t length = 0;
	while (length < sizeof(output)) {
		ssize_t count = read(descriptors[0], output + length,
			sizeof(output) - length);
		if (count < 0 && errno == EINTR) continue;
		if (count <= 0) break;
		length += (size_t)count;
	}
	(void)close(descriptors[0]);
	static const char expected[] = "event\nraw\n";
	return stayed_blocked && flushed && joined && restored
		&& context.result == 4 && length == sizeof(expected) - 1
		&& memcmp(output, expected, sizeof(expected) - 1) == 0;
}

static bool
test_terminal_sequences(void)
{
	int master = posix_openpt(O_RDWR | O_NOCTTY);
	if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
		if (master >= 0) (void)close(master);
		return false;
	}
	char *path = ptsname(master);
	if (!path) { (void)close(master); return false; }
	int terminal = open(path, O_RDWR | O_NOCTTY);
	if (terminal < 0) { (void)close(master); return false; }
	(void)setenv("TERM", "xterm-256color", 1);
	struct winsize dimensions = { .ws_row = 24, .ws_col = 80 };
	uint64_t rows = 0;
	uint64_t columns = 0;
	static const char expected[] =
		"\033[2K\033[3A\033[1B\033[2D\033[1C"
		"\033[s\033[u\033[?25l\033[?25h"
		"\033[38;5;196m\033[104m\033[38;2;1;2;3m"
		"\033[4m\033[39;49m\033[0m";
	char actual[256];
	bool valid = ioctl(terminal, TIOCSWINSZ, &dimensions) == 0
		&& vitte_io_terminal_size(terminal, &rows, &columns)
		&& rows == 24 && columns == 80
		&& vitte_io_ansi_supported(terminal)
		&& vitte_io_terminal_clear_line(terminal)
		&& vitte_io_terminal_cursor_up(terminal, 3)
		&& vitte_io_terminal_cursor_down(terminal, 0)
		&& vitte_io_terminal_cursor_left(terminal, 2)
		&& vitte_io_terminal_cursor_right(terminal, 1)
		&& vitte_io_terminal_cursor_save(terminal)
		&& vitte_io_terminal_cursor_restore(terminal)
		&& vitte_io_terminal_cursor_hide(terminal)
		&& vitte_io_terminal_cursor_show(terminal)
		&& vitte_io_terminal_foreground(terminal, 196)
		&& vitte_io_terminal_background(terminal, 12)
		&& vitte_io_terminal_rgb(terminal, 1, 2, 3, false)
		&& vitte_io_terminal_style(terminal, 4)
		&& vitte_io_terminal_reset_color(terminal)
		&& vitte_io_terminal_reset(terminal);
	int flags = fcntl(master, F_GETFL);
	valid = valid && flags >= 0
		&& fcntl(master, F_SETFL, flags | O_NONBLOCK) == 0;
	size_t received = 0;
	while (valid && received < sizeof(actual)) {
		ssize_t count = read(master, actual + received, sizeof(actual) - received);
		if (count < 0 && errno == EINTR) continue;
		if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		if (count <= 0) { valid = false; break; }
		received += (size_t)count;
	}
	valid = valid && received == sizeof(expected) - 1
		&& memcmp(actual, expected, sizeof(expected) - 1) == 0;
	if (!valid) {
		fprintf(stderr, "terminal pty mismatch: received=%zu expected=%zu errno=%d\n",
			received, sizeof(expected) - 1, errno);
		for (size_t i = 0; i < received; ++i) {
			fprintf(stderr, "%02x%s", (unsigned char)actual[i],
				i + 1 == received ? "\n" : " ");
		}
	}
	(void)close(terminal);
	(void)close(master);
	return valid;
}
#endif

int
main(void)
{
	static const char text[] = {'v', 'i', 't', 't', 'e'};
	struct vitte_string value = make_string(text, sizeof(text));
	struct vitte_string prefix = make_string("vit", 3);
	struct vitte_string suffix = make_string("tte", 3);
	struct vitte_string absent = make_string("xyz", 3);
	struct vitte_string empty = make_string(NULL, 0);
	const char env_name[] = "VITTE_RUNTIME_TEST_ENV";
	const char missing_env[] = "VITTE_RUNTIME_TEST_MISSING";
	static const char embedded_nul_path[] = {
		'R', 'E', 'A', 'D', 'M', 'E', '.', 'm', 'd', '\0', '/', 'x',
	};
	struct vitte_string env = make_string(env_name, sizeof(env_name) - 1);
	struct vitte_string no_env = make_string(missing_env, sizeof(missing_env) - 1);
	char path_buffer[64];
	int path_length = snprintf(path_buffer, sizeof(path_buffer),
		".vitte-runtime-test-%" PRIu64 ".tmp", vitte_os_process_id());
	expect(path_length > 0 && (size_t)path_length < sizeof(path_buffer));
	struct vitte_string path = make_string(path_buffer, (size_t)path_length);

	expect(vitte_string_length(value) == 5);
	expect(!vitte_strcmp(NULL, &value));
	struct vitte_string malformed_string = {
		.data = NULL, .length = 1, .capacity = 1,
	};
	expect(!vitte_strcmp(&malformed_string, &value));
	errno = 0;
	vitte_write(NULL, 1, 1);
	expect(errno == EINVAL);
	vitte_assert(true);
	expect(assert_failure_is_fatal());
	expect(vitte_string_starts_with(value, prefix));
	expect(vitte_string_starts_with(value, empty));
	expect(!vitte_string_starts_with(prefix, value));
	expect(vitte_string_contains(value, suffix));
	expect(vitte_string_contains(value, empty));
	expect(!vitte_string_contains(value, absent));
	expect(vitte_fs_exists(make_string("README.md", 9)));
	errno = 0;
	expect(!vitte_fs_exists(make_string(embedded_nul_path,
		sizeof(embedded_nul_path))));
	expect(errno == EINVAL);
	expect(!vitte_fs_exists(make_string(".vitte-file-that-does-not-exist", 31)));
	expect(vitte_fs_file_size(make_string("README.md", 9)) > 0);
	expect(vitte_fs_file_size(make_string(".vitte-file-that-does-not-exist", 31)) == -1);
	expect(!vitte_fs_exists(path));
	expect(vitte_fs_write_text(path, value));
	expect(vitte_fs_file_size(path) == 5);
	expect(vitte_fs_remove(path));
	expect(!vitte_fs_exists(path));
	expect(vitte_os_process_id() > 0);
	expect(vitte_os_environment_exists(env));
	expect(!vitte_os_environment_exists(no_env));
	expect(vitte_time_unix_seconds() >= 0);
	expect(vitte_time_unix_milliseconds() >= 0);
	int64_t monotonic_before = vitte_time_monotonic_ns();
	expect(monotonic_before >= 0);
	expect(vitte_time_sleep_us(1000));
	int64_t monotonic_after = vitte_time_monotonic_ns();
	expect(monotonic_after >= monotonic_before + 1000000);
	expect(vitte_time_monotonic_ms() >= monotonic_before / 1000000);
	expect(vitte_time_sleep_ms(0));
#if !defined(_WIN32)
	expect(test_stderr_write_serialization());
	expect(test_terminal_sequences());
#endif
	expect(vitte_io_output_string(1, NULL, 1, 0) == -1);
	expect(vitte_io_output_string(3, "x", 1, 0) == -1);
	errno = 0;
	expect(vitte_io_output_string(1, "x", (uint64_t)INT64_MAX + 1, 0) == -1);
	expect(errno == EOVERFLOW);
	uint64_t aliased_dimension = 0;
	errno = 0;
	expect(!vitte_io_terminal_size(0, &aliased_dimension, &aliased_dimension));
	expect(errno == EINVAL);
	errno = 0;
	expect(vitte_io_write_all(1, "x", (uint64_t)INT64_MAX + 1) == -1);
	expect(errno == EOVERFLOW);
	errno = 0;
	expect(vitte_io_open_read((struct vitte_string){
		.data = NULL, .length = 1, .capacity = 1,
	}) == -1);
	expect(errno == EINVAL);
	errno = 0;
	expect(vitte_io_output_rune(1, 0xd800, 0) == -1);
	expect(errno == EILSEQ);
	expect(vitte_io_output_rune(1, 'x', 2) == -1);
	errno = 0;
	expect(!vitte_io_key_available(-1));
	expect(errno == EINVAL);

	int descriptors[2];
	int32_t aliased_descriptor = 42;
	errno = 0;
	expect(!vitte_io_pipe(&aliased_descriptor, &aliased_descriptor));
	expect(errno == EINVAL && aliased_descriptor == 42);
	uint64_t buffered_length = 0;
	errno = 0;
	expect(vitte_io_buffered_write(1, NULL, 0, &buffered_length, "x",
		(uint64_t)INT64_MAX + 1) == -1);
	expect(errno == EOVERFLOW && buffered_length == 0);
	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	struct vitte_string line = make_string("first line\r\n", 12);
	expect(vitte_io_write_string(descriptors[1], line) == 12);
	expect(vitte_io_close(descriptors[1]));
	char line_buffer[16] = {0};
	uint64_t line_length = 0;
	expect(vitte_io_read_line(descriptors[0], line_buffer,
		sizeof(line_buffer), &line_length) == 0);
	expect(line_length == 10 && memcmp(line_buffer, "first line", 10) == 0);
	expect(vitte_io_read_byte(descriptors[0]) == -1);
	expect(vitte_io_close(descriptors[0]));

	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_all(descriptors[1], "key:value", 9) == 9);
	expect(vitte_io_close(descriptors[1]));
	char until_buffer[8] = {0};
	uint64_t until_length = 0;
	expect(vitte_io_read_until(descriptors[0], until_buffer,
		sizeof(until_buffer), ':', &until_length) == 0);
	expect(until_length == 3 && memcmp(until_buffer, "key", 3) == 0);
	char remaining[8] = {0};
	uint64_t remaining_length = 0;
	expect(vitte_io_read_all(descriptors[0], remaining,
		sizeof(remaining), &remaining_length) == 0);
	expect(remaining_length == 5 && memcmp(remaining, "value", 5) == 0);
	expect(vitte_io_close(descriptors[0]));

	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_all(descriptors[1], "abcdef", 6) == 6);
	expect(vitte_io_close(descriptors[1]));
	char limited[3] = {0};
	uint64_t limited_length = 0;
	expect(vitte_io_read_until(descriptors[0], limited, sizeof(limited),
		'\n', &limited_length) == 2);
	expect(limited_length == sizeof(limited));
	expect(vitte_io_read_byte(descriptors[0]) == 'd');
	expect(vitte_io_close(descriptors[0]));

	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_u32(descriptors[1], UINT32_C(0x12345678), true) == 0);
	expect(vitte_io_close(descriptors[1]));
	uint32_t binary = 0;
	expect(vitte_io_read_u32(descriptors[0], &binary, true) == 0);
	expect(binary == UINT32_C(0x12345678));
	expect(vitte_io_close(descriptors[0]));

	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_i32(descriptors[1], INT32_MIN, false) == 0);
	expect(vitte_io_write_f64(descriptors[1], 1.5, true) == 0);
	expect(vitte_io_write_bool(descriptors[1], true) == 0);
	expect(vitte_io_close(descriptors[1]));
	int32_t signed_binary = 0;
	double float_binary = 0;
	bool bool_binary = false;
	expect(vitte_io_read_i32(descriptors[0], &signed_binary, false) == 0);
	expect(signed_binary == INT32_MIN);
	expect(vitte_io_read_f64(descriptors[0], &float_binary, true) == 0);
	expect(float_binary == 1.5);
	expect(vitte_io_read_bool(descriptors[0], &bool_binary) == 0 && bool_binary);
	expect(vitte_io_close(descriptors[0]));

	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_all(descriptors[1], "xy", 2) == 2);
	expect(vitte_io_close(descriptors[1]));
	char exact[4] = {0};
	expect(vitte_io_read_exact(descriptors[0], exact, sizeof(exact)) == 2);
	expect(memcmp(exact, "xy", 2) == 0);
	expect(vitte_io_close(descriptors[0]));

	int32_t parsed = 17;
	expect(vitte_io_parse_i32(make_string(" -2147483648 ", 13), &parsed));
	expect(parsed == INT32_MIN);
	expect(!vitte_io_parse_i32(make_string("12tail", 6), &parsed));
	expect(parsed == INT32_MIN);
	uint64_t parsed_unsigned = 0;
	expect(vitte_io_parse_u64(make_string("18446744073709551615", 20),
		&parsed_unsigned));
	expect(parsed_unsigned == UINT64_MAX);
	expect(!vitte_io_parse_u64(make_string("-1", 2), &parsed_unsigned));
	double parsed_float = 0;
	expect(vitte_io_parse_f64(make_string("nan", 3), &parsed_float));
	expect(isnan(parsed_float));
	bool parsed_bool = false;
	expect(vitte_io_parse_bool(make_string("TrUe", 4), &parsed_bool));
	expect(parsed_bool);
	expect(!vitte_io_parse_bool(make_string("yes", 3), &parsed_bool));
	bool unchanged_bool = true;
	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_write_byte(descriptors[1], 2) == 1);
	expect(vitte_io_close(descriptors[1]));
	expect(vitte_io_read_bool(descriptors[0], &unchanged_bool) == -2);
	expect(unchanged_bool);
	expect(vitte_io_close(descriptors[0]));

	char formatted[64] = {0};
	expect(vitte_io_format_i64(INT64_MIN, formatted, sizeof(formatted)) == 20);
	expect(memcmp(formatted, "-9223372036854775808", 20) == 0);
	expect(vitte_io_format_u64_base(UINT64_MAX, 16, formatted,
		sizeof(formatted)) == 16);
	expect(memcmp(formatted, "ffffffffffffffff", 16) == 0);
	expect(vitte_io_format_f64(1.25, 2, formatted, sizeof(formatted)) == 4);
	expect(memcmp(formatted, "1.25", 4) == 0);

	unsigned char overlap[] = {1, 2, 3, 4};
	struct vitte_slice overlap_slice = {
		.data = overlap, .length = sizeof(overlap), .capacity = sizeof(overlap),
	};
	expect(vitte_io_copy_slice((struct vitte_slice){
		.data = overlap + 1, .length = 3, .capacity = 3,
	}, overlap_slice, 3, true));
	expect(overlap[1] == 1 && overlap[2] == 2 && overlap[3] == 3);
	static const unsigned char valid_utf8[] = {0xf0, 0x9f, 0x98, 0x80};
	static const unsigned char invalid_utf8[] = {0xc0, 0x80};
	expect(vitte_io_validate_utf8_slice((struct vitte_slice){
		.data = (void *)valid_utf8, .length = sizeof(valid_utf8),
		.capacity = sizeof(valid_utf8),
	}));
	expect(!vitte_io_validate_utf8_slice((struct vitte_slice){
		.data = (void *)invalid_utf8, .length = sizeof(invalid_utf8),
		.capacity = sizeof(invalid_utf8),
	}));

	int file = vitte_io_open_write(path);
	expect(file >= 0);
	expect(vitte_io_write_all(file, "seek-data", 9) == 9);
	expect(vitte_io_tell(file) == 9);
	expect(vitte_io_seek(file, 0, SEEK_SET) == 0);
	expect(vitte_io_close(file));
	file = vitte_io_open_read(path);
	expect(file >= 0);
	char seek_buffer[10] = {0};
	expect(vitte_io_read(file, seek_buffer, 9) == 9);
	expect(memcmp(seek_buffer, "seek-data", 9) == 0);
	expect(vitte_io_seek(file, 0, SEEK_SET) == 0);
	expect(vitte_io_read(file, seek_buffer, 4) == 4);
	expect(memcmp(seek_buffer, "seek", 4) == 0);
	expect(vitte_io_close(file));
	expect(vitte_fs_remove(path));

#if !defined(_WIN32)
	expect(vitte_io_pipe(&descriptors[0], &descriptors[1]));
	expect(vitte_io_close(descriptors[0]));
	errno = 0;
	expect(vitte_io_write(descriptors[1], "x", 1) == -1);
	expect(errno == EPIPE);
	expect(vitte_io_close(descriptors[1]));
#endif

	puts("Vitte runtime tests passed");
	return EXIT_SUCCESS;
}
