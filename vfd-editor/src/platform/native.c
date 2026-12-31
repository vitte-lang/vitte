// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/* POSIX terminal and file primitives for VFD Editor. */
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#include "vitte.h"

enum {
	VFD_EVENT_NONE = 0,
	VFD_EVENT_TEXT = 1,
	VFD_EVENT_ENTER = 2,
	VFD_EVENT_BACKSPACE = 3,
	VFD_EVENT_DELETE = 4,
	VFD_EVENT_LEFT = 5,
	VFD_EVENT_RIGHT = 6,
	VFD_EVENT_UP = 7,
	VFD_EVENT_DOWN = 8,
	VFD_EVENT_HOME = 9,
	VFD_EVENT_END = 10,
	VFD_EVENT_TAB = 11,
	VFD_EVENT_SAVE = 12,
	VFD_EVENT_QUIT = 13,
	VFD_EVENT_RESIZE = 14,
};

#ifndef VFD_DOCUMENT_ONLY
static struct termios vfd_saved_terminal;
static bool vfd_terminal_active;
static volatile sig_atomic_t vfd_resize_pending;
static volatile sig_atomic_t vfd_termination_pending;
#endif
static char *vfd_loaded_path;
static bool vfd_loaded_file_exists;
static struct stat vfd_loaded_stat;

#ifndef VFD_DOCUMENT_ONLY
static void
vfd_restore_terminal(void)
{
	if (!vfd_terminal_active) return;
	(void)tcsetattr(STDIN_FILENO, TCSAFLUSH, &vfd_saved_terminal);
	static const char restore[] = "\033[0m\033[?25h\033[?1049l";
	(void)write(STDOUT_FILENO, restore, sizeof(restore) - 1);
	vfd_terminal_active = false;
}

static void
vfd_signal_handler(int signal_number)
{
	if (signal_number == SIGWINCH) {
		vfd_resize_pending = 1;
		return;
	}
	vfd_termination_pending = signal_number;
}

int32_t
vfd_terminal_enter(void)
{
	if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) return -ENOTTY;
	const char *term = getenv("TERM");
	if (!term || !*term || strcmp(term, "dumb") == 0) return -ENOTSUP;
	if (tcgetattr(STDIN_FILENO, &vfd_saved_terminal) != 0) return -errno;
	struct termios raw = vfd_saved_terminal;
	raw.c_iflag &= (tcflag_t)~(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
	raw.c_cflag |= CS8;
	raw.c_lflag &= (tcflag_t)~(ECHO | ICANON | IEXTEN);
	raw.c_oflag &= (tcflag_t)~OPOST;
	raw.c_cc[VMIN] = 1;
	raw.c_cc[VTIME] = 0;
	if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw) != 0) return -errno;
	vfd_terminal_active = true;
	(void)atexit(vfd_restore_terminal);
	struct sigaction action;
	memset(&action, 0, sizeof(action));
	action.sa_handler = vfd_signal_handler;
	sigemptyset(&action.sa_mask);
	(void)sigaction(SIGINT, &action, NULL);
	(void)sigaction(SIGTERM, &action, NULL);
	(void)sigaction(SIGHUP, &action, NULL);
	(void)sigaction(SIGWINCH, &action, NULL);
	static const char enter[] = "\033[?1049h\033[?25h\033[2J\033[H";
	if (write(STDOUT_FILENO, enter, sizeof(enter) - 1) < 0) {
		int saved_errno = errno;
		vfd_restore_terminal();
		return -saved_errno;
	}
	return 0;
}

int32_t
vfd_terminal_restore(void)
{
	if (!vfd_terminal_active) return 0;
	vfd_restore_terminal();
	return 0;
}

int32_t
vfd_terminal_dimensions(int32_t *rows, int32_t *columns)
{
	if (!rows || !columns) return -EINVAL;
	struct winsize size;
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0) return -errno;
	if (size.ws_row == 0 || size.ws_col == 0) return -ERANGE;
	*rows = (int32_t)size.ws_row;
	*columns = (int32_t)size.ws_col;
	return 0;
}

int32_t
vfd_terminal_clear(void)
{
	static const char sequence[] = "\033[2J\033[H";
	return vitte_io_write_all(STDOUT_FILENO, sequence, sizeof(sequence) - 1)
		== (int64_t)(sizeof(sequence) - 1) ? 0 : -errno;
}

