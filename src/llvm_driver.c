// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "llvm_driver.h"
#include "profile_metrics.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if defined(_WIN32)
#include <io.h>
#include <process.h>
#include <windows.h>
#else
#include <dirent.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

static void
set_error(char *error, size_t error_size, const char *format,
	const char *value)
{
	if (error && error_size)
		(void)snprintf(error, error_size, format, value ? value : "unknown");
}

static bool is_file(const char *path);
static char *join_path(const char *left, const char *right);
static char *append_suffix(const char *path, const char *suffix);
static char *copy_string(const char *value);

static bool
is_executable(const char *path)
{
	if (!is_file(path)) return false;
#if defined(_WIN32)
	return _access(path, 0) == 0;
#else
	return access(path, X_OK) == 0;
#endif
}

static bool
executable_on_path(const char *name)
{
	if (!name || !*name) return false;
	if (strchr(name, '/') || strchr(name, '\\')) return is_executable(name);
	const char *path = getenv("PATH");
	if (!path) return false;
#if defined(_WIN32)
	const char separator = ';';
#else
	const char separator = ':';
#endif
	const char *segment = path;
	for (;;) {
		const char *end = strchr(segment, separator);
		size_t directory_size = end ? (size_t)(end - segment) : strlen(segment);
		char *directory = NULL;
		if (directory_size == 0) {
			directory = copy_string(".");
		} else {
			directory = malloc(directory_size + 1);
			if (directory) {
				memcpy(directory, segment, directory_size);
				directory[directory_size] = '\0';
			}
		}
		char *candidate = directory ? join_path(directory, name) : NULL;
		free(directory);
		if (candidate && is_executable(candidate)) {
			free(candidate);
			return true;
		}
#if defined(_WIN32)
		if (candidate && !strchr(name, '.')) {
			char *with_extension = append_suffix(candidate, ".exe");
			if (with_extension && is_executable(with_extension)) {
				free(with_extension);
				free(candidate);
				return true;
			}
			free(with_extension);
		}
#endif
		free(candidate);
		if (!end) break;
		segment = end + 1;
	}
	return false;
}

enum selected_linker {
	LINKER_AUTO,
	LINKER_LLD,
	LINKER_GNU,
	LINKER_GOLD,
	LINKER_MOLD,
	LINKER_APPLE,
	LINKER_MSVC,
	LINKER_DRIVER,
};

static enum selected_linker
parse_linker_selection(const char *value)
{
	if (!value || !*value || strcmp(value, "auto") == 0) return LINKER_AUTO;
	if (strcmp(value, "lld") == 0) return LINKER_LLD;
	if (strcmp(value, "gnu") == 0 || strcmp(value, "bfd") == 0)
		return LINKER_GNU;
	if (strcmp(value, "gold") == 0) return LINKER_GOLD;
	if (strcmp(value, "mold") == 0) return LINKER_MOLD;
	if (strcmp(value, "apple") == 0) return LINKER_APPLE;
	if (strcmp(value, "msvc") == 0) return LINKER_MSVC;
	return LINKER_DRIVER;
}

static const char *
target_lld_name(const char *triple)
{
	const char *target = triple ? triple : "";
	if (strstr(target, "wasi") || strstr(target, "wasm")) return "wasm-ld";
	if (strstr(target, "windows-msvc")) return "lld-link";
	if (strstr(target, "apple-") || strstr(target, "darwin"))
		return "ld64.lld";
#if defined(__APPLE__)
	if (!triple) return "ld64.lld";
#elif defined(_WIN32)
	if (!triple) return "lld-link";
#endif
	return "ld.lld";
}

static bool
is_elf_target(const char *triple, bool darwin, bool windows, bool wasm)
{
	if (darwin || windows || wasm) return false;
	if (triple)
		return strstr(triple, "linux") || strstr(triple, "freebsd")
			|| strstr(triple, "openbsd") || strstr(triple, "netbsd")
			|| strstr(triple, "dragonfly") || strstr(triple, "solaris")
			|| strstr(triple, "illumos") || strstr(triple, "haiku");
#if defined(__linux__) || defined(__FreeBSD__) || defined(__OpenBSD__) \
	|| defined(__NetBSD__) || defined(__DragonFly__) || defined(__sun)
	return true;
#else
	return false;
#endif
}

