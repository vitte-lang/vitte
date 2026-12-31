// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L

#include "server.h"
#include "json.h"
#include "transport.h"
#include "../include/vfs.h"
#include "../include/semantic_ids.h"
#include "../formatter/formatter.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef VERSION
#define VERSION "unknown"
#endif

#define LSP_MAX_DOCUMENTS 256
#define LSP_ANALYSIS_TIMEOUT_MS 5000
#define LSP_MAX_DIAGNOSTIC_BYTES (8u * 1024u * 1024u)
#define LSP_MAX_ANALYSIS_BYTES (64u * 1024u * 1024u)

enum server_state {
	SERVER_PREINITIALIZE,
	SERVER_RUNNING,
	SERVER_SHUTDOWN,
};

struct buffer {
	char *data;
	size_t length;
	size_t capacity;
	bool failed;
};

struct document {
	char *uri;
	char *canonical_uri;
	char *path;
	char *source_path;
	char *text;
	FileId file_id;
	DocumentId id;
	RevisionId revision_id;
	size_t text_length;
	char *analysis_json;
	struct json_document analysis;
	bool analysis_valid;
	char *analysis_diagnostics;
	size_t analysis_diagnostics_length;
	RevisionId analysis_revision_id;
	bool analysis_reuse_ready;
	uint64_t analysis_generation;
	long long version;
	bool versioned;
	bool open;
};

struct server {
	enum server_state state;
	bool exit_received;
	bool initialized;
	bool protocol_negotiated;
	char *compiler;
	char *workspace_uri;
	char *workspace_path;
	const char *position_encoding;
	long long started_at_ms;
	clock_t started_cpu;
	uint64_t analysis_runs;
	uint64_t analysis_failures;
	uint64_t analysis_duration_total_ms;
	uint64_t analysis_duration_max_ms;
	uint64_t semantic_reuses;
	uint64_t semantic_reuse_trailing_trivia;
	uint64_t document_invalidations;
	uint64_t published_diagnostics;
	uint64_t error_diagnostics;
	uint64_t semantic_requests;
	uint64_t cancellation_notifications;
	uint64_t query_sequence;
	QueryId active_query_id;
	semantic_id_registry *identities;
	vitte_vfs *filesystem;
	struct document documents[LSP_MAX_DOCUMENTS];
	size_t document_count;
};

static void
buffer_append(struct buffer *buffer, const char *data, size_t length)
{
	if (buffer->failed || length > SIZE_MAX - buffer->length - 1) {
		buffer->failed = true;
		return;
	}
	size_t needed = buffer->length + length + 1;
	if (needed > buffer->capacity) {
		size_t capacity = buffer->capacity ? buffer->capacity : 256;
		while (capacity < needed) {
			if (capacity > SIZE_MAX / 2) { buffer->failed = true; return; }
			capacity *= 2;
		}
		char *allocation = realloc(buffer->data, capacity);
		if (!allocation) { buffer->failed = true; return; }
		buffer->data = allocation;
		buffer->capacity = capacity;
	}
	memcpy(buffer->data + buffer->length, data, length);
	buffer->length += length;
	buffer->data[buffer->length] = '\0';
}

static void
buffer_string(struct buffer *buffer, const char *value)
{
	buffer_append(buffer, value, strlen(value));
}

static void
buffer_format(struct buffer *buffer, const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	va_list copy;
	va_copy(copy, arguments);
	int needed = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	if (needed < 0) {
		buffer->failed = true;
		va_end(arguments);
		return;
	}
	char *temporary = malloc((size_t)needed + 1);
	if (!temporary) {
		buffer->failed = true;
		va_end(arguments);
		return;
	}
	(void)vsnprintf(temporary, (size_t)needed + 1, format, arguments);
	va_end(arguments);
	buffer_append(buffer, temporary, (size_t)needed);
	free(temporary);
}

static void
buffer_json_string(struct buffer *buffer, const char *value, size_t length)
{
	buffer_string(buffer, "\"");
	for (size_t i = 0; i < length; ++i) {
		unsigned char c = (unsigned char)value[i];
		switch (c) {
		case '"': buffer_string(buffer, "\\\""); break;
		case '\\': buffer_string(buffer, "\\\\"); break;
		case '\b': buffer_string(buffer, "\\b"); break;
		case '\f': buffer_string(buffer, "\\f"); break;
		case '\n': buffer_string(buffer, "\\n"); break;
		case '\r': buffer_string(buffer, "\\r"); break;
		case '\t': buffer_string(buffer, "\\t"); break;
		default:
			if (c < 0x20) buffer_format(buffer, "\\u%04x", c);
			else buffer_append(buffer, (const char *)&value[i], 1);
		}
	}
	buffer_string(buffer, "\"");
}

static bool
send_buffer(struct buffer *buffer)
{
	bool result = !buffer->failed && lsp_write_message(buffer->data ? buffer->data : "",
		buffer->length);
	free(buffer->data);
	*buffer = (struct buffer){0};
	return result;
}

static bool
send_response(struct server *server, const struct json_document *document,
	int id, const char *result)
{
	if (id < 0) return true;
	size_t id_length = 0;
	const char *raw_id = json_raw(document, id, &id_length);
	if (!raw_id) { raw_id = "null"; id_length = 4; }
	struct buffer response = {0};
	buffer_string(&response, "{\"jsonrpc\":\"2.0\",\"id\":");
	buffer_append(&response, raw_id, id_length);
	buffer_string(&response, ",\"result\":");
	buffer_string(&response, result);
	buffer_string(&response, "}");
	(void)server;
	return send_buffer(&response);
}

static bool
send_error(struct server *server, const struct json_document *document,
	int id, int code, const char *message)
{
	size_t id_length = 0;
	const char *raw_id = json_raw(document, id, &id_length);
	if (id < 0 || !raw_id || (size_t)id >= document->token_count
			|| (document->tokens[id].kind != JSON_STRING
			&& document->tokens[id].kind != JSON_NUMBER
			&& document->tokens[id].kind != JSON_NULL)) {
		raw_id = "null";
		id_length = 4;
	}
	struct buffer response = {0};
	buffer_string(&response, "{\"jsonrpc\":\"2.0\",\"id\":");
	buffer_append(&response, raw_id, id_length);
	buffer_format(&response, ",\"error\":{\"code\":%d,\"message\":", code);
	buffer_json_string(&response, message, strlen(message));
	buffer_string(&response, "}}");
	(void)server;
	return send_buffer(&response);
}

static bool
send_notification(const char *method, const char *params)
{
	struct buffer output = {0};
	buffer_string(&output, "{\"jsonrpc\":\"2.0\",\"method\":");
	buffer_json_string(&output, method, strlen(method));
	if (params) {
		buffer_string(&output, ",\"params\":");
		buffer_string(&output, params);
	}
	buffer_string(&output, "}");
	return send_buffer(&output);
}

static void
log_message(const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	fputs("vitte-lsp: ", stderr);
	vfprintf(stderr, format, arguments);
	fputc('\n', stderr);
	va_end(arguments);
}

static int
token_field(const struct json_document *document, int object, const char *field)
{
	return json_object_get(document, object, field);
}

static char *
token_string(const struct json_document *document, int object, const char *field)
{
	return json_string_copy(document, token_field(document, object, field));
}

static bool
token_integer(const struct json_document *document, int object, const char *field,
	long long *value)
{
	return json_number_i64(document, token_field(document, object, field), value);
}

static char *
uri_to_path(const char *uri)
{
	return vfs_uri_to_path(uri);
}

static char *
path_to_uri(const char *path)
{
	return vfs_path_to_uri(path);
}

static char *
path_parent(const char *path)
{
	if (!path || !*path) return NULL;
	char *copy = strdup(path);
	if (!copy) return NULL;
	char *slash = strrchr(copy, '/');
	if (!slash) {
		free(copy);
		return strdup(".");
	}
	if (slash == copy) slash[1] = '\0';
	else *slash = '\0';
	return copy;
}

static char *
path_join(const char *left, const char *right)
{
	if (!left || !*left) return strdup(right ? right : "");
	if (!right || !*right) return strdup(left);
	struct buffer joined = {0};
	buffer_string(&joined, left);
	if (joined.length && joined.data[joined.length - 1] != '/') buffer_string(&joined, "/");
	while (*right == '/') ++right;
	buffer_string(&joined, right);
	if (joined.failed) { free(joined.data); return NULL; }
	return joined.data;
}

static bool
directory_exists(const char *path)
{
	struct stat status;
	return path && stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static char *
executable_path(const char *argv0)
{
	if (argv0 && strchr(argv0, '/')) {
		char *resolved = realpath(argv0, NULL);
		return resolved ? resolved : strdup(argv0);
	}
	const char *path = getenv("PATH");
	if (!path) return NULL;
	const char *start = path;
	while (true) {
		const char *end = strchr(start, ':');
		size_t length = end ? (size_t)(end - start) : strlen(start);
		char *directory = length ? strndup(start, length) : strdup(".");
		char *candidate = directory ? path_join(directory, argv0 ? argv0 : "vitte-lsp") : NULL;
		free(directory);
		if (candidate && access(candidate, X_OK) == 0) {
			char *resolved = realpath(candidate, NULL);
			if (resolved) { free(candidate); return resolved; }
			return candidate;
		}
		free(candidate);
		if (!end) break;
		start = end + 1;
	}
	return NULL;
}

static char *
find_on_path(const char *name)
{
	if (!name || !*name) return NULL;
	if (strchr(name, '/')) {
		char *resolved = realpath(name, NULL);
		if (resolved && access(resolved, X_OK) == 0) return resolved;
		free(resolved);
		return NULL;
	}
	const char *path = getenv("PATH");
	if (!path) return NULL;
	const char *start = path;
	while (true) {
		const char *end = strchr(start, ':');
		size_t length = end ? (size_t)(end - start) : strlen(start);
		char *directory = length ? strndup(start, length) : strdup(".");
		char *candidate = directory ? path_join(directory, name) : NULL;
		free(directory);
		if (candidate && access(candidate, X_OK) == 0) {
			char *resolved = realpath(candidate, NULL);
			if (resolved) { free(candidate); return resolved; }
			return candidate;
		}
		free(candidate);
		if (!end) break;
		start = end + 1;
	}
	return NULL;
}

static char *
find_compiler(const char *argv0)
{
	const char *environment = getenv("VITTEC");
	char *compiler = environment ? find_on_path(environment) : NULL;
	if (compiler) return compiler;
	char *server = executable_path(argv0);
	char *directory = server ? path_parent(server) : NULL;
	char *candidate = directory ? path_join(directory, "vittec") : NULL;
	if (candidate && access(candidate, X_OK) == 0) {
		char *resolved = realpath(candidate, NULL);
		free(server); free(directory);
		if (resolved) { free(candidate); return resolved; }
		return candidate;
	}
	free(candidate);
	if (directory) {
		static const char *relative[] = {
			"../.bin/vittec", "../bin/vittec", "../lib/vitte/vittec",
		};
		for (size_t i = 0; i < sizeof(relative) / sizeof(relative[0]); ++i) {
			candidate = path_join(directory, relative[i]);
			if (candidate && access(candidate, X_OK) == 0) {
				char *resolved = realpath(candidate, NULL);
				free(server); free(directory);
				if (resolved) { free(candidate); return resolved; }
				return candidate;
			}
			free(candidate);
		}
	}
	free(server); free(directory);
	return find_on_path("vittec");
}

static char *
compiler_package_dir(const char *compiler)
{
	char *directory = path_parent(compiler);
	if (!directory) return NULL;
	static const char *relative[] = {
		"../package", "package", "../lib/vitte/package", "../share/vitte/package",
	};
	for (size_t i = 0; i < sizeof(relative) / sizeof(relative[0]); ++i) {
		char *candidate = path_join(directory, relative[i]);
		if (directory_exists(candidate)) {
			char *resolved = realpath(candidate, NULL);
			free(candidate); free(directory);
			return resolved;
		}
		free(candidate);
	}
	free(directory);
	return NULL;
}

static char *
analysis_paths(const struct server *server, const char *document_directory)
{
	struct buffer paths = {0};
	char *installed = compiler_package_dir(server->compiler);
	const char *old_path = getenv("VITTE_PATH");
	if (!old_path || !*old_path) old_path = getenv("VITTE_PACKAGE_PATH");
	if (directory_exists(document_directory)) {
		buffer_string(&paths, document_directory);
	}
	for (size_t workspace = 0; workspace < vfs_workspace_count(server->filesystem);
			++workspace) {
		const char *root = vfs_workspace_path(server->filesystem, workspace);
		char *workspace_package = root ? path_join(root, ".vitte/packages") : NULL;
		char *workspace_std = root ? path_join(root, "package") : NULL;
		const char *candidates[] = {workspace_package, workspace_std};
		for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
			if (directory_exists(candidates[i])) {
				if (paths.length) buffer_string(&paths, ":");
				buffer_string(&paths, candidates[i]);
			}
		}
		free(workspace_package); free(workspace_std);
	}
	if (directory_exists(installed)) {
		if (paths.length) buffer_string(&paths, ":");
		buffer_string(&paths, installed);
	}
	if (old_path && *old_path) {
		if (paths.length) buffer_string(&paths, ":");
		buffer_string(&paths, old_path);
	}
	free(installed);
	if (paths.failed) { free(paths.data); return NULL; }
	return paths.data ? paths.data : strdup("");
}

static long long
milliseconds_now(void)
{
	struct timespec time;
	if (clock_gettime(CLOCK_MONOTONIC, &time) != 0) return 0;
	return (long long)time.tv_sec * 1000 + time.tv_nsec / 1000000;
}

static void
statistics_add(uint64_t *counter, uint64_t amount)
{
	if (UINT64_MAX - *counter < amount) *counter = UINT64_MAX;
	else *counter += amount;
}

static long long
server_peak_rss_bytes(void)
{
	struct rusage usage;
	if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0) return -1;
#if defined(__APPLE__)
	return (long long)usage.ru_maxrss;
#else
	if ((uint64_t)usage.ru_maxrss > (uint64_t)LLONG_MAX / 1024) return LLONG_MAX;
	return (long long)usage.ru_maxrss * 1024;
#endif
}

static bool
set_nonblocking(int descriptor)
{
	int flags = fcntl(descriptor, F_GETFL);
	return flags >= 0 && fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == 0;
}

static void
close_if_open(int *descriptor)
{
	if (*descriptor >= 0) close(*descriptor);
	*descriptor = -1;
}

static bool
drain_compiler_pipe(int *descriptor, bool *is_open, struct buffer *output,
	size_t output_limit, pid_t child)
{
	char chunk[16384];
	for (;;) {
		ssize_t count = read(*descriptor, chunk, sizeof(chunk));
		if (count > 0) {
			if ((size_t)count > output_limit - output->length) {
				output->failed = true;
				(void)kill(child, SIGTERM);
				return false;
			}
			buffer_append(output, chunk, (size_t)count);
			if (output->failed) {
				(void)kill(child, SIGTERM);
				return false;
			}
			continue;
		}
		if (count == 0) {
			close_if_open(descriptor);
			*is_open = false;
			return true;
		}
		int read_error = errno;
		if (read_error == EINTR || read_error == EAGAIN
				|| read_error == EWOULDBLOCK) return true;
		output->failed = true;
		close_if_open(descriptor);
		*is_open = false;
		return false;
	}
}

static char *
write_vfs_snapshot_file(const struct server *server)
{
	vitte_vfs *snapshot = vfs_snapshot(server->filesystem);
	if (!snapshot) return NULL;
	char template[] = "/tmp/vitte-vfs-XXXXXX";
	int descriptor = mkstemp(template);
	if (descriptor < 0) { vfs_destroy(snapshot); return NULL; }
	FILE *stream = fdopen(descriptor, "wb");
	if (!stream) {
		close(descriptor); unlink(template); vfs_destroy(snapshot); return NULL;
	}
	bool ok = vfs_snapshot_write(snapshot, stream);
	if (fclose(stream) != 0) ok = false;
	vfs_destroy(snapshot);
	if (!ok) { unlink(template); return NULL; }
	return strdup(template);
}

