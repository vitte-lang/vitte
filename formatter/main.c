// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifdef __APPLE__
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <dirent.h>
#include <unistd.h>
#include "formatter.h"
#include "util.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

struct buffer { char *data; size_t length, capacity; };
struct line { size_t start, content_end, end; bool newline; };

struct options {
	bool check, diff, stdin_mode, stdout_mode, verbose, quiet, all;
	const char *virtual_path;
	const char **paths;
	size_t path_count, path_capacity;
	int changed, errors, syntax_errors, safety_errors;
};

static bool same_snapshot(const struct stat *a, const struct stat *b);

static void
buffer_append(struct buffer *buffer, const char *data, size_t length)
{
	if (length > SIZE_MAX - buffer->length - 1) abort();
	size_t need = buffer->length + length + 1;
	if (need > buffer->capacity) {
		size_t capacity = buffer->capacity ? buffer->capacity : 4096;
		while (capacity < need) {
			if (capacity > SIZE_MAX / 2) abort();
			capacity *= 2;
		}
		buffer->data = xrealloc(buffer->data, capacity);
		buffer->capacity = capacity;
	}
	memcpy(buffer->data + buffer->length, data, length);
	buffer->length += length;
	buffer->data[buffer->length] = '\0';
}

static bool
read_fd(int fd, struct buffer *buffer)
{
	char chunk[16384];
	for (;;) {
		ssize_t count = read(fd, chunk, sizeof(chunk));
		if (count < 0 && errno == EINTR) continue;
		if (count < 0) return false;
		if (!count) break;
		buffer_append(buffer, chunk, (size_t)count);
	}
	if (!buffer->data) {
		buffer->data = xcalloc(1, 1);
		buffer->capacity = 1;
	}
	return true;
}

static bool
read_path(const char *path, struct buffer *buffer, struct stat *snapshot)
{
	struct stat before, after, finished;
	if (lstat(path, &before) != 0) {
		fprintf(stderr, "vitte-fmt: cannot inspect %s: %s\n", path, strerror(errno));
		return false;
	}
	if (!S_ISREG(before.st_mode)) {
		fprintf(stderr, "vitte-fmt: refusing non-regular file %s\n", path);
		return false;
	}
	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "vitte-fmt: cannot open %s: %s\n", path, strerror(errno));
		return false;
	}
	if (fstat(fd, &after) != 0 || !S_ISREG(after.st_mode)
			|| before.st_dev != after.st_dev || before.st_ino != after.st_ino) {
		fprintf(stderr, "vitte-fmt: file changed while opening %s\n", path);
		close(fd);
		return false;
	}
	bool okay = read_fd(fd, buffer);
	if (okay && (fstat(fd, &finished) != 0 || !same_snapshot(&after, &finished))) {
		fprintf(stderr, "vitte-fmt: file changed while reading %s\n", path);
		okay = false;
	}
	if (okay) *snapshot = after;
	close(fd);
	if (!okay) fprintf(stderr, "vitte-fmt: cannot read %s: %s\n", path, strerror(errno));
	return okay;
}

static bool
same_snapshot(const struct stat *a, const struct stat *b)
{
	if (a->st_dev != b->st_dev || a->st_ino != b->st_ino
			|| a->st_size != b->st_size || a->st_mode != b->st_mode) return false;
#if defined(__APPLE__)
	return a->st_mtimespec.tv_sec == b->st_mtimespec.tv_sec
		&& a->st_mtimespec.tv_nsec == b->st_mtimespec.tv_nsec
		&& a->st_ctimespec.tv_sec == b->st_ctimespec.tv_sec
		&& a->st_ctimespec.tv_nsec == b->st_ctimespec.tv_nsec;
#else
	return a->st_mtim.tv_sec == b->st_mtim.tv_sec
		&& a->st_mtim.tv_nsec == b->st_mtim.tv_nsec
		&& a->st_ctim.tv_sec == b->st_ctim.tv_sec
		&& a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
#endif
}

