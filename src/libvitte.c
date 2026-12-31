// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE 1
#endif

#include "libvitte.h"

#include "vfs.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

#define LIBVITTE_MAX_SOURCE_BYTES (64u * 1024u * 1024u)
#define LIBVITTE_MAX_OUTPUT_BYTES (128u * 1024u * 1024u)
#define LIBVITTE_DEFAULT_TOTAL_SOURCE_BYTES (256u * 1024u * 1024u)
#define LIBVITTE_DEFAULT_MAX_SESSIONS 256u

struct vitte_context {
	atomic_uint references;
	atomic_bool filesystem_lock;
	uint64_t vfs_revision;
	size_t max_session_source_bytes;
	size_t max_total_source_bytes;
	size_t source_bytes;
	uint32_t max_sessions;
	uint32_t session_count;
	char *compiler_path;
	vitte_vfs *filesystem;
	struct vitte_session *sessions;
};

struct vitte_session {
	vitte_context *context;
	atomic_bool lock;
	atomic_bool cancelled;
	atomic_int active_pid;
	char *source_path;
	char *source_uri;
	char *directory;
	char *source_file;
	char *source_pending_file;
	char *source_previous_file;
	char *snapshot_file;
	char *stdout_file;
	char *stderr_file;
	size_t source_length;
	uint64_t revision;
	bool has_source;
	struct vitte_session *next;
};

struct vitte_result {
	vitte_status status;
	int exit_code;
	uint64_t revision;
	char *semantic_json;
	char *diagnostics_json;
	char *standard_error;
	char *artifact_path;
};

static bool
try_lock(atomic_bool *lock)
{
	bool unlocked = false;
	return atomic_compare_exchange_strong_explicit(lock, &unlocked, true,
		memory_order_acquire, memory_order_relaxed);
}

static void
unlock(atomic_bool *lock)
{
	atomic_store_explicit(lock, false, memory_order_release);
}

static void
lock_blocking(atomic_bool *lock)
{
	while (!try_lock(lock)) (void)sched_yield();
}

static char *
copy_string(const char *text)
{
	if (!text) return NULL;
	size_t length = strlen(text);
	if (length == SIZE_MAX) return NULL;
	char *copy = malloc(length + 1);
	if (copy) memcpy(copy, text, length + 1);
	return copy;
}

static char *
join_path(const char *directory, const char *name)
{
	if (!directory || !name) return NULL;
	size_t left = strlen(directory), right = strlen(name);
	bool slash = left > 0 && directory[left - 1] != '/';
	if (left > SIZE_MAX - right - (slash ? 2u : 1u)) return NULL;
	char *path = malloc(left + right + (slash ? 2u : 1u));
	if (!path) return NULL;
	memcpy(path, directory, left);
	size_t offset = left;
	if (slash) path[offset++] = '/';
	memcpy(path + offset, name, right + 1);
	return path;
}

static bool
context_retain(vitte_context *context)
{
	unsigned references = atomic_load_explicit(&context->references,
		memory_order_relaxed);
	for (;;) {
		if (references == UINT_MAX) return false;
		if (atomic_compare_exchange_weak_explicit(&context->references,
				&references, references + 1, memory_order_relaxed,
				memory_order_relaxed)) return true;
	}
}

static void
context_release(vitte_context *context)
{
	if (!context || atomic_fetch_sub_explicit(&context->references, 1,
			memory_order_acq_rel) != 1) return;
	vfs_destroy(context->filesystem);
	free(context->compiler_path);
	free(context);
}

uint32_t vitte_abi_version(void) { return VITTE_ABI_VERSION; }
uint32_t vitte_library_version_major(void) { return VITTE_LIBRARY_VERSION_MAJOR; }
uint32_t vitte_library_version_minor(void) { return VITTE_LIBRARY_VERSION_MINOR; }