static char *
run_compiler(struct server *server, const struct document *document,
	size_t *analysis_length, char **diagnostic_output, size_t *diagnostic_length,
	int *exit_code, bool *timed_out)
{
	*analysis_length = 0;
	*diagnostic_output = NULL;
	*diagnostic_length = 0;
	*exit_code = -1;
	*timed_out = false;
	if (!server->compiler) return NULL;
	char *path = document->path ? strdup(document->path) : NULL;
	char *document_directory = path ? path_parent(path) : NULL;
	char *directory = server->workspace_path && directory_exists(server->workspace_path)
		? strdup(server->workspace_path)
		: document_directory ? strdup(document_directory) : getcwd(NULL, 0);
	if (!directory) { free(path); free(document_directory); return NULL; }
	char *module_path = analysis_paths(server,
		document_directory ? document_directory : directory);
	char *snapshot_path = write_vfs_snapshot_file(server);
	if (!snapshot_path) {
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	int input_pipe[2] = {-1, -1}, analysis_pipe[2] = {-1, -1};
	int diagnostic_pipe[2] = {-1, -1};
	if (pipe(input_pipe) != 0 || pipe(analysis_pipe) != 0
			|| pipe(diagnostic_pipe) != 0) {
		log_message("cannot create compiler pipes: %s", strerror(errno));
		int *pipes[] = { input_pipe, analysis_pipe, diagnostic_pipe };
		for (size_t i = 0; i < 3; ++i) {
			if (pipes[i][0] >= 0) close(pipes[i][0]);
			if (pipes[i][1] >= 0) close(pipes[i][1]);
		}
		unlink(snapshot_path); free(snapshot_path);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	pid_t child = fork();
	if (child < 0) {
		log_message("cannot start compiler: %s", strerror(errno));
		close(input_pipe[0]); close(input_pipe[1]);
		close(analysis_pipe[0]); close(analysis_pipe[1]);
		close(diagnostic_pipe[0]); close(diagnostic_pipe[1]);
		unlink(snapshot_path); free(snapshot_path);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	if (child == 0) {
		(void)dup2(input_pipe[0], STDIN_FILENO);
		(void)dup2(analysis_pipe[1], STDOUT_FILENO);
		(void)dup2(diagnostic_pipe[1], STDERR_FILENO);
		close(input_pipe[0]); close(input_pipe[1]);
		close(analysis_pipe[0]); close(analysis_pipe[1]);
		close(diagnostic_pipe[0]); close(diagnostic_pipe[1]);
		if (directory && chdir(directory) != 0) {
			fprintf(stderr, "vitte-lsp: cannot enter source directory: %s\n", strerror(errno));
			_exit(126);
		}
		if (module_path) (void)setenv("VITTE_PATH", module_path, 1);
		(void)setenv("VITTEC_COLOR", "never", 1);
		(void)setenv("NO_COLOR", "1", 1);
		char *const with_source_path[] = { server->compiler, "--editor-json",
			"--diagnostic-format", "json", "--editor-source-path",
			(char *)document->source_path, "--editor-vfs-snapshot",
			snapshot_path, "-", NULL };
		execv(server->compiler, with_source_path);
		fprintf(stderr, "vitte-lsp: cannot execute %s: %s\n", server->compiler, strerror(errno));
		_exit(127);
	}
	close(input_pipe[0]); close(analysis_pipe[1]); close(diagnostic_pipe[1]);
	int write_fd = input_pipe[1], analysis_fd = analysis_pipe[0];
	int diagnostic_fd = diagnostic_pipe[0];
	if (!set_nonblocking(write_fd) || !set_nonblocking(analysis_fd)
			|| !set_nonblocking(diagnostic_fd)) {
		log_message("cannot configure compiler pipes: %s", strerror(errno));
		(void)kill(child, SIGTERM);
		close_if_open(&write_fd); close_if_open(&analysis_fd);
		close_if_open(&diagnostic_fd);
		(void)waitpid(child, NULL, 0);
		unlink(snapshot_path); free(snapshot_path);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	struct buffer analysis = {0}, diagnostics = {0};
	size_t source_offset = 0;
	bool source_open = true, analysis_open = true, diagnostics_open = true;
	bool child_done = false;
	int child_status = 0;
	long long deadline = milliseconds_now() + LSP_ANALYSIS_TIMEOUT_MS;
	if (document->text_length == 0) {
		close_if_open(&write_fd);
		source_open = false;
	}
	while (source_open || analysis_open || diagnostics_open || !child_done) {
		long long remaining = deadline - milliseconds_now();
		if (remaining <= 0) {
			*timed_out = true;
			(void)kill(child, SIGTERM);
			break;
		}
		struct pollfd descriptors[3];
		nfds_t count = 0;
		if (source_open) descriptors[count++] = (struct pollfd){write_fd, POLLOUT, 0};
		if (analysis_open) descriptors[count++] = (struct pollfd){analysis_fd, POLLIN | POLLHUP, 0};
		if (diagnostics_open) descriptors[count++] = (struct pollfd){diagnostic_fd, POLLIN | POLLHUP, 0};
		int ready = poll(descriptors, count,
			remaining > 100 ? 100 : (int)remaining);
		if (ready < 0 && errno != EINTR) {
			log_message("compiler pipe polling failed: %s", strerror(errno));
			(void)kill(child, SIGTERM);
			break;
		}
		for (nfds_t i = 0; i < count; ++i) {
			if (descriptors[i].fd == write_fd && descriptors[i].revents) {
				size_t amount = document->text_length - source_offset;
				if (amount > 65536) amount = 65536;
				ssize_t written = write(write_fd,
					document->text + source_offset, amount);
				if (written > 0) source_offset += (size_t)written;
				else if (written < 0 && errno != EINTR && errno != EAGAIN
						&& errno != EWOULDBLOCK) {
					close_if_open(&write_fd);
					source_open = false;
				}
				if (source_offset >= document->text_length && source_open) {
					close_if_open(&write_fd);
					source_open = false;
				}
			}
			if (descriptors[i].fd == analysis_fd && descriptors[i].revents)
				(void)drain_compiler_pipe(&analysis_fd, &analysis_open, &analysis,
					LSP_MAX_ANALYSIS_BYTES, child);
			if (descriptors[i].fd == diagnostic_fd && descriptors[i].revents)
				(void)drain_compiler_pipe(&diagnostic_fd, &diagnostics_open,
					&diagnostics, LSP_MAX_DIAGNOSTIC_BYTES, child);
		}
		if (!child_done) {
			pid_t waited = waitpid(child, &child_status, WNOHANG);
			if (waited == child) child_done = true;
			else if (waited < 0 && errno != EINTR) child_done = true;
		}
		if (child_done && !analysis_open && !diagnostics_open) break;
	}
	if (*timed_out || analysis.failed || diagnostics.failed)
		(void)kill(child, SIGKILL);
	if (!child_done) {
		while (waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
	}
	close_if_open(&write_fd); close_if_open(&analysis_fd);
	close_if_open(&diagnostic_fd);
	unlink(snapshot_path); free(snapshot_path);
	free(path); free(document_directory); free(directory); free(module_path);
	if (WIFEXITED(child_status)) *exit_code = WEXITSTATUS(child_status);
	else if (WIFSIGNALED(child_status)) *exit_code = 128 + WTERMSIG(child_status);
	*analysis_length = analysis.length;
	*diagnostic_length = diagnostics.length;
	if (analysis.failed || diagnostics.failed) {
		free(analysis.data); free(diagnostics.data);
		return NULL;
	}
	if (!analysis.data) analysis.data = strdup("");
	if (!diagnostics.data) diagnostics.data = strdup("");
	*diagnostic_output = diagnostics.data;
	return analysis.data;
}

static uint32_t
utf8_rune(const unsigned char *text, size_t remaining, size_t *width)
{
	if (!remaining) { *width = 0; return 0; }
	unsigned char first = text[0];
	if (first < 0x80) { *width = 1; return first; }
	if (first >= 0xc2 && first <= 0xdf && remaining >= 2
			&& (text[1] & 0xc0) == 0x80) {
		*width = 2;
		return ((uint32_t)(first & 0x1f) << 6) | (text[1] & 0x3f);
	}
	if (first >= 0xe0 && first <= 0xef && remaining >= 3
			&& (text[1] & 0xc0) == 0x80 && (text[2] & 0xc0) == 0x80) {
		uint32_t rune = ((uint32_t)(first & 0x0f) << 12)
			| ((uint32_t)(text[1] & 0x3f) << 6) | (text[2] & 0x3f);
		if (rune >= 0x800 && !(rune >= 0xd800 && rune <= 0xdfff)) {
			*width = 3;
			return rune;
		}
	}
	if (first >= 0xf0 && first <= 0xf4 && remaining >= 4
			&& (text[1] & 0xc0) == 0x80 && (text[2] & 0xc0) == 0x80
			&& (text[3] & 0xc0) == 0x80) {
		uint32_t rune = ((uint32_t)(first & 7) << 18)
			| ((uint32_t)(text[1] & 0x3f) << 12)
			| ((uint32_t)(text[2] & 0x3f) << 6) | (text[3] & 0x3f);
		if (rune >= 0x10000 && rune <= 0x10ffff) {
			*width = 4;
			return rune;
		}
	}
	*width = 1;
	return first;
}

static long long
compiler_column_to_client(const struct server *server, const struct document *document,
	long long line_number, long long compiler_column)
{
	if (line_number < 1 || compiler_column < 1) return 0;
	size_t start = 0;
	long long line = 1;
	while (line < line_number && start < document->text_length) {
		if (document->text[start++] == '\n') ++line;
	}
	if (line != line_number) return 0;
	size_t end = start;
	while (end < document->text_length && document->text[end] != '\n') ++end;
	if (end > start && document->text[end - 1] == '\r') --end;
	size_t offset = start;
	long long display_column = 0;
	long long encoded_column = 0;
	long long target = compiler_column - 1;
	while (offset < end && display_column < target) {
		size_t width = 0;
		uint32_t rune = utf8_rune((const unsigned char *)document->text + offset, end - offset, &width);
		if (!width) break;
		long long next_display = rune == '\t' ? ((display_column / 8) + 1) * 8 : display_column + 1;
		if (target < next_display) break;
		display_column = next_display;
		if (strcmp(server->position_encoding, "utf-8") == 0) encoded_column += (long long)width;
		else if (strcmp(server->position_encoding, "utf-32") == 0) ++encoded_column;
		else encoded_column += rune > 0xffff ? 2 : 1;
		offset += width;
	}
	return encoded_column;
}

static int
diagnostic_severity(const struct json_document *document, int severity)
{
	if (json_string_equals(document, severity, "warning")) return 2;
	if (json_string_equals(document, severity, "information")) return 3;
	if (json_string_equals(document, severity, "hint")) return 4;
	return 1;
}

static bool
publish_clear(const char *uri)
{
	struct buffer params = {0};
	buffer_string(&params, "{\"uri\":");
	buffer_json_string(&params, uri, strlen(uri));
	buffer_string(&params, ",\"diagnostics\":[]}");
	if (params.failed) { free(params.data); return false; }
	return send_notification("textDocument/publishDiagnostics", params.data);
}

static bool
publish_server_diagnostic(const struct server *server, const struct document *document,
	const char *code, const char *message)
{
	struct buffer params = {0};
	buffer_string(&params, "{\"uri\":");
	buffer_json_string(&params, document->uri, strlen(document->uri));
	if (document->versioned) buffer_format(&params, ",\"version\":%lld", document->version);
	buffer_string(&params, ",\"diagnostics\":[{\"range\":{\"start\":{\"line\":0,\"character\":0},"
		"\"end\":{\"line\":0,\"character\":0}},\"severity\":2,\"source\":\"vitte-lsp\",\"code\":");
	buffer_json_string(&params, code, strlen(code));
	buffer_string(&params, ",\"message\":");
	buffer_json_string(&params, message, strlen(message));
	buffer_string(&params, "}]}");
	bool result = !params.failed && send_notification("textDocument/publishDiagnostics", params.data);
	free(params.data);
	(void)server;
	return result;
}

static bool
publish_compiler_diagnostics(struct server *server, const struct document *document,
	const char *compiler_output, size_t output_length, int compiler_status, bool timed_out)
{
	struct json_document diagnostics = {0};
	bool parsed = output_length && json_parse(compiler_output, output_length, &diagnostics);
	int list = parsed ? json_object_get(&diagnostics, diagnostics.root, "diagnostics") : -1;
	char *document_path = document->path ? strdup(document->path) : NULL;
	struct buffer params = {0};
	buffer_string(&params, "{\"uri\":");
	buffer_json_string(&params, document->uri, strlen(document->uri));
	if (document->versioned) buffer_format(&params, ",\"version\":%lld", document->version);
	buffer_string(&params, ",\"diagnostics\":[");
	bool comma = false;
	uint64_t published_count = 0;
	uint64_t error_count = 0;
	if (list >= 0 && diagnostics.tokens[list].kind == JSON_ARRAY) {
		for (int item = diagnostics.tokens[list].first_child; item >= 0;
				item = diagnostics.tokens[item].next_sibling) {
			int file_token = json_object_get(&diagnostics, item, "file");
			bool same_document = json_string_equals(&diagnostics, file_token,
				"<stdin>") || json_string_equals(&diagnostics, file_token, "-");
			if (!same_document && document->source_path
					&& file_token >= 0
					&& diagnostics.tokens[file_token].kind == JSON_STRING)
				same_document = diagnostics.tokens[file_token].string_length
					== strlen(document->source_path)
					&& memcmp(diagnostics.tokens[file_token].string,
						document->source_path, strlen(document->source_path)) == 0;
			if (!same_document && document_path && file_token >= 0
					&& diagnostics.tokens[file_token].kind == JSON_STRING)
				same_document = diagnostics.tokens[file_token].string_length
					== strlen(document_path)
					&& memcmp(diagnostics.tokens[file_token].string, document_path,
						strlen(document_path)) == 0;
			if (!same_document) continue;
			int range = json_object_get(&diagnostics, item, "range");
			int start = json_object_get(&diagnostics, range, "start");
			long long line = 1, column = 1;
			(void)token_integer(&diagnostics, start, "line", &line);
			(void)token_integer(&diagnostics, start, "column", &column);
			int code = json_object_get(&diagnostics, item, "code");
			int message = json_object_get(&diagnostics, item, "message");
			int severity = diagnostic_severity(&diagnostics,
				json_object_get(&diagnostics, item, "severity"));
			statistics_add(&published_count, 1);
			if (severity == 1) statistics_add(&error_count, 1);
			if (comma) buffer_string(&params, ",");
			buffer_format(&params, "{\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
				"\"end\":{\"line\":%lld,\"character\":%lld}},\"severity\":%d,\"source\":\"vittec\"",
				line > 0 ? line - 1 : 0,
				compiler_column_to_client(server, document, line, column),
				line > 0 ? line - 1 : 0,
				compiler_column_to_client(server, document, line, column), severity);
			if (code >= 0) {
				size_t raw_length = 0;
				const char *raw = json_raw(&diagnostics, code, &raw_length);
				if (raw) { buffer_string(&params, ",\"code\":"); buffer_append(&params, raw, raw_length); }
			}
			if (message >= 0 && diagnostics.tokens[message].kind == JSON_STRING) {
				buffer_string(&params, ",\"message\":");
				buffer_json_string(&params, diagnostics.tokens[message].string,
					diagnostics.tokens[message].string_length);
			} else buffer_string(&params, ",\"message\":\"Compiler diagnostic\"");
			buffer_string(&params, "}");
			comma = true;
		}
	}
	if (timed_out || (!parsed && compiler_status != 0)) {
		if (comma) buffer_string(&params, ",");
		buffer_string(&params, "{\"range\":{\"start\":{\"line\":0,\"character\":0},"
			"\"end\":{\"line\":0,\"character\":0}},\"severity\":2,"
			"\"source\":\"vitte-lsp\",\"code\":\"LSP001\",\"message\":");
		const char *notice = timed_out ? "Compiler analysis timed out after 5 seconds"
			: "Compiler returned output that could not be decoded as diagnostics";
		buffer_json_string(&params, notice, strlen(notice));
		buffer_string(&params, "}");
		statistics_add(&published_count, 1);
	}
	buffer_string(&params, "]}");
	bool ok = !params.failed && send_notification("textDocument/publishDiagnostics", params.data);
	free(params.data);
	free(document_path);
	statistics_add(&server->published_diagnostics, published_count);
	statistics_add(&server->error_diagnostics, error_count);
	if (parsed) json_document_destroy(&diagnostics);
	return ok;
}

static void
clear_document_analysis(struct document *document)
{
	if (document->analysis.tokens) json_document_destroy(&document->analysis);
	free(document->analysis_json);
	free(document->analysis_diagnostics);
	document->analysis_json = NULL;
	document->analysis_diagnostics = NULL;
	document->analysis_diagnostics_length = 0;
	document->analysis_revision_id = (RevisionId){0};
	document->analysis_reuse_ready = false;
	document->analysis_valid = false;
}

static bool
store_document_analysis(struct document *document, char *analysis_json,
	size_t analysis_length)
{
	struct json_document parsed = { .root = -1 };
	bool valid = analysis_length && json_parse(analysis_json, analysis_length, &parsed);
	int schema = valid ? json_object_get(&parsed, parsed.root, "schema") : -1;
	int version = valid ? json_object_get(&parsed, parsed.root, "schemaVersion") : -1;
	int complete = valid ? json_object_get(&parsed, parsed.root, "complete") : -1;
	long long schema_version = 0;
	valid = valid && json_string_equals(&parsed, schema,
		"vitte.semantic-analysis")
		&& json_number_i64(&parsed, version, &schema_version)
		&& (schema_version == 1 || schema_version == 2)
		&& complete >= 0 && parsed.tokens[complete].kind == JSON_TRUE;
	if (!valid) {
		if (parsed.tokens) json_document_destroy(&parsed);
		free(analysis_json);
		clear_document_analysis(document);
		return false;
	}
	clear_document_analysis(document);
	document->analysis_json = analysis_json;
	document->analysis = parsed;
	document->analysis_valid = true;
	++document->analysis_generation;
	return true;
}

/*
 * Adding or removing only whitespace and line comments at the end cannot
 * change an already complete source unit. Keep this deliberately narrow:
 * edits before the end, imports, invalid prior analyses, and documents with
 * dependencies all use the ordinary compiler pipeline.
 */
static bool
trailing_trivia_only(const char *text, size_t length)
{
	for (size_t offset = 0; offset < length;) {
		unsigned char byte = (unsigned char)text[offset];
		if (byte == ' ' || byte == '\t' || byte == '\r' || byte == '\n') {
			++offset;
			continue;
		}
		if (byte != '#') return false;
		size_t word_start = ++offset;
		while (offset < length) {
			byte = (unsigned char)text[offset];
			if (!((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z')
					|| (byte >= '0' && byte <= '9') || byte == '_')) break;
			++offset;
		}
		bool import_word = offset - word_start == sizeof("import") - 1
			&& memcmp(text + word_start, "import", sizeof("import") - 1) == 0;
		bool next_is_identifier = offset < length
			&& (((unsigned char)text[offset] >= 'a' && (unsigned char)text[offset] <= 'z')
				|| ((unsigned char)text[offset] >= 'A' && (unsigned char)text[offset] <= 'Z')
				|| ((unsigned char)text[offset] >= '0' && (unsigned char)text[offset] <= '9')
				|| text[offset] == '_');
		if (import_word && !next_is_identifier) return false;
		while (offset < length && text[offset] != '\n' && text[offset] != '\r')
			++offset;
	}
	return true;
}

static bool
document_can_reuse_trailing_trivia(const struct document *document,
	const char *next_text, size_t next_length)
{
	if (!document || !document->analysis_valid || !document->analysis_reuse_ready
			|| !document->text || !next_text
			|| document->analysis_revision_id.value != document->revision_id.value)
		return false;
	if (next_length >= document->text_length) {
		if (memcmp(document->text, next_text, document->text_length) != 0
				|| !trailing_trivia_only(next_text + document->text_length,
					next_length - document->text_length)) return false;
	} else if (memcmp(document->text, next_text, next_length) != 0
			|| !trailing_trivia_only(document->text + next_length,
				document->text_length - next_length)) return false;
	int imports = json_object_get(&document->analysis, document->analysis.root,
		"imports");
	return imports >= 0 && document->analysis.tokens[imports].kind == JSON_ARRAY
		&& document->analysis.tokens[imports].first_child < 0;
}

static bool
publish_reused_trailing_trivia(struct server *server, struct document *document)
{
	document->analysis_revision_id = document->revision_id;
	statistics_add(&server->semantic_reuses, 1);
	statistics_add(&server->semantic_reuse_trailing_trivia, 1);
	return publish_compiler_diagnostics(server, document,
		document->analysis_diagnostics, document->analysis_diagnostics_length,
		0, false);
}

static bool
analyze_and_publish(struct server *server, struct document *document)
{
	long long analysis_started = milliseconds_now();
	statistics_add(&server->analysis_runs, 1);
	if (!server->compiler) {
		long long duration = milliseconds_now() - analysis_started;
		if (duration < 0) duration = 0;
		statistics_add(&server->analysis_duration_total_ms, (uint64_t)duration);
		if ((uint64_t)duration > server->analysis_duration_max_ms)
			server->analysis_duration_max_ms = (uint64_t)duration;
		statistics_add(&server->analysis_failures, 1);
		log_message("vittec was not found; diagnostics are unavailable (set VITTEC to its path)");
		clear_document_analysis(document);
		return publish_server_diagnostic(server, document, "LSP002",
			"vittec was not found; set VITTEC to enable compiler diagnostics");
	}
	size_t output_length = 0;
	size_t diagnostic_length = 0;
	int compiler_status = 0;
	bool timed_out = false;
	char *diagnostics = NULL;
	char *analysis = run_compiler(server, document, &output_length,
		&diagnostics, &diagnostic_length, &compiler_status, &timed_out);
	long long duration = milliseconds_now() - analysis_started;
	if (duration < 0) duration = 0;
	statistics_add(&server->analysis_duration_total_ms, (uint64_t)duration);
	if ((uint64_t)duration > server->analysis_duration_max_ms)
		server->analysis_duration_max_ms = (uint64_t)duration;
	if (!analysis || !diagnostics) {
		statistics_add(&server->analysis_failures, 1);
		log_message("compiler analysis failed for %s", document->uri);
		free(analysis); free(diagnostics);
		clear_document_analysis(document);
		return publish_server_diagnostic(server, document, "LSP003",
			"Compiler analysis could not be started");
	}
	if (compiler_status != 0) statistics_add(&server->analysis_failures, 1);
	bool semantic_snapshot_valid = false;
	if (compiler_status == 0) {
		char *owned_analysis = analysis;
		analysis = NULL;
		if (!store_document_analysis(document, owned_analysis, output_length)) {
			statistics_add(&server->analysis_failures, 1);
			log_message("compiler returned an invalid semantic snapshot for %s",
				document->uri);
		} else semantic_snapshot_valid = true;
	} else {
		clear_document_analysis(document);
	}
	bool result = publish_compiler_diagnostics(server, document, diagnostics,
		diagnostic_length, compiler_status, timed_out);
	if (semantic_snapshot_valid && !timed_out) {
		char *diagnostic_copy = malloc(diagnostic_length + 1);
		if (diagnostic_copy) {
			if (diagnostic_length)
				memcpy(diagnostic_copy, diagnostics, diagnostic_length);
			diagnostic_copy[diagnostic_length] = '\0';
			document->analysis_diagnostics = diagnostic_copy;
			document->analysis_diagnostics_length = diagnostic_length;
			document->analysis_revision_id = document->revision_id;
			document->analysis_reuse_ready = true;
		}
	}
	free(analysis);
	free(diagnostics);
	return result;
}

static struct document *
find_document(struct server *server, const char *uri)
{
	char *canonical = vfs_uri_canonicalize(uri);
	if (!canonical) return NULL;
	for (size_t i = 0; i < server->document_count; ++i) {
		if (server->documents[i].open
				&& server->documents[i].canonical_uri
				&& strcmp(server->documents[i].canonical_uri, canonical) == 0) {
			free(canonical);
			return &server->documents[i];
		}
	}
	free(canonical);
	return NULL;
}

static char *
virtual_source_name(const char *uri)
{
	uint64_t hash = UINT64_C(14695981039346656037);
	for (const unsigned char *cursor = (const unsigned char *)uri; *cursor; ++cursor) {
		hash ^= *cursor;
		hash *= UINT64_C(1099511628211);
	}
	char *name = malloc(40);
	if (name) (void)snprintf(name, 40, "<vitte-vfs:%016" PRIx64 ">", hash);
	return name;
}

static struct document *
open_document(struct server *server, const char *uri)
{
	struct document *existing = find_document(server, uri);
	if (existing) return existing;
	struct document *document = NULL;
	bool appended = false;
	for (size_t i = 0; i < server->document_count; ++i) {
		if (!server->documents[i].open && !server->documents[i].uri) {
			document = &server->documents[i];
			break;
		}
	}
	if (!document) {
		if (server->document_count >= LSP_MAX_DOCUMENTS) return NULL;
		document = &server->documents[server->document_count++];
		appended = true;
	}
	char *canonical_uri = vfs_uri_canonicalize(uri);
	char *path = vfs_uri_to_path(uri);
	char *source_path = path ? strdup(path)
		: canonical_uri ? virtual_source_name(canonical_uri) : NULL;
	*document = (struct document){ .uri = strdup(uri),
		.canonical_uri = canonical_uri, .path = path,
		.source_path = source_path, .version = -1, .open = true };
	if (!document->uri || !document->canonical_uri || !document->source_path) {
		free(document->uri); free(document->canonical_uri);
		free(document->path); free(document->source_path);
		*document = (struct document){0};
		if (appended) --server->document_count;
		return NULL;
	}
	return document;
}

static bool
set_document_text(struct document *document, const char *text, size_t length)
{
	char *copy = malloc(length + 1);
	if (!copy) return false;
	memcpy(copy, text, length);
	copy[length] = '\0';
	free(document->text);
	document->text = copy;
	document->text_length = length;
	return true;
}

static bool
refresh_document_ids(struct server *server, struct document *document)
{
	return server && document && vfs_document_ids(server->filesystem,
		document->uri, &document->file_id, &document->id,
		&document->revision_id);
}

static const char *
choose_position_encoding(struct server *server, const struct json_document *document,
	int params)
{
	int capabilities = json_object_get(document, params, "capabilities");
	int general = json_object_get(document, capabilities, "general");
	int encodings = json_object_get(document, general, "positionEncodings");
	if (encodings < 0 || document->tokens[encodings].kind != JSON_ARRAY) return "utf-16";
	for (int item = document->tokens[encodings].first_child; item >= 0;
			item = document->tokens[item].next_sibling) {
		if (json_string_equals(document, item, "utf-8")) return "utf-8";
		if (json_string_equals(document, item, "utf-16")) return "utf-16";
		if (json_string_equals(document, item, "utf-32")) return "utf-32";
	}
	(void)server;
	return "utf-16";
}

static void
set_workspace(struct server *server, const struct json_document *document, int params)
{
	int folders = token_field(document, params, "workspaceFolders");
	if (folders >= 0 && document->tokens[folders].kind == JSON_ARRAY) {
		for (int item = document->tokens[folders].first_child; item >= 0;
				item = document->tokens[item].next_sibling) {
			char *uri = token_string(document, item, "uri");
			if (!uri) continue;
			(void)vfs_add_workspace(server->filesystem, uri);
			if (!server->workspace_uri) {
				server->workspace_uri = vfs_uri_canonicalize(uri);
				server->workspace_path = uri_to_path(uri);
			}
			free(uri);
		}
	}
	if (server->workspace_uri) return;
	char *uri = token_string(document, params, "rootUri");
	if (uri) {
		(void)vfs_add_workspace(server->filesystem, uri);
		server->workspace_path = uri_to_path(uri);
		server->workspace_uri = vfs_uri_canonicalize(uri);
		free(uri);
		return;
	}
	char *legacy = token_string(document, params, "rootPath");
	if (legacy) {
		server->workspace_path = vfs_path_canonicalize(legacy);
		server->workspace_uri = server->workspace_path
			? path_to_uri(server->workspace_path) : NULL;
		if (server->workspace_uri)
			(void)vfs_add_workspace(server->filesystem, server->workspace_uri);
		free(legacy);
		return;
	}
	server->workspace_path = getcwd(NULL, 0);
	if (server->workspace_path) {
		server->workspace_uri = path_to_uri(server->workspace_path);
		if (server->workspace_uri)
			(void)vfs_add_workspace(server->filesystem, server->workspace_uri);
	}
}

static bool
initialize_request(struct server *server, const struct json_document *document,
	int id, int params)
{
	if (server->state != SERVER_PREINITIALIZE || server->initialized) {
		return send_error(server, document, id, -32600, "initialize may only be sent once");
	}
	if (params < 0 || document->tokens[params].kind != JSON_OBJECT) {
		return send_error(server, document, id, -32602, "initialize requires an object params value");
	}
	int client_capabilities = json_object_get(document, params, "capabilities");
	if (client_capabilities < 0 || document->tokens[client_capabilities].kind != JSON_OBJECT) {
		return send_error(server, document, id, -32602,
			"initialize requires an object capabilities value");
	}
	int experimental = json_object_get(document, params, "experimental");
	if (experimental >= 0 && document->tokens[experimental].kind != JSON_OBJECT) {
		return send_error(server, document, id, -32602,
			"initialize.experimental must be an object");
	}
	int vitte_protocol = json_object_get(document, experimental, "vitte");
	if (vitte_protocol >= 0 && document->tokens[vitte_protocol].kind != JSON_OBJECT) {
		return send_error(server, document, id, -32602,
			"initialize.experimental.vitte must be an object");
	}
	int protocol_version = json_object_get(document, vitte_protocol, "protocolVersion");
	if (protocol_version >= 0) {
		long long requested_version;
		if (!json_number_i64(document, protocol_version, &requested_version)) {
			return send_error(server, document, id, -32602,
				"experimental.vitte.protocolVersion must be an integer");
		}
		if (requested_version != 1) {
			return send_error(server, document, id, -32004,
				"Unsupported Vitte LSP protocol version; supported version is 1");
		}
		server->protocol_negotiated = true;
	}
	server->position_encoding = choose_position_encoding(server, document, params);
	set_workspace(server, document, params);
	server->initialized = true;
	server->state = SERVER_RUNNING;
	struct buffer result = {0};
	buffer_string(&result, "{\"capabilities\":{\"positionEncoding\":");
	buffer_json_string(&result, server->position_encoding, strlen(server->position_encoding));
	buffer_string(&result, ",\"textDocumentSync\":{\"openClose\":true,\"change\":1,\"save\":{\"includeText\":true}},"
		"\"documentFormattingProvider\":true,\"documentRangeFormattingProvider\":true,"
		"\"documentOnTypeFormattingProvider\":{\"firstTriggerCharacter\":\"\\n\"},"
		"\"completionProvider\":{\"triggerCharacters\":[\".\",\":\",\"#\"],\"resolveProvider\":true},"
		"\"hoverProvider\":true,"
		"\"signatureHelpProvider\":{\"triggerCharacters\":[\"(\",\",\"]},"
		"\"definitionProvider\":true,\"declarationProvider\":true,\"typeDefinitionProvider\":true,"
		"\"referencesProvider\":true,"
		"\"documentHighlightProvider\":true,"
		"\"documentLinkProvider\":{\"resolveProvider\":false},"
		"\"foldingRangeProvider\":true,\"selectionRangeProvider\":true,"
		"\"inlayHintProvider\":{\"resolveProvider\":false},"
		"\"renameProvider\":{\"prepareProvider\":true},"
		"\"documentSymbolProvider\":true,"
		"\"semanticTokensProvider\":{\"legend\":{\"tokenTypes\":[\"namespace\",\"type\",\"function\",\"variable\",\"property\",\"keyword\",\"string\",\"number\",\"comment\"],"
		"\"tokenModifiers\":[\"declaration\",\"readonly\"]},\"full\":true},"
		"\"workspace\":{\"workspaceFolders\":{\"supported\":true,\"changeNotifications\":true},"
		"\"fileOperations\":{\"didCreate\":[{\"scheme\":\"file\",\"pattern\":{\"glob\":\"**/*\"}}],"
		"\"didRename\":[{\"scheme\":\"file\",\"pattern\":{\"glob\":\"**/*\"}}],"
		"\"didDelete\":[{\"scheme\":\"file\",\"pattern\":{\"glob\":\"**/*\"}}]} }},"
		"\"experimental\":{\"vitte\":{\"protocolVersion\":1,"
		"\"transport\":\"json-rpc-2.0-content-length\","
		"\"capabilities\":[\"diagnostics\",\"formatting\",\"hover\","
		"\"completion\",\"completionResolve\",\"signatureHelp\",\"definition\","
		"\"rangeFormatting\",\"onTypeFormatting\","
		"\"declaration\",\"typeDefinition\",\"references\",\"documentHighlight\","
		"\"documentLinks\",\"foldingRanges\",\"selectionRanges\",\"inlayHints\","
		"\"rename\",\"documentSymbols\",\"typeInformation\",\"semanticTokens\","
		"\"semanticSnapshot\",\"statistics\"],\"negotiated\":");
	buffer_string(&result, server->protocol_negotiated ? "true}}," : "false}},");
	buffer_string(&result, "\"serverInfo\":{\"name\":\"vitte-lsp\",\"version\":");
	buffer_json_string(&result, VERSION, strlen(VERSION));
	buffer_string(&result, "}}");
	if (result.failed) { free(result.data); return false; }
	bool sent = send_response(server, document, id, result.data);
	free(result.data);
	return sent;
}

static void
document_end_position(const struct server *server, const struct document *document,
		long long *line_number, long long *character)
{
	size_t line_start = 0;
	*line_number = 0;
	for (size_t i = 0; i < document->text_length; ++i) {
		if (document->text[i] == '\r' || document->text[i] == '\n') {
			if (document->text[i] == '\r' && i + 1 < document->text_length
					&& document->text[i + 1] == '\n') ++i;
			++*line_number;
			line_start = i + 1;
		}
	}
	long long result = 0;
	for (size_t offset = line_start; offset < document->text_length;) {
		size_t width = 0;
		uint32_t rune = utf8_rune((const unsigned char *)document->text + offset,
			document->text_length - offset, &width);
		if (!width) break;
		if (strcmp(server->position_encoding, "utf-8") == 0) result += (long long)width;
		else if (strcmp(server->position_encoding, "utf-32") == 0) ++result;
		else result += rune > 0xffff ? 2 : 1;
		offset += width;
	}
	*character = result;
}

static bool
formatting_request(struct server *server, const struct json_document *document,
		int id, int params)
{
	int text_document = json_object_get(document, params, "textDocument");
	char *uri = token_string(document, text_document, "uri");
	if (!uri) return send_error(server, document, id, -32602,
		"textDocument/formatting requires textDocument.uri");
	struct document *open = find_document(server, uri);
	if (!open) {
		free(uri);
		return send_response(server, document, id, "[]");
	}
	char *formatted = NULL;
	size_t formatted_length = 0;
	int status = vitte_format_source(uri, open->text, open->text_length,
		&formatted, &formatted_length);
	free(uri);
	if (status != 0) {
		log_message("formatting refused for invalid document (status %d)", status);
		free(formatted);
		return send_response(server, document, id, "[]");
	}
	if (formatted_length == open->text_length
			&& memcmp(formatted, open->text, formatted_length) == 0) {
		free(formatted);
		return send_response(server, document, id, "[]");
	}
	long long end_line, end_character;
	document_end_position(server, open, &end_line, &end_character);
	struct buffer edits = {0};
	buffer_format(&edits, "[{\"range\":{\"start\":{\"line\":0,\"character\":0},"
		"\"end\":{\"line\":%lld,\"character\":%lld}},\"newText\":",
		end_line, end_character);
	buffer_json_string(&edits, formatted, formatted_length);
	buffer_string(&edits, "}]");
	free(formatted);
	if (edits.failed) { free(edits.data); return false; }
	bool sent = send_response(server, document, id, edits.data);
	free(edits.data);
	return sent;
}

static int
analysis_occurrences(const struct document *document)
{
	return document->analysis_valid
		? json_object_get(&document->analysis, document->analysis.root,
			"occurrences") : -1;
}

static int
analysis_symbols(const struct document *document)
{
	return document->analysis_valid
		? json_object_get(&document->analysis, document->analysis.root,
			"symbols") : -1;
}

static bool
token_bool(const struct json_document *document, int token)
{
	return token >= 0 && document->tokens[token].kind == JSON_TRUE;
}

static long long
token_i64_or(const struct json_document *document, int token, long long fallback)
{
	long long value = 0;
	return json_number_i64(document, token, &value) ? value : fallback;
}

static const char *
raw_or_null(const struct json_document *document, int token, size_t *length)
{
	const char *raw = json_raw(document, token, length);
	if (raw) return raw;
	*length = 4;
	return "null";
}

static void
buffer_raw_token(struct buffer *buffer, const struct json_document *document,
	int token)
{
	size_t length = 0;
	const char *raw = raw_or_null(document, token, &length);
	buffer_append(buffer, raw, length);
}

static char *
analysis_path_to_uri(const struct server *server, const char *path)
{
	if (!path || !*path) return NULL;
	for (size_t index = 0; index < server->document_count; ++index) {
		const struct document *document = &server->documents[index];
		if (document->open && document->source_path
				&& strcmp(document->source_path, path) == 0)
			return strdup(document->uri);
	}
	if (path[0] == '/') return path_to_uri(path);
	char *base = server->workspace_path
		? strdup(server->workspace_path) : getcwd(NULL, 0);
	char *absolute = base ? path_join(base, path) : NULL;
	free(base);
	char *uri = absolute ? path_to_uri(absolute) : NULL;
	free(absolute);
	return uri;
}

static struct document *
document_for_analysis_path(struct server *server, const char *path)
{
	for (size_t i = 0; i < server->document_count; ++i) {
		struct document *document = &server->documents[i];
		if (!document->open) continue;
		if (document->source_path && strcmp(document->source_path, path) == 0)
			return document;
		bool matches = document->path && strcmp(document->path, path) == 0;
		if (!matches && document->path) {
			char *canonical = vfs_path_canonicalize(path);
			matches = canonical && strcmp(document->path, canonical) == 0;
			free(canonical);
		}
		if (matches) return document;
	}
	return NULL;
}

static long long
utf8_units(const char *text, const char *encoding)
{
	long long units = 0;
	size_t length = strlen(text), offset = 0;
	while (offset < length) {
		size_t width = 0;
		uint32_t rune = utf8_rune((const unsigned char *)text + offset,
			length - offset, &width);
		if (!width) break;
		if (strcmp(encoding, "utf-8") == 0) units += (long long)width;
		else if (strcmp(encoding, "utf-32") == 0) ++units;
		else units += rune > 0xffff ? 2 : 1;
		offset += width;
	}
	return units;
}

static bool
analysis_location(const struct server *server, const struct json_document *analysis,
	int location, char **uri, long long *line, long long *character)
{
	if (location < 0 || analysis->tokens[location].kind != JSON_OBJECT) return false;
	char *path = token_string(analysis, location, "path");
	if (!path) return false;
	*uri = analysis_path_to_uri(server, path);
	free(path);
	*line = token_i64_or(analysis, token_field(analysis, location, "line"), -1);
	*character = token_i64_or(analysis,
		token_field(analysis, location, "character"), -1);
	return *uri && *line >= 0 && *character >= 0;
}

static long long
analysis_client_character(const struct server *server,
	const struct json_document *analysis, int location, const char *name)
{
	char *path = token_string(analysis, location, "path");
	long long line = token_i64_or(analysis,
		token_field(analysis, location, "line"), -1);
	long long character = token_i64_or(analysis,
		token_field(analysis, location, "character"), -1);
	struct document *open = path ? document_for_analysis_path((struct server *)server,
		path) : NULL;
	long long result = character;
	if (open && line >= 0 && character >= 0)
		result = compiler_column_to_client(server, open, line + 1, character + 1);
	free(path);
	if (name && strcmp(server->position_encoding, "utf-8") == 0
			&& !open) return result;
	return result;
}

static void
append_lsp_range(struct buffer *buffer, const struct server *server,
	const struct json_document *analysis, int location, const char *name)
{
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!analysis_location(server, analysis, location, &uri, &line, &character)) {
		buffer_string(buffer, "{\"start\":{\"line\":0,\"character\":0},"
			"\"end\":{\"line\":0,\"character\":0}}");
		free(uri);
		return;
	}
	long long start = analysis_client_character(server, analysis, location, name);
	long long length = name ? utf8_units(name, server->position_encoding) : 0;
	buffer_format(buffer, "{\"start\":{\"line\":%lld,\"character\":%lld},"
		"\"end\":{\"line\":%lld,\"character\":%lld}}",
		line, start, line, start + length);
	free(uri);
}

static bool
analysis_location_in_document(const struct server *server,
	const struct document *document, const struct json_document *analysis,
	int location)
{
	char *path = token_string(analysis, location, "path");
	bool same = path && document->source_path
		&& strcmp(path, document->source_path) == 0;
	if (!same && path && document->path) {
		char *canonical = vfs_path_canonicalize(path);
		same = canonical && strcmp(canonical, document->path) == 0;
		free(canonical);
	}
	free(path);
	(void)server;
	return same;
}

static int
occurrence_at_position(const struct server *server, const struct document *document,
	long long line, long long character)
{
	const struct json_document *analysis = &document->analysis;
	int occurrences = analysis_occurrences(document);
	if (occurrences < 0 || analysis->tokens[occurrences].kind != JSON_ARRAY) return -1;
	for (int item = analysis->tokens[occurrences].first_child; item >= 0;
			item = analysis->tokens[item].next_sibling) {
		int location = token_field(analysis, item, "location");
		if (!analysis_location_in_document(server, document, analysis, location)) continue;
		long long occurrence_line = token_i64_or(analysis,
			token_field(analysis, location, "line"), -1);
		long long occurrence_column = token_i64_or(analysis,
			token_field(analysis, location, "character"), -1);
		if (occurrence_line != line || occurrence_column < 0) continue;
		char *name = token_string(analysis, item, "name");
		if (!name) continue;
		long long start = analysis_client_character(server, analysis, location, name);
		long long end = start + utf8_units(name, server->position_encoding);
		free(name);
		if (character >= start && character < end) return item;
	}
	return -1;
}

static bool
request_document_position(struct server *server,
	const struct json_document *request, int params, struct document **document,
	char **uri, long long *line, long long *character)
{
	int text_document = token_field(request, params, "textDocument");
	*uri = token_string(request, text_document, "uri");
	int position = token_field(request, params, "position");
	if (!*uri || position < 0
			|| !token_integer(request, position, "line", line)
			|| !token_integer(request, position, "character", character)) {
		free(*uri);
		*uri = NULL;
		return false;
	}
	*document = find_document(server, *uri);
	return *document != NULL;
}

static bool
request_position_params_valid(const struct json_document *request, int params)
{
	if (params < 0 || request->tokens[params].kind != JSON_OBJECT) return false;
	int text_document = token_field(request, params, "textDocument");
	if (text_document < 0 || request->tokens[text_document].kind != JSON_OBJECT)
		return false;
	char *uri = token_string(request, text_document, "uri");
	bool uri_valid = uri && uri[0];
	free(uri);
	if (!uri_valid) return false;
	int position = token_field(request, params, "position");
	if (position < 0 || request->tokens[position].kind != JSON_OBJECT) return false;
	long long line = -1, character = -1;
	return token_integer(request, position, "line", &line)
		&& token_integer(request, position, "character", &character)
		&& line >= 0 && character >= 0;
}

static bool
hover_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	if (!request_position_params_valid(request, params))
		return send_error(server, request, id, -32602,
			"hover requires textDocument.uri and non-negative position coordinates");
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	statistics_add(&server->semantic_requests, 1);
	int occurrence = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	if (occurrence < 0) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	const struct json_document *analysis = &document->analysis;
	char *name = token_string(analysis, occurrence, "name");
	char *kind = token_string(analysis, occurrence, "kind");
	int type = token_field(analysis, occurrence, "type");
	char *display = token_string(analysis, type, "display");
	struct buffer result = {0};
	buffer_string(&result, "{\"contents\":{\"kind\":\"markdown\",\"value\":");
	struct buffer markdown = {0};
	buffer_string(&markdown, "```vitte\n");
	buffer_string(&markdown, name ? name : "symbol");
	buffer_string(&markdown, " : ");
	buffer_string(&markdown, display ? display : kind ? kind : "unknown type");
	buffer_string(&markdown, "\n```");
	buffer_json_string(&result, markdown.data ? markdown.data : "", markdown.length);
	int location = token_field(analysis, occurrence, "location");
	buffer_string(&result, "},\"range\":");
	append_lsp_range(&result, server, analysis, location, name);
	buffer_string(&result, "}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(markdown.data); free(result.data); free(name); free(kind); free(display); free(uri);
	return sent;
}

static bool
definition_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "[]");
	}
	statistics_add(&server->semantic_requests, 1);
	int occurrence = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	if (occurrence < 0) {
		free(uri);
		return send_response(server, request, id, "[]");
	}
	const struct json_document *analysis = &document->analysis;
	int definition = token_field(analysis, occurrence, "definition");
	char *target_uri = NULL;
	long long target_line = 0, target_character = 0;
	char *name = token_string(analysis, occurrence, "name");
	if (!analysis_location(server, analysis, definition, &target_uri,
			&target_line, &target_character)) {
		free(uri); free(name);
		return send_response(server, request, id, "[]");
	}
	long long client_character = analysis_client_character(server, analysis,
		definition, name);
	long long length = name ? utf8_units(name, server->position_encoding) : 0;
	struct buffer result = {0};
	buffer_format(&result, "[{\"uri\":");
	buffer_json_string(&result, target_uri, strlen(target_uri));
	buffer_format(&result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
		"\"end\":{\"line\":%lld,\"character\":%lld}}}]",
		target_line, client_character, target_line, client_character + length);
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(target_uri); free(name); free(uri);
	return sent;
}

static bool
type_display_matches(const char *candidate, const char *display)
{
	if (!candidate || !display || !*candidate || !*display) return false;
	if (strcmp(candidate, display) == 0) return true;
	const char *candidate_tail = strrchr(candidate, ':');
	const char *display_tail = strrchr(display, ':');
	if (candidate_tail) candidate_tail += candidate_tail[1] == ':' ? 2 : 1;
	else candidate_tail = candidate;
	if (display_tail) display_tail += display_tail[1] == ':' ? 2 : 1;
	else display_tail = display;
	if (strcmp(candidate_tail, display_tail) == 0) return true;
	const char *candidate_word = strrchr(candidate_tail, ' ');
	const char *display_word = strrchr(display_tail, ' ');
	return strcmp(candidate_word ? candidate_word + 1 : candidate_tail,
		display_word ? display_word + 1 : display_tail) == 0;
}

static bool same_occurrence_symbol(const struct json_document *analysis,
	int left, int right);
static bool document_offset_at_position(const struct server *server,
	const struct document *document, long long line_number,
	long long character, size_t *out_offset);
static void position_at_offset(const struct server *server,
	const struct document *document, size_t offset,
	long long *line, long long *character);

static bool
append_type_definition(struct server *server, const char *display,
	struct buffer *result, bool *comma)
{
	if (!display || !*display) return false;
	char *selected_uri = NULL;
	char *selected_name = NULL;
	long long selected_line = -1, selected_character = -1;
	bool ambiguous = false;
	for (size_t d = 0; d < server->document_count; ++d) {
		struct document *candidate_document = &server->documents[d];
		if (!candidate_document->analysis_valid) continue;
		int symbols = analysis_symbols(candidate_document);
		for (int symbol = symbols >= 0
				&& candidate_document->analysis.tokens[symbols].kind == JSON_ARRAY
				? candidate_document->analysis.tokens[symbols].first_child : -1;
				symbol >= 0; symbol = candidate_document->analysis.tokens[symbol].next_sibling) {
			if (!json_string_equals(&candidate_document->analysis,
					token_field(&candidate_document->analysis, symbol, "kind"), "type")) continue;
			char *name = token_string(&candidate_document->analysis, symbol, "name");
			char *qualified = token_string(&candidate_document->analysis, symbol, "qualifiedName");
			int declared_type = token_field(&candidate_document->analysis, symbol, "type");
			char *declared_display = json_string_copy(&candidate_document->analysis,
				token_field(&candidate_document->analysis, declared_type, "display"));
			bool match = type_display_matches(name, display)
				|| type_display_matches(qualified, display)
				|| type_display_matches(declared_display, display);
			free(name); free(qualified); free(declared_display);
			if (!match) continue;
			int location = token_field(&candidate_document->analysis, symbol, "location");
			char *target_uri = NULL;
			long long line = 0, character = 0;
			char *symbol_name = token_string(&candidate_document->analysis, symbol, "name");
			if (!analysis_location(server, &candidate_document->analysis, location,
					&target_uri, &line, &character)) {
				free(target_uri);
				free(symbol_name);
				continue;
			}
			character = analysis_client_character(server, &candidate_document->analysis,
				location, symbol_name);
			if (!selected_uri) {
				selected_uri = target_uri;
				selected_name = symbol_name;
				selected_line = line;
				selected_character = character;
			} else {
				if (strcmp(selected_uri, target_uri) != 0 || selected_line != line
						|| selected_character != character) ambiguous = true;
				free(symbol_name); free(target_uri);
			}
		}
	}
	if (ambiguous || !selected_uri || !selected_name) {
		free(selected_uri); free(selected_name);
		return false;
	}
	if (*comma) buffer_string(result, ",");
	*comma = true;
	long long length = utf8_units(selected_name, server->position_encoding);
	buffer_string(result, "{\"uri\":");
	buffer_json_string(result, selected_uri, strlen(selected_uri));
	buffer_format(result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
		"\"end\":{\"line\":%lld,\"character\":%lld}}}",
		selected_line, selected_character, selected_line, selected_character + length);
	free(selected_uri); free(selected_name);
	return true;
}

static bool
type_definition_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "[]");
	}
	statistics_add(&server->semantic_requests, 1);
	int occurrence = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	if (occurrence >= 0) {
		const struct json_document *analysis = &document->analysis;
		if (json_string_equals(analysis, token_field(analysis, occurrence, "kind"), "type")) {
			int definition = token_field(analysis, occurrence, "definition");
			char *target_uri = NULL;
			long long target_line = 0, target_character = 0;
			char *name = token_string(analysis, occurrence, "name");
			if (analysis_location(server, analysis, definition, &target_uri,
					&target_line, &target_character)) {
				target_character = analysis_client_character(server, analysis, definition, name);
				long long length = name ? utf8_units(name, server->position_encoding) : 0;
				buffer_string(&result, "{\"uri\":");
				buffer_json_string(&result, target_uri, strlen(target_uri));
				buffer_format(&result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
					"\"end\":{\"line\":%lld,\"character\":%lld}}}", target_line,
					target_character, target_line, target_character + length);
				comma = true;
			}
			free(name); free(target_uri);
		} else {
			int type = token_field(analysis, occurrence, "type");
			for (unsigned depth = 0; type >= 0 && depth < 8; ++depth) {
				char *display = json_string_copy(analysis, token_field(analysis, type, "display"));
				if (display) (void)append_type_definition(server, display, &result, &comma);
				free(display);
				if (comma) break;
				const char *links[] = { "underlying", "referent", "element" };
				int next = -1;
				for (size_t link = 0; link < sizeof(links) / sizeof(links[0]); ++link) {
					next = token_field(analysis, type, links[link]);
					if (next >= 0 && analysis->tokens[next].kind == JSON_OBJECT) break;
					next = -1;
				}
				type = next;
			}
		}
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(uri);
	return sent;
}