int32_t
vfd_terminal_style(int32_t style)
{
	if (style < 0 || style > 107) return -EINVAL;
	char sequence[16];
	int length = snprintf(sequence, sizeof(sequence), "\033[%dm", style);
	if (length < 0 || (size_t)length >= sizeof(sequence)) return -EOVERFLOW;
	return vitte_io_write_all(STDOUT_FILENO, sequence, (uint64_t)length) == length
		? 0 : -errno;
}

int32_t
vfd_terminal_cursor(int32_t row, int32_t column)
{
	if (row < 1 || column < 1) return -EINVAL;
	char sequence[48];
	int length = snprintf(sequence, sizeof(sequence), "\033[%d;%dH", row, column);
	if (length < 0 || (size_t)length >= sizeof(sequence)) return -EOVERFLOW;
	return vitte_io_write_all(STDOUT_FILENO, sequence, (uint64_t)length) == length
		? 0 : -errno;
}

int32_t
vfd_terminal_write_number(int32_t value)
{
	char text[32];
	int length = snprintf(text, sizeof(text), "%d", value);
	if (length < 0 || (size_t)length >= sizeof(text)) return -EOVERFLOW;
	return (int32_t)vitte_io_write_all(STDOUT_FILENO, text, (uint64_t)length);
}

int32_t
vfd_terminal_write_line_number(int32_t value)
{
	char text[40];
	int length = snprintf(text, sizeof(text), "%7d │ ", value);
	if (length < 0 || (size_t)length >= sizeof(text)) return -EOVERFLOW;
	return (int32_t)vitte_io_write_all(STDOUT_FILENO, text, (uint64_t)length);
}

int64_t
vfd_terminal_write(const uint8_t *bytes, int32_t length)
{
	if (length < 0 || (!bytes && length != 0)) return -EINVAL;
	return vitte_io_write_all(STDOUT_FILENO, bytes, (uint64_t)length);
}

static int
vfd_read_byte(int timeout_ms, uint8_t *byte)
{
	if (vfd_termination_pending) return -EINTR;
	struct pollfd input = { .fd = STDIN_FILENO, .events = POLLIN };
	int ready;
	do {
		ready = poll(&input, 1, timeout_ms);
	} while (ready < 0 && errno == EINTR && !vfd_resize_pending
		&& !vfd_termination_pending);
	if (vfd_termination_pending) return -EINTR;
	if (vfd_resize_pending) {
		vfd_resize_pending = 0;
		return VFD_EVENT_RESIZE;
	}
	if (ready == 0) return 0;
	if (ready < 0) return -errno;
	if (vfd_termination_pending) return -EINTR;
	ssize_t count;
	do {
		count = read(STDIN_FILENO, byte, 1);
	} while (count < 0 && errno == EINTR);
	if (count == 0) return -EIO;
	if (count < 0) return -errno;
	return 1;
}

int32_t
vfd_terminal_read_event(uint8_t *text_byte)
{
	if (!text_byte) return -EINVAL;
	uint8_t byte = 0;
	int result = vfd_read_byte(-1, &byte);
	if (result < 0) return result;
	if (result == VFD_EVENT_RESIZE) return result;
	if (byte == 0x13) return VFD_EVENT_SAVE;
	if (byte == 0x11) return VFD_EVENT_QUIT;
	if (byte == '\r' || byte == '\n') return VFD_EVENT_ENTER;
	if (byte == '\t') return VFD_EVENT_TAB;
	if (byte == 0x08 || byte == 0x7f) return VFD_EVENT_BACKSPACE;
	if (byte == 0x1b) {
		uint8_t second = 0, third = 0, fourth = 0;
		result = vfd_read_byte(30, &second);
		if (result == VFD_EVENT_RESIZE) return result;
		if (result <= 0) return VFD_EVENT_NONE;
		if (second == 'O') {
			result = vfd_read_byte(30, &third);
			if (result <= 0) return VFD_EVENT_NONE;
			if (third == 'H') return VFD_EVENT_HOME;
			if (third == 'F') return VFD_EVENT_END;
			return VFD_EVENT_NONE;
		}
		if (second != '[') return VFD_EVENT_NONE;
		result = vfd_read_byte(30, &third);
		if (result <= 0) return VFD_EVENT_NONE;
		if (third == 'A') return VFD_EVENT_UP;
		if (third == 'B') return VFD_EVENT_DOWN;
		if (third == 'C') return VFD_EVENT_RIGHT;
		if (third == 'D') return VFD_EVENT_LEFT;
		if (third == 'H') return VFD_EVENT_HOME;
		if (third == 'F') return VFD_EVENT_END;
		if (third >= '0' && third <= '9') {
			result = vfd_read_byte(30, &fourth);
			if (result > 0 && fourth == '~') {
				if (third == '1' || third == '7') return VFD_EVENT_HOME;
				if (third == '4' || third == '8') return VFD_EVENT_END;
				if (third == '3') return VFD_EVENT_DELETE;
			}
		}
		return VFD_EVENT_NONE;
	}
	if (byte >= 0x20) {
		*text_byte = byte;
		return VFD_EVENT_TEXT;
	}
	return VFD_EVENT_NONE;
}
#endif