const char *
vitte_status_name(vitte_status status)
{
	switch (status) {
	case VITTE_STATUS_OK: return "ok";
	case VITTE_STATUS_INVALID_ARGUMENT: return "invalid-argument";
	case VITTE_STATUS_OUT_OF_MEMORY: return "out-of-memory";
	case VITTE_STATUS_BUSY: return "busy";
	case VITTE_STATUS_IO_ERROR: return "io-error";
	case VITTE_STATUS_SPAWN_ERROR: return "spawn-error";
	case VITTE_STATUS_COMPILER_ERROR: return "compiler-error";
	case VITTE_STATUS_CANCELLED: return "cancelled";
	case VITTE_STATUS_STALE_REVISION: return "stale-revision";
	case VITTE_STATUS_UNSUPPORTED: return "unsupported";
	case VITTE_STATUS_ABI_MISMATCH: return "abi-mismatch";
	case VITTE_STATUS_RESOURCE_LIMIT: return "resource-limit";
	}
	return "unknown-status";
}

vitte_status
vitte_context_create(const vitte_context_options *options, vitte_context **out_context)
{
	if (!out_context) return VITTE_STATUS_INVALID_ARGUMENT;
	*out_context = NULL;
	size_t options_base_size = offsetof(vitte_context_options, compiler_path)
		+ sizeof(options->compiler_path);
	if (options && (options->struct_size < options_base_size
			|| options->abi_version != VITTE_ABI_VERSION))
		return VITTE_STATUS_ABI_MISMATCH;
	vitte_context *context = calloc(1, sizeof(*context));
	if (!context) return VITTE_STATUS_OUT_OF_MEMORY;
	atomic_init(&context->references, 1);
	atomic_init(&context->filesystem_lock, false);
	context->max_session_source_bytes = LIBVITTE_MAX_SOURCE_BYTES;
	context->max_total_source_bytes = LIBVITTE_DEFAULT_TOTAL_SOURCE_BYTES;
	context->max_sessions = LIBVITTE_DEFAULT_MAX_SESSIONS;
	if (options && options->struct_size >= offsetof(vitte_context_options,
			max_session_source_bytes) + sizeof(options->max_session_source_bytes)
			&& options->max_session_source_bytes)
		context->max_session_source_bytes = options->max_session_source_bytes;
	if (options && options->struct_size >= offsetof(vitte_context_options,
			max_total_source_bytes) + sizeof(options->max_total_source_bytes)
			&& options->max_total_source_bytes)
		context->max_total_source_bytes = options->max_total_source_bytes;
	if (options && options->struct_size >= offsetof(vitte_context_options,
			max_sessions) + sizeof(options->max_sessions)
			&& options->max_sessions)
		context->max_sessions = options->max_sessions;
	if (context->max_session_source_bytes > LIBVITTE_MAX_SOURCE_BYTES) {
		free(context);
		return VITTE_STATUS_INVALID_ARGUMENT;
	}
	context->filesystem = vfs_create();
	context->compiler_path = copy_string(options && options->compiler_path
		&& *options->compiler_path ? options->compiler_path : "vittec");
	if (!context->filesystem || !context->compiler_path) {
		vfs_destroy(context->filesystem);
		free(context->compiler_path);
		free(context);
		return VITTE_STATUS_OUT_OF_MEMORY;
	}
	*out_context = context;
	return VITTE_STATUS_OK;
}

void
vitte_context_destroy(vitte_context *context)
{
	context_release(context);
}

static char *
session_directory(void)
{
	const char *temporary = getenv("TMPDIR");
	if (!temporary || !*temporary) temporary = "/tmp";
	char *pattern = join_path(temporary, "vitte-lib-XXXXXX");
	if (!pattern) return NULL;
	if (!mkdtemp(pattern)) { free(pattern); return NULL; }
	return pattern;
}

static void
session_free_fields(vitte_session *session)
{
	free(session->source_path);
	free(session->source_uri);
	free(session->directory);
	free(session->source_file);
	free(session->source_pending_file);
	free(session->source_previous_file);
	free(session->snapshot_file);
	free(session->stdout_file);
	free(session->stderr_file);
}

static void
remove_session_files(vitte_session *session)
{
	if (session->source_file) (void)remove(session->source_file);
	if (session->source_pending_file) (void)remove(session->source_pending_file);
	if (session->source_previous_file) (void)remove(session->source_previous_file);
	if (session->snapshot_file) (void)remove(session->snapshot_file);
	if (session->stdout_file) (void)remove(session->stdout_file);
	if (session->stderr_file) (void)remove(session->stderr_file);
	if (session->directory) (void)rmdir(session->directory);
}