static bool
document_highlight_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "[]");
	}
	int target = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	if (target >= 0) {
		int occurrences = analysis_occurrences(document);
		for (int item = occurrences >= 0
				&& document->analysis.tokens[occurrences].kind == JSON_ARRAY
				? document->analysis.tokens[occurrences].first_child : -1;
				item >= 0; item = document->analysis.tokens[item].next_sibling) {
			if (!same_occurrence_symbol(&document->analysis, target, item)) continue;
			int location = token_field(&document->analysis, item, "location");
			if (!analysis_location_in_document(server, document, &document->analysis, location)) continue;
			char *name = token_string(&document->analysis, item, "name");
			char *path = token_string(&document->analysis, location, "path");
			long long item_line = token_i64_or(&document->analysis,
				token_field(&document->analysis, location, "line"), -1);
			if (item_line < 0 || !name || !path) { free(name); free(path); continue; }
			long long start = analysis_client_character(server, &document->analysis, location, name);
			long long length = utf8_units(name, server->position_encoding);
			if (comma) buffer_string(&result, ",");
			comma = true;
			buffer_format(&result, "{\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
				"\"end\":{\"line\":%lld,\"character\":%lld}},\"kind\":%d}",
				item_line, start, item_line, start + length,
				token_bool(&document->analysis, token_field(&document->analysis, item, "declaration")) ? 3 : 2);
			free(name); free(path);
		}
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(uri);
	return sent;
}