static int
resolve_linker_selection(const char *requested, const char *triple,
	bool use_lto, enum llvm_driver_lto_mode lto,
	enum selected_linker *selected, const char **driver_option,
	char *error, size_t error_size)
{
	enum selected_linker choice = parse_linker_selection(requested);
	const char *lld_name = target_lld_name(triple);
	bool apple_target = triple
		? strstr(triple, "apple-") != NULL || strstr(triple, "darwin") != NULL
#if defined(__APPLE__)
		: true;
#else
		: false;
#endif
	if (lto == LLVM_DRIVER_LTO_THIN) {
		if (choice != LINKER_AUTO && choice != LINKER_LLD) {
			set_error(error, error_size,
				"ThinLTO requires LLD; selected linker is not LLD: %s",
				requested ? requested : "auto");
			return -1;
		}
		choice = LINKER_LLD;
	}
	if (choice == LINKER_AUTO && executable_on_path(lld_name))
		choice = LINKER_LLD;
	else if (choice == LINKER_AUTO && triple
			&& (strstr(triple, "wasm") || strstr(triple, "wasi"))) {
		set_error(error, error_size,
			"WASI/WebAssembly executable linking requires 'wasm-ld' on PATH: %s",
			triple);
		return -1;
	}
	if (choice == LINKER_AUTO) {
		*selected = LINKER_AUTO;
		*driver_option = NULL;
		return 0;
	}
	if (choice == LINKER_DRIVER) {
		*selected = choice;
		*driver_option = NULL;
		return 0;
	}
	if (choice == LINKER_LLD) {
		if (!executable_on_path(lld_name)) {
			set_error(error, error_size,
				"LLD was requested but target linker '%s' was not found on PATH",
				lld_name);
			return -1;
		}
		*driver_option = "-fuse-ld=lld";
	} else if (choice == LINKER_GNU) {
		if (!executable_on_path("ld.bfd") && !executable_on_path("ld")) {
			set_error(error, error_size,
				"GNU ld was requested but neither 'ld.bfd' nor 'ld' was found on PATH",
				"GNU ld missing");
			return -1;
		}
		*driver_option = "-fuse-ld=bfd";
	} else if (choice == LINKER_GOLD) {
		if (!executable_on_path("ld.gold")) {
			set_error(error, error_size,
				"gold was requested but 'ld.gold' was not found on PATH",
				"gold missing");
			return -1;
		}
		*driver_option = "-fuse-ld=gold";
	} else if (choice == LINKER_MOLD) {
		if (!executable_on_path("mold")) {
			set_error(error, error_size,
				"mold was requested but 'mold' was not found on PATH",
				"mold missing");
			return -1;
		}
		*driver_option = "-fuse-ld=mold";
	} else if (choice == LINKER_APPLE) {
		if (!apple_target) {
			set_error(error, error_size,
				"Apple ld requires an Apple target triple: %s",
				triple ? triple : "<host target>");
			return -1;
		}
#if !defined(__APPLE__)
		set_error(error, error_size,
			"Apple ld is available only through the macOS SDK toolchain: %s",
			triple);
		return -1;
#else
		if (!executable_on_path("ld")) {
			set_error(error, error_size,
				"Apple ld was requested but the system linker was not found: %s",
				"ld");
			return -1;
		}
#endif
		*driver_option = NULL;
	} else {
		set_error(error, error_size,
			"MSVC linker integration is not available in this target driver: %s",
			requested ? requested : "msvc");
		return -1;
	}
	if (choice != LINKER_APPLE && apple_target && choice != LINKER_LLD) {
		set_error(error, error_size,
			"selected linker does not support Apple target triple '%s'",
			triple ? triple : "host Apple target");
		return -1;
	}
	if (choice == LINKER_GOLD || choice == LINKER_GNU || choice == LINKER_MOLD) {
		if ((triple && (strstr(triple, "wasm")
				|| strstr(triple, "windows-msvc")))
#if defined(_WIN32)
				|| (!triple && choice != LINKER_MOLD)
#endif
				) {
			set_error(error, error_size,
				"selected linker does not support target triple '%s'",
				triple);
			return -1;
		}
	}
	(void)use_lto;
	*selected = choice;
	return 0;
}

static bool
is_file(const char *path)
{
	struct stat status;
	if (!path || stat(path, &status) != 0) return false;
#if defined(_WIN32)
	return (status.st_mode & _S_IFMT) == _S_IFREG;
#else
	return S_ISREG(status.st_mode);
#endif
}

static bool
is_directory(const char *path)
{
	struct stat status;
	if (!path || stat(path, &status) != 0) return false;
#if defined(_WIN32)
	return (status.st_mode & _S_IFMT) == _S_IFDIR;
#else
	return S_ISDIR(status.st_mode);
#endif
}

static char *
join_path(const char *left, const char *right)
{
	if (!left || !right) return NULL;
	size_t left_size = strlen(left), right_size = strlen(right);
	if (left_size > SIZE_MAX - right_size - 2) return NULL;
	char *result = malloc(left_size + right_size + 2);
	if (!result) return NULL;
	(void)snprintf(result, left_size + right_size + 2, "%s/%s", left, right);
	return result;
}

static char *
append_suffix(const char *path, const char *suffix)
{
	if (!path || !suffix) return NULL;
	size_t path_size = strlen(path), suffix_size = strlen(suffix);
	if (path_size > SIZE_MAX - suffix_size - 1) return NULL;
	char *result = malloc(path_size + suffix_size + 1);
	if (!result) return NULL;
	memcpy(result, path, path_size);
	memcpy(result + path_size, suffix, suffix_size + 1);
	return result;
}

static const char *
path_basename(const char *path)
{
	const char *base = path ? strrchr(path, '/') : NULL;
	const char *backslash = path ? strrchr(path, '\\') : NULL;
	if (backslash && (!base || backslash > base)) base = backslash;
	return base ? base + 1 : path;
}

static int
rename_dsym_binary(const char *bundle, const char *artifact_path,
	const char *final_artifact_path)
{
	if (!bundle || !artifact_path || !final_artifact_path) return -1;
	const char *old_name = path_basename(artifact_path);
	const char *new_name = path_basename(final_artifact_path);
	if (strcmp(old_name, new_name) == 0) return 0;
	char *dwarf_directory = join_path(bundle, "Contents/Resources/DWARF");
	char *old_file = dwarf_directory ? join_path(dwarf_directory, old_name) : NULL;
	char *new_file = dwarf_directory ? join_path(dwarf_directory, new_name) : NULL;
	int result = old_file && new_file ? rename(old_file, new_file) : -1;
	free(dwarf_directory);
	free(old_file);
	free(new_file);
	return result;
}

#if !defined(_WIN32)
static int
remove_dsym_tree(const char *path)
{
	struct stat status;
	if (lstat(path, &status) != 0) return errno == ENOENT ? 0 : -1;
	if (!S_ISDIR(status.st_mode) || S_ISLNK(status.st_mode))
		return unlink(path);
	DIR *directory = opendir(path);
	if (!directory) return -1;
	int result = 0;
	struct dirent *entry;
	while ((entry = readdir(directory))) {
		if (strcmp(entry->d_name, ".") == 0
				|| strcmp(entry->d_name, "..") == 0) continue;
		char *child = join_path(path, entry->d_name);
		if (!child || remove_dsym_tree(child) != 0) result = -1;
		free(child);
	}
	if (closedir(directory) != 0) result = -1;
	if (result == 0 && rmdir(path) != 0) result = -1;
	return result;
}
#else
static int
remove_dsym_tree(const char *path)
{
	(void)path;
	return -1;
}
#endif

static int
publish_dsym_bundle(const char *stage, const char *destination,
	const char *backup)
{
#if defined(_WIN32)
	(void)stage;
	(void)destination;
	(void)backup;
	return -1;
#else
	bool has_backup = false;
	if (rename(destination, backup) == 0) {
		has_backup = true;
	} else if (errno != ENOENT) {
		return -1;
	}
	if (rename(stage, destination) != 0) {
		int saved_error = errno;
		if (has_backup) (void)rename(backup, destination);
		errno = saved_error;
		return -1;
	}
	if (has_backup) (void)remove_dsym_tree(backup);
	return 0;
#endif
}

static char *
copy_string(const char *value)
{
	if (!value) return NULL;
	size_t length = strlen(value);
	char *copy = malloc(length + 1);
	if (copy) memcpy(copy, value, length + 1);
	return copy;
}