vitte_status
vitte_session_create(vitte_context *context, const char *source_path,
	vitte_session **out_session)
{
	if (!context || !source_path || !*source_path || !out_session)
		return VITTE_STATUS_INVALID_ARGUMENT;
	*out_session = NULL;
	char *path = strncmp(source_path, "file://", 7) == 0
		? vfs_uri_to_path(source_path) : vfs_path_canonicalize(source_path);
	if (!path) return VITTE_STATUS_INVALID_ARGUMENT;
	char *uri = vfs_path_to_uri(path);
	if (!uri) { free(path); return VITTE_STATUS_OUT_OF_MEMORY; }
	vitte_session *session = calloc(1, sizeof(*session));
	if (!session) { free(path); free(uri); return VITTE_STATUS_OUT_OF_MEMORY; }
	atomic_init(&session->lock, false);
	atomic_init(&session->cancelled, false);
	atomic_init(&session->active_pid, 0);
	session->context = context;
	session->source_path = path;
	session->source_uri = uri;
	session->directory = session_directory();
	if (session->directory) {
		session->source_file = join_path(session->directory, "source.vit");
		session->source_pending_file = join_path(session->directory, "source.pending");
		session->source_previous_file = join_path(session->directory, "source.previous");
		session->snapshot_file = join_path(session->directory, "vfs.snapshot");
		session->stdout_file = join_path(session->directory, "compiler.stdout");
		session->stderr_file = join_path(session->directory, "compiler.stderr");
	}
	if (!session->directory || !session->source_file || !session->source_pending_file
			|| !session->source_previous_file || !session->snapshot_file
			|| !session->stdout_file || !session->stderr_file) {
		remove_session_files(session);
		session_free_fields(session);
		free(session);
		return VITTE_STATUS_IO_ERROR;
	}
	lock_blocking(&context->filesystem_lock);
	if (context->session_count >= context->max_sessions) {
		unlock(&context->filesystem_lock);
		remove_session_files(session);
		session_free_fields(session);
		free(session);
		return VITTE_STATUS_RESOURCE_LIMIT;
	}
	for (vitte_session *existing = context->sessions; existing; existing = existing->next) {
		if (strcmp(existing->source_path, path) == 0) {
			unlock(&context->filesystem_lock);
			remove_session_files(session);
			session_free_fields(session);
			free(session);
			return VITTE_STATUS_INVALID_ARGUMENT;
		}
	}
	char *workspace_path = copy_string(path);
	if (workspace_path) {
		char *slash = strrchr(workspace_path, '/');
		if (slash && slash != workspace_path) *slash = '\0';
		else if (slash) slash[1] = '\0';
		char *workspace_uri = vfs_path_to_uri(workspace_path);
		if (workspace_uri) {
			(void)vfs_add_workspace(context->filesystem, workspace_uri);
			free(workspace_uri);
		}
	}
	free(workspace_path);
	bool opened = vfs_open_document(context->filesystem, session->source_uri,
		"", 0, 0, false);
	if (!opened) {
		unlock(&context->filesystem_lock);
		remove_session_files(session);
		session_free_fields(session);
		free(session);
		return VITTE_STATUS_OUT_OF_MEMORY;
	}
	if (!context_retain(context)) {
		(void)vfs_close_document(context->filesystem, session->source_uri);
		unlock(&context->filesystem_lock);
		remove_session_files(session);
		session_free_fields(session);
		free(session);
		return VITTE_STATUS_OUT_OF_MEMORY;
	}
	session->next = context->sessions;
	context->sessions = session;
	++context->session_count;
	unlock(&context->filesystem_lock);
	*out_session = session;
	return VITTE_STATUS_OK;
}