static void
append_range_offsets(struct buffer *result, const struct server *server,
	const struct document *document, size_t start, size_t end)
{
	long long start_line = 0, start_character = 0, end_line = 0, end_character = 0;
	position_at_offset(server, document, start, &start_line, &start_character);
	position_at_offset(server, document, end, &end_line, &end_character);
	buffer_format(result, "{\"start\":{\"line\":%lld,\"character\":%lld},"
		"\"end\":{\"line\":%lld,\"character\":%lld}}",
		start_line, start_character, end_line, end_character);
}

static bool
document_links_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	int imports = document && document->analysis_valid
		? token_field(&document->analysis, document->analysis.root, "imports") : -1;
	for (int item = imports >= 0 && document->analysis.tokens[imports].kind == JSON_ARRAY
			? document->analysis.tokens[imports].first_child : -1;
			item >= 0; item = document->analysis.tokens[item].next_sibling) {
		if (!token_bool(&document->analysis, token_field(&document->analysis, item, "resolved"))) continue;
		char *path = token_string(&document->analysis, item, "resolvedPath");
		int location = token_field(&document->analysis, item, "location");
		long long line = token_i64_or(&document->analysis,
			token_field(&document->analysis, location, "line"), -1);
		char *target = path ? analysis_path_to_uri(server, path) : NULL;
		free(path);
		if (!target || line < 0) { free(target); continue; }
		size_t start = 0;
		if (!document_offset_at_position(server, document, line, 0, &start)) {
			free(target);
			continue;
		}
		size_t end = start;
		while (end < document->text_length && document->text[end] != '\n') ++end;
		if (end > start && document->text[end - 1] == '\r') --end;
		if (comma) buffer_string(&result, ",");
		comma = true;
		buffer_string(&result, "{\"range\":");
		append_range_offsets(&result, server, document, start, end);
		buffer_string(&result, ",\"target\":");
		buffer_json_string(&result, target, strlen(target));
		buffer_string(&result, "}");
		free(target);
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

struct fold_frame {
	long long start_line;
	long long child_indent;
};

static bool
folding_range_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	struct fold_frame *stack = NULL;
	size_t depth = 0, capacity = 0;
	long long previous_line = -1, previous_indent = -1;
	long long line_number = 0;
	size_t line_start = 0;
	if (document) while (line_start <= document->text_length) {
		size_t line_end = line_start;
		while (line_end < document->text_length && document->text[line_end] != '\n') ++line_end;
		size_t content_end = line_end;
		if (content_end > line_start && document->text[content_end - 1] == '\r') --content_end;
		size_t cursor = line_start;
		long long indent = 0;
		while (cursor < content_end && (document->text[cursor] == ' '
				|| document->text[cursor] == '\t')) {
			indent += document->text[cursor] == '\t' ? 4 : 1;
			++cursor;
		}
		bool blank = cursor == content_end;
		if (!blank) {
			while (depth > 0 && indent < stack[depth - 1].child_indent) {
				struct fold_frame frame = stack[--depth];
				long long end_line = line_number - 1;
				if (end_line > frame.start_line) {
					if (comma) buffer_string(&result, ",");
					comma = true;
					buffer_format(&result, "{\"startLine\":%lld,\"endLine\":%lld}",
						frame.start_line, end_line);
				}
			}
			if (previous_line >= 0 && indent > previous_indent) {
				if (depth == capacity) {
					size_t next = capacity ? capacity * 2 : 16;
					struct fold_frame *grown = next > SIZE_MAX / sizeof(*stack)
						? NULL : realloc(stack, next * sizeof(*stack));
					if (!grown) { result.failed = true; break; }
					stack = grown;
					capacity = next;
				}
				stack[depth++] = (struct fold_frame){ previous_line, indent };
			}
			previous_line = line_number;
			previous_indent = indent;
		}
		if (line_end == document->text_length) break;
		line_start = line_end + 1;
		++line_number;
	}
	if (document) {
		while (depth > 0) {
			struct fold_frame frame = stack[--depth];
			if (previous_line > frame.start_line) {
				if (comma) buffer_string(&result, ",");
				comma = true;
				buffer_format(&result, "{\"startLine\":%lld,\"endLine\":%lld}",
					frame.start_line, previous_line);
			}
		}
	}
	free(stack);
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

static bool
identifier_byte(unsigned char c)
{
	return isalnum(c) || c == '_' || c >= 0x80;
}

static bool
selection_range_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	int positions = token_field(request, params, "positions");
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	if (!document || positions < 0 || request->tokens[positions].kind != JSON_ARRAY) {
		buffer_string(&result, "]");
		bool sent = send_response(server, request, id, result.data);
		free(result.data);
		return sent;
	}
	for (int item = positions >= 0 && request->tokens[positions].kind == JSON_ARRAY
			? request->tokens[positions].first_child : -1;
			item >= 0; item = request->tokens[item].next_sibling) {
		long long line = -1, character = -1;
		size_t offset = 0;
		if (!document || !token_integer(request, item, "line", &line)
				|| !token_integer(request, item, "character", &character)
				|| line < 0 || character < 0
				|| !document_offset_at_position(server, document, line, character, &offset)) continue;
		size_t line_start = offset;
		while (line_start > 0 && document->text[line_start - 1] != '\n') --line_start;
		size_t line_end = offset;
		while (line_end < document->text_length && document->text[line_end] != '\n') ++line_end;
		if (line_end > line_start && document->text[line_end - 1] == '\r') --line_end;
		size_t token_start = offset, token_end = offset;
		if (offset < document->text_length && identifier_byte((unsigned char)document->text[offset])) {
			while (token_start > line_start && identifier_byte((unsigned char)document->text[token_start - 1])) --token_start;
			while (token_end < line_end && identifier_byte((unsigned char)document->text[token_end])) ++token_end;
		} else if (offset > line_start && identifier_byte((unsigned char)document->text[offset - 1])) {
			token_start = offset - 1;
			token_end = offset;
			while (token_start > line_start && identifier_byte((unsigned char)document->text[token_start - 1])) --token_start;
			while (token_end < line_end && identifier_byte((unsigned char)document->text[token_end])) ++token_end;
		}
		if (comma) buffer_string(&result, ",");
		comma = true;
		if (token_start < token_end) {
			buffer_string(&result, "{\"range\":");
			append_range_offsets(&result, server, document, token_start, token_end);
			buffer_string(&result, ",\"parent\":{\"range\":");
			append_range_offsets(&result, server, document, line_start, line_end);
			buffer_string(&result, ",\"parent\":{\"range\":");
			append_range_offsets(&result, server, document, 0, document->text_length);
			buffer_string(&result, "}}}");
		} else {
			buffer_string(&result, "{\"range\":");
			append_range_offsets(&result, server, document, line_start, line_end);
			buffer_string(&result, ",\"parent\":{\"range\":");
			append_range_offsets(&result, server, document, 0, document->text_length);
			buffer_string(&result, "}}");
		}
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

static bool
inlay_hint_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	int range = token_field(request, params, "range");
	int start = token_field(request, range, "start");
	int end = token_field(request, range, "end");
	long long start_line = 0, start_character = 0, end_line = LLONG_MAX, end_character = LLONG_MAX;
	(void)token_integer(request, start, "line", &start_line);
	(void)token_integer(request, start, "character", &start_character);
	(void)token_integer(request, end, "line", &end_line);
	(void)token_integer(request, end, "character", &end_character);
	size_t range_start = 0, range_end = document ? document->text_length : 0;
	if (!document || start_line < 0 || start_character < 0 || end_line < start_line
			|| !document_offset_at_position(server, document, start_line, start_character, &range_start)
			|| !document_offset_at_position(server, document, end_line, end_character, &range_end)) {
		return send_response(server, request, id, "[]");
	}
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	int occurrences = document->analysis_valid ? analysis_occurrences(document) : -1;
	for (int item = occurrences >= 0 && document->analysis.tokens[occurrences].kind == JSON_ARRAY
			? document->analysis.tokens[occurrences].first_child : -1;
			item >= 0; item = document->analysis.tokens[item].next_sibling) {
		if (!token_bool(&document->analysis, token_field(&document->analysis, item, "declaration"))
				|| !json_string_equals(&document->analysis,
					token_field(&document->analysis, item, "kind"), "variable")) continue;
		int location = token_field(&document->analysis, item, "location");
		if (!analysis_location_in_document(server, document, &document->analysis, location)) continue;
		char *name = token_string(&document->analysis, item, "name");
		char *path = token_string(&document->analysis, location, "path");
		char *display = json_string_copy(&document->analysis,
			token_field(&document->analysis, token_field(&document->analysis, item, "type"), "display"));
		long long line = token_i64_or(&document->analysis,
			token_field(&document->analysis, location, "line"), -1);
		if (!name || !path || !display || line < 0) { free(name); free(path); free(display); continue; }
		long long character = analysis_client_character(server, &document->analysis, location, name);
		long long after_character = character + utf8_units(name, server->position_encoding);
		size_t name_end = 0;
		if (!document_offset_at_position(server, document, line, after_character, &name_end)
				|| name_end < range_start || name_end > range_end) {
			free(name); free(path); free(display); continue;
		}
		size_t probe = name_end;
		while (probe < document->text_length && (document->text[probe] == ' '
				|| document->text[probe] == '\t')) ++probe;
		if (probe < document->text_length && document->text[probe] == ':') {
			free(name); free(path); free(display); continue;
		}
		if (comma) buffer_string(&result, ",");
		comma = true;
		buffer_format(&result, "{\"position\":{\"line\":%lld,\"character\":%lld},\"label\":",
			line, after_character);
		struct buffer label = {0};
		buffer_string(&label, ": ");
		buffer_string(&label, display);
		buffer_json_string(&result, label.data ? label.data : "", label.length);
		buffer_string(&result, ",\"kind\":1,\"paddingLeft\":true}");
		free(label.data); free(name); free(path); free(display);
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

static bool
same_occurrence_symbol(const struct json_document *analysis, int left, int right)
{
	int left_stable = token_field(analysis, left, "stableId");
	int right_stable = token_field(analysis, right, "stableId");
	if (left_stable >= 0 && right_stable >= 0
			&& analysis->tokens[left_stable].kind == JSON_STRING
			&& analysis->tokens[right_stable].kind == JSON_STRING) {
		const struct json_token *a = &analysis->tokens[left_stable];
		const struct json_token *b = &analysis->tokens[right_stable];
		return a->string_length == b->string_length
			&& memcmp(a->string, b->string, a->string_length) == 0;
	}
	int left_id = token_field(analysis, left, "symbolId");
	int right_id = token_field(analysis, right, "symbolId");
	if (left_id >= 0 && right_id >= 0
			&& analysis->tokens[left_id].kind == JSON_NUMBER
			&& analysis->tokens[right_id].kind == JSON_NUMBER) {
		size_t left_length = 0, right_length = 0;
		const char *left_raw = json_raw(analysis, left_id, &left_length);
		const char *right_raw = json_raw(analysis, right_id, &right_length);
		return left_length == right_length && left_raw && right_raw
			&& memcmp(left_raw, right_raw, left_length) == 0;
	}
	char *left_name = token_string(analysis, left, "name");
	char *right_name = token_string(analysis, right, "name");
	int left_definition = token_field(analysis, left, "definition");
	int right_definition = token_field(analysis, right, "definition");
	char *left_path = token_string(analysis, left_definition, "path");
	char *right_path = token_string(analysis, right_definition, "path");
	bool same = left_name && right_name && left_path && right_path
		&& strcmp(left_name, right_name) == 0 && strcmp(left_path, right_path) == 0
		&& token_i64_or(analysis, token_field(analysis, left_definition, "line"), -1)
			== token_i64_or(analysis, token_field(analysis, right_definition, "line"), -2)
		&& token_i64_or(analysis, token_field(analysis, left_definition, "character"), -1)
			== token_i64_or(analysis, token_field(analysis, right_definition, "character"), -2);
	free(left_name); free(right_name); free(left_path); free(right_path);
	return same;
}

static bool
same_occurrence_location(const struct json_document *analysis, int left, int right)
{
	int left_location = token_field(analysis, left, "location");
	int right_location = token_field(analysis, right, "location");
	char *left_path = token_string(analysis, left_location, "path");
	char *right_path = token_string(analysis, right_location, "path");
	bool same = left_path && right_path && strcmp(left_path, right_path) == 0
		&& token_i64_or(analysis, token_field(analysis, left_location, "line"), -1)
			== token_i64_or(analysis, token_field(analysis, right_location, "line"), -2)
		&& token_i64_or(analysis,
			token_field(analysis, left_location, "character"), -1)
			== token_i64_or(analysis,
				token_field(analysis, right_location, "character"), -2);
	free(left_path); free(right_path);
	return same;
}

static bool
references_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "[]");
	}
	statistics_add(&server->semantic_requests, 1);
	int target = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	int context = token_field(request, params, "context");
	bool include_declaration = token_bool(request,
		token_field(request, context, "includeDeclaration"));
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	if (target >= 0) {
		const struct json_document *analysis = &document->analysis;
		int occurrences = analysis_occurrences(document);
		for (int item = analysis->tokens[occurrences].first_child; item >= 0;
				item = analysis->tokens[item].next_sibling) {
			if (!same_occurrence_symbol(analysis, target, item)
					|| (!include_declaration && token_bool(analysis,
						token_field(analysis, item, "declaration")))) continue;
			bool duplicate = false;
			for (int previous = analysis->tokens[occurrences].first_child;
					previous >= 0 && previous != item;
					previous = analysis->tokens[previous].next_sibling) {
				if (same_occurrence_symbol(analysis, target, previous)
						&& same_occurrence_location(analysis, previous, item)) {
					duplicate = true;
					break;
				}
			}
			if (duplicate) continue;
			int location = token_field(analysis, item, "location");
			char *target_uri = NULL;
			long long target_line = 0, target_character = 0;
			char *name = token_string(analysis, item, "name");
			if (!analysis_location(server, analysis, location, &target_uri,
					&target_line, &target_character)) {
				free(name);
				continue;
			}
			if (comma) buffer_string(&result, ",");
			comma = true;
			long long client_character = analysis_client_character(server,
				analysis, location, name);
			long long length = name ? utf8_units(name, server->position_encoding) : 0;
			buffer_string(&result, "{\"uri\":");
			buffer_json_string(&result, target_uri, strlen(target_uri));
			buffer_format(&result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
				"\"end\":{\"line\":%lld,\"character\":%lld}}}",
				target_line, client_character, target_line, client_character + length);
			free(name); free(target_uri);
		}
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(uri);
	return sent;
}

static bool
type_information_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	statistics_add(&server->semantic_requests, 1);
	int occurrence = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	if (occurrence < 0) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	struct buffer result = {0};
	buffer_string(&result, "{\"schema\":\"vitte.semantic-type\",\"schemaVersion\":1,\"name\":");
	int name = token_field(&document->analysis, occurrence, "name");
	buffer_raw_token(&result, &document->analysis, name);
	buffer_string(&result, ",\"type\":");
	buffer_raw_token(&result, &document->analysis,
		token_field(&document->analysis, occurrence, "type"));
	buffer_string(&result, "}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(uri);
	return sent;
}

static bool
document_offset_at_position(const struct server *server,
	const struct document *document, long long line_number,
	long long character, size_t *out_offset)
{
	if (line_number < 0 || character < 0) return false;
	size_t offset = 0;
	long long line = 0;
	while (line < line_number) {
		while (offset < document->text_length && document->text[offset] != '\n')
			++offset;
		if (offset == document->text_length) return false;
		++offset;
		++line;
	}
	long long units = 0;
	while (offset < document->text_length && document->text[offset] != '\n'
			&& units < character) {
		size_t width = 0;
		uint32_t rune = utf8_rune((const unsigned char *)document->text + offset,
			document->text_length - offset, &width);
		if (!width) break;
		long long advance = strcmp(server->position_encoding, "utf-8") == 0
			? (long long)width : strcmp(server->position_encoding, "utf-32") == 0
				? 1 : rune > 0xffff ? 2 : 1;
		if (units + advance > character) break;
		units += advance;
		offset += width;
	}
	*out_offset = offset;
	return true;
}

static int
completion_kind(const char *kind)
{
	if (strcmp(kind, "function") == 0) return 3;
	if (strcmp(kind, "type") == 0) return 7;
	if (strcmp(kind, "field") == 0) return 5;
	if (strcmp(kind, "constant") == 0 || strcmp(kind, "global") == 0) return 21;
	return 6;
}

static void
position_at_offset(const struct server *server, const struct document *document,
	size_t offset, long long *line, long long *character)
{
	*line = 0;
	size_t line_start = 0;
	if (offset > document->text_length) offset = document->text_length;
	for (size_t i = 0; i < offset; ++i) {
		if (document->text[i] == '\n') {
			++*line;
			line_start = i + 1;
		}
	}
	*character = 0;
	for (size_t i = line_start; i < offset;) {
		size_t width = 0;
		uint32_t rune = utf8_rune((const unsigned char *)document->text + i,
			offset - i, &width);
		if (!width) break;
		if (strcmp(server->position_encoding, "utf-8") == 0)
			*character += (long long)width;
		else if (strcmp(server->position_encoding, "utf-32") == 0)
			++*character;
		else *character += rune > 0xffff ? 2 : 1;
		i += width;
	}
}

static bool
format_region_response(struct server *server, const struct json_document *request,
	int id, struct document *document, long long first_line, long long last_line)
{
	if (!document || first_line < 0 || last_line < first_line) return send_response(server, request, id, "[]");
	long long document_last_line = 0, document_last_character = 0;
	document_end_position(server, document, &document_last_line, &document_last_character);
	if (last_line > document_last_line) return send_response(server, request, id, "[]");
	size_t region_start = 0, region_end;
	if (!document_offset_at_position(server, document, first_line, 0, &region_start))
		return send_response(server, request, id, "[]");
	size_t end_line_start = 0;
	if (!document_offset_at_position(server, document, last_line, 0, &end_line_start))
		return send_response(server, request, id, "[]");
	region_end = end_line_start;
	while (region_end < document->text_length && document->text[region_end] != '\n') ++region_end;
	if (region_end > end_line_start && document->text[region_end - 1] == '\r') --region_end;
	char *formatted = NULL;
	size_t formatted_length = 0;
	int status = vitte_format_source(document->uri, document->text,
		document->text_length, &formatted, &formatted_length);
	if (status != 0 || !formatted) {
		free(formatted);
		return send_response(server, request, id, "[]");
	}
	size_t suffix_length = document->text_length - region_end;
	if (region_start > formatted_length || suffix_length > formatted_length - region_start
			|| memcmp(formatted, document->text, region_start) != 0
			|| memcmp(formatted + formatted_length - suffix_length,
				document->text + region_end, suffix_length) != 0) {
		free(formatted);
		return send_response(server, request, id, "[]");
	}
	size_t formatted_region_end = formatted_length - suffix_length;
	size_t original_region_length = region_end - region_start;
	size_t formatted_region_length = formatted_region_end - region_start;
	if (original_region_length == formatted_region_length
			&& memcmp(document->text + region_start, formatted + region_start,
				original_region_length) == 0) {
		free(formatted);
		return send_response(server, request, id, "[]");
	}
	long long end_line = 0, end_character = 0;
	position_at_offset(server, document, region_end, &end_line, &end_character);
	struct buffer edits = {0};
	buffer_format(&edits, "[{\"range\":{\"start\":{\"line\":%lld,\"character\":0},"
		"\"end\":{\"line\":%lld,\"character\":%lld}},\"newText\":",
		first_line, end_line, end_character);
	buffer_json_string(&edits, formatted + region_start, formatted_region_length);
	buffer_string(&edits, "}]");
	free(formatted);
	if (edits.failed) { free(edits.data); return false; }
	bool sent = send_response(server, request, id, edits.data);
	free(edits.data);
	return sent;
}

static bool
range_formatting_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	int range = token_field(request, params, "range");
	int start = token_field(request, range, "start");
	int end = token_field(request, range, "end");
	long long first_line = -1, last_line = -1;
	long long start_character = -1, end_character = -1;
	if (!token_integer(request, start, "line", &first_line)
			|| !token_integer(request, end, "line", &last_line)
			|| !token_integer(request, start, "character", &start_character)
			|| !token_integer(request, end, "character", &end_character))
		return send_response(server, request, id, "[]");
	if (start_character != 0 || first_line < 0 || last_line < first_line
			|| end_character < 0) return send_response(server, request, id, "[]");
	size_t requested_end = 0, line_start = 0;
	struct document *open = document;
	if (!open || !document_offset_at_position(server, open, last_line, end_character, &requested_end)
			|| !document_offset_at_position(server, open, last_line, 0, &line_start))
		return send_response(server, request, id, "[]");
	size_t line_end = line_start;
	while (line_end < open->text_length && open->text[line_end] != '\n') ++line_end;
	if (line_end > line_start && open->text[line_end - 1] == '\r') --line_end;
	if (requested_end < line_end) return send_response(server, request, id, "[]");
	return format_region_response(server, request, id, document, first_line, last_line);
}

