#define _POSIX_C_SOURCE 200809L

#include "server.h"
#include "json.h"
#include "transport.h"
#include "../formatter/formatter.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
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
	char *text;
	size_t text_length;
	long long version;
	bool versioned;
	bool open;
};

struct server {
	enum server_state state;
	bool exit_received;
	bool initialized;
	char *compiler;
	char *workspace_uri;
	char *workspace_path;
	const char *position_encoding;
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
	if (!uri || strncmp(uri, "file://", 7) != 0) return NULL;
	const char *path = uri + 7;
	if (*path != '/') {
		if (strncmp(path, "localhost/", 10) != 0) return NULL;
		path += 9;
	}
	size_t length = strlen(path);
	char *decoded = malloc(length + 1);
	if (!decoded) return NULL;
	size_t out = 0;
	for (size_t i = 0; i < length; ++i) {
		unsigned char value = (unsigned char)path[i];
		if (value == '%') {
			if (length - i < 3) { free(decoded); return NULL; }
			char a = path[i + 1], b = path[i + 2];
			if (!isxdigit((unsigned char)a) || !isxdigit((unsigned char)b)) { free(decoded); return NULL; }
			unsigned high = (unsigned)(isdigit((unsigned char)a) ? a - '0' : tolower((unsigned char)a) - 'a' + 10);
			unsigned low = (unsigned)(isdigit((unsigned char)b) ? b - '0' : tolower((unsigned char)b) - 'a' + 10);
			value = (unsigned char)((high << 4) | low);
			i += 2;
		}
		if (value == 0) { free(decoded); return NULL; }
		decoded[out++] = (char)value;
	}
	decoded[out] = '\0';
	return decoded;
}

static char *
path_to_uri(const char *path)
{
	struct buffer uri = {0};
	buffer_string(&uri, "file://");
	for (const unsigned char *p = (const unsigned char *)path; *p; ++p) {
		unsigned char c = *p;
		if (isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~') {
			buffer_append(&uri, (const char *)p, 1);
		} else {
			buffer_format(&uri, "%%%02X", c);
		}
	}
	if (uri.failed) { free(uri.data); return NULL; }
	return uri.data;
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
	char *workspace_package = server->workspace_path ? path_join(server->workspace_path, ".vitte/packages") : NULL;
	char *workspace_std = server->workspace_path ? path_join(server->workspace_path, "package") : NULL;
	char *installed = compiler_package_dir(server->compiler);
	const char *old_path = getenv("VITTE_PATH");
	if (!old_path || !*old_path) old_path = getenv("VITTE_PACKAGE_PATH");
	const char *candidates[] = {document_directory, workspace_package, workspace_std, installed};
	for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
		if (directory_exists(candidates[i])) {
			if (paths.length) buffer_string(&paths, ":");
			buffer_string(&paths, candidates[i]);
		}
	}
	if (old_path && *old_path) {
		if (paths.length) buffer_string(&paths, ":");
		buffer_string(&paths, old_path);
	}
	free(workspace_package); free(workspace_std); free(installed);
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