void
vitte_session_destroy(vitte_session *session)
{
	if (!session) return;
	atomic_store_explicit(&session->cancelled, true, memory_order_release);
	int pid = atomic_load_explicit(&session->active_pid, memory_order_acquire);
	if (pid > 0) (void)kill(-pid, SIGTERM);
	lock_blocking(&session->lock);
	lock_blocking(&session->context->filesystem_lock);
	(void)vfs_close_document(session->context->filesystem, session->source_uri);
	vitte_session **link = &session->context->sessions;
	while (*link && *link != session) link = &(*link)->next;
	if (*link == session) {
		*link = session->next;
		if (session->context->source_bytes >= session->source_length)
			session->context->source_bytes -= session->source_length;
		else session->context->source_bytes = 0;
		if (session->context->session_count) --session->context->session_count;
	}
	unlock(&session->context->filesystem_lock);
	remove_session_files(session);
	session_free_fields(session);
	vitte_context *context = session->context;
	free(session);
	context_release(context);
}

static bool
write_bytes_file(const char *path, const char *data, size_t length)
{
	FILE *stream = fopen(path, "wb");
	if (!stream) return false;
	bool ok = !length || fwrite(data, 1, length, stream) == length;
	if (fclose(stream) != 0) ok = false;
	return ok;
}

vitte_status
vitte_session_update(vitte_session *session, const char *utf8_source,
	size_t source_length, uint64_t revision)
{
	if (!session || (!utf8_source && source_length > 0)
			|| revision > INT64_MAX)
		return VITTE_STATUS_INVALID_ARGUMENT;
	if (source_length > session->context->max_session_source_bytes)
		return VITTE_STATUS_RESOURCE_LIMIT;
	if (!try_lock(&session->lock)) return VITTE_STATUS_BUSY;
	if (session->has_source && revision <= session->revision) {
		unlock(&session->lock);
		return VITTE_STATUS_STALE_REVISION;
	}
	char *source = malloc(source_length + 1);
	if (!source) { unlock(&session->lock); return VITTE_STATUS_OUT_OF_MEMORY; }
	if (source_length) memcpy(source, utf8_source, source_length);
	source[source_length] = '\0';
	lock_blocking(&session->context->filesystem_lock);
	if (session->context->source_bytes < session->source_length) {
		unlock(&session->context->filesystem_lock);
		free(source); unlock(&session->lock); return VITTE_STATUS_IO_ERROR;
	}
	size_t retained_bytes = session->context->source_bytes - session->source_length;
	if (source_length > session->context->max_total_source_bytes - retained_bytes) {
		unlock(&session->context->filesystem_lock);
		free(source); unlock(&session->lock); return VITTE_STATUS_RESOURCE_LIMIT;
	}
	if (!write_bytes_file(session->source_pending_file, source, source_length)) {
		(void)remove(session->source_pending_file);
		unlock(&session->context->filesystem_lock);
		free(source); unlock(&session->lock); return VITTE_STATUS_IO_ERROR;
	}
	bool had_source = session->has_source;
	if (had_source && rename(session->source_file,
			session->source_previous_file) != 0) {
		(void)remove(session->source_pending_file);
		unlock(&session->context->filesystem_lock);
		free(source); unlock(&session->lock); return VITTE_STATUS_IO_ERROR;
	}
	if (rename(session->source_pending_file, session->source_file) != 0) {
		if (had_source)
			(void)rename(session->source_previous_file, session->source_file);
		(void)remove(session->source_pending_file);
		unlock(&session->context->filesystem_lock);
		free(source); unlock(&session->lock); return VITTE_STATUS_IO_ERROR;
	}
	bool updated = false;
	if (session->context->vfs_revision < INT64_MAX) {
		++session->context->vfs_revision;
		updated = vfs_update_document(session->context->filesystem,
			session->source_uri, source, source_length,
			(int64_t)session->context->vfs_revision, true);
	}
	if (updated) {
		session->context->source_bytes = retained_bytes + source_length;
		session->source_length = source_length;
		if (had_source) (void)remove(session->source_previous_file);
	} else {
		(void)remove(session->source_file);
		if (had_source)
			(void)rename(session->source_previous_file, session->source_file);
	}
	unlock(&session->context->filesystem_lock);
	if (!updated) {
		free(source); unlock(&session->lock); return VITTE_STATUS_IO_ERROR;
	}
	free(source);
	session->revision = revision;
	session->has_source = true;
	atomic_store_explicit(&session->cancelled, false, memory_order_release);
	unlock(&session->lock);
	return VITTE_STATUS_OK;
}