static bool
on_type_formatting_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	int position = token_field(request, params, "position");
	long long line = -1, character = -1;
	if (!token_integer(request, position, "line", &line)
			|| !token_integer(request, position, "character", &character))
		return send_response(server, request, id, "[]");
	char *trigger = token_string(request, params, "ch");
	bool supported_trigger = trigger && strcmp(trigger, "\n") == 0;
	free(trigger);
	if (!supported_trigger) return send_response(server, request, id, "[]");
	long long first_line = line > 0 ? line - 1 : 0;
	return format_region_response(server, request, id, document, first_line, line);
}

static bool
name_already_emitted(char **names, size_t count, const char *name)
{
	for (size_t i = 0; i < count; ++i)
		if (strcmp(names[i], name) == 0) return true;
	return false;
}

static bool
completion_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "{\"isIncomplete\":false,\"items\":[]}");
	}
	statistics_add(&server->semantic_requests, 1);
	size_t offset = 0;
	if (!document_offset_at_position(server, document, line, character, &offset)) {
		free(uri);
		return send_response(server, request, id, "{\"isIncomplete\":false,\"items\":[]}");
	}
	size_t prefix_start = offset;
	while (prefix_start > 0) {
		unsigned char c = (unsigned char)document->text[prefix_start - 1];
		if (!(isalnum(c) || c == '_' || c >= 0x80)) break;
		--prefix_start;
	}
	size_t prefix_length = offset - prefix_start;
	bool member_completion = prefix_start > 0
		&& document->text[prefix_start - 1] == '.';
	int receiver_occurrence = -1;
	if (member_completion && document->analysis_valid) {
		size_t receiver_end = prefix_start - 1;
		while (receiver_end > 0
				&& isspace((unsigned char)document->text[receiver_end - 1]))
			--receiver_end;
		size_t receiver_start = receiver_end;
		while (receiver_start > 0) {
			unsigned char c = (unsigned char)document->text[receiver_start - 1];
			if (!(isalnum(c) || c == '_' || c >= 0x80)) break;
			--receiver_start;
		}
		if (receiver_start < receiver_end) {
			long long receiver_line = 0, receiver_character = 0;
			position_at_offset(server, document, receiver_start, &receiver_line,
				&receiver_character);
			receiver_occurrence = occurrence_at_position(server, document,
				receiver_line, receiver_character);
		}
	}
	struct buffer result = {0};
	buffer_string(&result, "{\"isIncomplete\":false,\"items\":[");
	bool comma = false;
	char **emitted = NULL;
	size_t emitted_count = 0, emitted_capacity = 0;
	int symbols = document->analysis_valid ? analysis_symbols(document) : -1;
	if (member_completion && receiver_occurrence >= 0) {
		int type = token_field(&document->analysis, receiver_occurrence, "type");
		int members = token_field(&document->analysis, type, "members");
		for (int member = members >= 0
				&& document->analysis.tokens[members].kind == JSON_ARRAY
				? document->analysis.tokens[members].first_child : -1;
				member >= 0; member = document->analysis.tokens[member].next_sibling) {
			char *name = token_string(&document->analysis, member, "name");
			char *detail = token_string(&document->analysis, member, "type");
			if (!name || strlen(name) < prefix_length
					|| memcmp(name, document->text + prefix_start, prefix_length) != 0) {
				free(name); free(detail); continue;
			}
			if (comma) buffer_string(&result, ",");
			comma = true;
			buffer_string(&result, "{\"label\":");
			buffer_json_string(&result, name, strlen(name));
			buffer_string(&result, ",\"kind\":5,\"data\":{\"vitte\":1}");
			if (detail) {
				buffer_string(&result, ",\"detail\":");
				buffer_json_string(&result, detail, strlen(detail));
			}
			buffer_string(&result, "}");
			free(name); free(detail);
		}
	} else if (!member_completion && symbols >= 0
			&& document->analysis.tokens[symbols].kind == JSON_ARRAY) {
		for (int symbol = document->analysis.tokens[symbols].first_child;
				symbol >= 0; symbol = document->analysis.tokens[symbol].next_sibling) {
			char *name = token_string(&document->analysis, symbol, "name");
			char *kind = token_string(&document->analysis, symbol, "kind");
			if (!name || !kind || strlen(name) < prefix_length
					|| memcmp(name, document->text + prefix_start, prefix_length) != 0
					|| name_already_emitted(emitted, emitted_count, name)) {
				free(name); free(kind);
				continue;
			}
			if (emitted_count == emitted_capacity) {
				size_t capacity = emitted_capacity ? emitted_capacity * 2 : 16;
				char **grown = capacity > SIZE_MAX / sizeof(*emitted) ? NULL
					: realloc(emitted, capacity * sizeof(*emitted));
				if (!grown) { free(name); free(kind); break; }
				emitted = grown;
				emitted_capacity = capacity;
			}
			emitted[emitted_count++] = strdup(name);
			if (!emitted[emitted_count - 1]) {
				--emitted_count;
				free(name); free(kind);
				break;
			}
			if (comma) buffer_string(&result, ",");
			comma = true;
			buffer_string(&result, "{\"label\":");
			buffer_json_string(&result, name, strlen(name));
			buffer_format(&result, ",\"kind\":%d", completion_kind(kind));
			buffer_string(&result, ",\"data\":{\"vitte\":1}");
			int type = token_field(&document->analysis, symbol, "type");
			char *display = token_string(&document->analysis, type, "display");
			if (display) {
				buffer_string(&result, ",\"detail\":");
				buffer_json_string(&result, display, strlen(display));
			}
			buffer_string(&result, "}");
			free(display); free(name); free(kind);
		}
	}
	for (size_t i = 0; i < emitted_count; ++i) free(emitted[i]);
	free(emitted);
	buffer_string(&result, "]}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(uri);
	return sent;
}