static char *
run_compiler(struct server *server, const struct document *document,
	size_t *output_length, int *exit_code, bool *timed_out)
{
	*output_length = 0;
	*exit_code = -1;
	*timed_out = false;
	if (!server->compiler) return NULL;
	char *path = uri_to_path(document->uri);
	char *document_directory = path ? path_parent(path) : NULL;
	char *directory = server->workspace_path && directory_exists(server->workspace_path)
		? strdup(server->workspace_path)
		: document_directory ? strdup(document_directory) : getcwd(NULL, 0);
	if (!directory) { free(path); free(document_directory); return NULL; }
	char *module_path = analysis_paths(server, document_directory ? document_directory : directory);
	int input_pipe[2] = {-1, -1}, error_pipe[2] = {-1, -1};
	if (pipe(input_pipe) != 0 || pipe(error_pipe) != 0) {
		log_message("cannot create compiler pipes: %s", strerror(errno));
		if (input_pipe[0] >= 0) close(input_pipe[0]);
		if (input_pipe[1] >= 0) close(input_pipe[1]);
		if (error_pipe[0] >= 0) close(error_pipe[0]);
		if (error_pipe[1] >= 0) close(error_pipe[1]);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	pid_t child = fork();
	if (child < 0) {
		log_message("cannot start compiler: %s", strerror(errno));
		close(input_pipe[0]); close(input_pipe[1]); close(error_pipe[0]); close(error_pipe[1]);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	if (child == 0) {
		(void)dup2(input_pipe[0], STDIN_FILENO);
		(void)dup2(error_pipe[1], STDERR_FILENO);
		int nullfd = open("/dev/null", O_WRONLY);
		if (nullfd >= 0) (void)dup2(nullfd, STDOUT_FILENO);
		close(input_pipe[0]); close(input_pipe[1]); close(error_pipe[0]); close(error_pipe[1]);
		if (nullfd > STDERR_FILENO) close(nullfd);
		if (directory && chdir(directory) != 0) {
			fprintf(stderr, "vitte-lsp: cannot enter source directory: %s\n", strerror(errno));
			_exit(126);
		}
		if (module_path) (void)setenv("VITTE_PATH", module_path, 1);
		(void)setenv("VITTEC_COLOR", "never", 1);
		(void)setenv("NO_COLOR", "1", 1);
		char *const arguments[] = {server->compiler, "--check", "--diagnostic-format", "json", "-", NULL};
		execv(server->compiler, arguments);
		fprintf(stderr, "vitte-lsp: cannot execute %s: %s\n", server->compiler, strerror(errno));
		_exit(127);
	}
	close(input_pipe[0]); close(error_pipe[1]);
	int write_fd = input_pipe[1], read_fd = error_pipe[0];
	if (!set_nonblocking(write_fd) || !set_nonblocking(read_fd)) {
		log_message("cannot configure compiler pipes: %s", strerror(errno));
		kill(child, SIGTERM);
		close_if_open(&write_fd); close_if_open(&read_fd);
		(void)waitpid(child, NULL, 0);
		free(path); free(document_directory); free(directory); free(module_path);
		return NULL;
	}
	struct buffer output = {0};
	size_t source_offset = 0;
	bool source_open = true, output_open = true, child_done = false;
	int child_status = 0;
	long long deadline = milliseconds_now() + LSP_ANALYSIS_TIMEOUT_MS;
	while (source_open || output_open || !child_done) {
		long long remaining = deadline - milliseconds_now();
		if (remaining <= 0) {
			*timed_out = true;
			kill(child, SIGTERM);
			break;
		}
		struct pollfd descriptors[2];
		nfds_t count = 0;
		if (source_open) descriptors[count++] = (struct pollfd){write_fd, POLLOUT, 0};
		if (output_open) descriptors[count++] = (struct pollfd){read_fd, POLLIN | POLLHUP, 0};
		int ready = poll(descriptors, count, remaining > 100 ? 100 : (int)remaining);
		if (ready < 0 && errno != EINTR) {
			log_message("compiler pipe polling failed: %s", strerror(errno));
			kill(child, SIGTERM);
			break;
		}
		for (nfds_t i = 0; i < count; ++i) {
			if (descriptors[i].fd == write_fd && descriptors[i].revents) {
				if (source_offset < document->text_length) {
					size_t amount = document->text_length - source_offset;
					if (amount > 65536) amount = 65536;
					ssize_t written = write(write_fd, document->text + source_offset, amount);
					if (written > 0) source_offset += (size_t)written;
					else if (written < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
						close_if_open(&write_fd); source_open = false;
					}
				}
				if (source_offset >= document->text_length && source_open) {
					close_if_open(&write_fd); source_open = false;
				}
			}
			if (descriptors[i].fd == read_fd && descriptors[i].revents) {
				char chunk[16384];
				for (;;) {
					ssize_t got = read(read_fd, chunk, sizeof(chunk));
					if (got > 0) {
						if ((size_t)got > LSP_MAX_DIAGNOSTIC_BYTES - output.length) {
						output.failed = true;
						kill(child, SIGTERM);
						break;
					}
					buffer_append(&output, chunk, (size_t)got);
					continue;
				}
				if (got == 0) { close_if_open(&read_fd); output_open = false; }
				else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
					close_if_open(&read_fd); output_open = false;
				}
				break;
				}
			}
		}
		if (!child_done) {
			pid_t waited = waitpid(child, &child_status, WNOHANG);
			if (waited == child) child_done = true;
			else if (waited < 0 && errno != EINTR) child_done = true;
		}
		if (child_done && !output_open) break;
	}
	if (*timed_out || output.failed) {
		(void)kill(child, SIGKILL);
	}
	if (!child_done) {
		while (waitpid(child, &child_status, 0) < 0 && errno == EINTR) {}
	}
	close_if_open(&write_fd); close_if_open(&read_fd);
	free(path); free(document_directory); free(directory); free(module_path);
	if (WIFEXITED(child_status)) *exit_code = WEXITSTATUS(child_status);
	else if (WIFSIGNALED(child_status)) *exit_code = 128 + WTERMSIG(child_status);
	*output_length = output.length;
	if (output.failed) { free(output.data); return NULL; }
	if (!output.data) output.data = strdup("");
	return output.data;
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
	struct buffer params = {0};
	buffer_string(&params, "{\"uri\":");
	buffer_json_string(&params, document->uri, strlen(document->uri));
	if (document->versioned) buffer_format(&params, ",\"version\":%lld", document->version);
	buffer_string(&params, ",\"diagnostics\":[");
	bool comma = false;
	if (list >= 0 && diagnostics.tokens[list].kind == JSON_ARRAY) {
		for (int item = diagnostics.tokens[list].first_child; item >= 0;
				item = diagnostics.tokens[item].next_sibling) {
			int file_token = json_object_get(&diagnostics, item, "file");
			if (!json_string_equals(&diagnostics, file_token, "<stdin>")
					&& !json_string_equals(&diagnostics, file_token, "-")) continue;
			int range = json_object_get(&diagnostics, item, "range");
			int start = json_object_get(&diagnostics, range, "start");
			long long line = 1, column = 1;
			(void)token_integer(&diagnostics, start, "line", &line);
			(void)token_integer(&diagnostics, start, "column", &column);
			int code = json_object_get(&diagnostics, item, "code");
			int message = json_object_get(&diagnostics, item, "message");
			int severity = diagnostic_severity(&diagnostics,
				json_object_get(&diagnostics, item, "severity"));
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
	}
	buffer_string(&params, "]}");
	bool ok = !params.failed && send_notification("textDocument/publishDiagnostics", params.data);
	free(params.data);
	if (parsed) json_document_destroy(&diagnostics);
	return ok;
}

static bool
analyze_and_publish(struct server *server, const struct document *document)
{
	if (!server->compiler) {
		log_message("vittec was not found; diagnostics are unavailable (set VITTEC to its path)");
		return publish_server_diagnostic(server, document, "LSP002",
			"vittec was not found; set VITTEC to enable compiler diagnostics");
	}
	size_t output_length = 0;
	int compiler_status = 0;
	bool timed_out = false;
	char *output = run_compiler(server, document, &output_length, &compiler_status, &timed_out);
	if (!output) {
		log_message("compiler analysis failed for %s", document->uri);
		return publish_server_diagnostic(server, document, "LSP003",
			"Compiler analysis could not be started");
	}
	bool result = publish_compiler_diagnostics(server, document, output,
		output_length, compiler_status, timed_out);
	free(output);
	return result;
}

static struct document *
find_document(struct server *server, const char *uri)
{
	for (size_t i = 0; i < server->document_count; ++i) {
		if (server->documents[i].open && strcmp(server->documents[i].uri, uri) == 0) {
			return &server->documents[i];
		}
	}
	return NULL;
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
	*document = (struct document){ .uri = strdup(uri), .version = -1, .open = true };
	if (!document->uri) {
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
	char *uri = token_string(document, params, "rootUri");
	if (!uri) {
		int folders = json_object_get(document, params, "workspaceFolders");
		if (folders >= 0 && document->tokens[folders].kind == JSON_ARRAY) {
			int first = document->tokens[folders].first_child;
			if (first >= 0) uri = token_string(document, first, "uri");
		}
	}
	if (uri) {
		server->workspace_path = uri_to_path(uri);
		server->workspace_uri = uri;
		return;
	}
	char *legacy = token_string(document, params, "rootPath");
	if (legacy) {
		server->workspace_path = legacy;
		server->workspace_uri = path_to_uri(legacy);
		return;
	}
	server->workspace_path = getcwd(NULL, 0);
	if (server->workspace_path) server->workspace_uri = path_to_uri(server->workspace_path);
}

static bool
initialize_request(struct server *server, const struct json_document *document,
	int id, int params)
{
	if (server->state != SERVER_PREINITIALIZE || server->initialized) {
		return send_error(server, document, id, -32600, "initialize may only be sent once");
	}
	server->position_encoding = choose_position_encoding(server, document, params);
	set_workspace(server, document, params);
	server->initialized = true;
	server->state = SERVER_RUNNING;
	struct buffer result = {0};
	buffer_string(&result, "{\"capabilities\":{\"positionEncoding\":");
	buffer_json_string(&result, server->position_encoding, strlen(server->position_encoding));
	buffer_string(&result, ",\"textDocumentSync\":{\"openClose\":true,\"change\":1,\"save\":{\"includeText\":true}},"
		"\"documentFormattingProvider\":true},"
		"\"serverInfo\":{\"name\":\"vitte-lsp\",\"version\":");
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

static bool
request_identifier_valid(const struct json_document *document, int id)
{
	return id < 0 || document->tokens[id].kind == JSON_STRING
		|| document->tokens[id].kind == JSON_NUMBER
		|| document->tokens[id].kind == JSON_NULL;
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
		if (text_token < 0 || document->tokens[text_token].kind != JSON_STRING
				|| !set_document_text(open, document->tokens[text_token].string,
					document->tokens[text_token].string_length)) {
			free(uri);
			return true;
		}
		if (has_version) { open->versioned = true; open->version = version; }
		bool ok = analyze_and_publish(server, open);
		free(uri);
		return ok;
	}
	if (strcmp(method, "textDocument/didSave") == 0) {
		int text_token = json_object_get(document, params, "text");
		if (text_token >= 0 && document->tokens[text_token].kind == JSON_STRING) {
			if (!set_document_text(open, document->tokens[text_token].string,
					document->tokens[text_token].string_length)) { free(uri); return true; }
		}
		bool ok = analyze_and_publish(server, open);
		free(uri);
		return ok;
	}
	if (strcmp(method, "textDocument/didClose") == 0) {
		bool ok = publish_clear(uri);
		for (size_t i = 0; i < server->document_count; ++i) {
			if (&server->documents[i] == open) {
				free(open->uri); free(open->text);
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
		/* Analysis is synchronous; no cancellable request is advertised yet. */
		if (!notification) sent = send_error(server, &document, id, -32600,
			"$/cancelRequest must be sent as a notification");
	} else if (server->state == SERVER_PREINITIALIZE) {
		if (!notification) sent = send_error(server, &document, id, -32002, "Server not initialized");
	} else if (server->state == SERVER_SHUTDOWN) {
		if (!notification) sent = send_error(server, &document, id, -32600, "Server has shut down");
	} else if (strcmp(method, "textDocument/formatting") == 0) {
		if (!notification) sent = formatting_request(server, &document, id, params);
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
		free(server->documents[i].text);
	}
	free(server->compiler);
	free(server->workspace_uri);
	free(server->workspace_path);
}

int
vitte_lsp_run(const char *argv0)
{
	(void)signal(SIGPIPE, SIG_IGN);
	struct server server = {
		.state = SERVER_PREINITIALIZE,
		.compiler = find_compiler(argv0),
		.position_encoding = "utf-16",
	};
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