static bool
write_vfs_snapshot(vitte_session *session)
{
	FILE *stream = fopen(session->snapshot_file, "wb");
	if (!stream) return false;
	/* Serialize the live VFS while holding its lock instead of cloning all open
	 * document buffers into a second full-size snapshot allocation. */
	lock_blocking(&session->context->filesystem_lock);
	bool ok = vfs_snapshot_write(session->context->filesystem, stream);
	unlock(&session->context->filesystem_lock);
	if (stream && fclose(stream) != 0) ok = false;
	return ok;
}

static char *
read_file(const char *path, size_t limit)
{
	FILE *stream = fopen(path, "rb");
	if (!stream) return NULL;
	if (fseek(stream, 0, SEEK_END) != 0) { fclose(stream); return NULL; }
	long end = ftell(stream);
	if (end < 0 || (uintmax_t)end > (uintmax_t)limit || fseek(stream, 0, SEEK_SET) != 0) {
		fclose(stream);
		return NULL;
	}
	size_t length = (size_t)end;
	char *data = malloc(length + 1);
	if (!data) { fclose(stream); return NULL; }
	bool ok = !length || fread(data, 1, length, stream) == length;
	if (fclose(stream) != 0) ok = false;
	if (!ok) { free(data); return NULL; }
	data[length] = '\0';
	return data;
}

static vitte_result *
result_create(uint64_t revision)
{
	vitte_result *result = calloc(1, sizeof(*result));
	if (!result) return NULL;
	result->status = VITTE_STATUS_OK;
	result->exit_code = -1;
	result->revision = revision;
	return result;
}