static bool
completion_resolve_request(const struct json_document *request, int id, int params)
{
	if (params < 0 || request->tokens[params].kind != JSON_OBJECT) {
		return send_error(NULL, request, id, -32602,
			"completionItem/resolve requires a CompletionItem");
	}
	int data = token_field(request, params, "data");
	long long marker = 0;
	bool ours = token_integer(request, data, "vitte", &marker) && marker == 1;
	if (!ours) {
		size_t raw_length = 0;
		const char *raw = json_raw(request, params, &raw_length);
		return raw && send_response(NULL, request, id, raw);
	}
	char *label = token_string(request, params, "label");
	char *detail = token_string(request, params, "detail");
	if (!label) {
		free(detail);
		return send_error(NULL, request, id, -32602,
			"completion item has no string label");
	}
	struct buffer markdown = {0}, result = {0};
	buffer_string(&markdown, "`");
	buffer_string(&markdown, label);
	buffer_string(&markdown, "`");
	if (detail && *detail) {
		buffer_string(&markdown, "\n\n");
		buffer_string(&markdown, detail);
	}
	buffer_string(&result, "{");
	bool comma = false;
	for (int key = request->tokens[params].first_child; key >= 0;) {
		int value = request->tokens[key].next_sibling;
		if (value < 0) break;
		if (!json_string_equals(request, key, "documentation")) {
			if (comma) buffer_string(&result, ",");
			size_t key_length = 0, value_length = 0;
			const char *raw_key = json_raw(request, key, &key_length);
			const char *raw_value = json_raw(request, value, &value_length);
			if (!raw_key || !raw_value) result.failed = true;
			else {
				buffer_append(&result, raw_key, key_length);
				buffer_string(&result, ":");
				buffer_append(&result, raw_value, value_length);
				comma = true;
			}
		}
		key = request->tokens[value].next_sibling;
	}
	if (comma) buffer_string(&result, ",");
	buffer_string(&result, "\"documentation\":{\"kind\":\"markdown\",\"value\":");
	buffer_json_string(&result, markdown.data ? markdown.data : "", markdown.length);
	buffer_string(&result, "}}");
	bool sent = !markdown.failed && !result.failed
		&& send_response(NULL, request, id, result.data);
	free(result.data); free(markdown.data); free(label); free(detail);
	return sent;
}

static bool
signature_help_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	statistics_add(&server->semantic_requests, 1);
	size_t cursor = 0;
	if (!document_offset_at_position(server, document, line, character, &cursor)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	size_t opens[256], depths = 0;
	unsigned active_parameters[256] = {0};
	bool in_string = false, escape = false, in_line_comment = false;
	for (size_t i = 0; i < cursor; ++i) {
		char c = document->text[i];
		if (in_line_comment) {
			if (c == '\n') in_line_comment = false;
			continue;
		}
		if (in_string) {
			if (escape) escape = false;
			else if (c == '\\') escape = true;
			else if (c == '"') in_string = false;
			continue;
		}
		if (c == '/' && i + 1 < cursor && document->text[i + 1] == '/') {
			in_line_comment = true;
			++i;
			continue;
		}
		if (c == '"') { in_string = true; continue; }
		if (c == '(' && depths < sizeof(opens) / sizeof(opens[0])) {
			opens[depths] = i;
			active_parameters[depths++] = 0;
		} else if (c == ')' && depths) {
			--depths;
		} else if (c == ',' && depths && active_parameters[depths - 1] < UINT_MAX) {
			++active_parameters[depths - 1];
		}
	}
	if (!depths) { free(uri); return send_response(server, request, id, "null"); }
	size_t open = opens[depths - 1], name_end = open;
	while (name_end > 0 && isspace((unsigned char)document->text[name_end - 1])) --name_end;
	size_t name_start = name_end;
	while (name_start > 0) {
		unsigned char c = (unsigned char)document->text[name_start - 1];
		if (!(isalnum(c) || c == '_' || c >= 0x80)) break;
		--name_start;
	}
	if (name_start == name_end) { free(uri); return send_response(server, request, id, "null"); }
	char *callee = strndup(document->text + name_start, name_end - name_start);
	const struct json_document *analysis = &document->analysis;
	int symbols = document->analysis_valid ? analysis_symbols(document) : -1;
	int selected = -1;
	if (callee && symbols >= 0 && analysis->tokens[symbols].kind == JSON_ARRAY) {
		for (int symbol = analysis->tokens[symbols].first_child; symbol >= 0;
				symbol = analysis->tokens[symbol].next_sibling) {
			char *name = token_string(analysis, symbol, "name");
			int type = token_field(analysis, symbol, "type");
			int function = token_field(analysis, type, "function");
			bool match = name && strcmp(name, callee) == 0 && function >= 0;
			free(name);
			if (match) { selected = symbol; break; }
		}
	}
	if (selected < 0) {
		free(callee); free(uri);
		return send_response(server, request, id, "null");
	}
	int function = token_field(analysis,
		token_field(analysis, selected, "type"), "function");
	int parameters = token_field(analysis, function, "parameters");
	char *return_type = token_string(analysis, function, "returnType");
	struct buffer label = {0}, parameter_json = {0}, result = {0};
	buffer_string(&label, callee);
	buffer_string(&label, "(");
	buffer_string(&parameter_json, "[");
	bool comma = false;
	unsigned parameter_count = 0;
	if (parameters >= 0 && analysis->tokens[parameters].kind == JSON_ARRAY) {
		for (int parameter = analysis->tokens[parameters].first_child;
				parameter >= 0; parameter = analysis->tokens[parameter].next_sibling) {
			char *parameter_name = token_string(analysis, parameter, "name");
			char *parameter_type = token_string(analysis, parameter, "type");
			struct buffer text = {0};
			buffer_string(&text, parameter_name ? parameter_name : "arg");
			buffer_string(&text, ": ");
			buffer_string(&text, parameter_type ? parameter_type : "unknown");
			if (comma) { buffer_string(&label, ", "); buffer_string(&parameter_json, ","); }
			buffer_string(&label, text.data ? text.data : "arg");
			buffer_string(&parameter_json, "{\"label\":");
			buffer_json_string(&parameter_json, text.data ? text.data : "arg",
				text.length);
			buffer_string(&parameter_json, "}");
			comma = true;
			++parameter_count;
			free(text.data); free(parameter_name); free(parameter_type);
		}
	}
	buffer_string(&label, ") -> ");
	buffer_string(&label, return_type ? return_type : "void");
	buffer_string(&parameter_json, "]");
	unsigned active = active_parameters[depths - 1];
	if (parameter_count && active >= parameter_count) active = parameter_count - 1;
	buffer_string(&result, "{\"signatures\":[{\"label\":");
	buffer_json_string(&result, label.data ? label.data : "", label.length);
	buffer_string(&result, ",\"parameters\":");
	buffer_string(&result, parameter_json.data ? parameter_json.data : "[]");
	buffer_format(&result, "}],\"activeSignature\":0,\"activeParameter\":%u}", active);
	bool sent = !label.failed && !parameter_json.failed && !result.failed
		&& send_response(server, request, id, result.data);
	free(result.data); free(parameter_json.data); free(label.data);
	free(return_type); free(callee); free(uri);
	return sent;
}

static int
lsp_symbol_kind(const char *kind)
{
	if (strcmp(kind, "function") == 0) return 12;
	if (strcmp(kind, "type") == 0) return 5;
	if (strcmp(kind, "field") == 0) return 8;
	if (strcmp(kind, "constant") == 0) return 14;
	if (strcmp(kind, "global") == 0 || strcmp(kind, "variable") == 0) return 13;
	return 13;
}

static bool
document_symbols_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	if (!document) return send_response(server, request, id, "[]");
	statistics_add(&server->semantic_requests, 1);
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	int symbols = analysis_symbols(document);
	if (symbols >= 0 && document->analysis.tokens[symbols].kind == JSON_ARRAY) {
		for (int symbol = document->analysis.tokens[symbols].first_child;
				symbol >= 0; symbol = document->analysis.tokens[symbol].next_sibling) {
		int location = token_field(&document->analysis, symbol, "location");
		if (!analysis_location_in_document(server, document,
				&document->analysis, location)) continue;
		char *name = token_string(&document->analysis, symbol, "name");
		char *kind = token_string(&document->analysis, symbol, "kind");
		if (!name || !kind) { free(name); free(kind); continue; }
		char *path = token_string(&document->analysis, location, "path");
		char *symbol_uri = path ? analysis_path_to_uri(server, path) : NULL;
		free(path);
		long long line = token_i64_or(&document->analysis,
			token_field(&document->analysis, location, "line"), 0);
		long long start = analysis_client_character(server, &document->analysis,
			location, name);
		long long length = utf8_units(name, server->position_encoding);
		if (comma) buffer_string(&result, ",");
		comma = true;
		buffer_string(&result, "{\"name\":");
		buffer_json_string(&result, name, strlen(name));
		buffer_format(&result, ",\"kind\":%d,\"location\":{\"uri\":",
			lsp_symbol_kind(kind));
		buffer_json_string(&result, symbol_uri ? symbol_uri : document->uri,
			strlen(symbol_uri ? symbol_uri : document->uri));
		buffer_format(&result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
			"\"end\":{\"line\":%lld,\"character\":%lld}}},\"containerName\":",
			line, start, line, start + length);
		int qualified = token_field(&document->analysis, symbol, "qualifiedName");
		buffer_raw_token(&result, &document->analysis, qualified);
		buffer_string(&result, "}");
		free(name); free(kind); free(symbol_uri);
	}
	}
	buffer_string(&result, "]");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

static bool
workspace_symbols_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	char *query = token_string(request, params, "query");
	struct buffer result = {0};
	buffer_string(&result, "[");
	bool comma = false;
	for (size_t d = 0; d < server->document_count; ++d) {
		struct document *document = &server->documents[d];
		int symbols = analysis_symbols(document);
		if (symbols < 0 || document->analysis.tokens[symbols].kind != JSON_ARRAY) continue;
		for (int symbol = document->analysis.tokens[symbols].first_child;
				symbol >= 0; symbol = document->analysis.tokens[symbol].next_sibling) {
		char *name = token_string(&document->analysis, symbol, "name");
		char *kind = token_string(&document->analysis, symbol, "kind");
		if (!name || !kind || (query && *query && !strstr(name, query))) {
			free(name); free(kind); continue;
		}
		int location = token_field(&document->analysis, symbol, "location");
		char *path = token_string(&document->analysis, location, "path");
		char *symbol_uri = path ? analysis_path_to_uri(server, path) : NULL;
		free(path);
		long long line = token_i64_or(&document->analysis,
			token_field(&document->analysis, location, "line"), 0);
		long long start = analysis_client_character(server, &document->analysis,
			location, name);
		long long length = utf8_units(name, server->position_encoding);
		if (comma) buffer_string(&result, ",");
		comma = true;
		buffer_string(&result, "{\"name\":");
		buffer_json_string(&result, name, strlen(name));
		buffer_format(&result, ",\"kind\":%d,\"location\":{\"uri\":",
			lsp_symbol_kind(kind));
		buffer_json_string(&result, symbol_uri ? symbol_uri : document->uri,
			strlen(symbol_uri ? symbol_uri : document->uri));
		buffer_format(&result, ",\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
			"\"end\":{\"line\":%lld,\"character\":%lld}}},\"containerName\":",
			line, start, line, start + length);
		buffer_raw_token(&result, &document->analysis,
			token_field(&document->analysis, symbol, "qualifiedName"));
		buffer_string(&result, "}");
		free(name); free(kind); free(symbol_uri);
		}
	}
	buffer_string(&result, "]");
	statistics_add(&server->semantic_requests, 1);
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(query);
	return sent;
}