static bool
write_atomic(const char *path, const struct buffer *source,
		const struct stat *snapshot, const char *formatted, size_t length)
{
	struct stat current;
	if (lstat(path, &current) != 0 || !S_ISREG(current.st_mode)
			|| !same_snapshot(snapshot, &current)) {
		fprintf(stderr, "vitte-fmt: refusing to replace %s because it changed during formatting\n", path);
		return false;
	}
	size_t path_length = strlen(path);
	char *temporary = xcalloc(path_length + sizeof(".vitte-fmt-XXXXXX"), 1);
	memcpy(temporary, path, path_length);
	memcpy(temporary + path_length, ".vitte-fmt-XXXXXX", sizeof(".vitte-fmt-XXXXXX"));
	int fd = mkstemp(temporary);
	if (fd < 0) {
		fprintf(stderr, "vitte-fmt: cannot create temporary file for %s: %s\n", path, strerror(errno));
		free(temporary);
		return false;
	}
	int write_error = 0;
	bool okay = fchmod(fd, snapshot->st_mode & 07777) == 0;
	if (!okay) write_error = errno;
	size_t offset = 0;
	while (okay && offset < length) {
		ssize_t count = write(fd, formatted + offset, length - offset);
		if (count < 0 && errno == EINTR) continue;
		if (count <= 0) {
			write_error = count < 0 ? errno : EIO;
			okay = false;
			break;
		}
		offset += (size_t)count;
	}
	if (okay && fsync(fd) != 0) {
		write_error = errno;
		okay = false;
	}
	if (close(fd) != 0) {
		if (!write_error) write_error = errno;
		okay = false;
	}
	bool source_changed = false;
	if (okay) {
		if (lstat(path, &current) != 0) {
			write_error = errno;
			okay = false;
		} else if (!same_snapshot(snapshot, &current)) {
			fprintf(stderr, "vitte-fmt: refusing to replace %s because it changed during formatting\n", path);
			source_changed = true;
			okay = false;
		}
	}
	if (okay && rename(temporary, path) != 0) {
		write_error = errno;
		okay = false;
	}
	if (!okay) {
		if (!source_changed && write_error)
			fprintf(stderr, "vitte-fmt: cannot write %s: %s\n", path,
				strerror(write_error));
		unlink(temporary);
	}
	free(temporary);
	(void)source;
	return okay;
}

static size_t
split_lines(const char *text, size_t length, struct line **result)
{
	size_t count = 0;
	for (size_t i = 0; i < length; ++i) if (text[i] == '\n' || text[i] == '\r') {
		++count;
		if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n') ++i;
	}
	if (length && text[length - 1] != '\n' && text[length - 1] != '\r') ++count;
	struct line *lines = xcalloc(count ? count : 1, sizeof(*lines));
	size_t start = 0, index = 0;
	while (start < length && index < count) {
		size_t end = start;
		while (end < length && text[end] != '\n' && text[end] != '\r') ++end;
		lines[index].start = start;
		lines[index].content_end = end;
		lines[index].end = end;
		if (end < length) {
			if (text[end] == '\r' && end + 1 < length && text[end + 1] == '\n') end += 2;
			else ++end;
			lines[index].end = end;
			lines[index].newline = true;
		}
		start = end;
		++index;
	}
	*result = lines;
	return count;
}

static bool
same_line(const char *a, const struct line *la, const char *b, const struct line *lb)
{
	size_t alen = la->content_end - la->start;
	size_t blen = lb->content_end - lb->start;
	return alen == blen && la->newline == lb->newline
		&& memcmp(a + la->start, b + lb->start, alen) == 0;
}

static void
print_diff(const char *path, const struct buffer *before, const char *after, size_t after_length)
{
	struct line *old_lines, *new_lines;
	size_t old_count = split_lines(before->data, before->length, &old_lines);
	size_t new_count = split_lines(after, after_length, &new_lines);
	size_t prefix = 0;
	while (prefix < old_count && prefix < new_count
			&& same_line(before->data, &old_lines[prefix], after, &new_lines[prefix])) ++prefix;
	size_t suffix = 0;
	while (suffix < old_count - prefix && suffix < new_count - prefix
			&& same_line(before->data, &old_lines[old_count - suffix - 1],
				after, &new_lines[new_count - suffix - 1])) ++suffix;
	size_t old_changed = old_count - prefix - suffix;
	size_t new_changed = new_count - prefix - suffix;
	if (!old_changed && !new_changed) { free(old_lines); free(new_lines); return; }
	printf("--- %s\n+++ %s\n", path, path);
	size_t old_start = old_changed ? prefix + 1 : prefix;
	size_t new_start = new_changed ? prefix + 1 : prefix;
	printf("@@ -%zu,%zu +%zu,%zu @@\n", old_start, old_changed, new_start, new_changed);
	for (size_t i = prefix; i < prefix + old_changed; ++i) {
		putchar('-');
		fwrite(before->data + old_lines[i].start, 1,
			old_lines[i].content_end - old_lines[i].start, stdout);
		putchar('\n');
		if (!old_lines[i].newline) puts("\\ No newline at end of file");
	}
	for (size_t i = prefix; i < prefix + new_changed; ++i) {
		putchar('+');
		fwrite(after + new_lines[i].start, 1,
			new_lines[i].content_end - new_lines[i].start, stdout);
		putchar('\n');
		if (!new_lines[i].newline) puts("\\ No newline at end of file");
	}
	free(old_lines); free(new_lines);
}