static vitte_status
run_compiler(vitte_session *session, char *const arguments[], vitte_result *result)
{
	if (!write_vfs_snapshot(session)) return VITTE_STATUS_IO_ERROR;
	(void)remove(session->stdout_file);
	(void)remove(session->stderr_file);
	posix_spawn_file_actions_t actions;
	posix_spawnattr_t attributes;
	if (posix_spawn_file_actions_init(&actions) != 0) return VITTE_STATUS_SPAWN_ERROR;
	int action_error = posix_spawn_file_actions_addopen(&actions, STDIN_FILENO,
		session->source_file, O_RDONLY, 0);
	if (!action_error) action_error = posix_spawn_file_actions_addopen(&actions,
		STDOUT_FILENO, session->stdout_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (!action_error) action_error = posix_spawn_file_actions_addopen(&actions,
		STDERR_FILENO, session->stderr_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (action_error) {
		posix_spawn_file_actions_destroy(&actions);
		return VITTE_STATUS_SPAWN_ERROR;
	}
	if (posix_spawnattr_init(&attributes) != 0) {
		posix_spawn_file_actions_destroy(&actions);
		return VITTE_STATUS_SPAWN_ERROR;
	}
	short flags = POSIX_SPAWN_SETPGROUP;
	int attr_error = posix_spawnattr_setflags(&attributes, flags);
	if (!attr_error) attr_error = posix_spawnattr_setpgroup(&attributes, 0);
	if (attr_error) {
		posix_spawnattr_destroy(&attributes);
		posix_spawn_file_actions_destroy(&actions);
		return VITTE_STATUS_SPAWN_ERROR;
	}
	pid_t child = 0;
	int spawn_error = posix_spawnp(&child, session->context->compiler_path,
		&actions, &attributes, arguments, environ);
	posix_spawnattr_destroy(&attributes);
	posix_spawn_file_actions_destroy(&actions);
	if (spawn_error != 0) return VITTE_STATUS_SPAWN_ERROR;
	atomic_store_explicit(&session->active_pid, (int)child, memory_order_release);
	if (atomic_load_explicit(&session->cancelled, memory_order_acquire))
		(void)kill(-child, SIGTERM);
	int wait_status = 0;
	while (waitpid(child, &wait_status, 0) < 0) {
		if (errno == EINTR) continue;
		atomic_store_explicit(&session->active_pid, 0, memory_order_release);
		return VITTE_STATUS_SPAWN_ERROR;
	}
	atomic_store_explicit(&session->active_pid, 0, memory_order_release);
	result->exit_code = WIFEXITED(wait_status) ? WEXITSTATUS(wait_status)
		: WIFSIGNALED(wait_status) ? 128 + WTERMSIG(wait_status) : -1;
	result->standard_error = read_file(session->stderr_file, LIBVITTE_MAX_OUTPUT_BYTES);
	if (!result->standard_error) return VITTE_STATUS_IO_ERROR;
	/* JSON-formatted diagnostics and raw stderr are the same captured bytes. */
	result->diagnostics_json = result->standard_error;
	if (atomic_load_explicit(&session->cancelled, memory_order_acquire))
		return VITTE_STATUS_CANCELLED;
	return result->exit_code == 0 ? VITTE_STATUS_OK : VITTE_STATUS_COMPILER_ERROR;
}

static vitte_status
prepare_operation(vitte_session *session, vitte_result **out_result,
	vitte_result **operation_result)
{
	if (!session || !out_result) return VITTE_STATUS_INVALID_ARGUMENT;
	*out_result = NULL;
	if (!try_lock(&session->lock)) return VITTE_STATUS_BUSY;
	if (!session->has_source) { unlock(&session->lock); return VITTE_STATUS_INVALID_ARGUMENT; }
	atomic_store_explicit(&session->cancelled, false, memory_order_release);
	*operation_result = result_create(session->revision);
	if (!*operation_result) { unlock(&session->lock); return VITTE_STATUS_OUT_OF_MEMORY; }
	return VITTE_STATUS_OK;
}

vitte_status
vitte_session_analyze(vitte_session *session, vitte_result **out_result)
{
	vitte_result *result = NULL;
	vitte_status status = prepare_operation(session, out_result, &result);
	if (status != VITTE_STATUS_OK) return status;
	char *arguments[] = {
		session->context->compiler_path,
		"--editor-json", "--diagnostic-format", "json",
		"--editor-source-path", session->source_path,
		"--editor-vfs-snapshot", session->snapshot_file, "-", NULL,
	};
	status = run_compiler(session, arguments, result);
	if (status == VITTE_STATUS_OK) {
		result->semantic_json = read_file(session->stdout_file, LIBVITTE_MAX_OUTPUT_BYTES);
		if (!result->semantic_json) status = VITTE_STATUS_IO_ERROR;
	}
	result->status = status;
	*out_result = result;
	unlock(&session->lock);
	return status;
}

static const char *
artifact_name(vitte_artifact_kind kind)
{
	switch (kind) {
	case VITTE_ARTIFACT_EXECUTABLE: return "exe";
	case VITTE_ARTIFACT_OBJECT: return "obj";
	case VITTE_ARTIFACT_STATIC_LIBRARY: return "staticlib";
	case VITTE_ARTIFACT_SHARED_LIBRARY: return "sharedlib";
	case VITTE_ARTIFACT_LLVM_IR: return "llvm-ir";
	case VITTE_ARTIFACT_LLVM_BITCODE: return "llvm-bc";
	case VITTE_ARTIFACT_ASSEMBLY: return "asm";
	}
	return NULL;
}

static bool
optimization_valid(const char *optimization)
{
	return !optimization || !*optimization || strcmp(optimization, "O0") == 0
		|| strcmp(optimization, "O1") == 0 || strcmp(optimization, "O2") == 0
		|| strcmp(optimization, "O3") == 0 || strcmp(optimization, "Os") == 0
		|| strcmp(optimization, "Oz") == 0;
}

vitte_status
vitte_session_compile(vitte_session *session, const vitte_compile_options *options,
	vitte_result **out_result)
{
	if (!options || options->struct_size < sizeof(*options)
			|| options->abi_version != VITTE_ABI_VERSION)
		return VITTE_STATUS_ABI_MISMATCH;
	const char *format = artifact_name(options->artifact);
	if (!format || !optimization_valid(options->optimization))
		return VITTE_STATUS_INVALID_ARGUMENT;
	vitte_result *result = NULL;
	vitte_status status = prepare_operation(session, out_result, &result);
	if (status != VITTE_STATUS_OK) return status;
	char *output = options->output_path ? copy_string(options->output_path)
		: join_path(session->directory, options->artifact == VITTE_ARTIFACT_EXECUTABLE
			? "program" : "artifact.out");
	char *emit_arg = NULL, *target_arg = NULL, *cpu_arg = NULL, *features_arg = NULL;
	if (output) {
		size_t size = strlen(format) + sizeof("--emit=");
		emit_arg = malloc(size);
		if (emit_arg) (void)snprintf(emit_arg, size, "--emit=%s", format);
	}
	if (options->target && *options->target) {
		size_t size = strlen(options->target) + sizeof("--target=");
		target_arg = malloc(size);
		if (target_arg) (void)snprintf(target_arg, size, "--target=%s", options->target);
	}
	if (options->cpu && *options->cpu) {
		size_t size = strlen(options->cpu) + sizeof("--cpu=");
		cpu_arg = malloc(size);
		if (cpu_arg) (void)snprintf(cpu_arg, size, "--cpu=%s", options->cpu);
	}
	if (options->features && *options->features) {
		size_t size = strlen(options->features) + sizeof("--features=");
		features_arg = malloc(size);
		if (features_arg) (void)snprintf(features_arg, size, "--features=%s", options->features);
	}
	char *optimization_arg = NULL;
	if (options->optimization && *options->optimization) {
		size_t size = strlen(options->optimization) + 2;
		optimization_arg = malloc(size);
		if (optimization_arg) (void)snprintf(optimization_arg, size, "-%s", options->optimization);
	}
	if (!output || !emit_arg || ((options->target && *options->target) && !target_arg)
			|| ((options->cpu && *options->cpu) && !cpu_arg)
			|| ((options->features && *options->features) && !features_arg)
			|| ((options->optimization && *options->optimization) && !optimization_arg)) {
		status = VITTE_STATUS_OUT_OF_MEMORY;
	} else {
		char *arguments[16];
		size_t count = 0;
		arguments[count++] = session->context->compiler_path;
		arguments[count++] = "--diagnostic-format";
		arguments[count++] = "json";
		arguments[count++] = "--editor-vfs-snapshot";
		arguments[count++] = session->snapshot_file;
		arguments[count++] = emit_arg;
		if (target_arg) arguments[count++] = target_arg;
		if (cpu_arg) arguments[count++] = cpu_arg;
		if (features_arg) arguments[count++] = features_arg;
		if (optimization_arg) arguments[count++] = optimization_arg;
		arguments[count++] = "-o";
		arguments[count++] = output;
		arguments[count++] = session->source_path;
		arguments[count] = NULL;
		status = run_compiler(session, arguments, result);
		result->artifact_path = copy_string(output);
		if (!result->artifact_path && status == VITTE_STATUS_OK) status = VITTE_STATUS_OUT_OF_MEMORY;
	}
	free(output); free(emit_arg); free(target_arg); free(cpu_arg);
	free(features_arg); free(optimization_arg);
	result->status = status;
	*out_result = result;
	unlock(&session->lock);
	return status;
}

vitte_status
vitte_session_cancel(vitte_session *session)
{
	if (!session) return VITTE_STATUS_INVALID_ARGUMENT;
	atomic_store_explicit(&session->cancelled, true, memory_order_release);
	int pid = atomic_load_explicit(&session->active_pid, memory_order_acquire);
	if (pid > 0 && kill(-pid, SIGTERM) != 0 && errno != ESRCH) return VITTE_STATUS_IO_ERROR;
	return VITTE_STATUS_OK;
}

void
vitte_result_destroy(vitte_result *result)
{
	if (!result) return;
	free(result->semantic_json);
	free(result->standard_error);
	free(result->artifact_path);
	free(result);
}

vitte_status vitte_result_status(const vitte_result *result)
{ return result ? result->status : VITTE_STATUS_INVALID_ARGUMENT; }
int vitte_result_exit_code(const vitte_result *result)
{ return result ? result->exit_code : -1; }
uint64_t vitte_result_revision(const vitte_result *result)
{ return result ? result->revision : 0; }
const char *vitte_result_semantic_json(const vitte_result *result)
{ return result ? result->semantic_json : NULL; }
const char *vitte_result_diagnostics_json(const vitte_result *result)
{ return result ? result->diagnostics_json : NULL; }
const char *vitte_result_standard_error(const vitte_result *result)
{ return result ? result->standard_error : NULL; }
const char *vitte_result_artifact_path(const vitte_result *result)
{ return result ? result->artifact_path : NULL; }