static long
current_process_id(void)
{
#if defined(_WIN32)
	return (long)_getpid();
#else
	return (long)getpid();
#endif
}

static char *
runtime_from_root(const char *root)
{
	if (!root || !*root) return NULL;
	const char *candidates[] = { "rt", "lib/vitte", "lib/vitte/runtime" };
	for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
		char *candidate = join_path(root, candidates[i]);
		char *runtime = candidate ? join_path(candidate, "vitte.c") : NULL;
		bool available = is_file(runtime);
		free(runtime);
		if (available) return candidate;
		free(candidate);
	}
	return NULL;
}

static char *
find_runtime(const char *requested, const char *compiler_path)
{
	if (requested) {
		char *direct_source = join_path(requested, "vitte.c");
		if (is_file(direct_source)) {
			free(direct_source);
			return copy_string(requested);
		}
		free(direct_source);
		return runtime_from_root(requested);
	}
	const char *runtime_env = getenv("VITTE_RUNTIME_DIR");
	if (runtime_env && *runtime_env) {
		char *direct_source = join_path(runtime_env, "vitte.c");
		if (is_file(direct_source)) {
			free(direct_source);
			return copy_string(runtime_env);
		}
		free(direct_source);
		return runtime_from_root(runtime_env);
	}
	const char *root_env = getenv("VITTE_ROOT");
	char *runtime = runtime_from_root(root_env);
	if (runtime) return runtime;
#if !defined(_WIN32)
	if (compiler_path && *compiler_path) {
		char resolved[4096];
		if (realpath(compiler_path, resolved)) {
			char *slash = strrchr(resolved, '/');
			if (slash) {
				*slash = '\0';
				runtime = runtime_from_root(resolved);
				if (runtime) return runtime;
				slash = strrchr(resolved, '/');
				if (slash) {
					*slash = '\0';
					runtime = runtime_from_root(resolved);
					if (runtime) return runtime;
				}
			}
		}
	}
#endif
	return NULL;
}

static int
run_program_direct(char *const arguments[], char *const environment[])
{
#if defined(_WIN32)
	intptr_t status = environment
		? _spawnvpe(_P_WAIT, arguments[0], (const char *const *)arguments,
			(const char *const *)environment)
		: _spawnvp(_P_WAIT, arguments[0], (const char *const *)arguments);
	return status < 0 ? -1 : (int)status;
#else
	pid_t process;
	int error = posix_spawnp(&process, arguments[0], NULL, NULL, arguments,
		environment ? environment : environ);
	if (error) {
		errno = error;
		return -1;
	}
	int status;
	while (waitpid(process, &status, 0) < 0) {
		if (errno == EINTR) continue;
		return -1;
	}
	if (WIFEXITED(status)) return WEXITSTATUS(status);
	if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
	return 1;
#endif
}

static FILE *
open_response_file(char *path, size_t path_size)
{
#if defined(_WIN32)
	char directory[MAX_PATH + 1];
	DWORD length = GetTempPathA(MAX_PATH, directory);
	if (length == 0 || length >= MAX_PATH
			|| !GetTempFileNameA(directory, "vtt", 0, path)) {
		errno = EIO;
		return NULL;
	}
	if (strlen(path) >= path_size) {
		(void)DeleteFileA(path);
		errno = ENAMETOOLONG;
		return NULL;
	}
	FILE *stream = fopen(path, "wb");
	if (!stream) (void)DeleteFileA(path);
	return stream;
#else
	const char *directory = getenv("TMPDIR");
	if (!directory || !*directory) directory = "/tmp";
	int written = snprintf(path, path_size, "%s/vitte-link-args.XXXXXX",
		directory);
	if (written < 0 || (size_t)written >= path_size) {
		errno = ENAMETOOLONG;
		return NULL;
	}
	int descriptor = mkstemp(path);
	if (descriptor < 0) return NULL;
	FILE *stream = fdopen(descriptor, "wb");
	if (!stream) {
		int saved_error = errno;
		(void)close(descriptor);
		(void)unlink(path);
		errno = saved_error;
	}
	return stream;
#endif
}

static bool
write_response_argument(FILE *stream, const char *argument)
{
	if (fputc('"', stream) == EOF) return false;
	for (const unsigned char *cursor = (const unsigned char *)argument;
			*cursor; ++cursor) {
		if (*cursor == '\n' || *cursor == '\r') {
			errno = EINVAL;
			return false;
		}
		if ((*cursor == '\\' || *cursor == '"')
				&& fputc('\\', stream) == EOF) return false;
		if (fputc(*cursor, stream) == EOF) return false;
	}
	return fputs("\"\n", stream) >= 0;
}

static int
run_program_with_environment(char *const arguments[], char *const environment[])
{
	size_t argument_count = 0;
	size_t response_bytes = 0;
	for (size_t i = 1; arguments[i]; ++i) {
		size_t length = strlen(arguments[i]);
		if (length > SIZE_MAX - response_bytes - 4) {
			errno = E2BIG;
			return -2;
		}
		response_bytes += length + 4;
		++argument_count;
	}
	if (response_bytes < 48 * 1024 && argument_count < 1024)
		return run_program_direct(arguments, environment);
	char response_path[4096];
	FILE *response = open_response_file(response_path, sizeof(response_path));
	if (!response) return -2;
	bool written = true;
	errno = 0;
	for (size_t i = 1; arguments[i]; ++i) {
		if (!write_response_argument(response, arguments[i])) {
			written = false;
			break;
		}
	}
	if (fclose(response) != 0) written = false;
	if (!written) {
		int saved_error = EIO;
#if defined(_WIN32)
		(void)DeleteFileA(response_path);
#else
		(void)unlink(response_path);
#endif
		errno = saved_error;
		return -2;
	}
	char *response_argument = malloc(strlen(response_path) + 2);
	if (!response_argument) {
#if defined(_WIN32)
		(void)DeleteFileA(response_path);
#else
		(void)unlink(response_path);
#endif
		errno = ENOMEM;
		return -2;
	}
	response_argument[0] = '@';
	memcpy(response_argument + 1, response_path, strlen(response_path) + 1);
	char *response_arguments[] = {
		arguments[0], response_argument, NULL,
	};
	int result = run_program_direct(response_arguments, environment);
#if defined(_WIN32)
	(void)DeleteFileA(response_path);
#else
	(void)unlink(response_path);
#endif
	free(response_argument);
	return result;
}