static char *
vfd_copy_path(const uint8_t *path, int32_t path_length)
{
	if (path_length < 0 || (!path && path_length != 0)
			|| (path_length > 0 && memchr(path, '\0', (size_t)path_length) != NULL)) {
		errno = EINVAL;
		return NULL;
	}
	char *copy = malloc((size_t)path_length + 1);
	if (!copy) return NULL;
	if (path_length) memcpy(copy, path, (size_t)path_length);
	copy[path_length] = '\0';
	return copy;
}

static bool
vfd_same_file_version(const struct stat *left, const struct stat *right)
{
#if defined(__APPLE__)
	return left->st_dev == right->st_dev && left->st_ino == right->st_ino
		&& left->st_size == right->st_size
		&& left->st_mtimespec.tv_sec == right->st_mtimespec.tv_sec
		&& left->st_mtimespec.tv_nsec == right->st_mtimespec.tv_nsec;
#else
	return left->st_dev == right->st_dev && left->st_ino == right->st_ino
		&& left->st_size == right->st_size
		&& left->st_mtim.tv_sec == right->st_mtim.tv_sec
		&& left->st_mtim.tv_nsec == right->st_mtim.tv_nsec;
#endif
}

static bool
vfd_remember_file(const char *path, const struct stat *info, bool exists)
{
	if (vfd_loaded_path && strcmp(path, vfd_loaded_path) == 0) {
		vfd_loaded_file_exists = exists;
		if (exists && info) vfd_loaded_stat = *info;
		return true;
	}
	char *copy = strdup(path);
	if (!copy) return false;
	free(vfd_loaded_path);
	vfd_loaded_path = copy;
	vfd_loaded_file_exists = exists;
	if (exists && info) vfd_loaded_stat = *info;
	return true;
}

int32_t
vfd_document_load(const uint8_t *path, int32_t path_length,
	uint8_t *destination, int32_t capacity, int32_t *output_length)
{
	if (!destination || !output_length || capacity < 0) return -EINVAL;
	char *name = vfd_copy_path(path, path_length);
	if (!name) return -errno;
	struct stat link_info;
	if (lstat(name, &link_info) == 0 && !S_ISREG(link_info.st_mode)) {
		free(name);
		return -EINVAL;
	}
	int descriptor = open(name, O_RDONLY | O_NOFOLLOW);
	if (descriptor < 0) {
		int saved_errno = errno;
		if (saved_errno == ENOENT) {
			if (!vfd_remember_file(name, NULL, false)) {
				free(name);
				return -ENOMEM;
			}
			*output_length = 0;
			free(name);
			return 1;
		}
		free(name);
		return -saved_errno;
	}
	struct stat info;
	if (fstat(descriptor, &info) != 0 || !S_ISREG(info.st_mode)) {
		int saved_errno = errno ? errno : EINVAL;
		(void)close(descriptor);
		free(name);
		return -saved_errno;
	}
	int32_t length = 0;
	while (length < capacity) {
		ssize_t count = read(descriptor, destination + length,
			(size_t)(capacity - length));
		if (count > 0) { length += (int32_t)count; continue; }
		if (count == 0) break;
		if (errno == EINTR) continue;
		int saved_errno = errno;
		(void)close(descriptor);
		free(name);
		return -saved_errno;
	}
	if (length == capacity) {
		uint8_t extra;
		ssize_t count;
		do { count = read(descriptor, &extra, 1); }
		while (count < 0 && errno == EINTR);
		if (count > 0) {
			(void)close(descriptor);
			free(name);
			return -EFBIG;
		}
		if (count < 0) {
			int saved_errno = errno;
			(void)close(descriptor);
			free(name);
			return -saved_errno;
		}
	}
	if (close(descriptor) != 0) {
		int saved_errno = errno;
		free(name);
		return -saved_errno;
	}
	if (!vfd_remember_file(name, &info, true)) {
		free(name);
		return -ENOMEM;
	}
	*output_length = length;
	free(name);
	return 0;
}