struct semantic_token_item {
	long long line;
	long long character;
	uint32_t length;
	uint32_t type;
	uint32_t modifiers;
};

static int
compare_semantic_token_items(const void *left, const void *right)
{
	const struct semantic_token_item *a = left;
	const struct semantic_token_item *b = right;
	if (a->line != b->line) return a->line < b->line ? -1 : 1;
	if (a->character != b->character) return a->character < b->character ? -1 : 1;
	if (a->length != b->length) return a->length < b->length ? -1 : 1;
	return 0;
}

static uint32_t
semantic_token_kind(const char *kind)
{
	if (strcmp(kind, "type") == 0) return 1;
	if (strcmp(kind, "function") == 0) return 2;
	if (strcmp(kind, "field") == 0) return 4;
	if (strcmp(kind, "constant") == 0) return 3;
	return 3;
}

static bool
semantic_tokens_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	if (!document) return send_response(server, request, id, "{\"data\":[]}");
	statistics_add(&server->semantic_requests, 1);
	struct semantic_token_item *items = NULL;
	size_t count = 0, capacity = 0;
	int occurrences = analysis_occurrences(document);
	if (occurrences >= 0 && document->analysis.tokens[occurrences].kind == JSON_ARRAY) {
		for (int item = document->analysis.tokens[occurrences].first_child;
				item >= 0; item = document->analysis.tokens[item].next_sibling) {
		int location = token_field(&document->analysis, item, "location");
		if (!analysis_location_in_document(server, document,
				&document->analysis, location)) continue;
		char *name = token_string(&document->analysis, item, "name");
		char *kind = token_string(&document->analysis, item, "kind");
		if (!name || !kind) { free(name); free(kind); continue; }
		if (count == capacity) {
			size_t next = capacity ? capacity * 2 : 32;
			struct semantic_token_item *grown = next > SIZE_MAX / sizeof(*items)
				? NULL : realloc(items, next * sizeof(*items));
			if (!grown) { free(name); free(kind); break; }
			items = grown;
			capacity = next;
		}
		long long line = token_i64_or(&document->analysis,
			token_field(&document->analysis, location, "line"), -1);
		long long character = analysis_client_character(server,
			&document->analysis, location, name);
		long long length = utf8_units(name, server->position_encoding);
		uint32_t modifiers = token_bool(&document->analysis,
			token_field(&document->analysis, item, "declaration")) ? 1u : 0u;
		if (json_string_equals(&document->analysis,
			token_field(&document->analysis, item, "kind"), "constant"))
			modifiers |= 2u;
		items[count++] = (struct semantic_token_item){ .line = line,
			.character = character, .length = length > UINT32_MAX
				? UINT32_MAX : (uint32_t)length,
			.type = semantic_token_kind(kind), .modifiers = modifiers };
		free(name); free(kind);
		}
	}
	qsort(items, count, sizeof(*items), compare_semantic_token_items);
	struct buffer result = {0};
	buffer_string(&result, "{\"data\":[");
	long long previous_line = 0, previous_character = 0;
	bool comma = false;
	for (size_t i = 0; i < count; ++i) {
		if (i && items[i].line == items[i - 1].line
				&& items[i].character == items[i - 1].character
				&& items[i].length == items[i - 1].length) continue;
		long long delta_line = items[i].line - previous_line;
		long long delta_character = delta_line == 0
			? items[i].character - previous_character : items[i].character;
		if (comma) buffer_string(&result, ",");
		comma = true;
		buffer_format(&result, "%lld,%lld,%u,%u,%u", delta_line,
			delta_character, items[i].length, items[i].type, items[i].modifiers);
		previous_line = items[i].line;
		previous_character = items[i].character;
	}
	buffer_string(&result, "]}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(items);
	return sent;
}

static bool
valid_identifier(const char *name)
{
	if (!name || !*name) return false;
	for (size_t i = 0; name[i]; ++i) {
		unsigned char c = (unsigned char)name[i];
		if (!(isalpha(c) || c == '_' || c >= 0x80
				|| (i > 0 && isdigit(c)))) return false;
	}
	return true;
}

static bool
prepare_rename_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	int occurrence = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	if (occurrence < 0) { free(uri); return send_response(server, request, id, "null"); }
	statistics_add(&server->semantic_requests, 1);
	char *name = token_string(&document->analysis, occurrence, "name");
	int location = token_field(&document->analysis, occurrence, "location");
	struct buffer result = {0};
	buffer_string(&result, "{\"range\":");
	append_lsp_range(&result, server, &document->analysis, location, name);
	buffer_string(&result, ",\"placeholder\":");
	buffer_json_string(&result, name ? name : "", name ? strlen(name) : 0);
	buffer_string(&result, "}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data); free(name); free(uri);
	return sent;
}

struct rename_document_edits {
	char *uri;
	struct buffer edits;
	bool has_edits;
};

static bool
rename_request(struct server *server, const struct json_document *request,
	int id, int params)
{
	struct document *document = NULL;
	char *uri = NULL;
	long long line = 0, character = 0;
	if (!request_document_position(server, request, params, &document, &uri,
			&line, &character)) {
		free(uri);
		return send_response(server, request, id, "null");
	}
	char *new_name = token_string(request, params, "newName");
	if (!valid_identifier(new_name)) {
		free(new_name); free(uri);
		return send_error(server, request, id, -32602, "newName must be an identifier");
	}
	int target = document->analysis_valid
		? occurrence_at_position(server, document, line, character) : -1;
	if (target < 0) {
		free(new_name); free(uri);
		return send_response(server, request, id, "null");
	}
	statistics_add(&server->semantic_requests, 1);
	const struct json_document *analysis = &document->analysis;
	int occurrences = analysis_occurrences(document);
	size_t count = 0;
	for (int item = occurrences >= 0 ? analysis->tokens[occurrences].first_child : -1;
			item >= 0; item = analysis->tokens[item].next_sibling) ++count;
	struct rename_document_edits *groups = count
		? calloc(count, sizeof(*groups)) : NULL;
	if (count && !groups) { free(new_name); free(uri); return false; }
	size_t group_count = 0;
	for (int item = occurrences >= 0 ? analysis->tokens[occurrences].first_child : -1;
			item >= 0; item = analysis->tokens[item].next_sibling) {
		if (!same_occurrence_symbol(analysis, target, item)) continue;
		bool duplicate = false;
		for (int previous = analysis->tokens[occurrences].first_child;
				previous >= 0 && previous != item;
				previous = analysis->tokens[previous].next_sibling) {
			if (same_occurrence_symbol(analysis, target, previous)
					&& same_occurrence_location(analysis, previous, item)) {
				duplicate = true;
				break;
			}
		}
		if (duplicate) continue;
		int location = token_field(analysis, item, "location");
		char *path = token_string(analysis, location, "path");
		char *target_uri = path ? analysis_path_to_uri(server, path) : NULL;
		free(path);
		if (!target_uri) continue;
		size_t group = 0;
		while (group < group_count && strcmp(groups[group].uri, target_uri) != 0) ++group;
		if (group == group_count) {
			groups[group].uri = target_uri;
			++group_count;
		} else free(target_uri);
		if (groups[group].has_edits) buffer_string(&groups[group].edits, ",");
		groups[group].has_edits = true;
		char *name = token_string(analysis, item, "name");
		long long target_line = token_i64_or(analysis,
			token_field(analysis, location, "line"), 0);
		long long start = analysis_client_character(server, analysis, location, name);
		long long length = name ? utf8_units(name, server->position_encoding) : 0;
		buffer_format(&groups[group].edits,
			"{\"range\":{\"start\":{\"line\":%lld,\"character\":%lld},"
			"\"end\":{\"line\":%lld,\"character\":%lld}},\"newText\":",
			target_line, start, target_line, start + length);
		buffer_json_string(&groups[group].edits, new_name, strlen(new_name));
		buffer_string(&groups[group].edits, "}");
		free(name);
	}
	struct buffer result = {0};
	buffer_string(&result, "{\"changes\":{");
	for (size_t i = 0; i < group_count; ++i) {
		if (i) buffer_string(&result, ",");
		buffer_json_string(&result, groups[i].uri, strlen(groups[i].uri));
		buffer_string(&result, ":[");
		buffer_string(&result, groups[i].edits.data ? groups[i].edits.data : "");
		buffer_string(&result, "]");
		free(groups[i].uri); free(groups[i].edits.data);
	}
	buffer_string(&result, "}}");
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(groups); free(result.data); free(new_name); free(uri);
	return sent;
}

static bool
statistics_request(struct server *server, const struct json_document *request,
	int id)
{
	size_t open_documents = 0;
	uint64_t analysed = 0;
	for (size_t i = 0; i < server->document_count; ++i) {
		if (!server->documents[i].open) continue;
		++open_documents;
		if (server->documents[i].analysis_valid) ++analysed;
	}
	long long elapsed = milliseconds_now() - server->started_at_ms;
	double process_cpu_seconds = 0.0;
	clock_t current_cpu = clock();
	clock_t cpu_elapsed = current_cpu - server->started_cpu;
	bool process_cpu_available = server->started_cpu != (clock_t)-1
		&& current_cpu != (clock_t)-1 && cpu_elapsed >= 0 && CLOCKS_PER_SEC > 0;
	if (process_cpu_available)
		process_cpu_seconds = (double)cpu_elapsed / (double)CLOCKS_PER_SEC;
	long long peak_rss = server_peak_rss_bytes();
	struct buffer result = {0};
	buffer_format(&result, "{\"schema\":\"vitte.server-statistics\",\"schemaVersion\":1,"
		"\"openDocuments\":%zu,\"analysedDocuments\":%" PRIu64
		",\"analysisRuns\":%" PRIu64 ",\"analysisFailures\":%" PRIu64
		",\"analysisDurationMsTotal\":%" PRIu64
		",\"analysisDurationMsMax\":%" PRIu64
		",\"documentInvalidations\":%" PRIu64
		",\"publishedDiagnostics\":%" PRIu64
		",\"errorDiagnostics\":%" PRIu64
		",\"semanticRequests\":%" PRIu64
		",\"cancellationNotifications\":%" PRIu64
		",\"uptimeMilliseconds\":%lld,\"serverProcessCpuSeconds\":",
		open_documents, analysed, server->analysis_runs,
		server->analysis_failures, server->analysis_duration_total_ms,
		server->analysis_duration_max_ms, server->document_invalidations,
		server->published_diagnostics, server->error_diagnostics,
		server->semantic_requests, server->cancellation_notifications,
		elapsed);
	if (process_cpu_available)
		buffer_format(&result, "%.6f", process_cpu_seconds);
	else
		buffer_string(&result, "null");
	buffer_string(&result, ",\"serverPeakRssBytes\":");
	if (peak_rss < 0) buffer_string(&result, "null");
	else buffer_format(&result, "%lld", peak_rss);
	buffer_format(&result,
		",\"cache\":{\"residentDocumentSnapshots\":%" PRIu64
		",\"analysisHits\":null,\"analysisMisses\":null,\"persistent\":false},"
		"\"semanticReuse\":{\"total\":%" PRIu64
		",\"trailingTrivia\":%" PRIu64 "},"
		"\"availability\":{\"analysisCacheHitCounts\":false}}",
		analysed, server->semantic_reuses,
		server->semantic_reuse_trailing_trivia);
	bool sent = !result.failed && send_response(server, request, id, result.data);
	free(result.data);
	return sent;
}

static bool
semantic_snapshot_request(struct server *server,
	const struct json_document *request, int id, int params)
{
	int text_document = token_field(request, params, "textDocument");
	char *uri = token_string(request, text_document, "uri");
	struct document *document = uri ? find_document(server, uri) : NULL;
	free(uri);
	if (!document || !document->analysis_valid || !document->analysis_json)
		return send_response(server, request, id, "null");
	size_t length = strlen(document->analysis_json);
	if (length > LSP_MAX_MESSAGE - 256)
		return send_error(server, request, id, -32005,
			"Semantic snapshot exceeds the LSP response limit");
	statistics_add(&server->semantic_requests, 1);
	return send_response(server, request, id, document->analysis_json);
}

static bool
workspace_folders_changed(struct server *server,
	const struct json_document *document, int params)
{
	int event = token_field(document, params, "event");
	int added = token_field(document, event, "added");
	char *next_uri = NULL;
	if (added >= 0 && document->tokens[added].kind == JSON_ARRAY) {
		for (int item = document->tokens[added].first_child; item >= 0;
				item = document->tokens[item].next_sibling) {
			char *uri = token_string(document, item, "uri");
			if (!uri) continue;
			(void)vfs_add_workspace(server->filesystem, uri);
			if (!next_uri) next_uri = strdup(uri);
			free(uri);
		}
	}
	bool removed_current = false;
	int removed = token_field(document, event, "removed");
	if (removed >= 0 && document->tokens[removed].kind == JSON_ARRAY) {
		for (int item = document->tokens[removed].first_child; item >= 0;
				item = document->tokens[item].next_sibling) {
			char *uri = token_string(document, item, "uri");
			char *canonical = uri ? vfs_uri_canonicalize(uri) : NULL;
			if (canonical && server->workspace_uri
					&& strcmp(canonical, server->workspace_uri) == 0)
				removed_current = true;
			if (uri) (void)vfs_remove_workspace(server->filesystem, uri);
			free(uri); free(canonical);
		}
	}
	if (!next_uri && removed_current && vfs_workspace_count(server->filesystem)) {
		next_uri = strdup(vfs_workspace_uri(server->filesystem, 0));
	}
	if (!next_uri && removed_current) {
		char *cwd = getcwd(NULL, 0);
		char *cwd_uri = cwd ? path_to_uri(cwd) : NULL;
		if (cwd_uri) (void)vfs_add_workspace(server->filesystem, cwd_uri);
		free(cwd_uri);
		next_uri = cwd ? path_to_uri(cwd) : NULL;
		free(cwd);
	}
	if (next_uri) {
		char *next_path = uri_to_path(next_uri);
		char *canonical = vfs_uri_canonicalize(next_uri);
		if (canonical) {
			free(server->workspace_uri);
			free(server->workspace_path);
			server->workspace_uri = canonical;
			server->workspace_path = next_path;
			next_path = NULL;
		}
		free(next_path); free(next_uri);
	}
	/* A workspace root change can change module resolution for every open file. */
	for (size_t i = 0; i < server->document_count; ++i) {
		if (!server->documents[i].open) continue;
		statistics_add(&server->document_invalidations, 1);
		if (!analyze_and_publish(server, &server->documents[i])) return false;
	}
	return true;
}

static bool
request_identifier_valid(const struct json_document *document, int id)
{
	return id < 0 || document->tokens[id].kind == JSON_STRING
		|| document->tokens[id].kind == JSON_NUMBER
		|| document->tokens[id].kind == JSON_NULL;
}

static bool
reanalyze_open_documents(struct server *server)
{
	for (size_t index = 0; index < server->document_count; ++index) {
		if (!server->documents[index].open) continue;
		statistics_add(&server->document_invalidations, 1);
		if (!analyze_and_publish(server, &server->documents[index])) return false;
	}
	return true;
}

static bool
document_rekey(struct server *server, struct document *document, const char *uri)
{
	char *next_uri = strdup(uri);
	char *canonical_uri = vfs_uri_canonicalize(uri);
	char *path = vfs_uri_to_path(uri);
	char *source_path = path ? strdup(path)
		: canonical_uri ? virtual_source_name(canonical_uri) : NULL;
	if (!next_uri || !canonical_uri || !source_path) {
		free(next_uri); free(canonical_uri); free(path); free(source_path);
		return false;
	}
	free(document->uri); free(document->canonical_uri);
	free(document->path); free(document->source_path);
	document->uri = next_uri;
	document->canonical_uri = canonical_uri;
	document->path = path;
	document->source_path = source_path;
	(void)refresh_document_ids(server, document);
	clear_document_analysis(document);
	(void)server;
	return true;
}

static char *
file_event_uri(const struct json_document *document, int params, int item,
	const char *field)
{
	int value = field ? token_field(document, item, field)
		: token_field(document, item, "uri");
	char *uri = json_string_copy(document, value);
	(void)params;
	return uri;
}

static bool
lsp_path_in_tree(const char *path, const char *root)
{
	if (!path || !root) return false;
	size_t length = strlen(root);
	if (strcmp(path, root) == 0) return true;
	if (length == 1 && root[0] == '/') return path[0] == '/';
	return strncmp(path, root, length) == 0 && path[length] == '/';
}

static char *
lsp_rebase_path(const char *path, const char *old_root, const char *new_root)
{
	if (!lsp_path_in_tree(path, old_root)) return NULL;
	const char *suffix = path + strlen(old_root);
	if (old_root[0] == '/' && old_root[1] == '\0') suffix = path + 1;
	while (*suffix == '/') ++suffix;
	size_t new_length = strlen(new_root), suffix_length = strlen(suffix);
	bool slash = new_length != 0 && new_root[new_length - 1] != '/'
		&& suffix_length != 0;
	if (new_length > SIZE_MAX - suffix_length - (slash ? 2 : 1)) return NULL;
	char *rebased = malloc(new_length + suffix_length + (slash ? 2 : 1));
	if (!rebased) return NULL;
	memcpy(rebased, new_root, new_length);
	size_t offset = new_length;
	if (slash) rebased[offset++] = '/';
	memcpy(rebased + offset, suffix, suffix_length + 1);
	return rebased;
}