static int
run_program(char *const arguments[])
{
	return run_program_with_environment(arguments, NULL);
}

static char **
zero_archive_date_environment(void)
{
#if defined(__APPLE__)
	size_t count = 0;
	for (char **entry = environ; entry && *entry; ++entry)
		if (strncmp(*entry, "ZERO_AR_DATE=", sizeof("ZERO_AR_DATE=") - 1) != 0)
			++count;
	if (count > (SIZE_MAX / sizeof(char *)) - 2) return NULL;
	char **environment = calloc(count + 2, sizeof(*environment));
	if (!environment) return NULL;
	size_t output = 0;
	for (char **entry = environ; entry && *entry; ++entry)
		if (strncmp(*entry, "ZERO_AR_DATE=", sizeof("ZERO_AR_DATE=") - 1) != 0)
			environment[output++] = *entry;
	environment[output] = (char *)"ZERO_AR_DATE=1";
	return environment;
#else
	return NULL;
#endif
}

static int
archive_objects(const char *const *object_paths, size_t object_count,
	const char *archive_path,
	char *error, size_t error_size)
{
	const char *configured = getenv("LLVM_AR");
	if (!configured || !*configured) configured = getenv("AR");
	const char *candidates[] = { configured, "llvm-ar", "ar" };
	char **archive_environment = zero_archive_date_environment();
#if defined(__APPLE__)
	if (!archive_environment) {
		set_error(error, error_size,
			"cannot prepare deterministic archive environment: %s", "memory");
		return -1;
	}
#endif
	for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
		if (!candidates[i] || !*candidates[i]) continue;
		if (!executable_on_path(candidates[i])) continue;
		if (object_count > (SIZE_MAX / sizeof(char *)) - 4) {
			free(archive_environment);
			return -1;
		}
		char **arguments = calloc(object_count + 4, sizeof(*arguments));
		if (!arguments) {
			free(archive_environment);
			return -1;
		}
		arguments[0] = (char *)candidates[i];
		#if defined(__APPLE__)
		arguments[1] = "rcs";
		#else
		arguments[1] = "rcsD";
		#endif
		arguments[2] = (char *)archive_path;
		for (size_t j = 0; j < object_count; ++j)
			arguments[j + 3] = (char *)object_paths[j];
		errno = 0;
		int result = run_program_with_environment(arguments, archive_environment);
		free(arguments);
		if (result == 0) {
			free(archive_environment);
			return 0;
		}
		if (result == -2) {
			set_error(error, error_size,
				"cannot create archive response file: %s", strerror(errno));
			free(archive_environment);
			return -1;
		}
		if (result < 0 && i + 1 < sizeof(candidates) / sizeof(candidates[0]))
			continue;
		set_error(error, error_size,
			"archive tool '%s' failed while creating a static library",
			candidates[i]);
		free(archive_environment);
		return -1;
	}
	set_error(error, error_size,
		"no LLVM ar or system ar executable was found: %s", "archive tool missing");
	free(archive_environment);
	return -1;
}