static int
vfd_write_span(int descriptor, const uint8_t *bytes, size_t length)
{
	while (length) {
		ssize_t count = write(descriptor, bytes, length);
		if (count > 0) { bytes += count; length -= (size_t)count; continue; }
		if (count < 0 && errno == EINTR) continue;
		if (count == 0) errno = EIO;
		return -1;
	}
	return 0;
}

int32_t
vfd_document_save_atomic(const uint8_t *path, int32_t path_length,
	const uint8_t *document, int32_t capacity, int32_t gap_start,
	int32_t gap_end)
{
	if (!document || capacity < 0 || gap_start < 0 || gap_end < gap_start
			|| gap_end > capacity) return -EINVAL;
	char *name = vfd_copy_path(path, path_length);
	if (!name) return -errno;
	if (vfd_loaded_path && strcmp(name, vfd_loaded_path) == 0) {
		struct stat current;
		if (vfd_loaded_file_exists) {
			if (lstat(name, &current) != 0 || !S_ISREG(current.st_mode)
					|| !vfd_same_file_version(&current, &vfd_loaded_stat)) {
				free(name);
				return 1;
			}
		} else if (lstat(name, &current) == 0 || errno != ENOENT) {
			free(name);
			return 1;
		}
	}
	size_t name_length = strlen(name);
	static const char suffix[] = ".vfd-tmp-XXXXXX";
	if (name_length > SIZE_MAX - sizeof(suffix)) {
		free(name);
		return -ENAMETOOLONG;
	}
	char *temporary = malloc(name_length + sizeof(suffix));
	if (!temporary) { free(name); return -ENOMEM; }
	memcpy(temporary, name, name_length);
	memcpy(temporary + name_length, suffix, sizeof(suffix));
	int descriptor = mkstemp(temporary);
	if (descriptor < 0) {
		int saved_errno = errno;
		free(temporary); free(name);
		return -saved_errno;
	}
	mode_t mode = 0666;
	struct stat current;
	if (lstat(name, &current) == 0 && S_ISREG(current.st_mode)) {
		mode = current.st_mode & 0777;
	} else {
		mode_t mask = umask(0);
		(void)umask(mask);
		mode &= (mode_t)~mask;
	}
	int saved_errno = 0;
	if (fchmod(descriptor, mode) != 0
			|| vfd_write_span(descriptor, document, (size_t)gap_start) != 0
			|| vfd_write_span(descriptor, document + gap_end,
				(size_t)(capacity - gap_end)) != 0
			|| fsync(descriptor) != 0) {
		saved_errno = errno;
	}
	if (close(descriptor) != 0 && saved_errno == 0) saved_errno = errno;
	if (saved_errno == 0 && rename(temporary, name) != 0) saved_errno = errno;
	if (saved_errno != 0) (void)unlink(temporary);
	if (saved_errno == 0) {
		struct stat written;
		if (stat(name, &written) == 0
				&& !vfd_remember_file(name, &written, true)) saved_errno = ENOMEM;
	}
	free(temporary);
	free(name);
	return saved_errno == 0 ? 0 : -saved_errno;
}

int32_t
vfd_document_save_as_atomic(const uint8_t *path, int32_t path_length,
	const uint8_t *document, int32_t capacity, int32_t gap_start, int32_t gap_end)
{
	char *name = vfd_copy_path(path, path_length);
	if (!name) return -errno;
	if (vfd_loaded_path && strcmp(name, vfd_loaded_path) == 0) {
		free(name);
		return vfd_document_save_atomic(path, path_length, document, capacity,
			gap_start, gap_end);
	}
	struct stat current;
	if (lstat(name, &current) == 0) {
		free(name);
		return 1;
	}
	if (errno != ENOENT) {
		int saved_errno = errno;
		free(name);
		return -saved_errno;
	}
	if (!vfd_remember_file(name, NULL, false)) {
		free(name);
		return -ENOMEM;
	}
	free(name);
	return vfd_document_save_atomic(path, path_length, document, capacity,
		gap_start, gap_end);
}