static bool
workspace_file_events(struct server *server, const struct json_document *document,
	const char *method, int params)
{
	bool changed = false;
	if (strcmp(method, "workspace/didChangeWatchedFiles") == 0) {
		int changes = token_field(document, params, "changes");
		for (int item = changes >= 0 && document->tokens[changes].kind == JSON_ARRAY
				? document->tokens[changes].first_child : -1;
				item >= 0; item = document->tokens[item].next_sibling) {
			char *uri = file_event_uri(document, params, item, NULL);
			long long kind = 0;
			(void)token_integer(document, item, "type", &kind);
			enum vfs_file_change event = kind == 1 ? VFS_FILE_CREATED
				: kind == 3 ? VFS_FILE_DELETED : VFS_FILE_CHANGED;
			if (uri) {
				(void)vfs_note_external_change(server->filesystem, uri, event);
				changed = true;
			}
			free(uri);
		}
	} else if (strcmp(method, "workspace/didDeleteFiles") == 0) {
		int files = token_field(document, params, "files");
		for (int item = files >= 0 && document->tokens[files].kind == JSON_ARRAY
				? document->tokens[files].first_child : -1;
				item >= 0; item = document->tokens[item].next_sibling) {
			char *uri = file_event_uri(document, params, item, NULL);
			if (uri) {
				(void)vfs_delete_uri(server->filesystem, uri);
				changed = true;
			}
			free(uri);
		}
	} else if (strcmp(method, "workspace/didCreateFiles") == 0) {
		int files = token_field(document, params, "files");
		for (int item = files >= 0 && document->tokens[files].kind == JSON_ARRAY
				? document->tokens[files].first_child : -1;
				item >= 0; item = document->tokens[item].next_sibling) {
			char *uri = file_event_uri(document, params, item, NULL);
			if (uri) {
				(void)vfs_note_external_change(server->filesystem, uri, VFS_FILE_CREATED);
				changed = true;
			}
			free(uri);
		}
	} else if (strcmp(method, "workspace/didRenameFiles") == 0) {
		int files = token_field(document, params, "files");
		for (int item = files >= 0 && document->tokens[files].kind == JSON_ARRAY
				? document->tokens[files].first_child : -1;
				item >= 0; item = document->tokens[item].next_sibling) {
			char *old_uri = file_event_uri(document, params, item, "oldUri");
			char *new_uri = file_event_uri(document, params, item, "newUri");
			if (old_uri && new_uri) {
				char *old_path = vfs_uri_to_path(old_uri);
				char *new_path = vfs_uri_to_path(new_uri);
				if (vfs_rename_uri(server->filesystem, old_uri, new_uri)) {
					for (size_t index = 0; index < server->document_count; ++index) {
						struct document *open = &server->documents[index];
						if (!open->open || !open->path || !old_path || !new_path
								|| !lsp_path_in_tree(open->path, old_path)) continue;
						char *rebased = lsp_rebase_path(open->path, old_path, new_path);
						char *rebased_uri = rebased ? vfs_path_to_uri(rebased) : NULL;
						char *old_document_uri = strdup(open->uri);
						if (rebased_uri && old_document_uri) {
							(void)publish_clear(old_document_uri);
							(void)document_rekey(server, open, rebased_uri);
						}
						free(old_document_uri); free(rebased_uri); free(rebased);
					}
					if (old_path && new_path && server->workspace_path
							&& lsp_path_in_tree(server->workspace_path, old_path)) {
						char *rebased = lsp_rebase_path(server->workspace_path,
							old_path, new_path);
						char *rebased_uri = rebased ? vfs_path_to_uri(rebased) : NULL;
						if (rebased && rebased_uri) {
							free(server->workspace_path); free(server->workspace_uri);
							server->workspace_path = rebased;
							server->workspace_uri = rebased_uri;
						} else {
							free(rebased); free(rebased_uri);
						}
					}
					changed = true;
				}
				free(old_path); free(new_path);
			}
			free(old_uri); free(new_uri);
		}
	}
	return changed ? reanalyze_open_documents(server) : true;
}

static bool
dispatch_document_notification(struct server *server,
	const struct json_document *document, const char *method, int params)
{
	int text_document = json_object_get(document, params, "textDocument");
	char *uri = token_string(document, text_document, "uri");
	if (!uri) return true;
	struct document *open = find_document(server, uri);
	if (strcmp(method, "textDocument/didOpen") == 0) {
		int text_token = json_object_get(document, text_document, "text");
		if (text_token < 0 || document->tokens[text_token].kind != JSON_STRING) {
			log_message("didOpen ignored without a text string");
			free(uri);
			return true;
		}
		struct document *target = open_document(server, uri);
		if (!target || !set_document_text(target, document->tokens[text_token].string,
				document->tokens[text_token].string_length)) {
			log_message("cannot allocate document state for %s", uri);
			free(uri);
			return true;
		}
		long long version;
		target->versioned = token_integer(document, text_document, "version", &version);
		if (target->versioned) target->version = version;
		if (!vfs_open_document(server->filesystem, target->uri, target->text,
				target->text_length, target->version, target->versioned)) {
			log_message("cannot snapshot open document %s", target->uri);
		}
		(void)refresh_document_ids(server, target);
		statistics_add(&server->document_invalidations, 1);
		bool ok = analyze_and_publish(server, target);
		free(uri);
		return ok;
	}
	if (!open) { free(uri); return true; }
	if (strcmp(method, "textDocument/didChange") == 0) {
		long long version;
		bool has_version = token_integer(document, text_document, "version", &version);
		if (has_version && open->versioned && version <= open->version) {
			free(uri);
			return true;
		}
		int changes = json_object_get(document, params, "contentChanges");
		if (changes < 0 || document->tokens[changes].kind != JSON_ARRAY) {
			free(uri);
			return true;
		}
		int change = document->tokens[changes].first_child;
		if (change < 0) { free(uri); return true; }
		while (document->tokens[change].next_sibling >= 0) change = document->tokens[change].next_sibling;
		if (json_object_get(document, change, "range") >= 0) {
			log_message("incremental change received although full synchronization was negotiated");
			free(uri);
			return true;
		}
		int text_token = json_object_get(document, change, "text");
		if (text_token < 0
				|| document->tokens[text_token].kind != JSON_STRING) {
			free(uri);
			return true;
		}
		const char *next_text = document->tokens[text_token].string;
		size_t next_length = document->tokens[text_token].string_length;
		bool reuse_trailing_trivia = document_can_reuse_trailing_trivia(open,
			next_text, next_length);
		if (!set_document_text(open, next_text, next_length)) {
			free(uri);
			return true;
		}
		if (has_version) { open->versioned = true; open->version = version; }
		if (!vfs_update_document(server->filesystem, open->uri, open->text,
				open->text_length, open->version, open->versioned)) {
			log_message("cannot update VFS snapshot for %s", open->uri);
		}
		(void)refresh_document_ids(server, open);
		statistics_add(&server->document_invalidations, 1);
		bool ok = reuse_trailing_trivia
			? publish_reused_trailing_trivia(server, open)
			: analyze_and_publish(server, open);
		free(uri);
		return ok;
	}
	if (strcmp(method, "textDocument/didSave") == 0) {
		int text_token = json_object_get(document, params, "text");
		if (text_token >= 0 && document->tokens[text_token].kind == JSON_STRING) {
			if (!set_document_text(open, document->tokens[text_token].string,
					document->tokens[text_token].string_length)) { free(uri); return true; }
			if (!vfs_update_document(server->filesystem, open->uri, open->text,
					open->text_length, open->version, open->versioned)) {
				log_message("cannot update saved VFS snapshot for %s", open->uri);
			}
			(void)refresh_document_ids(server, open);
		}
		statistics_add(&server->document_invalidations, 1);
		bool ok = analyze_and_publish(server, open);
		free(uri);
		return ok;
	}
	if (strcmp(method, "textDocument/didClose") == 0) {
		bool ok = publish_clear(uri);
		(void)vfs_close_document(server->filesystem, open->uri);
		for (size_t i = 0; i < server->document_count; ++i) {
			if (&server->documents[i] == open) {
				free(open->uri); free(open->canonical_uri); free(open->path);
				free(open->source_path); free(open->text);
				clear_document_analysis(open);
				server->documents[i] = (struct document){0};
				break;
			}
		}
		free(uri);
		return ok;
	}
	free(uri);
	return true;
}

static bool
process_message(struct server *server, const char *body, size_t length)
{
	struct json_document document = {0};
	if (!json_parse(body, length, &document)) {
		/* JSON-RPC parse errors have a null id. */
		struct buffer response = {0};
		buffer_string(&response, "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"Parse error\"}}");
		(void)server;
		return send_buffer(&response);
	}
	int root = document.root;
	int id = json_object_get(&document, root, "id");
	int method_token = json_object_get(&document, root, "method");
	if (document.tokens[root].kind != JSON_OBJECT
			|| !json_string_equals(&document, json_object_get(&document, root, "jsonrpc"), "2.0")
			|| method_token < 0 || document.tokens[method_token].kind != JSON_STRING
			|| !request_identifier_valid(&document, id)) {
		bool sent = send_error(server, &document, id, -32600, "Invalid Request");
		json_document_destroy(&document);
		return sent;
	}
	char *method = json_string_copy(&document, method_token);
	int params = json_object_get(&document, root, "params");
	bool notification = id < 0;
	bool sent = true;
	if (!method) {
		if (!notification) sent = send_error(server, &document, id, -32603,
			"Unable to allocate request method");
		json_document_destroy(&document);
		return sent;
	}
	if (!notification) {
		if (server->query_sequence == UINT64_MAX) {
			sent = send_error(server, &document, id, -32603,
				"Semantic query identifier space exhausted");
			free(method); json_document_destroy(&document);
			return sent;
		}
		char key[64];
		(void)snprintf(key, sizeof(key), "session-query:%llu",
			(unsigned long long)++server->query_sequence);
		if (!semantic_query_id(server->identities, key,
				&server->active_query_id)) {
			sent = send_error(server, &document, id, -32603,
				"Unable to allocate semantic query identifier");
			free(method); json_document_destroy(&document);
			return sent;
		}
	}
	if (strcmp(method, "initialize") == 0) {
		if (notification) log_message("ignored initialize notification without a request id");
		else sent = initialize_request(server, &document, id, params);
	} else if (strcmp(method, "initialized") == 0) {
		/* The server does not need a second initialization pass. */
	} else if (strcmp(method, "shutdown") == 0) {
		if (notification) {
			log_message("ignored shutdown notification without a request id");
		} else if (server->state != SERVER_RUNNING) {
			sent = send_error(server, &document, id, -32002, "Server not initialized");
		} else {
			server->state = SERVER_SHUTDOWN;
			sent = send_response(server, &document, id, "null");
		}
	} else if (strcmp(method, "exit") == 0) {
		server->exit_received = true;
	} else if (strcmp(method, "$/cancelRequest") == 0) {
		/* Semantic lookups are served from the in-memory snapshot and finish inline. */
		if (notification) statistics_add(&server->cancellation_notifications, 1);
		if (!notification) sent = send_error(server, &document, id, -32600,
			"$/cancelRequest must be sent as a notification");
	} else if (server->state == SERVER_PREINITIALIZE) {
		if (!notification) sent = send_error(server, &document, id, -32002, "Server not initialized");
	} else if (server->state == SERVER_SHUTDOWN) {
		if (!notification) sent = send_error(server, &document, id, -32600, "Server has shut down");
	} else if (strcmp(method, "textDocument/hover") == 0) {
		if (!notification) sent = hover_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/completion") == 0) {
		if (!notification) sent = completion_request(server, &document, id, params);
	} else if (strcmp(method, "completionItem/resolve") == 0) {
		if (!notification) sent = completion_resolve_request(&document, id, params);
	} else if (strcmp(method, "textDocument/signatureHelp") == 0) {
		if (!notification) sent = signature_help_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/definition") == 0
			|| strcmp(method, "textDocument/declaration") == 0) {
		if (!notification) sent = definition_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/typeDefinition") == 0) {
		if (!notification) sent = type_definition_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/references") == 0) {
		if (!notification) sent = references_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/documentHighlight") == 0) {
		if (!notification) sent = document_highlight_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/documentLink") == 0) {
		if (!notification) sent = document_links_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/foldingRange") == 0) {
		if (!notification) sent = folding_range_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/selectionRange") == 0) {
		if (!notification) sent = selection_range_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/inlayHint") == 0) {
		if (!notification) sent = inlay_hint_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/prepareRename") == 0) {
		if (!notification) sent = prepare_rename_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/rename") == 0) {
		if (!notification) sent = rename_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/documentSymbol") == 0) {
		if (!notification) sent = document_symbols_request(server, &document, id, params);
	} else if (strcmp(method, "workspace/symbol") == 0) {
		if (!notification) sent = workspace_symbols_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/semanticTokens/full") == 0) {
		if (!notification) sent = semantic_tokens_request(server, &document, id, params);
	} else if (strcmp(method, "vitte/typeInformation") == 0) {
		if (!notification) sent = type_information_request(server, &document, id, params);
	} else if (strcmp(method, "vitte/semanticSnapshot") == 0) {
		if (!notification) sent = semantic_snapshot_request(server, &document, id, params);
	} else if (strcmp(method, "vitte/statistics") == 0) {
		if (!notification) sent = statistics_request(server, &document, id);
	} else if (strcmp(method, "vitte/session") == 0) {
		if (!notification) {
			struct buffer session = {0};
			buffer_format(&session, "{\"protocol\":\"vitte.semantic-server\","
				"\"protocolVersion\":1,\"sessionId\":\"%ld\",\"state\":\"running\"}",
				(long)getpid());
			sent = !session.failed && send_response(server, &document, id, session.data);
			free(session.data);
		}
	} else if (strcmp(method, "textDocument/formatting") == 0) {
		if (!notification) sent = formatting_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/rangeFormatting") == 0) {
		if (!notification) sent = range_formatting_request(server, &document, id, params);
	} else if (strcmp(method, "textDocument/onTypeFormatting") == 0) {
		if (!notification) sent = on_type_formatting_request(server, &document, id, params);
	} else if (strcmp(method, "workspace/didChangeWorkspaceFolders") == 0) {
		sent = workspace_folders_changed(server, &document, params);
	} else if (strcmp(method, "workspace/didChangeWatchedFiles") == 0
			|| strcmp(method, "workspace/didCreateFiles") == 0
			|| strcmp(method, "workspace/didRenameFiles") == 0
			|| strcmp(method, "workspace/didDeleteFiles") == 0) {
		sent = workspace_file_events(server, &document, method, params);
	} else if (strncmp(method, "textDocument/", 13) == 0
			&& (strcmp(method, "textDocument/didOpen") == 0
			|| strcmp(method, "textDocument/didChange") == 0
			|| strcmp(method, "textDocument/didSave") == 0
			|| strcmp(method, "textDocument/didClose") == 0)) {
		sent = dispatch_document_notification(server, &document, method, params);
	} else if (method[0] == '$' || strncmp(method, "workspace/", 10) == 0) {
		/* Unknown notifications do not require a response. */
		if (!notification) {
			sent = send_error(server, &document, id, -32601, "Method not found");
		}
	} else if (!notification) {
		sent = send_error(server, &document, id, -32601, "Method not found");
	}
	free(method);
	json_document_destroy(&document);
	return sent;
}

static void
destroy_server(struct server *server)
{
	for (size_t i = 0; i < server->document_count; ++i) {
		free(server->documents[i].uri);
		free(server->documents[i].canonical_uri);
		free(server->documents[i].path);
		free(server->documents[i].source_path);
		free(server->documents[i].text);
		clear_document_analysis(&server->documents[i]);
	}
	free(server->compiler);
	free(server->workspace_uri);
	free(server->workspace_path);
	semantic_ids_destroy(server->identities);
	vfs_destroy(server->filesystem);
}

int
vitte_lsp_run(const char *argv0)
{
	(void)signal(SIGPIPE, SIG_IGN);
	struct server server = {
		.state = SERVER_PREINITIALIZE,
		.compiler = find_compiler(argv0),
		.position_encoding = "utf-16",
		.started_at_ms = milliseconds_now(),
		.started_cpu = clock(),
		.identities = semantic_ids_create(),
		.filesystem = vfs_create(),
	};
	if (!server.filesystem || !server.identities) {
		log_message("cannot initialize semantic identity state");
		semantic_ids_destroy(server.identities);
		vfs_destroy(server.filesystem);
		free(server.compiler);
		return 1;
	}
	if (!server.compiler) log_message("vittec not found; set VITTEC to enable compiler diagnostics");
	for (;;) {
		char *body = NULL;
		size_t length = 0;
		enum lsp_read_result result = lsp_read_message(&body, &length);
		if (result == LSP_READ_EOF) break;
		if (result == LSP_READ_INVALID) {
			log_message("invalid or oversized Content-Length header");
			struct buffer error = {0};
			buffer_string(&error, "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32700,\"message\":\"Invalid LSP framing\"}}");
			(void)send_buffer(&error);
			break;
		}
		if (result == LSP_READ_ERROR) {
			log_message("failed while reading the LSP stream");
			break;
		}
		bool ok = process_message(&server, body, length);
		free(body);
		if (!ok) {
			log_message("failed to write LSP response");
			break;
		}
		if (server.exit_received) break;
	}
	int status = server.exit_received && server.state == SERVER_SHUTDOWN ? 0 : 1;
	destroy_server(&server);
	return status;
}