static int
llvm_driver_build_many_impl(enum llvm_driver_output output,
	const char *const *object_paths, size_t object_count,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi,
	const char *linker, const char *sysroot, const char *sdk,
	const char *requested_runtime, const char *compiler_path,
	bool debug_info, const struct llvm_driver_link_options *options,
	char *error, size_t error_size)
{
	if (!object_paths || object_count == 0 || !artifact_path) {
		set_error(error, error_size, "missing LLVM link input or output: %s", "path");
		return -1;
	}
	bool use_lto = options && options->lto != LLVM_DRIVER_LTO_OFF;
	if (use_lto && output == LLVM_DRIVER_STATIC_LIBRARY) {
		set_error(error, error_size,
			"LTO is only supported when linking an executable or shared library: %s",
			artifact_path);
		return -1;
	}
	if (options && options->pgo != LLVM_DRIVER_PGO_NONE && !use_lto) {
		set_error(error, error_size,
			"PGO requires LLVM LTO in the target link driver: %s", artifact_path);
		return -1;
	}
	if (options && ((unsigned int)options->security.stack_protector
			> VITTE_STACK_PROTECTOR_ALL
			|| (unsigned int)options->security.relro > VITTE_RELRO_FULL
			|| (unsigned int)options->security.sanitizer
				> VITTE_SANITIZER_MEMORY
			|| (options->security.fortify_level != 0
				&& options->security.fortify_level != 2))) {
		set_error(error, error_size,
			"invalid executable hardening mode: %s", "security options");
		return -1;
	}
	if (options && options->security.sanitizer == VITTE_SANITIZER_LEAK
			&& output != LLVM_DRIVER_EXECUTABLE) {
		set_error(error, error_size,
			"LeakSanitizer requires a compiler-driver link of an executable: %s",
			artifact_path);
		return -1;
	}
	if (options && options->pgo == LLVM_DRIVER_PGO_USE
			&& (!options->profile_path || !is_file(options->profile_path))) {
		set_error(error, error_size,
			"PGO profile file does not exist or is not a regular file: %s",
			options->profile_path ? options->profile_path : "<missing>");
		return -1;
	}
	if (options && options->lto == LLVM_DRIVER_LTO_THIN
			&& options->thinlto_cache_dir
			&& !is_directory(options->thinlto_cache_dir)) {
		set_error(error, error_size,
			"ThinLTO cache directory does not exist: %s",
			options->thinlto_cache_dir);
		return -1;
	}
	if (output == LLVM_DRIVER_STATIC_LIBRARY)
		return archive_objects(object_paths, object_count, artifact_path,
			error, error_size);
	const char *linker_spec = linker;
	if (!linker_spec || !*linker_spec) linker_spec = getenv("VITTE_LINKER");
	const char *driver_override = parse_linker_selection(linker_spec)
		== LINKER_DRIVER ? linker_spec : NULL;
	enum selected_linker selected;
	const char *linker_option = NULL;
	if (resolve_linker_selection(driver_override ? NULL : linker_spec,
			target_triple, use_lto,
			options ? options->lto : LLVM_DRIVER_LTO_OFF, &selected,
			&linker_option, error, error_size) != 0)
		return -1;
	const char *driver = driver_override;
	if (!driver || !*driver) {
		if (use_lto) {
			driver = getenv("VITTE_LTO_CLANG");
			if (!driver || !*driver) driver = getenv("CLANG");
			if (!driver || !*driver) driver = "clang";
		} else {
			driver = getenv("VITTE_CC");
			if (!driver || !*driver) {
				driver = getenv("CC");
				if (!driver || !*driver) driver = getenv("CLANG");
				if (!driver || !*driver)
					driver = (target_triple || linker_option
						|| (options && options->features && *options->features))
						&& executable_on_path("clang") ? "clang" : "cc";
			}
		}
	}
	if (!executable_on_path(driver)) {
		set_error(error, error_size,
				"cannot start target link driver '%s': not found or not executable",
				driver);
		return -1;
	}
	/* LLVM's CPU catalogue can be newer than the selected C compiler. Keep
	 * runtime compilation at the C driver's default CPU unless its Clang
	 * interface is explicit; LLVM-generated objects still use the full
	 * selected CPU and feature set. */
	bool clang_driver = strstr(driver, "clang") != NULL;
	bool clang_target_features = options && options->features
		&& *options->features && clang_driver;
	char *runtime = find_runtime(requested_runtime, compiler_path);
	if (requested_runtime && !runtime) {
		set_error(error, error_size,
			"requested Vitte runtime directory has no vitte.c: %s",
			requested_runtime);
		return -1;
	}
	if (sysroot && !is_directory(sysroot)) {
		free(runtime);
		set_error(error, error_size, "target sysroot directory does not exist: %s",
			sysroot);
		return -1;
	}
	if (sdk && !is_directory(sdk)) {
		free(runtime);
		set_error(error, error_size, "target SDK directory does not exist: %s",
			sdk);
		return -1;
	}
	const char *target_os = target_triple ? target_triple : "";
	bool darwin = strstr(target_os, "apple-") != NULL
		|| strstr(target_os, "darwin") != NULL;
	bool windows = strstr(target_os, "windows") != NULL
		|| strstr(target_os, "mingw") != NULL;
	bool wasm = strstr(target_os, "wasm") != NULL
		|| strstr(target_os, "wasi") != NULL;
	bool elf = is_elf_target(target_triple, darwin, windows, wasm);
	if (target_triple && strstr(target_triple, "windows-msvc")
			&& output != LLVM_DRIVER_STATIC_LIBRARY) {
		free(runtime);
		set_error(error, error_size,
			"linking target '%s' is not implemented: COFF object emission is available, but a clang-cl/MSVC SDK and CRT link path is not; use --emit=obj or configure a supported target driver",
			target_triple);
		return -1;
	}
#if defined(__APPLE__)
	if (!target_triple) darwin = true;
#endif
#if defined(_WIN32)
	if (!target_triple) windows = true;
#endif
	if (options && options->rpath_count && (windows || wasm)) {
		free(runtime);
		set_error(error, error_size,
			"RPATH is not supported for target triple '%s'",
			target_triple ? target_triple : "host target");
		return -1;
	}
	if (options && (options->security.relro != VITTE_RELRO_NONE
			|| options->security.non_executable_stack) && !elf) {
		free(runtime);
		set_error(error, error_size,
			"RELRO and NX stack flags require an ELF target; '%s' is not ELF",
			target_triple ? target_triple : "host target");
		return -1;
	}
	if (options && options->security.fortify_level != 0 && !elf) {
		free(runtime);
		set_error(error, error_size,
			"_FORTIFY_SOURCE is only exposed for ELF toolchains; target '%s' is not ELF",
			target_triple ? target_triple : "host target");
		return -1;
	}
	if (options && options->pie != LLVM_DRIVER_PIE_DEFAULT
			&& (windows || wasm)) {
		free(runtime);
		set_error(error, error_size,
			"PIE selection is not supported for target triple '%s'",
			target_triple ? target_triple : "host target");
		return -1;
	}
	bool arm64_apple = darwin && target_triple
		&& (strncmp(target_triple, "arm64-", 6) == 0
			|| strncmp(target_triple, "aarch64-", 8) == 0);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
	if (!target_triple) arm64_apple = true;
#endif
	if (options && options->pie == LLVM_DRIVER_PIE_DISABLED && arm64_apple) {
		free(runtime);
		set_error(error, error_size,
			"non-PIE executable mode is not supported for Apple ARM64: %s",
			target_triple ? target_triple : "host target");
		return -1;
	}
	size_t args_per_object = use_lto ? 5 : 1;
	size_t feature_count = 0;
	if (clang_target_features) {
		feature_count = 1;
		for (const char *feature = options->features; *feature; ++feature)
			if (*feature == ',') ++feature_count;
	}
	size_t link_arg_count = options ? options->link_arg_count : 0;
	size_t rpath_count = options ? options->rpath_count : 0;
	if (link_arg_count && (!options || !options->link_args)) {
		free(runtime);
		set_error(error, error_size, "link argument list is missing: %s", "arguments");
		return -1;
	}
	if (rpath_count && (!options || !options->rpaths)) {
		free(runtime);
		set_error(error, error_size, "RPATH list is missing: %s", "paths");
		return -1;
	}
	size_t argument_limit = SIZE_MAX / sizeof(char *);
	if (argument_limit < 64 || object_count > (argument_limit - 64) / args_per_object) {
		free(runtime);
		set_error(error, error_size, "too many LLVM link inputs: %s", "count");
		return -1;
	}
	size_t argument_capacity = object_count * args_per_object + 64;
	if (link_arg_count > argument_limit - argument_capacity) {
		free(runtime);
		set_error(error, error_size, "too many user link arguments: %s", "count");
		return -1;
	}
	argument_capacity += link_arg_count;
	if (rpath_count > (argument_limit - argument_capacity) / 4) {
		free(runtime);
		set_error(error, error_size, "too many RPATH entries: %s", "count");
		return -1;
	}
	argument_capacity += rpath_count * 4;
	if (feature_count > (argument_limit - argument_capacity) / 4) {
		free(runtime);
		set_error(error, error_size, "too many target feature options: %s", "count");
		return -1;
	}
	argument_capacity += feature_count * 4;
	const char **arguments = calloc(argument_capacity, sizeof(*arguments));
	if (!arguments) {
		free(runtime);
		set_error(error, error_size, "cannot allocate LLVM link arguments: %s", "memory");
		return -1;
	}
	size_t count = 0;
	char *runtime_c = NULL;
	char *runtime_io = NULL;
	char *install_name = NULL;
	char *cpu_option = NULL;
	char **feature_options = NULL;
	arguments[count++] = driver;
	if (use_lto) {
		arguments[count++] = options->lto == LLVM_DRIVER_LTO_THIN
			? "-flto=thin" : "-flto=full";
		if (options->optimization && *options->optimization)
			arguments[count++] = options->optimization;
	}
	if (linker_option) arguments[count++] = linker_option;
	if (target_triple) {
		/* Cross drivers must accept the Clang-compatible target spelling. */
		arguments[count++] = "-target";
		arguments[count++] = target_triple;
	}
	if (sysroot) {
		arguments[count++] = "--sysroot";
		arguments[count++] = sysroot;
	}
	if (sdk) {
		if (!darwin) {
			free(runtime);
			free((void *)arguments);
			set_error(error, error_size,
				"--sdk is only supported for Apple target triples: %s",
				target_triple);
			return -1;
		}
		arguments[count++] = "-isysroot";
		arguments[count++] = sdk;
	}
	if (abi) {
		static char abi_option[256];
		if (strlen(abi) + sizeof("-mabi=") > sizeof(abi_option)) {
			free(runtime);
			free((void *)arguments);
			set_error(error, error_size, "target ABI name is too long: %s", abi);
			return -1;
		}
		(void)snprintf(abi_option, sizeof(abi_option), "-mabi=%s", abi);
		arguments[count++] = abi_option;
	}
	if (clang_driver && options && options->cpu && *options->cpu
			&& strcmp(options->cpu, "generic") != 0) {
		bool x86 = target_triple
			? strncmp(target_triple, "x86_64", 6) == 0
				|| strncmp(target_triple, "i386", 4) == 0
				|| strncmp(target_triple, "i486", 4) == 0
				|| strncmp(target_triple, "i586", 4) == 0
				|| strncmp(target_triple, "i686", 4) == 0
#if defined(__i386__) || defined(__x86_64__)
			: true;
#else
			: false;
#endif
		const char *prefix = x86 ? "-march=" : "-mcpu=";
		size_t prefix_size = strlen(prefix), cpu_size = strlen(options->cpu);
		if (cpu_size > SIZE_MAX - prefix_size - 1) {
			free(runtime);
			free((void *)arguments);
			set_error(error, error_size, "target CPU name is too long: %s",
				options->cpu);
			return -1;
		}
		cpu_option = malloc(prefix_size + cpu_size + 1);
		if (!cpu_option) {
			free(runtime);
			free((void *)arguments);
			set_error(error, error_size, "cannot allocate target CPU option: %s",
				options->cpu);
			return -1;
		}
		memcpy(cpu_option, prefix, prefix_size);
		memcpy(cpu_option + prefix_size, options->cpu, cpu_size + 1);
		arguments[count++] = cpu_option;
	}
	if (output == LLVM_DRIVER_SHARED_LIBRARY)
		arguments[count++] = darwin ? "-dynamiclib" : "-shared";
	if (output == LLVM_DRIVER_SHARED_LIBRARY && !windows)
		arguments[count++] = "-fPIC";
	if (options && options->pie != LLVM_DRIVER_PIE_DEFAULT) {
		if (output != LLVM_DRIVER_EXECUTABLE) {
			set_error(error, error_size,
				"PIE selection is only valid for executable output: %s",
			artifact_path);
			free(cpu_option);
			free((void *)arguments);
			free(runtime);
			return -1;
		}
		if (darwin) {
			arguments[count++] = "-Xlinker";
			arguments[count++] = options->pie == LLVM_DRIVER_PIE_ENABLED
				? "-pie" : "-no_pie";
		} else {
			arguments[count++] = options->pie == LLVM_DRIVER_PIE_ENABLED
				? "-pie" : "-no-pie";
		}
	}
	if (output == LLVM_DRIVER_SHARED_LIBRARY && darwin) {
		const char *published_path = final_artifact_path
			? final_artifact_path : artifact_path;
		const char *basename = strrchr(published_path, '/');
		basename = basename ? basename + 1 : published_path;
		install_name = join_path("@rpath", basename);
		if (!install_name) {
			free(cpu_option);
			free((void *)arguments);
			free(runtime);
			set_error(error, error_size,
				"could not create the dylib install name for '%s'",
				published_path);
			return -1;
		}
		arguments[count++] = "-install_name";
		arguments[count++] = install_name;
	}
	if (!windows) arguments[count++] = "-pthread";
	if (options && options->security.stack_protector
			== VITTE_STACK_PROTECTOR_STRONG)
		arguments[count++] = "-fstack-protector-strong";
	else if (options && options->security.stack_protector
			== VITTE_STACK_PROTECTOR_ALL)
		arguments[count++] = "-fstack-protector-all";
	if (options && options->security.fortify_level == 2) {
		arguments[count++] = "-O2";
		arguments[count++] = "-D_FORTIFY_SOURCE=2";
	}
	if (options) {
		switch (options->security.sanitizer) {
		case VITTE_SANITIZER_NONE: break;
		case VITTE_SANITIZER_LEAK: arguments[count++] = "-fsanitize=leak"; break;
		case VITTE_SANITIZER_THREAD: arguments[count++] = "-fsanitize=thread"; break;
		case VITTE_SANITIZER_MEMORY: arguments[count++] = "-fsanitize=memory"; break;
		default:
			set_error(error, error_size, "invalid sanitizer mode: %s", "security options");
			free(runtime_c);
			free(runtime_io);
			free(install_name);
			free(cpu_option);
			free(runtime);
			free((void *)arguments);
			return -1;
		}
	}
	if (runtime) {
		runtime_c = join_path(runtime, "vitte.c");
		runtime_io = join_path(runtime, "vitte_io.c");
		if (!runtime_c || !is_file(runtime_c)) {
			free(runtime_c);
			free(runtime_io);
			free(install_name);
			free(cpu_option);
			free((void *)arguments);
			free(runtime);
			set_error(error, error_size,
				"Vitte runtime directory is missing vitte.c: %s", requested_runtime);
			return -1;
		}
		arguments[count++] = "-I";
		arguments[count++] = runtime;
		arguments[count++] = runtime_c;
		if (is_file(runtime_io)) arguments[count++] = runtime_io;
		/* runtime_c is kept alive through the synchronous driver invocation. */
	}
	char *profile_option = NULL;
	if (use_lto && options->pgo == LLVM_DRIVER_PGO_USE) {
		static const char prefix[] = "-fprofile-instr-use=";
		size_t path_size = strlen(options->profile_path);
		if (path_size > SIZE_MAX - sizeof(prefix)) {
			set_error(error, error_size, "PGO profile path is too long: %s",
				options->profile_path);
			free(runtime_c);
			free(runtime_io);
			free(install_name);
			free(cpu_option);
			free(runtime);
			free((void *)arguments);
			return -1;
		}
		profile_option = malloc(sizeof(prefix) + path_size);
		if (!profile_option) {
			set_error(error, error_size,
				"cannot allocate PGO profile option for '%s'",
				options->profile_path);
			free(runtime_c);
			free(runtime_io);
			free(install_name);
			free(cpu_option);
			free(runtime);
			free((void *)arguments);
			return -1;
		}
		memcpy(profile_option, prefix, sizeof(prefix) - 1);
		memcpy(profile_option + sizeof(prefix) - 1, options->profile_path,
			path_size + 1);
		arguments[count++] = profile_option;
	} else if (use_lto && options->pgo == LLVM_DRIVER_PGO_GENERATE) {
		arguments[count++] = "-fprofile-instr-generate";
	}
	if (use_lto && options->lto == LLVM_DRIVER_LTO_THIN
			&& options->thinlto_cache_dir) {
		if (darwin) {
			arguments[count++] = "-Xlinker";
			arguments[count++] = "-cache_path_lto";
			arguments[count++] = "-Xlinker";
			arguments[count++] = options->thinlto_cache_dir;
		} else {
			arguments[count++] = "-Xlinker";
			arguments[count++] = "--thinlto-cache-dir";
			arguments[count++] = "-Xlinker";
			arguments[count++] = options->thinlto_cache_dir;
		}
	}
	if (feature_count) {
		feature_options = calloc(feature_count, sizeof(*feature_options));
		if (!feature_options) {
			set_error(error, error_size, "cannot allocate target feature options: %s",
				options->features);
			free(cpu_option);
			free(profile_option);
			free(runtime_c);
			free(runtime_io);
			free(install_name);
			free(runtime);
			free((void *)arguments);
			return -1;
		}
		const char *cursor = options->features;
		for (size_t feature_index = 0; feature_index < feature_count;
				++feature_index) {
			const char *end = strchr(cursor, ',');
			size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
			feature_options[feature_index] = malloc(length + 1);
			if (!feature_options[feature_index]) {
				for (size_t previous = 0; previous < feature_index; ++previous)
					free(feature_options[previous]);
				free(feature_options);
				free(cpu_option);
				free(profile_option);
				free(runtime_c);
				free(runtime_io);
				free(install_name);
				free(runtime);
				free((void *)arguments);
				set_error(error, error_size,
					"cannot allocate target feature option for '%s'",
					options->features);
				return -1;
			}
			memcpy(feature_options[feature_index], cursor, length);
			feature_options[feature_index][length] = '\0';
			arguments[count++] = "-Xclang";
			arguments[count++] = "-target-feature";
			arguments[count++] = "-Xclang";
			arguments[count++] = feature_options[feature_index];
			cursor = end ? end + 1 : cursor + length;
		}
	}
	for (size_t i = 0; i < object_count; ++i) {
		if (use_lto) {
			arguments[count++] = "-x";
			arguments[count++] = "ir";
		}
		arguments[count++] = object_paths[i];
		if (use_lto && i + 1 < object_count) {
			arguments[count++] = "-x";
			arguments[count++] = "none";
		}
	}
	if (use_lto) {
		arguments[count++] = "-x";
		arguments[count++] = "none";
	}
	for (size_t i = 0; i < link_arg_count; ++i) {
		if (!options->link_args[i]) {
			set_error(error, error_size, "a user link argument is empty: %s", "argument");
			free((void *)arguments);
			free(install_name);
			free(cpu_option);
			free(profile_option);
			for (size_t j = 0; j < feature_count; ++j)
				free(feature_options[j]);
			free(feature_options);
			free(runtime_c);
			free(runtime_io);
			free(runtime);
			return -1;
		}
		arguments[count++] = options->link_args[i];
	}
	for (size_t i = 0; i < rpath_count; ++i) {
		if (!options->rpaths[i] || !*options->rpaths[i]) {
			set_error(error, error_size, "RPATH entries must be non-empty: %s", "path");
			free((void *)arguments);
			free(install_name);
			free(cpu_option);
			free(profile_option);
			for (size_t j = 0; j < feature_count; ++j)
				free(feature_options[j]);
			free(feature_options);
			free(runtime_c);
			free(runtime_io);
			free(runtime);
			return -1;
		}
		arguments[count++] = "-Xlinker";
		arguments[count++] = "-rpath";
		arguments[count++] = "-Xlinker";
		arguments[count++] = options->rpaths[i];
	}
	if (options && options->security.relro == VITTE_RELRO_PARTIAL)
		arguments[count++] = "-Wl,-z,relro";
	else if (options && options->security.relro == VITTE_RELRO_FULL) {
		arguments[count++] = "-Wl,-z,relro";
		arguments[count++] = "-Wl,-z,now";
	}
	if (options && options->security.non_executable_stack)
		arguments[count++] = "-Wl,-z,noexecstack";
	if (!windows) arguments[count++] = "-lm";
	arguments[count++] = "-o";
	arguments[count++] = artifact_path;
	arguments[count] = NULL;
	double link_started = vitte_profile_phase_start();
	int result = run_program((char *const *)arguments);
	vitte_profile_phase_end("target-link-driver", link_started);
	if (result == 0 && debug_info && darwin
			&& output != LLVM_DRIVER_STATIC_LIBRARY) {
		const char *debug_tool = getenv("VITTE_DSYMUTIL");
		if (!debug_tool || !*debug_tool) debug_tool = "dsymutil";
		char *debug_bundle = append_suffix(
			final_artifact_path ? final_artifact_path : artifact_path,
			".dSYM");
		char stage_suffix[64], backup_suffix[64];
		/* dsymutil writes this stage basename into Info.plist. Keep it stable
		 * so identical debug builds do not acquire a PID-dependent bundle ID. */
		(void)snprintf(stage_suffix, sizeof(stage_suffix), ".stage");
		(void)snprintf(backup_suffix, sizeof(backup_suffix),
			".backup.%ld", current_process_id());
		char *stage_bundle = debug_bundle
			? append_suffix(debug_bundle, stage_suffix) : NULL;
		char *backup_bundle = debug_bundle
			? append_suffix(debug_bundle, backup_suffix) : NULL;
		if (!debug_bundle || !stage_bundle || !backup_bundle) {
			set_error(error, error_size,
				"could not create the DWARF companion bundle path for '%s'",
				final_artifact_path ? final_artifact_path : artifact_path);
			result = -1;
		} else {
			char *debug_arguments[] = {
				(char *)debug_tool, (char *)artifact_path, "-o", stage_bundle,
				NULL,
			};
			int debug_result = run_program(debug_arguments);
			if (debug_result != 0) {
				set_error(error, error_size,
					"cannot generate DWARF companion bundle with '%s'",
					debug_tool);
				result = -1;
			} else if (rename_dsym_binary(stage_bundle, artifact_path,
					final_artifact_path ? final_artifact_path : artifact_path) != 0) {
				set_error(error, error_size,
					"cannot name the DWARF companion for '%s'",
					final_artifact_path ? final_artifact_path : artifact_path);
				result = -1;
			} else if (publish_dsym_bundle(stage_bundle, debug_bundle,
					backup_bundle) != 0) {
				set_error(error, error_size,
					"cannot publish the DWARF companion bundle for '%s'",
					final_artifact_path ? final_artifact_path : artifact_path);
				result = -1;
			}
			if (result != 0) (void)remove_dsym_tree(stage_bundle);
		}
		free(stage_bundle);
		free(backup_bundle);
		free(debug_bundle);
	}
	if (result != 0) {
		if (error && error_size && error[0]) {
			/* A more specific linker or DWARF tool diagnostic is already set. */
		} else if (result == -2) {
			if (error && error_size)
				(void)snprintf(error, error_size,
					"cannot create linker response file: %s", strerror(errno));
		} else if (result < 0) {
			if (error && error_size)
				(void)snprintf(error, error_size,
					"cannot start target link driver '%s': %s", driver,
					strerror(errno));
		}
		else
			set_error(error, error_size,
				"target link driver '%s' failed (inspect its diagnostic above)",
				driver);
	}
	free((void *)arguments);
	free(install_name);
	free(cpu_option);
	for (size_t i = 0; i < feature_count; ++i) free(feature_options[i]);
	free(feature_options);
	free(profile_option);
	free(runtime_c);
	free(runtime_io);
	free(runtime);
	return result == 0 ? 0 : -1;
}