static bool
source_file(const char *path)
{
	size_t length = strlen(path);
	return (length >= 4 && strcmp(path + length - 4, ".vit") == 0)
		|| (length >= 5 && strcmp(path + length - 5, ".vitl") == 0);
}

static int
process_file(struct options *options, const char *path)
{
	struct buffer original = {0};
	struct stat snapshot;
	if (!read_path(path, &original, &snapshot)) { ++options->errors; free(original.data); return 1; }
	char *formatted = NULL;
	size_t formatted_length = 0;
	int result = vitte_format_source(path, original.data, original.length,
		&formatted, &formatted_length);
	if (result != 0) {
		if (result == 4) {
			fprintf(stderr, "vitte-fmt: refusing to write %s\n", path);
			++options->safety_errors;
		}
		else if (result == 2) {
			fprintf(stderr, "vitte-fmt: internal validation failed for %s\n", path);
			++options->errors;
		} else if (result == 3) ++options->syntax_errors;
		else ++options->errors;
		free(original.data); free(formatted);
		return 1;
	}
	bool changed = original.length != formatted_length
		|| memcmp(original.data, formatted, original.length) != 0;
	if (changed) {
		++options->changed;
	}
	if (options->stdout_mode) {
		if (fwrite(formatted, 1, formatted_length, stdout) != formatted_length) {
			fprintf(stderr, "vitte-fmt: cannot write stdout: %s\n", strerror(errno));
			++options->errors;
		}
	} else if (changed) {
		if (options->check) {
			if (!options->quiet) printf("formatting needed: %s\n", path);
		} else if (options->diff) {
			print_diff(path, &original, formatted, formatted_length);
		} else if (!write_atomic(path, &original, &snapshot, formatted, formatted_length)) {
			++options->errors;
		} else if (options->verbose && !options->quiet) {
			printf("formatted: %s\n", path);
		}
	} else if (options->verbose && !options->quiet && !options->check && !options->diff) {
		printf("already formatted: %s\n", path);
	}
	free(original.data); free(formatted);
	return 0;
}

static bool
ignored_directory(const char *name)
{
	static const char *const ignored[] = {
		".git", ".vitte", ".cache", "build", "dist", "vendor", "generated",
		"node_modules", "target", "deps", NULL
	};
	for (size_t i = 0; ignored[i]; ++i) if (strcmp(name, ignored[i]) == 0) return true;
	return false;
}