int
llvm_driver_build_many(enum llvm_driver_output output,
	const char *const *object_paths, size_t object_count,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info, char *error,
	size_t error_size)
{
	return llvm_driver_build_many_impl(output, object_paths, object_count,
		artifact_path, final_artifact_path, target_triple, abi, linker,
		sysroot, sdk, runtime_dir, compiler_path, debug_info, NULL,
		error, error_size);
}

int
llvm_driver_build_many_with_options(enum llvm_driver_output output,
	const char *const *object_paths, size_t object_count,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info,
	const struct llvm_driver_link_options *options,
	char *error, size_t error_size)
{
	return llvm_driver_build_many_impl(output, object_paths, object_count,
		artifact_path, final_artifact_path, target_triple, abi, linker,
		sysroot, sdk, runtime_dir, compiler_path, debug_info, options,
		error, error_size);
}

int
llvm_driver_build_with_options(enum llvm_driver_output output,
	const char *object_path, const char *artifact_path,
	const char *final_artifact_path, const char *target_triple,
	const char *abi, const char *linker, const char *sysroot,
	const char *sdk, const char *runtime_dir, const char *compiler_path,
	bool debug_info, const struct llvm_driver_link_options *options,
	char *error, size_t error_size)
{
	const char *objects[] = { object_path };
	return llvm_driver_build_many_impl(output, objects, 1, artifact_path,
		final_artifact_path, target_triple, abi, linker, sysroot, sdk,
		runtime_dir, compiler_path, debug_info, options, error, error_size);
}