static void
walk_directory(struct options *options, const char *path)
{
	DIR *directory = opendir(path);
	if (!directory) {
		fprintf(stderr, "vitte-fmt: cannot open directory %s: %s\n", path, strerror(errno));
		++options->errors;
		return;
	}
	struct dirent *entry;
	while ((entry = readdir(directory)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
		size_t path_length = strlen(path), name_length = strlen(entry->d_name);
		bool slash = path_length && path[path_length - 1] != '/';
		char *child = xcalloc(path_length + (slash ? 1 : 0) + name_length + 1, 1);
		memcpy(child, path, path_length);
		if (slash) child[path_length++] = '/';
		memcpy(child + path_length, entry->d_name, name_length + 1);
		struct stat info;
		if (lstat(child, &info) == 0) {
			if (S_ISDIR(info.st_mode)) {
				if (!ignored_directory(entry->d_name)) walk_directory(options, child);
			} else if (S_ISREG(info.st_mode) && source_file(entry->d_name)) {
				process_file(options, child);
			}
		} else {
			fprintf(stderr, "vitte-fmt: cannot inspect %s: %s\n", child, strerror(errno));
			++options->errors;
		}
		free(child);
	}
	closedir(directory);
}

static void
add_path(struct options *options, const char *path)
{
	if (options->path_count == options->path_capacity) {
		size_t capacity = options->path_capacity ? options->path_capacity * 2 : 8;
		options->paths = xrealloc((void *)options->paths, capacity * sizeof(*options->paths));
		options->path_capacity = capacity;
	}
	options->paths[options->path_count++] = path;
}

static int
stdin_format(const char *virtual_path)
{
	struct buffer source = {0};
	if (!read_fd(STDIN_FILENO, &source)) {
		fprintf(stderr, "vitte-fmt: cannot read stdin: %s\n", strerror(errno));
		free(source.data);
		return 2;
	}
	char *formatted = NULL;
	size_t length = 0;
	int result = vitte_format_source(virtual_path, source.data, source.length, &formatted, &length);
	if (result == 0 && fwrite(formatted, 1, length, stdout) != length) {
		fprintf(stderr, "vitte-fmt: cannot write stdout: %s\n", strerror(errno));
		result = 2;
	}
	free(source.data); free(formatted);
	return result;
}

static void
usage(FILE *stream)
{
	fputs("Usage: vitte-fmt [OPTIONS] [FILE|DIRECTORY ...]\n"
		"Format Vitte .vit and .vitl source with the compiler's lexer and parser.\n\n"
		"  --check          Check formatting without writing (exit 1 if changed)\n"
		"  --diff           Print a unified diff without writing\n"
		"  --stdin          Format stdin to stdout\n"
		"  --path PATH      Virtual source path for --stdin diagnostics\n"
		"  --stdout         Format one file to stdout without writing\n"
		"  --all            Recursively format the current directory\n"
		"  --verbose        Report files processed\n"
		"  --quiet          Suppress routine status output\n"
		"  --version        Display version\n"
		"  --help           Display this help\n", stream);
}

int
main(int argc, char **argv)
{
	struct options options = {0};
	for (int i = 1; i < argc; ++i) {
		const char *argument = argv[i];
		if (strcmp(argument, "--help") == 0 || strcmp(argument, "-h") == 0) { usage(stdout); return 0; }
		if (strcmp(argument, "--version") == 0 || strcmp(argument, "-V") == 0) { printf("vitte-fmt %s\n", VERSION); return 0; }
		if (strcmp(argument, "--check") == 0) options.check = true;
		else if (strcmp(argument, "--diff") == 0) options.diff = true;
		else if (strcmp(argument, "--stdin") == 0) options.stdin_mode = true;
		else if (strcmp(argument, "--stdout") == 0) options.stdout_mode = true;
		else if (strcmp(argument, "--verbose") == 0) options.verbose = true;
		else if (strcmp(argument, "--quiet") == 0) options.quiet = true;
		else if (strcmp(argument, "--all") == 0) options.all = true;
		else if (strcmp(argument, "--path") == 0) {
			if (++i >= argc) { fprintf(stderr, "vitte-fmt: --path needs a value\n"); return 2; }
			options.virtual_path = argv[i];
		} else if (argument[0] == '-') {
			fprintf(stderr, "vitte-fmt: unknown option: %s\n", argument);
			return 2;
		} else add_path(&options, argument);
	}
	if ((options.check && options.diff) || (options.stdin_mode && (options.check || options.diff || options.stdout_mode || options.path_count))
			|| (options.stdout_mode && (options.check || options.diff || options.path_count != 1))
			|| (options.virtual_path && !options.stdin_mode)) {
		fprintf(stderr, "vitte-fmt: conflicting options or invalid path count\n");
		free((void *)options.paths);
		return 2;
	}
	if (options.stdin_mode) {
		int result = stdin_format(options.virtual_path ? options.virtual_path : "<stdin>");
		free((void *)options.paths);
		return result;
	}
	if (!options.path_count) add_path(&options, ".");
	for (size_t i = 0; i < options.path_count; ++i) {
		const char *path = options.paths[i];
		struct stat info;
		if (lstat(path, &info) != 0) {
			fprintf(stderr, "vitte-fmt: cannot inspect %s: %s\n", path, strerror(errno));
			++options.errors;
		} else if (S_ISDIR(info.st_mode) && options.stdout_mode) {
			fprintf(stderr, "vitte-fmt: --stdout accepts one source file, not a directory\n");
			++options.errors;
		} else if (S_ISDIR(info.st_mode)) walk_directory(&options, path);
		else if (S_ISREG(info.st_mode) && source_file(path)) process_file(&options, path);
		else {
			fprintf(stderr, "vitte-fmt: expected a .vit/.vitl file or directory: %s\n", path);
			++options.errors;
		}
	}
	free((void *)options.paths);
	if (options.errors) return 2;
	if (options.safety_errors) return 4;
	if (options.syntax_errors) return 3;
	if (options.check && options.changed) return 1;
	return 0;
}