int
llvm_driver_build(enum llvm_driver_output output, const char *object_path,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info, char *error, size_t error_size)
{
	const char *objects[] = { object_path };
	return llvm_driver_build_many(output, objects, 1, artifact_path,
		final_artifact_path, target_triple, abi, linker, sysroot, sdk,
		runtime_dir, compiler_path, debug_info, error, error_size);
}

int
llvm_driver_default_output(char *buffer, size_t buffer_size,
	const char *source_path, const char *target_triple,
	enum llvm_driver_output output)
{
	if (!buffer || buffer_size == 0 || !source_path || !*source_path) return -1;
	const char *base = strrchr(source_path, '/');
#if defined(_WIN32)
	const char *backslash = strrchr(source_path, '\\');
	if (!base || (backslash && backslash > base)) base = backslash;
#endif
	base = base ? base + 1 : source_path;
	size_t stem = strlen(base);
	const char *extension = strrchr(base, '.');
	if (extension) stem = (size_t)(extension - base);
	bool windows = target_triple &&
		(strstr(target_triple, "windows") || strstr(target_triple, "mingw"));
	bool darwin = target_triple && strstr(target_triple, "apple-darwin");
#if defined(_WIN32)
	if (!target_triple) windows = true;
#endif
#if defined(__APPLE__)
	if (!target_triple) darwin = true;
#endif
	const char *prefix = "";
	const char *suffix;
	switch (output) {
	case LLVM_DRIVER_EXECUTABLE: suffix = windows ? ".exe" : ""; break;
	case LLVM_DRIVER_STATIC_LIBRARY: prefix = "lib"; suffix = windows ? ".lib" : ".a"; break;
	case LLVM_DRIVER_SHARED_LIBRARY:
		prefix = "lib";
		suffix = windows ? ".dll" : darwin ? ".dylib" : ".so";
		break;
	default: suffix = ""; break;
	}
	int length = snprintf(buffer, buffer_size, "%s%.*s%s", prefix,
		(int)stem, base, suffix);
	return length < 0 || (size_t)length >= buffer_size ? -1 : 0;
}
