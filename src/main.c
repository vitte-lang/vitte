// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "compat/windows.h"
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <io.h>
#endif
#include "ast.h"
#include "check.h"
#include "diagnostic.h"
#include "editor.h"
#include "hir.h"
#ifdef VITTE_HAS_LLVM
#include <llvm-c/Core.h>
#include <llvm-c/TargetMachine.h>
#include "llvm_backend.h"
#include "llvm_driver.h"
#include "llvm_target.h"
#endif
#include "incremental.h"
#include "hardware_profile.h"
#include "build_security.h"
#include "lex.h"
#include "parse.h"
#include "profile_metrics.h"
#include "type_store.h"
#include "util.h"
#include "vfs.h"

static void
release_source_tables(void)
{
	/* Diagnostics can retain source locations until they are flushed. Keep the
	 * table alive for that flush, then clear the globals so an embedded or
	 * repeated compiler invocation cannot observe freed source paths. */
	diagnostic_flush();
	free((void *)sources);
	free((void *)full_sources);
	sources = NULL;
	full_sources = NULL;
	nsources = 0;
}

#ifdef VITTE_FUZZING
void
vitte_fuzz_release_source_tables(void)
{
	release_source_tables();
}
#endif

static void
usage(const char *argv_0)
{
	xfprintf(stderr,
		"Usage: %s [--check | --editor-json | --editor-query LINE CHARACTER] [--editor-source-path PATH] [--editor-vfs-snapshot PATH] [--emit-ir] [-a arch] [-D ident[:type]=value] [-e symbol] [-M path] [-m symbol] [-o output] [-v] input.vit...\n"
		"       %s build SOURCE [OPTIONS]\n"
		"       %s check SOURCE... | inspect SOURCE... | dump-symbols SOURCE...\n"
		"       %s serve --stdio | cache status|clean [--format=text|json] CACHE-DIRECTORY\n"
		"       %s version [--format=text|json] | capabilities [--format=json|text]\n"
		"       %s targets | target-info TRIPLE | explain CODE\n\n",
		argv_0, argv_0, argv_0, argv_0, argv_0, argv_0);
	xfprintf(stderr,
		"--check: validate source without generating code\n"
		"--editor-json: validate source and write the resolved semantic scope as JSON\n"
		"--editor-query LINE CHARACTER: resolve the symbol at a zero-based source position and list its references\n"
		"--editor-source-path PATH: use PATH as source and import context for editor input read from stdin\n"
		"--editor-vfs-snapshot PATH: read unsaved module contents from a VFS snapshot (editor JSON mode)\n"
		"serve --stdio: start the persistent native Language Server Protocol process\n"
		"--source-map-output PATH: write compiler-resolved Vitte source files and locations as JSON\n"
		"--stats-json PATH: write local, structured per-invocation compilation statistics\n"
		"--emit-ir: emit textual LLVM IR (compatibility alias)\n"
		"-a: set target architecture\n"
		"-D: define a constant\n"
		"-e: export a Vitte procedure with the same C symbol name (repeatable)\n"
		"-h: print this help text\n"
		"-M: set module path prefix, to be stripped from error messages\n"
		"-m: set symbol of hosted main function\n"
		"-o: set output file name\n"
		"-v: print version and exit\n");
	(void)fprintf(stderr,
		"--diagnostic-format: text, simple, json, or sarif\n"
		"--color: auto, always, or never\n"
		"--max-errors: stop recording after a positive error count\n"
		"vittec cache status|clean [--format=text|json] CACHE-DIRECTORY: inspect or remove persistent cache entries\n"
		"inspect / dump-symbols: write the versioned semantic-analysis JSON snapshot\n"
		"dump-llvm-ir: emit verified textual LLVM IR (LLVM-enabled builds)\n"
		"capabilities: print the versioned command and backend capability document\n"
		"--freestanding / --no-stdlib / --no-runtime / --linker-script / --entry: currently unsupported\n"
		"explain CODE: describe a stable diagnostic code\n");
#ifdef VITTE_HAS_LLVM
	xfprintf(stderr,
		"--emit-llvm-ir: emit verified LLVM IR for the currently supported lowering\n"
		"--emit-llvm-obj: emit a target object for the currently supported lowering\n"
		"--emit=llvm-ir|llvm-bc|asm|obj|exe|staticlib|sharedlib: select an LLVM artifact format\n"
		"--target=TRIPLE --cpu=NAME --features=LIST --abi=NAME: select LLVM target options\n"
		"--relocation-model=MODEL --code-model=MODEL: select LLVM machine models\n"
		"--list-targets / --target-info=TRIPLE: inspect LLVM backend and C ABI layout\n"
		"--sysroot=DIR --sdk=DIR --runtime=DIR: configure LLVM system linking\n"
		"--linker=auto|lld|gnu|gold|mold|apple|DRIVER: select link driver/backend\n"
		"--link-file=PATH -L DIR -l NAME: add user linker inputs\n"
		"--rpath=DIR --pie --no-pie: configure runtime paths and executable mode\n"
		"--stack-protector=strong|all --relro=partial|full --nx-stack: enable target hardening\n"
		"--fortify=2: enable supported C runtime fortification\n"
		"--sanitize=leak|thread|memory: instrument supported generated programs\n"
		"-g1: emit DWARF source-line tables; -g: emit DWARF functions and scalar locals\n"
		"vittec build SOURCE --emit=FORMAT: select an LLVM artifact format\n"
		"vittec jit SOURCE: explicitly execute one host-target program with experimental, unsandboxed LLVM ORC LLJIT\n"
		"vittec repl: not available until the frontend exposes persistent sessions\n"
		"--incremental: reuse exact LLVM artifacts or red-green per-module link objects\n"
		"--hardware-profile=NAME: select minimal, low-memory, balanced, performance, or server tuning\n"
		"--build-profile=NAME: select debug, release, release-size, release-min-size, release-lto, release-pgo, or sanitize settings\n"
		"build profile coverage: unavailable until LLVM source/branch coverage mapping exists\n"
		"vittec profile [NAME]: show effective hardware-profile settings\n"
		"--lto=off|thin|full: select linker-driven LLVM LTO for executables and shared libraries\n"
		"--thinlto-cache-dir=DIR: retain ThinLTO cache files in an existing directory\n"
		"--profile-generate / --profile-use=FILE: instrument a build or use merged llvm-profdata output\n"
		"-O0/-O1/-O2/-O3/-Os/-Oz: select the LLVM PassBuilder pipeline\n");
#endif
}

static void
json_string(FILE *stream, const char *value)
{
	const unsigned char *cursor = (const unsigned char *)(value ? value : "");
	fputc('"', stream);
	for (; *cursor; ++cursor) {
		switch (*cursor) {
		case '"': fputs("\\\"", stream); break;
		case '\\': fputs("\\\\", stream); break;
		case '\b': fputs("\\b", stream); break;
		case '\f': fputs("\\f", stream); break;
		case '\n': fputs("\\n", stream); break;
		case '\r': fputs("\\r", stream); break;
		case '\t': fputs("\\t", stream); break;
		default:
			if (*cursor < 0x20) fprintf(stream, "\\u%04x", *cursor);
			else fputc(*cursor, stream);
		}
	}
	fputc('"', stream);
}

static int
run_version_command(int argc, char **argv)
{
	const char *format = "text";
	for (int index = 2; index < argc; ++index) {
		if (strcmp(argv[index], "--format") == 0 && index + 1 < argc)
			format = argv[++index];
		else if (strncmp(argv[index], "--format=", 9) == 0)
			format = argv[index] + 9;
		else {
			fprintf(stderr, "Usage: %s version [--format=text|json]\n", argv[0]);
			return EXIT_USER;
		}
	}
	if (strcmp(format, "text") == 0) {
		printf("vittec %s\n", VERSION);
		return EXIT_SUCCESS;
	}
	if (strcmp(format, "json") == 0) {
		fputs("{\"schema\":\"vitte.version\",\"schemaVersion\":1,\"compiler\":\"vittec\",\"version\":", stdout);
		json_string(stdout, VERSION);
		fputs("}\n", stdout);
		return EXIT_SUCCESS;
	}
	fprintf(stderr, "vittec version: unsupported format '%s' (choose text or json)\n",
		format);
	return EXIT_USER;
}

static int
run_capabilities_command(int argc, char **argv)
{
	const char *format = "json";
	for (int index = 2; index < argc; ++index) {
		if (strcmp(argv[index], "--format") == 0 && index + 1 < argc)
			format = argv[++index];
		else if (strncmp(argv[index], "--format=", 9) == 0)
			format = argv[index] + 9;
		else {
			fprintf(stderr, "Usage: %s capabilities [--format=json|text]\n", argv[0]);
			return EXIT_USER;
		}
	}
	if (strcmp(format, "text") == 0) {
		fputs("vittec command capabilities (schema version 1)\n"
			"  check, inspect, dump-symbols, serve --stdio, cache status|clean, explain, version\n"
			"  build, targets, target-info, dump-llvm-ir, jit depend on the enabled LLVM build features\n"
			"  profiles: debug, release, release-size, release-min-size, release-lto, release-pgo, sanitize\n"
			"  profile prints the selected hardware profile; coverage mapping is unavailable\n"
			"  --stats-json writes structured local compiler statistics; vitte/statistics reports LSP session counters\n"
			"  --freestanding, --no-stdlib, --no-runtime, --linker-script, and --entry are not implemented\n"
			"  run, test, bench, doctor are provided by the vitte project driver\n"
			"  repl and dump-tokens/ast/hir/mir/cfg/dependencies are not exposed by vittec\n",
			stdout);
		return EXIT_SUCCESS;
	}
	if (strcmp(format, "json") != 0) {
		fprintf(stderr, "vittec capabilities: unsupported format '%s' (choose json or text)\n",
			format);
		return EXIT_USER;
	}
#ifdef VITTE_HAS_LLVM
	const char *llvm_enabled = "true";
#else
	const char *llvm_enabled = "false";
#endif
#ifdef VITTE_HAS_LLVM_ORC
	const char *jit_enabled = "true";
#else
	const char *jit_enabled = "false";
#endif
	fputs("{\"schema\":\"vitte.compiler-capabilities\",\"schemaVersion\":1,\"compiler\":{\"name\":\"vittec\",\"version\":", stdout);
	json_string(stdout, VERSION);
	fprintf(stdout,
		"},\"llvmBackend\":%s,\"jit\":%s,\"observability\":{"
		"\"compilerStatistics\":{\"available\":true,\"option\":\"--stats-json\","
		"\"schema\":\"vitte.compilation-statistics\",\"schemaVersion\":1},"
		"\"semanticServerStatistics\":{\"available\":true,\"method\":\"vitte/statistics\","
		"\"schema\":\"vitte.server-statistics\",\"schemaVersion\":1}},"
		"\"buildProfiles\":{\"available\":%s,"
		"\"profiles\":[\"debug\",\"release\",\"release-size\",\"release-min-size\",\"release-lto\",\"release-pgo\",\"sanitize\"],"
		"\"coverage\":{\"available\":false,\"reason\":\"LLVM source and branch coverage mapping is not implemented\"}},\"commands\":{"
		"\"build\":%s,\"check\":true,"
		"\"inspect\":{\"available\":true,\"outputSchema\":\"vitte.semantic-analysis\",\"schemaVersion\":1},"
		"\"dump-symbols\":{\"available\":true,\"alias\":\"inspect\"},"
		"\"dump-llvm-ir\":%s,\"targets\":%s,\"target-info\":%s,"
		"\"jit\":%s,\"serve\":{\"available\":true,\"transport\":\"stdio\",\"protocol\":\"JSON-RPC 2.0\"},"
		"\"cache\":{\"available\":true,\"operations\":[\"status\",\"clean\"],\"formats\":[\"text\",\"json\"]},"
		"\"explain\":true,\"profile\":true,\"version\":true},"
		"\"driverOnlyCommands\":[\"run\",\"test\",\"bench\",\"doctor\"],"
		"\"unavailableCompilerCommands\":[\"repl\",\"dump-tokens\",\"dump-ast\",\"dump-hir\",\"dump-mir\",\"dump-cfg\",\"dump-dependencies\"],"
		"\"unavailableOptions\":[\"--freestanding\",\"--no-stdlib\",\"--no-runtime\",\"--linker-script\",\"--entry\"]}\n",
		llvm_enabled, jit_enabled, llvm_enabled, llvm_enabled, llvm_enabled,
		llvm_enabled, llvm_enabled, jit_enabled);
	return EXIT_SUCCESS;
}

static int
run_cache_command(int argc, char **argv)
{
	if (argc < 4 || argc > 6 || (strcmp(argv[2], "status") != 0
			&& strcmp(argv[2], "clean") != 0)) {
		fprintf(stderr,
			"Usage: %s cache status|clean [--format=text|json] CACHE-DIRECTORY\n",
			argv[0]);
		return EXIT_USER;
	}
	const char *directory = NULL;
	const char *format = "text";
	for (int index = 3; index < argc; ++index) {
		if (strcmp(argv[index], "--format") == 0 && index + 1 < argc) {
			format = argv[++index];
		} else if (strncmp(argv[index], "--format=", 9) == 0) {
			format = argv[index] + 9;
		} else if (!directory) {
			directory = argv[index];
		} else {
			fprintf(stderr, "vittec cache: unexpected argument '%s'\n", argv[index]);
			return EXIT_USER;
		}
	}
	if (!directory || (strcmp(format, "text") != 0 && strcmp(format, "json") != 0)) {
		fprintf(stderr, "vittec cache: provide a directory and choose text or json format\n");
		return EXIT_USER;
	}
	if (!*directory || strcmp(directory, ".") == 0
			|| strcmp(directory, "..") == 0 || strcmp(directory, "/") == 0
			|| strcmp(directory, "\\") == 0) {
		fprintf(stderr, "vittec cache: refusing unsafe cache directory '%s'\n",
			directory);
		return EXIT_USER;
	}
	char error[512] = {0};
	if (strcmp(argv[2], "clean") == 0) {
		if (!incremental_cache_clean(directory, error, sizeof(error))) {
			fprintf(stderr, "vittec cache clean: %s\n",
				error[0] ? error : "could not clean cache directory");
			return EXIT_ABNORMAL;
		}
		if (strcmp(format, "json") == 0) {
			fputs("{\"schema\":\"vitte.cache-clean\",\"schemaVersion\":1,\"directory\":", stdout);
			json_string(stdout, directory);
			fputs(",\"cleaned\":true}\n", stdout);
		} else printf("cache cleaned: %s\n", directory);
		return EXIT_SUCCESS;
	}
	incremental_cache_stats stats;
	if (!incremental_cache_status(directory, &stats, error, sizeof(error))) {
		fprintf(stderr, "vittec cache status: %s\n",
			error[0] ? error : "could not inspect cache directory");
		return EXIT_ABNORMAL;
	}
	if (strcmp(format, "json") == 0) {
		fputs("{\"schema\":\"vitte.cache-status\",\"schemaVersion\":1,\"directory\":", stdout);
		json_string(stdout, directory);
		printf(",\"entryCount\":%llu,\"diskUsageBytes\":%llu,\"diskLimitBytes\":%llu,\"memoryLimitBytes\":%llu}\n",
			(unsigned long long)stats.entry_count,
			(unsigned long long)stats.total_bytes,
			(unsigned long long)stats.disk_limit_bytes,
			(unsigned long long)stats.memory_limit_bytes);
	} else {
		printf("cache directory: %s\n", directory);
		printf("entries: %llu\n", (unsigned long long)stats.entry_count);
		printf("disk usage: %llu bytes\n", (unsigned long long)stats.total_bytes);
		printf("disk limit: %llu bytes\n", (unsigned long long)stats.disk_limit_bytes);
		printf("memory limit: %llu bytes\n",
			(unsigned long long)stats.memory_limit_bytes);
	}
	return EXIT_SUCCESS;
}

static bool
take_diagnostic_option(int *argc, char **argv, int *index,
	const char *name, const char **value)
{
	static char option_value[64];
	size_t length = strlen(name);
	if (strncmp(argv[*index], name, length) != 0) return false;
	bool separate_value = false;
	if (argv[*index][length] == '=') {
		*value = argv[*index] + length + 1;
	} else if (argv[*index][length] == '\0') {
		if (*index + 1 >= *argc) return false;
		*value = argv[*index + 1];
		separate_value = true;
	} else {
		return false;
	}
	size_t value_length = strlen(*value);
	if (value_length >= sizeof(option_value)) return false;
	memcpy(option_value, *value, value_length + 1);
	*value = option_value;
	if (separate_value) {
		memmove(&argv[*index + 1], &argv[*index + 2],
			(size_t)(*argc - *index - 1) * sizeof(argv[0]));
		--*argc;
	}
	memmove(&argv[*index], &argv[*index + 1],
		(size_t)(*argc - *index) * sizeof(argv[0]));
	--*argc;
	return true;
}

static bool
take_option_value(int *argc, char **argv, int *index,
	const char *name, const char **value)
{
	size_t length = strlen(name);
	if (strncmp(argv[*index], name, length) != 0) return false;
	bool separate = false;
	if (argv[*index][length] == '=') {
		*value = argv[*index] + length + 1;
	} else if (argv[*index][length] == '\0') {
		if (*index + 1 < *argc) {
			*value = argv[*index + 1];
			separate = true;
		} else {
			*value = "";
		}
	} else {
		return false;
	}
	if (!*value) return false;
	memmove(&argv[*index], &argv[*index + (separate ? 2 : 1)],
		(size_t)(*argc - *index - (separate ? 1 : 0)) * sizeof(argv[0]));
	*argc -= separate ? 2 : 1;
	return true;
}

static bool
append_cli_argument(const char ***arguments, size_t *count, const char *value)
{
	if (!arguments || !count || !value || *count >= SIZE_MAX / sizeof(**arguments))
		return false;
	const char **grown = xrealloc((void *)*arguments,
		(*count + 1) * sizeof(**arguments));
	if (!grown) return false;
	grown[*count] = value;
	*arguments = grown;
	++*count;
	return true;
}

static FILE *open_temporary_output(const char *destination,
	char **temporary_path);
static FILE *open_stable_output(const char *destination, const char *suffix,
	char **temporary_path);
static bool create_stable_stage(const char *destination, const char *suffix,
	char **stage_directory, char **artifact_path);
static void cleanup_stable_stage(const char *stage_directory,
	const char *artifact_path);
static int replace_output_file(const char *temporary_path,
	const char *destination);

/*
 * Keep the language-server transport out of the compiler's normal startup
 * path.  The native LSP has POSIX-only transport code today, so the compiler
 * forwards this command to its companion binary instead of linking or
 * initializing a backend as part of semantic-server startup.
 */
static int
run_language_server(int argc, char **argv)
{
	if (argc == 3 && (strcmp(argv[2], "--help") == 0
			|| strcmp(argv[2], "-h") == 0)) {
		fputs("Usage: vittec serve --stdio\n"
			"Starts the persistent native Language Server Protocol process.\n",
			stdout);
		return EXIT_SUCCESS;
	}
	if (argc != 3 || strcmp(argv[2], "--stdio") != 0) {
		fputs("vittec serve: expected --stdio\n", stderr);
		return EXIT_USER;
	}
#if defined(_WIN32)
	fputs("vittec serve: the native stdio server is not built for Windows yet\n",
		stderr);
	return EXIT_USER;
#else
	char *server_path = NULL;
	const char *slash = strrchr(argv[0], '/');
	if (slash) {
		size_t directory_length = (size_t)(slash - argv[0]);
		if (directory_length <= SIZE_MAX - sizeof("/vitte-lsp")) {
			server_path = xcalloc(directory_length + sizeof("/vitte-lsp"), 1);
			if (server_path) {
				memcpy(server_path, argv[0], directory_length);
				memcpy(server_path + directory_length, "/vitte-lsp",
					sizeof("/vitte-lsp"));
			}
		}
	}
	char *server_argv[] = {"vitte-lsp", "--stdio", NULL};
	if (server_path && access(server_path, X_OK) == 0) {
		execv(server_path, server_argv);
		int saved_errno = errno;
		fprintf(stderr, "vittec serve: cannot start '%s': %s\n", server_path,
			strerror(saved_errno));
		free(server_path);
		return EXIT_ABNORMAL;
	}
	free(server_path);
	execvp(server_argv[0], server_argv);
	fprintf(stderr, "vittec serve: cannot find vitte-lsp; install it beside vittec or on PATH (%s)\n",
		strerror(errno));
	return EXIT_ABNORMAL;
#endif
}

#ifdef VITTE_HAS_LLVM
static void
append_cache_u64(char **buffer, size_t *length, size_t *capacity,
	uint64_t value)
{
	unsigned char bytes[8];
	for (size_t i = 0; i < sizeof(bytes); ++i) {
		bytes[i] = (unsigned char)(value & 0xffu);
		value >>= 8;
	}
	append_buffer(buffer, length, capacity, (const char *)bytes, sizeof(bytes));
}

static void
append_cache_field(char **buffer, size_t *length, size_t *capacity,
	const char *name, const char *value)
{
	if (!name) name = "";
	if (!value) value = "";
	size_t name_length = strlen(name);
	size_t value_length = strlen(value);
	append_cache_u64(buffer, length, capacity, (uint64_t)name_length);
	append_buffer(buffer, length, capacity, name, name_length);
	append_cache_u64(buffer, length, capacity, (uint64_t)value_length);
	append_buffer(buffer, length, capacity, value, value_length);
}

static bool ensure_cache_directory(const char *path);
static char *append_path_suffix(const char *path, const char *suffix);

static char *
incremental_cache_path(const char *output, const char *project_identity)
{
	if (!output || !project_identity) return NULL;
	char key[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	if (!incremental_project_key(project_identity, key)) return NULL;
	char *directory = append_path_suffix(output, ".vitte-modcache");
	if (!directory || !ensure_cache_directory(directory)) {
		free(directory);
		return NULL;
	}
	char name[96];
	(void)snprintf(name, sizeof(name), "artifact-%s.cache", key);
	size_t directory_size = strlen(directory), name_size = strlen(name);
	bool separator = directory_size > 0 && directory[directory_size - 1] != '/'
		&& directory[directory_size - 1] != '\\';
	if (directory_size > SIZE_MAX - name_size - (separator ? 2 : 1)) {
		free(directory);
		return NULL;
	}
	char *path = xcalloc(directory_size + name_size + (separator ? 2 : 1), 1);
	memcpy(path, directory, directory_size);
	if (separator) directory_size++;
	if (separator) path[directory_size - 1] = '/';
	memcpy(path + directory_size, name, name_size + 1);
	free(directory);
	return path;
}

static char *
resolve_compiler_image(const char *argv_zero)
{
	if (!argv_zero || !*argv_zero) return NULL;
	struct stat status;
	if (stat(argv_zero, &status) == 0 && S_ISREG(status.st_mode))
		return xstrdup(argv_zero);
	if (strchr(argv_zero, '/') || strchr(argv_zero, '\\')) return NULL;
	const char *search_path = getenv("PATH");
	if (!search_path) return NULL;
#if defined(_WIN32)
	const char separator = ';';
	const char slash = '\\';
#else
	const char separator = ':';
	const char slash = '/';
#endif
	const char *segment = search_path;
	for (;;) {
		const char *end = strchr(segment, separator);
		size_t directory_length = end
			? (size_t)(end - segment) : strlen(segment);
		if (directory_length == 0) {
			segment = ".";
			directory_length = 1;
		}
		size_t executable_length = strlen(argv_zero);
		if (directory_length <= SIZE_MAX - executable_length - 2) {
			char *candidate = xcalloc(directory_length + executable_length + 2, 1);
			if (!candidate) return NULL;
			memcpy(candidate, segment, directory_length);
			if (candidate[directory_length - 1] != '/' &&
					candidate[directory_length - 1] != '\\')
				candidate[directory_length++] = slash;
			memcpy(candidate + directory_length, argv_zero, executable_length + 1);
			if (stat(candidate, &status) == 0 && S_ISREG(status.st_mode))
				return candidate;
			free(candidate);
		}
		if (!end) break;
		segment = end + 1;
	}
	return NULL;
}

static bool
write_cache_u64(FILE *stream, uint64_t value)
{
	unsigned char bytes[8];
	for (size_t i = 0; i < sizeof(bytes); ++i) {
		bytes[i] = (unsigned char)(value & 0xffu);
		value >>= 8;
	}
	return fwrite(bytes, 1, sizeof(bytes), stream) == sizeof(bytes);
}

static bool
read_cache_u64(FILE *stream, uint64_t *value)
{
	unsigned char bytes[8];
	if (fread(bytes, 1, sizeof(bytes), stream) != sizeof(bytes)) return false;
	*value = 0;
	for (size_t i = sizeof(bytes); i > 0; --i)
		*value = (*value << 8) | bytes[i - 1];
	return true;
}

static bool
incremental_snapshot_matches(FILE *snapshot, const char *cache_path,
	const char *output_path)
{
	if (!snapshot || !cache_path || !output_path) return false;
	FILE *cached = fopen(cache_path, "rb");
	if (!cached) return false;
	FILE *artifact = fopen(output_path, "rb");
	if (!artifact) {
		(void)fclose(cached);
		return false;
	}
	if (fseek(snapshot, 0, SEEK_SET) != 0) {
		(void)fclose(cached);
		(void)fclose(artifact);
		return false;
	}
	bool same = true;
	unsigned char expected[8192], actual[8192];
	for (;;) {
		size_t expected_count = fread(expected, 1, sizeof(expected), snapshot);
		if (expected_count == 0) {
			if (ferror(snapshot)) same = false;
			break;
		}
		size_t actual_count = fread(actual, 1, expected_count, cached);
		if (expected_count != actual_count
				|| memcmp(expected, actual, expected_count) != 0) {
			same = false;
			break;
		}
	}
	uint64_t cached_size = 0;
	if (same && !read_cache_u64(cached, &cached_size)) same = false;
	if (same) {
		if (fseek(artifact, 0, SEEK_END) != 0) {
			same = false;
			goto finish;
		}
		long artifact_size = ftell(artifact);
		if (artifact_size < 0 || (uint64_t)artifact_size != cached_size) {
			same = false;
			goto finish;
		}
		if (fseek(artifact, 0, SEEK_SET) != 0) {
			same = false;
			goto finish;
		}
		clearerr(artifact);
		uint64_t remaining = cached_size;
		while (remaining > 0) {
			size_t requested = remaining > sizeof(expected)
				? sizeof(expected) : (size_t)remaining;
			size_t count = fread(expected, 1, requested, artifact);
			if (count != requested
					|| fread(actual, 1, count, cached) != count
					|| memcmp(expected, actual, count) != 0) {
				same = false;
				break;
			}
			remaining -= count;
		}
		if (same && (ferror(artifact) || ferror(cached)
				|| fgetc(cached) != EOF)) same = false;
	}
	finish:
	if (fclose(cached) != 0) same = false;
	if (fclose(artifact) != 0) same = false;
	if (fseek(snapshot, 0, SEEK_SET) != 0) same = false;
	return same;
}

static bool
incremental_snapshot_publish(FILE *snapshot, const char *cache_path,
	const char *output_path)
{
	if (!snapshot || !cache_path || !output_path) return false;
	char *temporary_path = NULL;
	FILE *destination = open_temporary_output(cache_path, &temporary_path);
	if (!destination) return false;
	FILE *artifact = fopen(output_path, "rb");
	if (!artifact) {
		(void)fclose(destination);
		(void)remove(temporary_path);
		free(temporary_path);
		return false;
	}
	bool ok = fseek(snapshot, 0, SEEK_SET) == 0;
	unsigned char buffer[8192];
	while (ok) {
		size_t count = fread(buffer, 1, sizeof(buffer), snapshot);
		if (count && fwrite(buffer, 1, count, destination) != count) {
			ok = false;
			break;
		}
		if (count == 0) {
			if (ferror(snapshot)) ok = false;
			break;
		}
	}
	if (!ok) goto finish;
	if (fseek(artifact, 0, SEEK_END) != 0) {
		ok = false;
		goto finish;
	}
	long artifact_size = ftell(artifact);
	if (artifact_size < 0) {
		ok = false;
		goto finish;
	}
	if (fseek(artifact, 0, SEEK_SET) != 0) {
		ok = false;
		goto finish;
	}
	clearerr(artifact);
	ok = write_cache_u64(destination, (uint64_t)artifact_size);
	uint64_t remaining = (uint64_t)artifact_size;
	while (ok && remaining > 0) {
		size_t requested = remaining > sizeof(buffer)
			? sizeof(buffer) : (size_t)remaining;
		size_t count = fread(buffer, 1, requested, artifact);
		if (count != requested || fwrite(buffer, 1, count, destination) != count) {
			ok = false;
			break;
		}
		remaining -= count;
	}
	finish:
	if (fclose(artifact) != 0) ok = false;
	if (fclose(destination) != 0) ok = false;
	if (ok && replace_output_file(temporary_path, cache_path) != 0) ok = false;
	if (!ok && temporary_path) (void)remove(temporary_path);
	free(temporary_path);
	return ok;
}

struct incremental_module_work {
	const struct unit *unit;
	incremental_node_id graph_node;
	incremental_node_id interface_input_node;
	incremental_node_id interface_node;
	incremental_fingerprint fingerprint;
	char *cache_path;
	char *interface_cache_path;
	char *object_path;
	bool cache_hit;
	bool interface_cache_hit;
	bool cache_publish_failed;
	bool interface_cache_publish_failed;
	enum llvm_backend_result result;
	char error[512];
};

static void
append_semantic_type(char **buffer, size_t *length, size_t *capacity,
	const struct type *type, const struct type **stack, size_t depth,
	bool *cacheable)
{
	if (!type || depth >= 64) {
		*cacheable = false;
		append_cache_field(buffer, length, capacity, "type", "unavailable");
		return;
	}
	for (size_t i = 0; i < depth; ++i) {
		if (stack[i] == type) {
			append_cache_field(buffer, length, capacity, "type-recursion", "recursive");
			return;
		}
	}
	stack[depth] = type;
	char number[64];
	(void)snprintf(number, sizeof(number), "%d", (int)type->storage);
	append_cache_field(buffer, length, capacity, "storage", number);
	(void)snprintf(number, sizeof(number), "%zu", type->size);
	append_cache_field(buffer, length, capacity, "size", number);
	(void)snprintf(number, sizeof(number), "%zu", type->align);
	append_cache_field(buffer, length, capacity, "align", number);
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM: {
		char *name = type->alias.ident ? ident_unparse(type->alias.ident) : NULL;
		append_cache_field(buffer, length, capacity, "alias", name);
		free(name);
		if (type->storage == STORAGE_ENUM) *cacheable = false;
		if (type->alias.generic_argument)
			append_semantic_type(buffer, length, capacity,
				type->alias.generic_argument, stack, depth + 1, cacheable);
		if (type->alias.type && type->alias.type != type)
			append_semantic_type(buffer, length, capacity, type->alias.type,
				stack, depth + 1, cacheable);
		break;
	}
	case STORAGE_POINTER:
		append_cache_field(buffer, length, capacity, "nullable",
			type->pointer.nullable ? "1" : "0");
		append_cache_field(buffer, length, capacity, "readonly",
			type->pointer.readonly ? "1" : "0");
		append_semantic_type(buffer, length, capacity, type->pointer.referent,
			stack, depth + 1, cacheable);
		break;
	case STORAGE_ARRAY:
	case STORAGE_SLICE:
		(void)snprintf(number, sizeof(number), "%zu", type->array.length);
		append_cache_field(buffer, length, capacity, "length", number);
		append_cache_field(buffer, length, capacity, "expandable",
			type->array.expandable ? "1" : "0");
		append_semantic_type(buffer, length, capacity, type->array.members,
			stack, depth + 1, cacheable);
		break;
	case STORAGE_FUNCTION:
		(void)snprintf(number, sizeof(number), "%d", (int)type->func.variadism);
		append_cache_field(buffer, length, capacity, "variadism", number);
		append_semantic_type(buffer, length, capacity, type->func.result,
			stack, depth + 1, cacheable);
		for (const struct type_func_param *parameter = type->func.params;
				parameter; parameter = parameter->next) {
			if (parameter->default_value) *cacheable = false;
			append_semantic_type(buffer, length, capacity, parameter->type,
				stack, depth + 1, cacheable);
		}
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		append_cache_field(buffer, length, capacity, "packed",
			type->struct_union.packed ? "1" : "0");
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			append_cache_field(buffer, length, capacity, "field-name", field->name);
			(void)snprintf(number, sizeof(number), "%zu:%zu", field->offset,
				field->size);
			append_cache_field(buffer, length, capacity, "field-layout", number);
			append_semantic_type(buffer, length, capacity, field->type,
				stack, depth + 1, cacheable);
		}
		break;
	case STORAGE_TAGGED:
		for (size_t i = 0; i < type->tagged.len; ++i)
			append_semantic_type(buffer, length, capacity, type->tagged.types[i],
				stack, depth + 1, cacheable);
		break;
	case STORAGE_TUPLE:
		for (const struct type_tuple *item = &type->tuple;
				item; item = item->next)
			append_semantic_type(buffer, length, capacity, item->type,
				stack, depth + 1, cacheable);
		break;
	case STORAGE_FCONST:
	case STORAGE_ICONST:
	case STORAGE_RCONST:
	case STORAGE_ERROR:
	case STORAGE_INVALID:
		*cacheable = false;
		break;
	default:
		break;
	}
}

static char *
semantic_interface_configuration(const struct unit *unit,
	const char *configuration, size_t configuration_size, size_t *out_size,
	bool *cacheable)
{
	char *buffer = NULL;
	size_t length = 0, capacity = 0;
	*cacheable = true;
	append_buffer(&buffer, &length, &capacity, configuration, configuration_size);
	const struct type *stack[64];
	for (const struct declarations *item = unit->declarations;
			item; item = item->next) {
		const struct declaration *decl = &item->decl;
		char *name = decl->ident ? ident_unparse(decl->ident) : NULL;
		append_cache_field(&buffer, &length, &capacity, "declaration-name", name);
		free(name);
		char kind[32];
		(void)snprintf(kind, sizeof(kind), "%d", (int)decl->decl_type);
		append_cache_field(&buffer, &length, &capacity, "declaration-kind", kind);
		append_cache_field(&buffer, &length, &capacity, "exported",
			decl->exported ? "1" : "0");
		switch (decl->decl_type) {
		case DECL_FUNC:
			append_cache_field(&buffer, &length, &capacity, "body-defined",
				decl->func.body ? "1" : "0");
			append_cache_field(&buffer, &length, &capacity, "symbol", decl->symbol);
			append_semantic_type(&buffer, &length, &capacity, decl->func.type,
				stack, 0, cacheable);
			break;
		case DECL_TYPE:
			append_semantic_type(&buffer, &length, &capacity, decl->type,
				stack, 0, cacheable);
			*cacheable = false;
			break;
		case DECL_GLOBAL:
			append_semantic_type(&buffer, &length, &capacity,
				decl->global.type, stack, 0, cacheable);
			*cacheable = false;
			break;
		case DECL_CONST:
			append_semantic_type(&buffer, &length, &capacity,
				decl->constant.type, stack, 0, cacheable);
			*cacheable = false;
			break;
		}
	}
	if (out_size) *out_size = length;
	return buffer;
}

struct incremental_module_context {
	const struct hir_unit *hir;
	const struct unit *root;
	size_t count;
	struct intern_table *itbl;
	struct incremental_module_work *work;
	const char *cache_directory;
	const char *target;
	const char *triple;
	const char *cpu;
	const char *features;
	const char *abi;
	const char *entry;
	bool wrap_entry;
	bool debug_enabled;
	enum llvm_backend_optimization optimization;
	enum llvm_backend_relocation_model relocation;
	enum llvm_backend_code_model code_model;
	enum llvm_backend_debug_info debug_info;
	vitte_build_security security;
};

static char *
append_path_suffix(const char *path, const char *suffix)
{
	if (!path || !suffix) return NULL;
	size_t path_length = strlen(path), suffix_length = strlen(suffix);
	if (path_length > SIZE_MAX - suffix_length - 1) return NULL;
	char *result = xcalloc(path_length + suffix_length + 1, 1);
	if (!result) return NULL;
	memcpy(result, path, path_length);
	memcpy(result + path_length, suffix, suffix_length + 1);
	return result;
}

static char *
incremental_cache_file_path(const char *directory, const char *name)
{
	if (!directory || !name) return NULL;
	size_t directory_size = strlen(directory), name_size = strlen(name);
	bool separator = directory_size > 0
		&& directory[directory_size - 1] != '/' && directory[directory_size - 1] != '\\';
	if (directory_size > SIZE_MAX - name_size - (separator ? 2 : 1)) return NULL;
	size_t capacity = directory_size + name_size + (separator ? 2 : 1);
	char *path = xcalloc(capacity, 1);
	if (!path) return NULL;
	memcpy(path, directory, directory_size);
	if (separator) path[directory_size++] = '/';
	memcpy(path + directory_size, name, name_size + 1);
	return path;
}

static bool
incremental_stream_read(FILE *stream, char **contents, size_t *size)
{
	if (!stream || !contents || !size || fseek(stream, 0, SEEK_END) != 0)
		return false;
	long end = ftell(stream);
	if (end < 0 || fseek(stream, 0, SEEK_SET) != 0
			|| (uint64_t)end > SIZE_MAX - 1) return false;
	char *buffer = xcalloc((size_t)end + 1, 1);
	if (!buffer) return false;
	if (fread(buffer, 1, (size_t)end, stream) != (size_t)end) {
		free(buffer);
		return false;
	}
	*contents = buffer;
	*size = (size_t)end;
	return true;
}

static bool
ensure_cache_directory(const char *path)
{
#if defined(_WIN32)
	if (CreateDirectoryA(path, NULL)) return true;
	if (GetLastError() != ERROR_ALREADY_EXISTS) return false;
#else
	if (mkdir(path, 0777) == 0) return true;
	if (errno != EEXIST) return false;
#endif
	struct stat status;
	return stat(path, &status) == 0 && S_ISDIR(status.st_mode);
}

static bool
copy_stream_to_path(FILE *input, const char *destination)
{
	char *temporary_path = NULL;
	FILE *output = open_temporary_output(destination, &temporary_path);
	if (!output) return false;
	bool ok = fseek(input, 0, SEEK_SET) == 0;
	unsigned char buffer[8192];
	while (ok) {
		size_t count = fread(buffer, 1, sizeof(buffer), input);
		if (count && fwrite(buffer, 1, count, output) != count) {
			ok = false;
			break;
		}
		if (count == 0) {
			if (ferror(input)) ok = false;
			break;
		}
	}
	if (fclose(output) != 0) ok = false;
	if (ok && replace_output_file(temporary_path, destination) != 0) ok = false;
	if (!ok && temporary_path) (void)remove(temporary_path);
	free(temporary_path);
	(void)fseek(input, 0, SEEK_SET);
	return ok;
}

static bool
incremental_emit_module(incremental_task_context *task_context, void *userdata)
{
	struct incremental_module_context *context = userdata;
	size_t index = incremental_task_current_id(task_context);
	if (incremental_task_cancelled(task_context)
			|| index >= context->count) return true;
	struct incremental_module_work *work = &context->work[index];
	FILE *object = tmpfile();
	FILE *bitcode = tmpfile();
	if (!object || !bitcode) {
		if (object) (void)fclose(object);
		if (bitcode) (void)fclose(bitcode);
		(void)snprintf(work->error, sizeof(work->error),
			"cannot create temporary module artifact streams");
		work->result = LLVM_BACKEND_FAILURE;
		return false;
	}
	work->cache_hit = incremental_module_cache_load(work->cache_path,
		&work->fingerprint, object, bitcode);
	vitte_profile_counter_add(work->cache_hit
		? VITTE_PROFILE_MODULE_CACHE_HITS : VITTE_PROFILE_MODULE_CACHE_MISSES, 1);
	if (!work->cache_hit) {
		(void)fclose(object);
		(void)fclose(bitcode);
		object = tmpfile();
		bitcode = tmpfile();
		if (!object || !bitcode) {
			if (object) (void)fclose(object);
			if (bitcode) (void)fclose(bitcode);
			(void)snprintf(work->error, sizeof(work->error),
				"cannot recreate temporary module artifact streams");
			work->result = LLVM_BACKEND_FAILURE;
			return false;
		}
		work->result = llvm_backend_emit_module(context->hir, work->unit,
			context->itbl, context->target, context->triple, context->cpu,
			context->features, context->abi, context->entry,
			context->wrap_entry && work->unit == context->root,
			context->optimization,
			context->relocation, context->code_model, context->debug_info,
			&context->security,
			object, bitcode, work->error, sizeof(work->error));
		if (work->result == LLVM_BACKEND_SUCCESS
				&& !incremental_task_cancelled(task_context)) {
			if (fflush(object) != 0 || fflush(bitcode) != 0
					|| fseek(object, 0, SEEK_SET) != 0
					|| fseek(bitcode, 0, SEEK_SET) != 0) {
				work->result = LLVM_BACKEND_FAILURE;
				(void)snprintf(work->error, sizeof(work->error),
					"cannot flush per-module LLVM artifacts");
			} else if (!incremental_module_cache_publish(work->cache_path,
					&work->fingerprint, object, bitcode)) {
				work->cache_publish_failed = true;
			}
		}
	} else {
		work->result = LLVM_BACKEND_SUCCESS;
	}
	if (incremental_task_cancelled(task_context)) {
		(void)fclose(object);
		(void)fclose(bitcode);
		return true;
	}
	if (work->result == LLVM_BACKEND_SUCCESS
			&& !copy_stream_to_path(object, work->object_path)) {
		work->result = LLVM_BACKEND_FAILURE;
		(void)snprintf(work->error, sizeof(work->error),
			"cannot publish cached module object '%s'", work->object_path);
	}
	(void)fclose(object);
	(void)fclose(bitcode);
	return work->result == LLVM_BACKEND_SUCCESS;
}

static size_t
module_count(const struct unit *root)
{
	size_t count = 1;
	for (const struct units *module = root->modules; module; module = module->next)
		if (module->unit) ++count;
	return count;
}

static char *
stable_module_identity(const struct unit *unit)
{
	if (!unit || !unit->ns || !unit->source_path) return NULL;
	char *name = ident_unparse(unit->ns);
	if (!name) return NULL;
	size_t name_length = strlen(name), path_length = strlen(unit->source_path);
	if (name_length > SIZE_MAX - path_length - 32) {
		free(name);
		return NULL;
	}
	size_t capacity = name_length + path_length + 32;
	char *identity = xcalloc(capacity, 1);
	if (identity)
		(void)snprintf(identity, capacity, "%zu:%s%s", name_length,
			name, unit->source_path);
	free(name);
	return identity;
}

static bool
module_graph_add_imports(incremental_graph *graph,
	struct incremental_module_work *work, const struct unit *const *units,
	size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		const struct unit *unit = units[i];
		for (const struct identifiers *import = unit->imports; import;
				import = import->next) {
			bool found = false;
			for (size_t j = 1; j < count; ++j) {
				if (units[j]->ns && ident_equal(units[j]->ns, import->ident)) {
					if (!incremental_graph_add_dependency(graph,
							work[i].graph_node, work[j].interface_node)) return false;
					if (i > 0 && !incremental_graph_add_dependency(graph,
							work[i].interface_node, work[j].interface_node)) return false;
					found = true;
					break;
				}
			}
			if (!found) return false;
		}
	}
	return true;
}

struct incremental_interface_context {
	incremental_graph *graph;
	struct incremental_module_work *work;
	const struct unit *const *units;
	size_t count;
	incremental_node_id compiler_node;
	const char *configuration;
	size_t configuration_size;
	const char *cache_directory;
	unsigned char *state;
};

static bool
module_index_for_units(const struct unit *const *units, size_t count,
	const struct ident *imported, size_t *out_index)
{
	for (size_t i = 1; i < count; ++i) {
		if (units[i]->ns && ident_equal(units[i]->ns, imported)) {
			*out_index = i;
			return true;
		}
	}
	return false;
}

static bool
module_index_for_import(const struct incremental_interface_context *context,
	const struct ident *imported, size_t *out_index)
{
	return module_index_for_units(context->units, context->count, imported,
		out_index);
}

static bool
module_interface_build(struct incremental_interface_context *context,
	size_t index)
{
	if (index == 0 || index >= context->count) return false;
	if (context->state[index] == 2) return true;
	if (context->state[index] == 1) return false;
	context->state[index] = 1;
	const struct unit *unit = context->units[index];
	for (const struct identifiers *import = unit->imports; import;
			import = import->next) {
		size_t imported_index;
		if (!module_index_for_import(context, import->ident, &imported_index)
				|| !module_interface_build(context, imported_index)) return false;
	}

	const char *base_identity = incremental_graph_identity(context->graph,
		context->work[index].graph_node);
	char *input_identity = append_path_suffix(base_identity,
		"#semantic-interface-input");
	char *interface_identity = append_path_suffix(base_identity,
		"#semantic-interface");
	const char *paths[] = { unit->source_path };
	if (!input_identity || !interface_identity || !unit->source_path) {
		free(input_identity);
		free(interface_identity);
		return false;
	}
	bool added = incremental_graph_add_node(context->graph, input_identity,
		paths, 1, context->configuration, context->configuration_size,
		&context->work[index].interface_input_node)
		&& incremental_graph_add_dependency(context->graph,
			context->work[index].interface_input_node, context->compiler_node);
	for (const struct identifiers *import = unit->imports; added && import;
			import = import->next) {
		size_t imported_index;
		added = module_index_for_import(context, import->ident, &imported_index)
			&& incremental_graph_add_dependency(context->graph,
				context->work[index].interface_input_node,
				context->work[imported_index].interface_node);
	}
	if (!added || !incremental_graph_evaluate(context->graph)) {
		free(input_identity);
		free(interface_identity);
		return false;
	}

	const incremental_fingerprint *query_key = incremental_graph_fingerprint(
		context->graph, context->work[index].interface_input_node);
	if (!query_key) {
		free(input_identity);
		free(interface_identity);
		return false;
	}
	uint64_t cache_id = incremental_graph_stable_id(context->graph,
		context->work[index].interface_input_node);
	char cache_name[64];
	(void)snprintf(cache_name, sizeof(cache_name), "%016llx.interface.cache",
		(unsigned long long)cache_id);
	context->work[index].interface_cache_path = incremental_cache_file_path(
		context->cache_directory, cache_name);
	if (!context->work[index].interface_cache_path) {
		free(input_identity);
		free(interface_identity);
		return false;
	}

	char *interface_configuration = NULL;
	size_t interface_size = 0;
	bool interface_cacheable = false;
	FILE *cached_payload = tmpfile();
	bool cache_hit = cached_payload && incremental_query_cache_load(
		context->work[index].interface_cache_path, query_key, cached_payload);
	if (cache_hit) {
		char *payload = NULL;
		size_t payload_size = 0;
		if (incremental_stream_read(cached_payload, &payload, &payload_size)
				&& payload_size > 0
				&& ((unsigned char)payload[0] == 0
					|| (unsigned char)payload[0] == 1)) {
			interface_cacheable = (unsigned char)payload[0] != 0;
			interface_size = payload_size - 1;
			interface_configuration = xcalloc(interface_size + 1, 1);
			if (interface_size)
				memcpy(interface_configuration, payload + 1, interface_size);
			context->work[index].interface_cache_hit = true;
		} else {
			cache_hit = false;
		}
		free(payload);
	}
	if (cached_payload) (void)fclose(cached_payload);
	if (!cache_hit) {
		vitte_profile_counter_add(VITTE_PROFILE_INTERFACE_RECOMPUTATIONS, 1);
		interface_configuration = semantic_interface_configuration(unit,
			context->configuration, context->configuration_size, &interface_size,
			&interface_cacheable);
		if (!interface_configuration) {
			free(input_identity);
			free(interface_identity);
			return false;
		}
		FILE *payload = tmpfile();
		bool published = payload
			&& fputc(interface_cacheable ? 1 : 0, payload) != EOF
			&& fwrite(interface_configuration, 1, interface_size, payload)
				== interface_size
			&& incremental_query_cache_publish(
				context->work[index].interface_cache_path, query_key, payload);
		if (payload) (void)fclose(payload);
		if (!published)
			context->work[index].interface_cache_publish_failed = true;
	}

	added = incremental_graph_add_node(context->graph, interface_identity,
		NULL, 0, interface_configuration, interface_size,
		&context->work[index].interface_node)
		&& incremental_graph_add_dependency(context->graph,
			context->work[index].interface_node, context->compiler_node);
	if (added && !interface_cacheable)
		added = incremental_graph_add_dependency(context->graph,
			context->work[index].interface_node,
			context->work[index].interface_input_node);
	for (const struct identifiers *import = unit->imports; added && import;
			import = import->next) {
		size_t imported_index;
		added = module_index_for_import(context, import->ident, &imported_index)
			&& incremental_graph_add_dependency(context->graph,
				context->work[index].interface_node,
				context->work[imported_index].interface_node);
	}
	free(interface_configuration);
	free(input_identity);
	free(interface_identity);
	if (!added) return false;
	context->state[index] = 2;
	return true;
}

static size_t
incremental_worker_count(size_t count)
{
	const char *requested = getenv("VITTEC_JOBS");
	if (requested && *requested) {
		char *end = NULL;
		errno = 0;
		unsigned long parsed = strtoul(requested, &end, 10);
		if (!errno && end && *end == '\0' && parsed > 0) {
			size_t workers = parsed > 64 ? 64 : (size_t)parsed;
			if (vitte_hardware_profile_is_explicit()) {
				const vitte_hardware_profile *profile =
					vitte_hardware_profile_current();
				size_t profile_limit = profile->parallel_compilation
					? profile->worker_threads : 1;
				if (workers > profile_limit) workers = profile_limit;
			}
			return workers < count ? workers : count;
		}
	}
	if (vitte_hardware_profile_is_explicit()) {
		const vitte_hardware_profile *profile =
			vitte_hardware_profile_current();
		size_t workers = profile->parallel_compilation
			? profile->worker_threads : 1;
		return workers < count ? workers : count;
	}
	return count < 4 ? count : 4;
}

static uint64_t
incremental_parallel_memory_budget(void)
{
	const uint64_t default_budget = vitte_hardware_profile_is_explicit()
		? vitte_hardware_profile_current()->parallel_memory_bytes
		: 512ull * 1024ull * 1024ull;
	const char *requested = getenv("VITTEC_PARALLEL_MEMORY_BYTES");
	if (!requested || !*requested || *requested == '-') return default_budget;
	errno = 0;
	char *end = NULL;
	unsigned long long parsed = strtoull(requested, &end, 10);
	return !errno && end && *end == '\0' && parsed != 0
		? (uint64_t)parsed : default_budget;
}

static uint64_t
incremental_module_memory_cost(const struct unit *unit,
	const char *const *root_sources, size_t root_source_count, bool is_root)
{
	uint64_t source_bytes = 0;
	size_t path_count = is_root ? root_source_count : 1;
	for (size_t i = 0; i < path_count; ++i) {
		const char *path = is_root ? root_sources[i] : unit->source_path;
		struct stat status;
		if (!path || stat(path, &status) != 0 || status.st_size < 0) continue;
		uint64_t size = (uint64_t)status.st_size;
		if (size > UINT64_MAX - source_bytes) {
			source_bytes = UINT64_MAX;
			break;
		}
		source_bytes += size;
	}
	static const uint64_t base_cost = 32ull * 1024ull * 1024ull;
	if (source_bytes > (UINT64_MAX - base_cost) / 8) return UINT64_MAX;
	return base_cost + source_bytes * 8;
}

static enum llvm_backend_result
incremental_build_linked_modules(const struct hir_unit *hir,
	struct intern_table *itbl, const char *const *root_sources,
	size_t root_source_count, const char *compiler_image,
	const char *configuration, size_t configuration_size,
	const char *output,
	enum llvm_driver_output link_output, const char *target,
	const char *triple, const char *cpu, const char *features,
	const char *abi, const char *linker, const char *sysroot,
	const char *sdk, const char *runtime, const char *entry,
	const struct llvm_driver_link_options *link_options,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info, const char *compiler_path,
	bool wrap_entry,
	char *error, size_t error_size)
{
	if (!hir || !hir->root || !compiler_image || !configuration || !output)
		return LLVM_BACKEND_FAILURE;
	vitte_profile_counter_add(VITTE_PROFILE_INTERFACE_RECOMPUTATIONS, 0);
	const struct unit *root = hir->root;
	char *cache_root = append_path_suffix(output, ".vitte-modcache");
	char project_key[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	char project_directory[INCREMENTAL_FINGERPRINT_SIZE * 2 + 16];
	if (root_source_count == 0 || !root_sources
			|| !incremental_project_key(root_sources[0], project_key)) {
		free(cache_root);
		(void)snprintf(error, error_size, "cannot identify incremental project input");
		return LLVM_BACKEND_FAILURE;
	}
	(void)snprintf(project_directory, sizeof(project_directory), "project-%s",
		project_key);
	char *cache_dir = cache_root
		? incremental_cache_file_path(cache_root, project_directory) : NULL;
	if (!cache_root || !ensure_cache_directory(cache_root) || !cache_dir
			|| !ensure_cache_directory(cache_dir)) {
		(void)snprintf(error, error_size,
			"cannot create incremental module cache directory: %s",
			cache_dir ? cache_dir : output);
		free(cache_root);
		free(cache_dir);
		return LLVM_BACKEND_FAILURE;
	}
	char cache_warning[512] = {0};
	if (!incremental_cache_prune(cache_root, incremental_cache_disk_limit(),
			NULL, cache_warning, sizeof(cache_warning)))
		fprintf(stderr, "vittec: warning: %s\n", cache_warning[0]
			? cache_warning : "could not prune incremental cache");
	size_t count = module_count(root);
	const struct unit **units = xcalloc(count, sizeof(*units));
	struct incremental_module_work *work = xcalloc(count, sizeof(*work));
	if (!units || !work) {
		free(units); free(work); free(cache_root); free(cache_dir);
		(void)snprintf(error, error_size, "out of memory building incremental module graph");
		return LLVM_BACKEND_FAILURE;
	}
	units[0] = root;
	size_t index = 1;
	for (const struct units *module = root->modules; module; module = module->next)
		if (module->unit) units[index++] = module->unit;
	count = index;
	incremental_graph *graph = incremental_graph_create();
	if (!graph) {
		free(units); free(work); free(cache_root); free(cache_dir);
		(void)snprintf(error, error_size, "cannot allocate incremental dependency graph");
		return LLVM_BACKEND_FAILURE;
	}
	const char *compiler_paths[] = { compiler_image };
	incremental_node_id compiler_node;
	if (!incremental_graph_add_node(graph, "vitte.compiler.image", compiler_paths,
			1, "compiler", sizeof("compiler") - 1, &compiler_node)) goto graph_failure;
	for (size_t i = 0; i < count; ++i) {
		char *owned_identity = i == 0 ? xstrdup("vitte.root.module")
			: stable_module_identity(units[i]);
		const char *identity = owned_identity;
		if (!identity || !*identity) {
			free(owned_identity);
			goto graph_failure;
		}
		const char *const *paths = NULL;
		size_t path_count = 0;
		if (i == 0) {
			paths = root_sources;
			path_count = root_source_count;
			if (path_count == 0 || !paths) {
				free(owned_identity);
				goto graph_failure;
			}
		} else {
			struct stat status;
			if (!units[i]->source_path
					|| stat(units[i]->source_path, &status) != 0
					|| !S_ISREG(status.st_mode)) {
				free(owned_identity);
				goto graph_failure;
			}
			paths = &units[i]->source_path;
			path_count = 1;
		}
		if (!incremental_graph_add_node(graph, identity, paths, path_count,
				configuration, configuration_size, &work[i].graph_node)
				|| !incremental_graph_add_dependency(graph,
					work[i].graph_node, compiler_node)) {
			free(owned_identity);
			goto graph_failure;
		}
		work[i].unit = units[i];
		if (i == 0) work[i].interface_node = work[i].graph_node;
		free(owned_identity);
	}
	unsigned char *interface_state = xcalloc(count, sizeof(*interface_state));
	if (!interface_state) goto graph_failure;
	struct incremental_interface_context interface_context = {
		.graph = graph, .work = work, .units = units, .count = count,
		.compiler_node = compiler_node, .configuration = configuration,
		.configuration_size = configuration_size, .cache_directory = cache_dir,
		.state = interface_state,
	};
	bool interfaces_built = true;
	for (size_t i = 1; i < count; ++i) {
		if (!module_interface_build(&interface_context, i)) {
			interfaces_built = false;
			break;
		}
	}
	free(interface_state);
	if (!interfaces_built || !module_graph_add_imports(graph, work, units, count)
			|| !incremental_graph_evaluate(graph)) goto graph_failure;
	for (size_t i = 0; i < count; ++i) {
		const incremental_fingerprint *fingerprint =
			incremental_graph_fingerprint(graph, work[i].graph_node);
		if (!fingerprint) goto graph_failure;
		work[i].fingerprint = *fingerprint;
		uint64_t stable_id = incremental_graph_stable_id(graph, work[i].graph_node);
		for (size_t j = 0; j < i; ++j) {
			if (incremental_graph_stable_id(graph, work[j].graph_node) == stable_id
					&& strcmp(incremental_graph_identity(graph, work[j].graph_node),
						incremental_graph_identity(graph, work[i].graph_node)) != 0)
				goto graph_failure;
		}
		char fingerprint_hex[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
		incremental_fingerprint_hex(fingerprint, fingerprint_hex);
		char file_name[96];
		(void)snprintf(file_name, sizeof(file_name), "%016llx.cache",
			(unsigned long long)stable_id);
		work[i].cache_path = append_path_suffix(cache_dir, "");
		if (!work[i].cache_path) goto graph_failure;
		size_t cache_length = strlen(work[i].cache_path);
		char *joined = xcalloc(cache_length + strlen(file_name) + 2, 1);
		if (!joined) goto graph_failure;
		memcpy(joined, work[i].cache_path, cache_length);
		if (cache_length && joined[cache_length - 1] != '/' && joined[cache_length - 1] != '\\')
			joined[cache_length++] = '/';
		strcpy(joined + cache_length, file_name);
		free(work[i].cache_path);
		work[i].cache_path = joined;
		(void)snprintf(file_name, sizeof(file_name), "%016llx-%s.o",
			(unsigned long long)stable_id, fingerprint_hex);
		joined = xcalloc(strlen(cache_dir) + strlen(file_name) + 2, 1);
		if (!joined) goto graph_failure;
		strcpy(joined, cache_dir);
		cache_length = strlen(joined);
		if (cache_length && joined[cache_length - 1] != '/' && joined[cache_length - 1] != '\\')
			joined[cache_length++] = '/';
		strcpy(joined + cache_length, file_name);
		work[i].object_path = joined;
	}
	struct incremental_module_context context = {
		.hir = hir, .root = root, .count = count, .itbl = itbl, .work = work,
		.cache_directory = cache_dir,
		.target = target, .triple = triple, .cpu = cpu, .features = features,
		.abi = abi, .entry = entry, .debug_enabled = debug_info != LLVM_BACKEND_DEBUG_NONE,
		.wrap_entry = wrap_entry,
		.optimization = optimization, .relocation = relocation,
		.code_model = code_model, .debug_info = debug_info,
		.security = link_options ? link_options->security
			: (vitte_build_security){0},
	};
	size_t *fanout = xcalloc(count, sizeof(*fanout));
	incremental_task_pool *pool = incremental_task_pool_create(
		incremental_worker_count(count), 0,
		incremental_parallel_memory_budget());
	bool tasks_added = fanout && pool;
	for (size_t i = 0; i < count && tasks_added; ++i) {
		for (const struct identifiers *import = units[i]->imports; import;
				import = import->next) {
			size_t dependency = 0;
			if (!module_index_for_units(units, count, import->ident,
					&dependency) || dependency >= count
					|| fanout[dependency] == SIZE_MAX) {
				tasks_added = false;
				break;
			}
			++fanout[dependency];
		}
	}
	for (size_t i = 0; i < count && tasks_added; ++i) {
		int priority = fanout[i] > (size_t)INT_MAX
			? INT_MAX : (int)fanout[i];
		uint64_t memory_cost = incremental_module_memory_cost(units[i],
			root_sources, root_source_count, i == 0);
		tasks_added = incremental_task_pool_add(pool, priority, memory_cost,
			incremental_emit_module, &context, NULL);
	}
	for (size_t i = 0; i < count && tasks_added; ++i) {
		for (const struct identifiers *import = units[i]->imports; import;
				import = import->next) {
			size_t dependency = 0;
			if (!module_index_for_units(units, count, import->ident,
					&dependency)
					|| !incremental_task_pool_add_dependency(pool, i, dependency)) {
				tasks_added = false;
				break;
			}
		}
	}
	incremental_task_id failed_task = SIZE_MAX;
	bool tasks_succeeded = tasks_added && incremental_task_pool_run(pool,
		&failed_task, NULL);
	incremental_task_pool_destroy(pool);
	free(fanout);
	if (!tasks_succeeded) {
		for (size_t i = 0; i < count; ++i) {
			if (work[i].result != LLVM_BACKEND_SUCCESS) {
				(void)snprintf(error, error_size, "module %.240s: %.240s",
					units[i]->source_path ? units[i]->source_path : "<root>",
					work[i].error[0] ? work[i].error : "incremental LLVM emission failed");
				break;
			}
		}
		if (!error[0]) {
			if (failed_task != SIZE_MAX)
				(void)snprintf(error, error_size,
					"parallel module scheduling failed at task %zu", failed_task);
			else
				(void)snprintf(error, error_size,
					"parallel module scheduling failed");
		}
		goto build_failure;
	}
	for (size_t i = 0; i < count; ++i) {
		if (work[i].cache_publish_failed)
			fprintf(stderr, "vittec: warning: could not publish module cache for %s\n",
				units[i]->source_path ? units[i]->source_path : "<root>");
		if (work[i].interface_cache_publish_failed)
			fprintf(stderr, "vittec: warning: could not publish interface analysis cache for %s\n",
				units[i]->source_path ? units[i]->source_path : "<root>");
		const char *trace = getenv("VITTEC_INCREMENTAL_TRACE");
		if (trace && strcmp(trace, "1") == 0) {
			fprintf(stderr, "vittec: incremental module %s: %s\n",
				units[i]->source_path ? units[i]->source_path : "<root>",
				work[i].cache_hit ? "green (object and bitcode reused)"
					: "red (object and bitcode rebuilt)");
			if (i > 0)
				fprintf(stderr, "vittec: incremental interface %s: %s\n",
					units[i]->source_path ? units[i]->source_path : "<unknown>",
					work[i].interface_cache_hit
						? "green (analysis reused)" : "red (analysis recomputed)");
		}
	}
	const char **objects = xcalloc(count, sizeof(*objects));
	if (!objects) goto graph_failure;
	for (size_t i = 0; i < count; ++i) objects[i] = work[i].object_path;
	char *stage_directory = NULL;
	char *artifact_path = NULL;
	if (!create_stable_stage(output, ".vitte-link-stage",
			&stage_directory, &artifact_path)) {
		free(objects);
		(void)snprintf(error, error_size, "cannot stage incremental link output: %s",
			strerror(errno));
		goto build_failure;
	}
	if (llvm_driver_build_many_with_options(link_output, objects, count, artifact_path, output,
			triple, abi, linker, sysroot, sdk, runtime, compiler_path,
			context.debug_enabled, link_options, error, error_size) != 0
			|| replace_output_file(artifact_path, output) != 0) {
		if (!error[0]) (void)snprintf(error, error_size,
			"could not publish incremental link output: %s", strerror(errno));
		cleanup_stable_stage(stage_directory, artifact_path);
		free(objects);
		free(artifact_path);
		free(stage_directory);
		goto build_failure;
	}
	cleanup_stable_stage(stage_directory, artifact_path);
	free(objects);
	free(artifact_path);
	free(stage_directory);
	if (!incremental_cache_prune(cache_root, incremental_cache_disk_limit(),
			NULL, cache_warning, sizeof(cache_warning)))
		fprintf(stderr, "vittec: warning: %s\n", cache_warning[0]
			? cache_warning : "could not prune incremental cache");
	for (size_t i = 0; i < count; ++i) {
		free(work[i].cache_path);
		free(work[i].interface_cache_path);
		free(work[i].object_path);
	}
	incremental_graph_destroy(graph);
	free(work); free(units); free(cache_root); free(cache_dir);
	return LLVM_BACKEND_SUCCESS;

graph_failure:
	(void)snprintf(error, error_size,
		"could not construct a complete incremental module dependency graph");
build_failure:
	for (size_t i = 0; i < count; ++i) {
		free(work[i].cache_path);
		free(work[i].interface_cache_path);
		free(work[i].object_path);
	}
	if (!incremental_cache_prune(cache_root, incremental_cache_disk_limit(),
			NULL, cache_warning, sizeof(cache_warning)))
		fprintf(stderr, "vittec: warning: %s\n", cache_warning[0]
			? cache_warning : "could not prune incremental cache");
	incremental_graph_destroy(graph);
	free(work); free(units); free(cache_root); free(cache_dir);
	return LLVM_BACKEND_FAILURE;
}
#endif

static void
driver_diagnostic(const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	diagnostic_vemitf(DIAGNOSTIC_DRIVER, (struct location){0}, format, arguments);
	va_end(arguments);
	diagnostic_flush();
}

#ifdef VITTE_HAS_LLVM
static bool
host_has_feature(const char *features, const char *name, size_t name_length)
{
	if (!features || !name) return false;
	bool found = false;
	const char *cursor = features;
	while (*cursor) {
		const char *end = strchr(cursor, ',');
		size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
		if (length == name_length + 1
				&& (cursor[0] == '+' || cursor[0] == '-')
				&& memcmp(cursor + 1, name, name_length) == 0)
			found = cursor[0] == '+';
		if (!end) break;
		cursor = end + 1;
	}
	return found;
}

static bool
host_supports_feature_overrides(const char *requested, const char *host_features,
	const char *host_cpu)
{
	if (!requested || !*requested) return true;
	const char *cursor = requested;
	while (*cursor) {
		const char *end = strchr(cursor, ',');
		size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
		if (length > 1 && cursor[0] == '+'
				&& !host_has_feature(host_features, cursor + 1, length - 1)) {
			char feature[160];
			size_t copy_length = length < sizeof(feature) - 1
				? length : sizeof(feature) - 1;
			memcpy(feature, cursor, copy_length);
			feature[copy_length] = '\0';
			driver_diagnostic("target feature %s is not available on native CPU '%s'",
				feature, host_cpu ? host_cpu : "unknown");
			return false;
		}
		if (!end) break;
		cursor = end + 1;
	}
	return true;
}

static bool
same_target_architecture(const char *left, const char *right)
{
	if (!left || !right) return false;
	size_t left_size = strcspn(left, "-");
	size_t right_size = strcspn(right, "-");
	if (left_size == 0 || right_size == 0 || left_size >= 32 || right_size >= 32)
		return false;
	char left_arch[32], right_arch[32];
	memcpy(left_arch, left, left_size);
	left_arch[left_size] = '\0';
	memcpy(right_arch, right, right_size);
	right_arch[right_size] = '\0';
	if (strcmp(left_arch, "arm64") == 0) strcpy(left_arch, "aarch64");
	if (strcmp(right_arch, "arm64") == 0) strcpy(right_arch, "aarch64");
	if (strcmp(left_arch, "amd64") == 0) strcpy(left_arch, "x86_64");
	if (strcmp(right_arch, "amd64") == 0) strcpy(right_arch, "x86_64");
	return strcmp(left_arch, right_arch) == 0;
}

static bool
resolve_llvm_cpu_options(struct intern_table *itbl,
	const char *target_triple, const char **cpu, const char **features,
	bool *uses_native_cpu)
{
	bool explicit_native = cpu && *cpu && strcmp(*cpu, "native") == 0;
	bool host_target_default = !target_triple && (!cpu || !*cpu);
	if (uses_native_cpu) *uses_native_cpu = false;
	if (!explicit_native && !host_target_default) return true;

	char *host_triple = LLVMGetDefaultTargetTriple();
	char *host_cpu = LLVMGetHostCPUName();
	char *host_features = LLVMGetHostCPUFeatures();
	if (!host_triple || !host_cpu || !host_features) {
		driver_diagnostic("LLVM could not discover the host target CPU and features");
		if (host_triple) LLVMDisposeMessage(host_triple);
		if (host_cpu) LLVMDisposeMessage(host_cpu);
		if (host_features) LLVMDisposeMessage(host_features);
		return false;
	}
	if (explicit_native && target_triple) {
		char *normalized_target = LLVMNormalizeTargetTriple(target_triple);
		if (!normalized_target
				|| !same_target_architecture(normalized_target, host_triple)) {
			driver_diagnostic(
				"--cpu=native requires the host architecture from '%s'; requested target is '%s'",
				host_triple, target_triple);
			if (normalized_target) LLVMDisposeMessage(normalized_target);
			LLVMDisposeMessage(host_triple);
			LLVMDisposeMessage(host_cpu);
			LLVMDisposeMessage(host_features);
			return false;
		}
		LLVMDisposeMessage(normalized_target);
	}
	if (*features && !host_supports_feature_overrides(*features,
			host_features, host_cpu)) {
		LLVMDisposeMessage(host_triple);
		LLVMDisposeMessage(host_cpu);
		LLVMDisposeMessage(host_features);
		return false;
	}
	const char *resolved_cpu = intern_copy(itbl, host_cpu);
	const char *resolved_features = intern_copy(itbl, host_features);
	if (!resolved_cpu || !resolved_features) {
		driver_diagnostic("cannot allocate the resolved native CPU configuration");
		LLVMDisposeMessage(host_triple);
		LLVMDisposeMessage(host_cpu);
		LLVMDisposeMessage(host_features);
		return false;
	}
	if (*features) {
		size_t base_size = strlen(resolved_features);
		size_t extra_size = strlen(*features);
		if (base_size > SIZE_MAX - extra_size - 2) {
			driver_diagnostic("native target feature list is too long");
			LLVMDisposeMessage(host_triple);
			LLVMDisposeMessage(host_cpu);
			LLVMDisposeMessage(host_features);
			return false;
		}
		char *combined = xcalloc(base_size + extra_size + 2, 1);
		if (!combined) {
			driver_diagnostic("cannot allocate the native target feature list");
			LLVMDisposeMessage(host_triple);
			LLVMDisposeMessage(host_cpu);
			LLVMDisposeMessage(host_features);
			return false;
		}
		memcpy(combined, resolved_features, base_size);
		combined[base_size] = ',';
		memcpy(combined + base_size + 1, *features, extra_size + 1);
		resolved_features = intern_copy(itbl, combined);
		free(combined);
		if (!resolved_features) {
			driver_diagnostic("cannot store the native target feature list");
			LLVMDisposeMessage(host_triple);
			LLVMDisposeMessage(host_cpu);
			LLVMDisposeMessage(host_features);
			return false;
		}
	}
	*cpu = resolved_cpu;
	*features = resolved_features;
	if (uses_native_cpu) *uses_native_cpu = true;
	LLVMDisposeMessage(host_triple);
	LLVMDisposeMessage(host_cpu);
	LLVMDisposeMessage(host_features);
	return true;
}
#endif

static bool
valid_linker_identifier(const char *name)
{
	if (!name || !(isalpha((unsigned char)name[0]) || name[0] == '_')) {
		return false;
	}
	for (const unsigned char *p = (const unsigned char *)name + 1; *p; ++p) {
		if (!(isalnum(*p) || *p == '_')) return false;
	}
	return true;
}

static const char *
frontend_target_for_triple(const char *triple)
{
	if (!triple) return NULL;
	if (strncmp(triple, "i386-", 5) == 0
			|| strncmp(triple, "i486-", 5) == 0
			|| strncmp(triple, "i586-", 5) == 0
			|| strncmp(triple, "i686-", 5) == 0)
		return "i386";
	if (strncmp(triple, "x86_64-", 7) == 0
			|| strncmp(triple, "amd64-", 6) == 0)
		return "x86_64";
	if (strncmp(triple, "aarch64-", 8) == 0
			|| strncmp(triple, "arm64-", 6) == 0)
		return "aarch64";
	if (strncmp(triple, "armv6", 5) == 0 || strncmp(triple, "armv7", 5) == 0
			|| strncmp(triple, "thumbv6", 7) == 0
			|| strncmp(triple, "thumbv7", 7) == 0)
		return "armv7";
	if (strncmp(triple, "riscv32", 7) == 0) return "riscv32";
	if (strncmp(triple, "riscv64", 7) == 0) return "riscv64";
	if (strncmp(triple, "wasm32", 6) == 0) return "wasm32";
	return NULL;
}

static bool
parse_editor_position(const char *text, int *out)
{
	if (!text || !*text || !out) return false;
	errno = 0;
	char *end = NULL;
	long value = strtol(text, &end, 10);
	if (errno || !end || *end || value < 0 || value > INT_MAX) return false;
	*out = (int)value;
	return true;
}

static FILE *
open_temporary_output(const char *destination, char **temporary_path)
{
	size_t path_length = strlen(destination);
	if (path_length > SIZE_MAX - 64) {
		errno = ENAMETOOLONG;
		return NULL;
	}
	size_t capacity = path_length + 64;
	char *path = xcalloc(capacity, 1);
	for (unsigned int attempt = 0; attempt < 100; ++attempt) {
		int length = snprintf(path, capacity, "%s.tmp.%ld.%u",
			destination, (long)getpid(), attempt);
		if (length < 0 || (size_t)length >= capacity) {
			free(path);
			errno = ENAMETOOLONG;
			return NULL;
		}
		FILE *file = fopen(path, "wbx");
		if (file) {
			*temporary_path = path;
			return file;
		}
		if (errno != EEXIST) {
			int error = errno;
			free(path);
			errno = error;
			return NULL;
		}
	}
	free(path);
	errno = EEXIST;
	return NULL;
}

static FILE *
open_stable_output(const char *destination, const char *suffix,
	char **temporary_path)
{
	if (!destination || !suffix || !temporary_path) {
		errno = EINVAL;
		return NULL;
	}
	size_t path_length = strlen(destination);
	size_t suffix_length = strlen(suffix);
	if (path_length > SIZE_MAX - suffix_length - 1) {
		errno = ENAMETOOLONG;
		return NULL;
	}
	char *path = xcalloc(path_length + suffix_length + 1, 1);
	if (!path) {
		errno = ENOMEM;
		return NULL;
	}
	memcpy(path, destination, path_length);
	memcpy(path + path_length, suffix, suffix_length + 1);
	FILE *file = fopen(path, "wbx");
	if (!file) {
		int saved_error = errno;
		free(path);
		errno = saved_error;
		return NULL;
	}
	*temporary_path = path;
	return file;
}

static bool
create_stable_stage(const char *destination, const char *suffix,
	char **stage_directory, char **artifact_path)
{
	if (!destination || !suffix || !stage_directory || !artifact_path) {
		errno = EINVAL;
		return false;
	}
	*stage_directory = append_path_suffix(destination, suffix);
	if (!*stage_directory) {
		errno = ENOMEM;
		return false;
	}
#if defined(_WIN32)
	if (!CreateDirectoryA(*stage_directory, NULL)) {
		DWORD error = GetLastError();
		errno = error == ERROR_ALREADY_EXISTS ? EEXIST
			: error == ERROR_ACCESS_DENIED ? EACCES : EIO;
		free(*stage_directory);
		*stage_directory = NULL;
		return false;
	}
#else
	if (mkdir(*stage_directory, 0700) != 0) {
		int saved_error = errno;
		free(*stage_directory);
		*stage_directory = NULL;
		errno = saved_error;
		return false;
	}
#endif
	size_t directory_length = strlen(*stage_directory);
	static const char child[] = "/artifact";
	if (directory_length > SIZE_MAX - sizeof(child)) {
		errno = ENAMETOOLONG;
		cleanup_stable_stage(*stage_directory, NULL);
		free(*stage_directory);
		*stage_directory = NULL;
		return false;
	}
	*artifact_path = xcalloc(directory_length + sizeof(child), 1);
	if (!*artifact_path) {
		errno = ENOMEM;
		cleanup_stable_stage(*stage_directory, NULL);
		free(*stage_directory);
		*stage_directory = NULL;
		return false;
	}
	memcpy(*artifact_path, *stage_directory, directory_length);
	memcpy(*artifact_path + directory_length, child, sizeof(child));
	return true;
}

static void
cleanup_stable_stage(const char *stage_directory, const char *artifact_path)
{
	if (artifact_path) (void)remove(artifact_path);
	if (!stage_directory) return;
#if defined(_WIN32)
	(void)RemoveDirectoryA(stage_directory);
#else
	(void)rmdir(stage_directory);
#endif
}

static int
replace_output_file(const char *temporary_path, const char *destination)
{
#if defined(_WIN32)
	if (MoveFileExA(temporary_path, destination,
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		return 0;
	}
	DWORD error = GetLastError();
	errno = error == ERROR_ACCESS_DENIED ? EACCES
		: error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND
		? ENOENT : EIO;
	return -1;
#else
	return rename(temporary_path, destination);
#endif
}

struct source_map_location {
	int line;
	int column;
};

static int
compare_source_map_locations(const void *left, const void *right)
{
	const struct source_map_location *a = left;
	const struct source_map_location *b = right;
	if (a->line != b->line) return a->line < b->line ? -1 : 1;
	if (a->column != b->column) return a->column < b->column ? -1 : 1;
	return 0;
}

static bool
emit_source_map(FILE *stream, const struct hir_unit *hir,
	const char *const *source_paths, size_t source_count)
{
	if (!stream || !hir || (source_count && !source_paths)) {
		errno = EINVAL;
		return false;
	}
	fputs("{\"schema\":\"vitte.source-map\",\"schemaVersion\":1,\"sources\":[",
		stream);
	for (size_t source_id = 1; source_id <= source_count; ++source_id) {
		if (source_id > 1) fputc(',', stream);
		fprintf(stream, "{\"id\":%zu,\"path\":", source_id);
		const char *source_path = source_paths[source_id];
		char *canonical_path = source_path && source_path[0] != '<'
			? vfs_path_canonicalize(source_path) : NULL;
		json_string(stream, canonical_path ? canonical_path : source_path);
		free(canonical_path);
		fputc('}', stream);
	}
	fputs("],\"procedures\":[", stream);
	struct source_map_location *locations = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*locations)) : NULL;
	size_t *stack = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*stack)) : NULL;
	size_t *visited = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*visited)) : NULL;
	bool first_procedure = true;
	size_t generation = 0;
	for (size_t index = 0; index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		const struct declaration *checked = declaration->checked;
		if (!checked || checked->decl_type != DECL_FUNC) continue;
		if (declaration->location.file < 1
				|| (size_t)declaration->location.file > source_count) {
			errno = EINVAL;
			goto fail;
		}
		if (generation == SIZE_MAX) {
			if (hir->expression_count)
				memset(visited, 0, hir->expression_count * sizeof(*visited));
			generation = 0;
		}
		++generation;
		size_t stack_count = 0, location_count = 0;
		if (declaration->body_expression_id != HIR_ID_NONE) {
			if (declaration->body_expression_id >= hir->expression_count) {
				errno = EINVAL;
				goto fail;
			}
			stack[stack_count++] = declaration->body_expression_id;
			visited[declaration->body_expression_id] = generation;
		}
		while (stack_count) {
			hir_id expression_id = (hir_id)stack[--stack_count];
			const struct hir_expression *expression =
				&hir->expressions[expression_id];
			if (expression->module_id == declaration->module_id
					&& expression->location.file == declaration->location.file
					&& expression->location.lineno > 0
					&& expression->location.colno > 0) {
				locations[location_count++] = (struct source_map_location){
					expression->location.lineno,
					expression->location.colno,
				};
			}
			if (expression->first_child > hir->expression_edge_count
					|| expression->child_count > hir->expression_edge_count
						- expression->first_child) {
				errno = EINVAL;
				goto fail;
			}
			for (size_t child_index = 0; child_index < expression->child_count;
					++child_index) {
				hir_id child = hir->expression_edges[
					expression->first_child + child_index].child;
				if (child >= hir->expression_count) {
					errno = EINVAL;
					goto fail;
				}
				if (visited[child] != generation) {
					visited[child] = generation;
					stack[stack_count++] = child;
				}
			}
		}
		if (location_count > 1)
			qsort(locations, location_count, sizeof(*locations),
				compare_source_map_locations);
		if (!first_procedure) fputc(',', stream);
		first_procedure = false;
		fputs("{\"name\":", stream);
		json_string(stream, checked->ident ? checked->ident->name : "");
		fprintf(stream, ",\"sourceId\":%d,\"locations\":[",
			declaration->location.file);
		bool first_location = true;
		for (size_t location = 0; location < location_count; ++location) {
			if (location && locations[location].line == locations[location - 1].line
					&& locations[location].column == locations[location - 1].column)
				continue;
			fprintf(stream, "%s{\"line\":%d,\"column\":%d}",
				first_location ? "" : ",",
				locations[location].line, locations[location].column);
			first_location = false;
		}
		fputs("]}", stream);
	}
	fputs("]}\n", stream);
	free(locations); free(stack); free(visited);
	return ferror(stream) == 0;

fail:
	free(locations); free(stack); free(visited);
	return false;
}

static bool
write_source_map(const char *destination, const struct hir_unit *hir,
	const char *const *source_paths, size_t source_count)
{
	char *temporary_path = NULL;
	FILE *stream = open_temporary_output(destination, &temporary_path);
	if (!stream) return false;
	bool okay = emit_source_map(stream, hir, source_paths, source_count);
	int write_error = okay ? 0 : (errno ? errno : EIO);
	if (fclose(stream) != 0 && okay) {
		write_error = errno ? errno : EIO;
		okay = false;
	}
	if (okay && replace_output_file(temporary_path, destination) != 0) {
		write_error = errno ? errno : EIO;
		okay = false;
	}
	if (!okay) {
		(void)remove(temporary_path);
		errno = write_error ? write_error : EIO;
	}
	free(temporary_path);
	return okay;
}


static void mark_exported_type(struct ast_unit *unit, struct ast_type *type);

static void
mark_exported_type_fields(struct ast_unit *unit,
	struct ast_struct_union_field *field)
{
	for (; field; field = field->next) {
		mark_exported_type(unit, field->type);
	}
}

static void
mark_exported_type(struct ast_unit *unit, struct ast_type *type)
{
	if (!type) return;
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM:
		for (struct ast_subunit *subunit = &unit->subunits;
				subunit; subunit = subunit->next) {
			for (struct ast_decls *item = subunit->decls;
					item; item = item->next) {
				struct ast_decl *decl = &item->decl;
				if (decl->decl_type != ADECL_TYPE
						|| !ident_equal(decl->type.ident, type->alias)) {
					continue;
				}
				if (!decl->exported) {
					decl->exported = true;
					mark_exported_type(unit, decl->type.type);
				}
				return;
			}
		}
		break;
	case STORAGE_POINTER:
		mark_exported_type(unit, type->pointer.referent);
		break;
	case STORAGE_ARRAY:
		mark_exported_type(unit, type->array.members);
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		mark_exported_type_fields(unit, &type->struct_union.fields);
		break;
	case STORAGE_TAGGED:
		for (struct ast_tagged_union_type *member = &type->tagged;
				member; member = member->next) {
			mark_exported_type(unit, member->type);
		}
		break;
	case STORAGE_TUPLE:
		for (struct ast_tuple_type *member = &type->tuple;
				member; member = member->next) {
			mark_exported_type(unit, member->type);
		}
		break;
	case STORAGE_FUNCTION:
		for (struct ast_function_parameters *param = type->func.params;
				param; param = param->next) {
			mark_exported_type(unit, param->type);
		}
		mark_exported_type(unit, type->func.result);
		break;
	default:
		break;
	}
}

static void
mark_exported_signature_types(struct ast_unit *unit,
	struct ast_function_type *signature)
{
	for (struct ast_function_parameters *param = signature->params;
			param; param = param->next) {
		mark_exported_type(unit, param->type);
	}
	mark_exported_type(unit, signature->result);
}

/* Apply CLI-selected C exports without changing Vitte's source grammar. */
static int
mark_export(struct ast_unit *unit, const char *name)
{
	for (struct ast_subunit *subunit = &unit->subunits;
			subunit; subunit = subunit->next) {
		for (struct ast_decls *item = subunit->decls;
				item; item = item->next) {
			struct ast_decl *decl = &item->decl;
			if (decl->decl_type != ADECL_FUNC
					|| strcmp(decl->function.ident->name, name) != 0) {
				continue;
			}
			if (!decl->function.body) return -1;
			decl->exported = true;
			decl->function.symbol = name;
			mark_exported_signature_types(unit, &decl->function.prototype);
			return 1;
		}
	}
	return 0;
}

static struct ast_decls *
parse_define(const char *argv_0, const char *in, struct intern_table *itbl,
	struct ast_decls *prior)
{
	if (*in == '\0') {
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}
	struct ast_decls *decls = xcalloc(1, sizeof(struct ast_decls));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	decls->decl.decl_type = ADECL_CONST;
	struct ast_global_decl *def = &decls->decl.constant;

	struct token tok;
	struct lexer lexer;
	#ifdef _WIN32
    FILE *f = vitte_fmemopen_read(in, strlen(in));
#else
    FILE *f = fmemopen((char *)in, strlen(in), "r");
#endif
	if (f == NULL) {
		perror("fmemopen");
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		exit(EXIT_ABNORMAL);
	}
	const char *d = "-D";
	const char **saved_sources = sources;
	const char **saved_full_sources = full_sources;
	sources = &d;
	full_sources = &d;
	lex_init(&lexer, f, 0, itbl);

	decls->decl.loc = lexer.loc;

	def->ident = parse_identifier(&lexer, NULL, NULL);
	def->type = NULL;
	if (lex(&lexer, &tok) == T_COLON) {
		def->type = parse_type(&lexer);
		lex(&lexer, &tok);
	}

	if (tok.token != T_EQUAL) {
		lex_finish(&lexer);
		sources = saved_sources;
		full_sources = saved_full_sources;
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}
	def->init = parse_expression(&lexer);
	enum lexical_token end = lex(&lexer, &tok);
	if (end == T_NEWLINE) {
		end = lex(&lexer, &tok);
	}
	if (end != T_EOF) {
		lex_finish(&lexer);
		sources = saved_sources;
		full_sources = saved_full_sources;
		ast_destroy_decls(decls);
		ast_destroy_decls(prior);
		intern_finish(itbl);
		usage(argv_0);
		exit(EXIT_USER);
	}

	lex_finish(&lexer);
	sources = saved_sources;
	full_sources = saved_full_sources;

	return decls;
}

enum vitte_build_profile {
	VITTE_BUILD_PROFILE_NONE,
	VITTE_BUILD_PROFILE_DEBUG,
	VITTE_BUILD_PROFILE_RELEASE,
	VITTE_BUILD_PROFILE_RELEASE_SIZE,
	VITTE_BUILD_PROFILE_RELEASE_MIN_SIZE,
	VITTE_BUILD_PROFILE_RELEASE_LTO,
	VITTE_BUILD_PROFILE_RELEASE_PGO,
	VITTE_BUILD_PROFILE_SANITIZE,
	VITTE_BUILD_PROFILE_COVERAGE,
};

static int
vittec_main(int argc, char *argv[])
{
	enum vitte_build_profile build_profile = VITTE_BUILD_PROFILE_NONE;
	if (argc > 1 && strcmp(argv[1], "version") == 0)
		return run_version_command(argc, argv);
	if (argc > 1 && strcmp(argv[1], "capabilities") == 0)
		return run_capabilities_command(argc, argv);
	if (argc > 1 && strcmp(argv[1], "check") == 0)
		argv[1] = "--check";
	else if (argc > 1 && (strcmp(argv[1], "inspect") == 0
			|| strcmp(argv[1], "dump-symbols") == 0))
		argv[1] = "--editor-json";
	else if (argc > 1 && strcmp(argv[1], "dump-llvm-ir") == 0)
		argv[1] = "--emit-llvm-ir";
	else if (argc > 1 && strcmp(argv[1], "targets") == 0)
		argv[1] = "--list-targets";
	else if (argc > 1 && strcmp(argv[1], "target-info") == 0)
		argv[1] = "--target-info";
	const char *profile_environment = getenv("VITTE_HARDWARE_PROFILE");
	if (profile_environment
			&& !vitte_hardware_profile_select(profile_environment)) {
		fprintf(stderr, "vittec: invalid VITTE_HARDWARE_PROFILE '%s' (choose %s)\n",
			profile_environment, vitte_hardware_profile_names());
		return EXIT_USER;
	}
	if (argc > 1 && strcmp(argv[1], "profile") == 0) {
		if (argc == 3 && !vitte_hardware_profile_select(argv[2])) {
			fprintf(stderr, "vittec profile: unknown profile '%s' (choose %s)\n",
				argv[2], vitte_hardware_profile_names());
			return EXIT_USER;
		}
		if (argc > 3) {
			fputs("Usage: vittec profile [NAME]\n", stderr);
			return EXIT_USER;
		}
		vitte_hardware_profile_print(stdout,
			vitte_hardware_profile_current());
		return EXIT_SUCCESS;
	}
	if (argc > 1 && strcmp(argv[1], "cache") == 0)
		return run_cache_command(argc, argv);
	if (argc > 1 && strcmp(argv[1], "serve") == 0)
		return run_language_server(argc, argv);
	bool build_subcommand = argc > 1 && strcmp(argv[1], "build") == 0;
	bool jit_subcommand = argc > 1 && strcmp(argv[1], "jit") == 0;
	if (argc > 1 && strcmp(argv[1], "repl") == 0) {
		fprintf(stderr,
			"vittec repl: unavailable; the current parser and semantic checker do not expose persistent interactive sessions\n");
		return EXIT_USER;
	}
	if (build_subcommand || jit_subcommand) {
		memmove(&argv[1], &argv[2], (size_t)(argc - 1) * sizeof(argv[0]));
		--argc;
	}
	bool llvm_jit_requested = jit_subcommand;
	bool incremental_requested = false;
	bool hardware_profile_option_seen = false;
	const char *output = NULL;
#ifdef VITTE_HAS_LLVM
	char default_output[4096];
#endif
	const char *target = DEFAULT_TARGET;
	bool target_was_set = false;
	bool stats_output_seen = false;
	const char *modpath = NULL;
	bool check_only = false, emit_ir = false, editor_json = false;
	bool editor_query = false;
	bool emit_llvm_ir = false, emit_llvm_object = false;
	bool emit_llvm_entry_wrapper = false;
	bool emit_llvm_bitcode = false, emit_llvm_assembly = false;
	bool emit_llvm_executable = false, emit_llvm_staticlib = false;
	bool emit_llvm_sharedlib = false;
	const char *llvm_target_triple = NULL;
	const char *llvm_cpu = NULL;
	const char *llvm_features = NULL;
	const char *llvm_abi = NULL;
	const char *llvm_linker = NULL, *llvm_sysroot = NULL;
	const char *llvm_sdk = NULL, *llvm_runtime = NULL;
#ifdef VITTE_HAS_LLVM
	const char **llvm_link_args = NULL;
	size_t llvm_link_arg_count = 0;
	const char **llvm_rpaths = NULL;
	size_t llvm_rpath_count = 0;
	enum llvm_driver_pie_mode llvm_pie = LLVM_DRIVER_PIE_DEFAULT;
	vitte_build_security llvm_security = {0};
	bool stack_protector_option_seen = false;
	bool relro_option_seen = false;
	bool fortify_option_seen = false;
	bool nx_stack_option_seen = false;
	bool sanitizer_option_seen = false;
#endif
	const char *llvm_target_info = NULL;
	const char *llvm_relocation_name = "default";
	const char *llvm_code_model_name = "default";
	bool llvm_list_targets = false;
	bool llvm_relocation_set = false;
	bool llvm_code_model_set = false;
	bool llvm_cpu_set = false;
#ifdef VITTE_HAS_LLVM
	enum llvm_backend_optimization llvm_optimization = LLVM_BACKEND_O0;
	enum llvm_driver_lto_mode llvm_lto = LLVM_DRIVER_LTO_OFF;
	enum llvm_driver_pgo_mode llvm_pgo = LLVM_DRIVER_PGO_NONE;
	const char *llvm_profile_path = NULL;
	const char *llvm_thinlto_cache_dir = NULL;
	bool llvm_lto_set = false;
	bool llvm_optimization_set = false;
	enum llvm_backend_relocation_model llvm_relocation = LLVM_BACKEND_RELOC_DEFAULT;
	enum llvm_backend_code_model llvm_code_model = LLVM_BACKEND_CODE_DEFAULT;
	enum llvm_backend_debug_info llvm_debug_info = LLVM_BACKEND_DEBUG_NONE;
	bool llvm_debug_info_set = false;
	char *incremental_config = NULL;
	size_t incremental_config_length = 0;
	size_t incremental_config_capacity = 0;
	char *incremental_module_config = NULL;
	size_t incremental_module_config_length = 0;
	size_t incremental_module_config_capacity = 0;
#endif
	int editor_line = -1, editor_character = -1;
	const char *editor_source_path = NULL;
	const char *editor_vfs_snapshot = NULL;
	const char *source_map_output = NULL;
	struct unit unit = {0};
	struct lexer lexer;
	struct ast_decls *defines = NULL, **next_def = &defines;
	struct intern_table itbl;

	intern_init(&itbl);
	const char *env_format = getenv("VITTEC_DIAGNOSTIC_FORMAT");
	if (env_format && !diagnostic_set_format(env_format)) {
		fprintf(stderr, "vittec: invalid diagnostic environment setting\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	const char *env_max_errors = getenv("VITTEC_MAX_ERRORS");
	if (env_max_errors) {
		char *end = NULL;
		errno = 0;
		unsigned long long parsed = strtoull(env_max_errors, &end, 10);
		if (errno || !*env_max_errors || !end || *end || parsed == 0
				|| parsed > SIZE_MAX
				|| !diagnostic_set_max_errors((size_t)parsed)) {
			fprintf(stderr, "vittec: invalid VITTEC_MAX_ERRORS setting\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
	for (int i = 1; i < argc;) {
		const char *value = NULL;
		if (take_option_value(&argc, argv, &i, "--stats-json", &value)) {
			if (stats_output_seen || !*value || strcmp(value, "-") == 0
					|| !vitte_profile_set_output_path(value)) {
				fprintf(stderr,
					"vittec: --stats-json needs one file path and may be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			stats_output_seen = true;
			continue;
		} else if (take_diagnostic_option(&argc, argv, &i,
				"--diagnostic-format", &value)) {
			if (!diagnostic_set_format(value)) {
				fprintf(stderr, "vittec: invalid --diagnostic-format: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_diagnostic_option(&argc, argv, &i, "--color", &value)) {
			if (!diagnostic_set_color(value)) {
				fprintf(stderr, "vittec: invalid --color: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_diagnostic_option(&argc, argv, &i, "--max-errors", &value)) {
			char *end = NULL;
			errno = 0;
			unsigned long long parsed = strtoull(value, &end, 10);
			if (errno || !*value || !end || *end || parsed == 0
					|| parsed > SIZE_MAX
					|| !diagnostic_set_max_errors((size_t)parsed)) {
				fprintf(stderr, "vittec: invalid --max-errors: %s\n", value);
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_option_value(&argc, argv, &i, "--linker", &value)) {
			if (!*value || value[0] == '-') {
				fprintf(stderr, "vittec: --linker needs auto, a linker name, or a compiler driver path\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (llvm_linker) {
				fprintf(stderr, "vittec: --linker may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_linker = value;
			continue;
		} else if (take_option_value(&argc, argv, &i, "--sysroot", &value)) {
			if (!*value || value[0] == '-') {
				fprintf(stderr, "vittec: --sysroot needs a directory\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (llvm_sysroot || llvm_sdk) {
				fprintf(stderr, "vittec: choose one of --sysroot and --sdk\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_sysroot = value;
			continue;
		} else if (take_option_value(&argc, argv, &i, "--sdk", &value)) {
			if (!*value || value[0] == '-') {
				fprintf(stderr, "vittec: --sdk needs a directory\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (llvm_sdk || llvm_sysroot) {
				fprintf(stderr, "vittec: choose one of --sysroot and --sdk\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_sdk = value;
			continue;
		} else if (take_option_value(&argc, argv, &i, "--runtime", &value)) {
			if (!*value || value[0] == '-') {
				fprintf(stderr, "vittec: --runtime needs a directory\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (llvm_runtime) {
				fprintf(stderr, "vittec: --runtime may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_runtime = value;
			continue;
#ifdef VITTE_HAS_LLVM
		} else if (take_option_value(&argc, argv, &i, "--link-file", &value)) {
			if (!*value || !append_cli_argument(&llvm_link_args,
					&llvm_link_arg_count, value)) {
				fprintf(stderr, "vittec: cannot record --link-file input\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_option_value(&argc, argv, &i, "--rpath", &value)) {
			if (!*value || !append_cli_argument(&llvm_rpaths,
					&llvm_rpath_count, value)) {
				fprintf(stderr, "vittec: --rpath needs a non-empty path\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (strcmp(argv[i], "--pie") == 0) {
			if (llvm_pie != LLVM_DRIVER_PIE_DEFAULT) {
				fprintf(stderr, "vittec: choose only one of --pie and --no-pie\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_pie = LLVM_DRIVER_PIE_ENABLED;
		} else if (strcmp(argv[i], "--no-pie") == 0) {
			if (llvm_pie != LLVM_DRIVER_PIE_DEFAULT) {
				fprintf(stderr, "vittec: choose only one of --pie and --no-pie\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_pie = LLVM_DRIVER_PIE_DISABLED;
		} else if (take_option_value(&argc, argv, &i,
				"--stack-protector", &value)) {
			if (stack_protector_option_seen) {
				fprintf(stderr, "vittec: --stack-protector may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (strcmp(value, "strong") == 0)
				llvm_security.stack_protector = VITTE_STACK_PROTECTOR_STRONG;
			else if (strcmp(value, "all") == 0)
				llvm_security.stack_protector = VITTE_STACK_PROTECTOR_ALL;
			else {
				fprintf(stderr,
					"vittec: --stack-protector accepts strong or all\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			stack_protector_option_seen = true;
			continue;
		} else if (take_option_value(&argc, argv, &i, "--relro", &value)) {
			if (relro_option_seen) {
				fprintf(stderr, "vittec: --relro may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (strcmp(value, "partial") == 0)
				llvm_security.relro = VITTE_RELRO_PARTIAL;
			else if (strcmp(value, "full") == 0)
				llvm_security.relro = VITTE_RELRO_FULL;
			else {
				fprintf(stderr, "vittec: --relro accepts partial or full\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			relro_option_seen = true;
			continue;
		} else if (strcmp(argv[i], "--nx-stack") == 0) {
			if (nx_stack_option_seen) {
				fprintf(stderr, "vittec: --nx-stack may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_security.non_executable_stack = true;
			nx_stack_option_seen = true;
		} else if (take_option_value(&argc, argv, &i, "--fortify", &value)) {
			if (fortify_option_seen || strcmp(value, "2") != 0) {
				fprintf(stderr,
					"vittec: --fortify currently accepts only level 2, once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_security.fortify_level = 2;
			fortify_option_seen = true;
			continue;
		} else if (take_option_value(&argc, argv, &i, "--sanitize", &value)) {
			if (sanitizer_option_seen) {
				fprintf(stderr, "vittec: --sanitize may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (strcmp(value, "leak") == 0)
				llvm_security.sanitizer = VITTE_SANITIZER_LEAK;
			else if (strcmp(value, "thread") == 0)
				llvm_security.sanitizer = VITTE_SANITIZER_THREAD;
			else if (strcmp(value, "memory") == 0)
				llvm_security.sanitizer = VITTE_SANITIZER_MEMORY;
			else if (strcmp(value, "address") == 0
					|| strcmp(value, "undefined") == 0) {
				fprintf(stderr,
					"vittec: generated-code %s instrumentation is unavailable in this LLVM C backend; use VITTE_COMPILER_SANITIZER=%s to instrument vittec itself\n",
					value, value);
				intern_finish(&itbl);
				return EXIT_USER;
			} else {
				fprintf(stderr,
					"vittec: --sanitize accepts leak, thread, or memory; address and undefined are not supported for generated Vitte code\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			sanitizer_option_seen = true;
			continue;
		} else if (take_option_value(&argc, argv, &i, "-L", &value)) {
			if (!*value || !append_cli_argument(&llvm_link_args,
					&llvm_link_arg_count, "-L")
					|| !append_cli_argument(&llvm_link_args,
						&llvm_link_arg_count, value)) {
				fprintf(stderr, "vittec: -L needs a directory\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_option_value(&argc, argv, &i, "-l", &value)) {
			if (!*value || !append_cli_argument(&llvm_link_args,
					&llvm_link_arg_count, "-l")
					|| !append_cli_argument(&llvm_link_args,
						&llvm_link_arg_count, value)) {
				fprintf(stderr, "vittec: -l needs a library name\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (strncmp(argv[i], "-L", 2) == 0 && argv[i][2]) {
			if (!append_cli_argument(&llvm_link_args, &llvm_link_arg_count,
					argv[i])) {
				fprintf(stderr, "vittec: cannot record library search path\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
		} else if (strncmp(argv[i], "-l", 2) == 0 && argv[i][2]) {
			if (!append_cli_argument(&llvm_link_args, &llvm_link_arg_count,
					argv[i])) {
				fprintf(stderr, "vittec: cannot record library name\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
#endif
		} else if (strcmp(argv[i], "--editor-query") == 0) {
			if (editor_query || i + 2 >= argc
					|| !parse_editor_position(argv[i + 1], &editor_line)
					|| !parse_editor_position(argv[i + 2], &editor_character)) {
				fprintf(stderr, "vittec: --editor-query requires non-negative LINE and CHARACTER values\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			editor_query = true;
			check_only = true;
			memmove(&argv[i], &argv[i + 3],
				(size_t)(argc - i - 3) * sizeof(argv[0]));
			argc -= 3;
			continue;
		} else if (strcmp(argv[i], "--editor-source-path") == 0) {
			if (editor_source_path || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --editor-source-path requires one non-empty path\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			editor_source_path = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strcmp(argv[i], "--editor-vfs-snapshot") == 0) {
			if (editor_vfs_snapshot || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --editor-vfs-snapshot requires one non-empty path\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			editor_vfs_snapshot = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strcmp(argv[i], "--source-map-output") == 0) {
			if (source_map_output || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --source-map-output requires one non-empty path and may be specified once\n");
				usage(argv[0]);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			source_map_output = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strcmp(argv[i], "--freestanding") == 0
				|| strcmp(argv[i], "--no-stdlib") == 0
				|| strcmp(argv[i], "--no-runtime") == 0
				|| strcmp(argv[i], "--linker-script") == 0
				|| strncmp(argv[i], "--linker-script=", 16) == 0
				|| strcmp(argv[i], "--entry") == 0
				|| strncmp(argv[i], "--entry=", 8) == 0) {
			fprintf(stderr,
				"vittec: %s is not supported: freestanding startup, entry-point, linker-script, and section control are not implemented; --emit=obj emits an unlinked object but does not certify kernel or firmware compatibility\n",
				argv[i]);
			intern_finish(&itbl);
			return EXIT_USER;
		} else if (strcmp(argv[i], "--check") == 0) {
			check_only = true;
		} else if (strcmp(argv[i], "--editor-json") == 0) {
			check_only = true;
			editor_json = true;
		} else if (strcmp(argv[i], "--emit-ir") == 0) {
			emit_ir = true;
		} else if (strcmp(argv[i], "--emit-llvm-ir") == 0) {
			emit_llvm_ir = true;
		} else if (strcmp(argv[i], "--emit-llvm-obj") == 0) {
			emit_llvm_object = true;
		} else if (strcmp(argv[i], "--entry-wrapper") == 0) {
			emit_llvm_entry_wrapper = true;
#ifdef VITTE_HAS_LLVM
		} else if (strcmp(argv[i], "-g0") == 0) {
			if (llvm_debug_info_set) {
				fprintf(stderr, "vittec: choose one debug-information level (-g0, -g1, or -g)\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_debug_info = LLVM_BACKEND_DEBUG_NONE;
			llvm_debug_info_set = true;
		} else if (strcmp(argv[i], "-g1") == 0) {
			if (llvm_debug_info_set) {
				fprintf(stderr, "vittec: choose one debug-information level (-g0, -g1, or -g)\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_debug_info = LLVM_BACKEND_DEBUG_LINES;
			llvm_debug_info_set = true;
		} else if (strcmp(argv[i], "-g") == 0) {
			if (llvm_debug_info_set) {
				fprintf(stderr, "vittec: choose one debug-information level (-g0, -g1, or -g)\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_debug_info = LLVM_BACKEND_DEBUG_FULL;
			llvm_debug_info_set = true;
#endif
		} else if (strcmp(argv[i], "-o") == 0) {
			if (output || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: -o needs one non-empty output path and may be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			output = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 2) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strncmp(argv[i], "--emit=", 7) == 0) {
			const char *format = argv[i] + 7;
			if (strcmp(format, "llvm-ir") == 0) emit_llvm_ir = true;
			else if (strcmp(format, "llvm-bc") == 0) emit_llvm_bitcode = true;
			else if (strcmp(format, "asm") == 0) emit_llvm_assembly = true;
			else if (strcmp(format, "obj") == 0) emit_llvm_object = true;
			else if (strcmp(format, "exe") == 0) emit_llvm_executable = true;
			else if (strcmp(format, "staticlib") == 0) emit_llvm_staticlib = true;
			else if (strcmp(format, "sharedlib") == 0) emit_llvm_sharedlib = true;
			else {
				fprintf(stderr, "vittec: unsupported --emit format: %s\n", format);
				intern_finish(&itbl);
				return EXIT_USER;
			}
		} else if (strcmp(argv[i], "--incremental") == 0) {
			if (incremental_requested) {
				fprintf(stderr, "vittec: --incremental may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			incremental_requested = true;
		} else if (take_option_value(&argc, argv, &i,
				"--hardware-profile", &value)) {
			if (hardware_profile_option_seen || !*value
					|| !vitte_hardware_profile_select(value)) {
				fprintf(stderr,
					"vittec: --hardware-profile needs one known profile: %s\n",
					vitte_hardware_profile_names());
				intern_finish(&itbl);
				return EXIT_USER;
			}
			hardware_profile_option_seen = true;
			continue;
		} else if (take_option_value(&argc, argv, &i,
				"--build-profile", &value)) {
			if (build_profile != VITTE_BUILD_PROFILE_NONE || !*value) {
				fprintf(stderr,
					"vittec: --build-profile needs one non-empty profile and may be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			if (strcmp(value, "debug") == 0)
				build_profile = VITTE_BUILD_PROFILE_DEBUG;
			else if (strcmp(value, "release") == 0)
				build_profile = VITTE_BUILD_PROFILE_RELEASE;
			else if (strcmp(value, "release-size") == 0)
				build_profile = VITTE_BUILD_PROFILE_RELEASE_SIZE;
			else if (strcmp(value, "release-min-size") == 0)
				build_profile = VITTE_BUILD_PROFILE_RELEASE_MIN_SIZE;
			else if (strcmp(value, "release-lto") == 0)
				build_profile = VITTE_BUILD_PROFILE_RELEASE_LTO;
			else if (strcmp(value, "release-pgo") == 0)
				build_profile = VITTE_BUILD_PROFILE_RELEASE_PGO;
			else if (strcmp(value, "sanitize") == 0)
				build_profile = VITTE_BUILD_PROFILE_SANITIZE;
			else if (strcmp(value, "coverage") == 0)
				build_profile = VITTE_BUILD_PROFILE_COVERAGE;
			else {
				fprintf(stderr,
					"vittec: unknown build profile '%s' (choose debug, release, release-size, release-min-size, release-lto, release-pgo, sanitize, or coverage)\n",
					value);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			continue;
		} else if (take_option_value(&argc, argv, &i,
				"--target", &value)) {
			if (llvm_target_triple || !*value) {
				fprintf(stderr, "vittec: --target needs one non-empty target triple\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_target_triple = value;
			continue;
		} else if (strncmp(argv[i], "--cpu=", 6) == 0) {
			if (llvm_cpu || !argv[i][6]) {
				fprintf(stderr, "vittec: --cpu needs one non-empty CPU name\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_cpu = argv[i] + 6;
			llvm_cpu_set = true;
		} else if (strncmp(argv[i], "--features=", 11) == 0) {
			if (llvm_features || !argv[i][11]) {
				fprintf(stderr, "vittec: --features needs one non-empty feature list\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_features = argv[i] + 11;
		} else if (strncmp(argv[i], "--abi=", 6) == 0) {
			if (llvm_abi || !argv[i][6]) {
				fprintf(stderr, "vittec: --abi needs one non-empty ABI name\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_abi = argv[i] + 6;
		} else if (strncmp(argv[i], "--relocation-model=", 19) == 0) {
			if (llvm_relocation_set || !argv[i][19]) {
				fprintf(stderr, "vittec: --relocation-model may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_relocation_name = argv[i] + 19;
			llvm_relocation_set = true;
		} else if (strncmp(argv[i], "--code-model=", 13) == 0) {
			if (llvm_code_model_set || !argv[i][13]) {
				fprintf(stderr, "vittec: --code-model may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_code_model_name = argv[i] + 13;
			llvm_code_model_set = true;
		} else if (strcmp(argv[i], "--list-targets") == 0) {
			llvm_list_targets = true;
		} else if (strcmp(argv[i], "--target-info") == 0) {
			if (llvm_target_info || i + 1 >= argc || !argv[i + 1][0]) {
				fprintf(stderr, "vittec: --target-info needs one non-empty target triple\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_target_info = argv[i + 1];
			memmove(&argv[i], &argv[i + 2],
				(size_t)(argc - i - 1) * sizeof(argv[0]));
			argc -= 2;
			continue;
		} else if (strncmp(argv[i], "--target-info=", 14) == 0) {
			if (llvm_target_info || !argv[i][14]) {
				fprintf(stderr, "vittec: --target-info needs one non-empty target triple\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_target_info = argv[i] + 14;
		}
#ifdef VITTE_HAS_LLVM
		else if (strncmp(argv[i], "--lto=", 6) == 0) {
			const char *lto = argv[i] + 6;
			if (llvm_lto_set) {
				fprintf(stderr, "vittec: --lto may only be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			} else if (strcmp(lto, "off") == 0) {
				llvm_lto = LLVM_DRIVER_LTO_OFF;
			} else if (strcmp(lto, "thin") == 0) {
				llvm_lto = LLVM_DRIVER_LTO_THIN;
			} else if (strcmp(lto, "full") == 0) {
				llvm_lto = LLVM_DRIVER_LTO_FULL;
			} else {
				fprintf(stderr, "vittec: invalid --lto mode: %s\n", lto);
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_lto_set = true;
		} else if (strcmp(argv[i], "--profile-generate") == 0) {
			if (llvm_pgo != LLVM_DRIVER_PGO_NONE) {
				fprintf(stderr, "vittec: choose only one PGO mode\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_pgo = LLVM_DRIVER_PGO_GENERATE;
		} else if (take_option_value(&argc, argv, &i,
				"--profile-use", &value)) {
			if (llvm_pgo != LLVM_DRIVER_PGO_NONE || !*value) {
				fprintf(stderr, "vittec: --profile-use needs one profile and cannot be combined with --profile-generate\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_pgo = LLVM_DRIVER_PGO_USE;
			llvm_profile_path = value;
			continue;
		} else if (take_option_value(&argc, argv, &i,
				"--thinlto-cache-dir", &value)) {
			if (llvm_thinlto_cache_dir || !*value) {
				fprintf(stderr, "vittec: --thinlto-cache-dir needs one non-empty directory and may be specified once\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_thinlto_cache_dir = value;
			continue;
#else
		else if (strncmp(argv[i], "--lto=", 6) == 0
				|| strcmp(argv[i], "--profile-generate") == 0
				|| strcmp(argv[i], "--profile-use") == 0
				|| strncmp(argv[i], "--profile-use=", 14) == 0
				|| strcmp(argv[i], "--thinlto-cache-dir") == 0
				|| strncmp(argv[i], "--thinlto-cache-dir=", 20) == 0) {
			fprintf(stderr, "vittec: LTO and PGO options require an LLVM-enabled build\n");
			intern_finish(&itbl);
			return EXIT_USER;
#endif
#ifdef VITTE_HAS_LLVM
		} else if (strcmp(argv[i], "-O0") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_O0;
			llvm_optimization_set = true;
		} else if (strcmp(argv[i], "-O1") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_O1;
			llvm_optimization_set = true;
		} else if (strcmp(argv[i], "-O2") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_O2;
			llvm_optimization_set = true;
		} else if (strcmp(argv[i], "-O3") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_O3;
			llvm_optimization_set = true;
		} else if (strcmp(argv[i], "-Os") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_OS;
			llvm_optimization_set = true;
		} else if (strcmp(argv[i], "-Oz") == 0) {
			if (llvm_optimization_set) {
				fprintf(stderr, "vittec: choose one LLVM optimization level per build\n");
				intern_finish(&itbl);
				return EXIT_USER;
			}
			llvm_optimization = LLVM_BACKEND_OZ;
			llvm_optimization_set = true;
#endif
		} else {
			++i;
			continue;
		}
		memmove(&argv[i], &argv[i + 1],
			(size_t)(argc - i) * sizeof(argv[0]));
		--argc;
	}
	if (build_profile != VITTE_BUILD_PROFILE_NONE
			&& (check_only || editor_json || editor_query || llvm_jit_requested)) {
		fprintf(stderr,
			"vittec: --build-profile applies to LLVM artifact builds, not check, editor inspection, or JIT modes\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (build_profile == VITTE_BUILD_PROFILE_COVERAGE) {
		fprintf(stderr,
			"vittec: build profile 'coverage' is unavailable: LLVM source and branch coverage mapping is not implemented; --profile-generate produces PGO data, not coverage reports\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
#ifndef VITTE_HAS_LLVM
	if (build_profile != VITTE_BUILD_PROFILE_NONE) {
		fprintf(stderr, "vittec: --build-profile requires an LLVM-enabled build\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
#else
	if (build_profile != VITTE_BUILD_PROFILE_NONE) {
		enum llvm_backend_optimization required_optimization = LLVM_BACKEND_O2;
		enum llvm_backend_debug_info required_debug = LLVM_BACKEND_DEBUG_NONE;
		enum llvm_driver_lto_mode default_lto = LLVM_DRIVER_LTO_OFF;
		bool lto_profile = false;
		bool pgo_profile = build_profile == VITTE_BUILD_PROFILE_RELEASE_PGO;
		switch (build_profile) {
		case VITTE_BUILD_PROFILE_DEBUG:
			required_optimization = LLVM_BACKEND_O0;
			required_debug = LLVM_BACKEND_DEBUG_FULL;
			break;
		case VITTE_BUILD_PROFILE_RELEASE:
			required_optimization = LLVM_BACKEND_O2;
			break;
		case VITTE_BUILD_PROFILE_RELEASE_SIZE:
			required_optimization = LLVM_BACKEND_OS;
			break;
		case VITTE_BUILD_PROFILE_RELEASE_MIN_SIZE:
			required_optimization = LLVM_BACKEND_OZ;
			break;
		case VITTE_BUILD_PROFILE_RELEASE_LTO:
			required_optimization = LLVM_BACKEND_O2;
			default_lto = LLVM_DRIVER_LTO_THIN;
			lto_profile = true;
			break;
		case VITTE_BUILD_PROFILE_RELEASE_PGO:
			required_optimization = LLVM_BACKEND_O2;
			default_lto = LLVM_DRIVER_LTO_FULL;
			lto_profile = true;
			break;
		case VITTE_BUILD_PROFILE_SANITIZE:
			required_optimization = LLVM_BACKEND_O1;
			required_debug = LLVM_BACKEND_DEBUG_LINES;
			break;
		case VITTE_BUILD_PROFILE_NONE:
		case VITTE_BUILD_PROFILE_COVERAGE:
			break;
		}
		if (llvm_optimization_set && llvm_optimization != required_optimization) {
			fprintf(stderr,
				"vittec: --build-profile conflicts with the explicit LLVM optimization level; omit the -O option or choose a matching profile\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (llvm_debug_info_set && llvm_debug_info != required_debug) {
			fprintf(stderr,
				"vittec: --build-profile conflicts with the explicit debug-information level; omit -g/-g0 or choose a matching profile\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (llvm_lto_set && ((!lto_profile && llvm_lto != LLVM_DRIVER_LTO_OFF)
				|| (lto_profile && llvm_lto == LLVM_DRIVER_LTO_OFF))) {
			fprintf(stderr,
				"vittec: selected build profile conflicts with --lto; release-lto and release-pgo require ThinLTO or Full LTO, other profiles require LTO off\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (pgo_profile && llvm_pgo == LLVM_DRIVER_PGO_NONE) {
			fprintf(stderr,
				"vittec: release-pgo requires --profile-generate for training or --profile-use=FILE for an optimized build\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (!pgo_profile && llvm_pgo != LLVM_DRIVER_PGO_NONE) {
			fprintf(stderr,
				"vittec: --profile-generate and --profile-use require --build-profile=release-pgo when a build profile is selected\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (pgo_profile && llvm_security.sanitizer != VITTE_SANITIZER_NONE) {
			fprintf(stderr,
				"vittec: release-pgo cannot combine PGO instrumentation with --sanitize; collect profiles from an unsanitized executable\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (build_profile == VITTE_BUILD_PROFILE_SANITIZE
				&& llvm_security.sanitizer == VITTE_SANITIZER_NONE) {
			fprintf(stderr,
				"vittec: build profile 'sanitize' requires one supported --sanitize=leak|thread|memory option\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		llvm_optimization = required_optimization;
		llvm_optimization_set = true;
		llvm_debug_info = required_debug;
		llvm_debug_info_set = true;
		if (!llvm_lto_set) llvm_lto = default_lto;
	}
	if (vitte_hardware_profile_is_explicit() && !llvm_optimization_set) {
		const vitte_hardware_profile *profile =
			vitte_hardware_profile_current();
		llvm_optimization = profile->optimization_level == 1
			? LLVM_BACKEND_O1 : profile->optimization_level == 2
			? LLVM_BACKEND_O2 : profile->optimization_level >= 3
			? LLVM_BACKEND_O3 : LLVM_BACKEND_O0;
	}
#endif
	if (llvm_list_targets || llvm_target_info) {
		if (llvm_list_targets && llvm_target_info) {
			fprintf(stderr, "vittec: choose --list-targets or --target-info, not both\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (argc != 1 || emit_ir || emit_llvm_ir || emit_llvm_object
				|| emit_llvm_bitcode || emit_llvm_assembly || llvm_target_triple
				|| llvm_cpu || llvm_features || llvm_abi
				|| llvm_relocation_set || llvm_code_model_set || llvm_linker
				|| llvm_sysroot || llvm_sdk || llvm_runtime
#ifdef VITTE_HAS_LLVM
				|| llvm_lto != LLVM_DRIVER_LTO_OFF
				|| llvm_pgo != LLVM_DRIVER_PGO_NONE
				|| llvm_thinlto_cache_dir
				|| llvm_link_arg_count || llvm_rpath_count
				|| build_profile != VITTE_BUILD_PROFILE_NONE
				|| llvm_pie != LLVM_DRIVER_PIE_DEFAULT
#endif
				) {
			fprintf(stderr, "vittec: LLVM target inspection cannot be combined with compilation options or source files\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
#ifdef VITTE_HAS_LLVM
		if (llvm_list_targets) {
			llvm_backend_list_targets(stdout);
			intern_finish(&itbl);
			return EXIT_SUCCESS;
		}
		char target_error[512] = {0};
		enum llvm_backend_result target_result = llvm_backend_target_info(
			llvm_target_info, stdout, target_error, sizeof(target_error));
		if (target_result != LLVM_BACKEND_SUCCESS && target_error[0])
			driver_diagnostic("LLVM target: %s", target_error);
		intern_finish(&itbl);
		return target_result == LLVM_BACKEND_SUCCESS ? EXIT_SUCCESS
			: target_result == LLVM_BACKEND_UNSUPPORTED ? EXIT_USER
			: EXIT_ABNORMAL;
#else
		fprintf(stderr, "vittec: target inspection requires an LLVM-enabled build\n");
		intern_finish(&itbl);
		return EXIT_USER;
#endif
	}
	if (build_subcommand && !emit_llvm_ir && !emit_llvm_object
			&& !emit_llvm_bitcode && !emit_llvm_assembly
			&& !emit_llvm_executable && !emit_llvm_staticlib
			&& !emit_llvm_sharedlib)
		emit_llvm_executable = true;
	if (llvm_jit_requested && (emit_llvm_ir || emit_llvm_object
			|| emit_llvm_bitcode || emit_llvm_assembly
			|| emit_llvm_executable || emit_llvm_staticlib
			|| emit_llvm_sharedlib || output || llvm_target_triple
			|| llvm_cpu || llvm_features || llvm_abi || llvm_linker
			|| llvm_sysroot || llvm_sdk || llvm_runtime
#ifdef VITTE_HAS_LLVM
			|| llvm_lto != LLVM_DRIVER_LTO_OFF
			|| llvm_pgo != LLVM_DRIVER_PGO_NONE || llvm_thinlto_cache_dir
			|| llvm_link_arg_count || llvm_rpath_count
			|| llvm_pie != LLVM_DRIVER_PIE_DEFAULT
#endif
			|| llvm_relocation_set || llvm_code_model_set
			|| build_profile != VITTE_BUILD_PROFILE_NONE)) {
		fprintf(stderr,
			"vittec jit: output, target-machine, and artifact options do not apply to a host JIT session\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_relocation_set || llvm_code_model_set || llvm_abi) {
		/* These settings are meaningful only when a TargetMachine is created. */
		if (!emit_llvm_ir && !emit_llvm_object && !emit_llvm_bitcode
				&& !emit_llvm_assembly && !emit_llvm_executable
				&& !emit_llvm_staticlib && !emit_llvm_sharedlib) {
			fprintf(stderr, "vittec: ABI, relocation, and code model options require an LLVM artifact output\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
#ifdef VITTE_HAS_LLVM
	if (strcmp(llvm_relocation_name, "default") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_DEFAULT;
	else if (strcmp(llvm_relocation_name, "static") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_STATIC;
	else if (strcmp(llvm_relocation_name, "pic") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_PIC;
	else if (strcmp(llvm_relocation_name, "dynamic-no-pic") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_DYNAMIC_NO_PIC;
	else if (strcmp(llvm_relocation_name, "ropi") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_ROPI;
	else if (strcmp(llvm_relocation_name, "rwpi") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_RWPI;
	else if (strcmp(llvm_relocation_name, "ropi-rwpi") == 0)
		llvm_relocation = LLVM_BACKEND_RELOC_ROPI_RWPI;
	else {
		fprintf(stderr, "vittec: unsupported relocation model: %s\n", llvm_relocation_name);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (strcmp(llvm_code_model_name, "default") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_DEFAULT;
	else if (strcmp(llvm_code_model_name, "jit-default") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_JIT_DEFAULT;
	else if (strcmp(llvm_code_model_name, "tiny") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_TINY;
	else if (strcmp(llvm_code_model_name, "small") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_SMALL;
	else if (strcmp(llvm_code_model_name, "kernel") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_KERNEL;
	else if (strcmp(llvm_code_model_name, "medium") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_MEDIUM;
	else if (strcmp(llvm_code_model_name, "large") == 0)
		llvm_code_model = LLVM_BACKEND_CODE_LARGE;
	else {
		fprintf(stderr, "vittec: unsupported code model: %s\n", llvm_code_model_name);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if ((emit_llvm_sharedlib || (emit_llvm_executable
			&& llvm_pie != LLVM_DRIVER_PIE_DISABLED)) && !llvm_relocation_set)
		llvm_relocation = LLVM_BACKEND_RELOC_PIC;
#else
	if (llvm_abi || llvm_relocation_set || llvm_code_model_set) {
		fprintf(stderr,
			"vittec: ABI '%s', relocation model '%s', and code model '%s' require an LLVM-enabled build\n",
			llvm_abi ? llvm_abi : "default", llvm_relocation_name,
			llvm_code_model_name);
		intern_finish(&itbl);
		return EXIT_USER;
	}
#endif
	if (emit_ir) {
		if (emit_llvm_ir || emit_llvm_object || emit_llvm_bitcode
				|| emit_llvm_assembly || emit_llvm_executable
				|| emit_llvm_staticlib || emit_llvm_sharedlib) {
			fprintf(stderr, "vittec: --emit-ir is an alias for --emit-llvm-ir and cannot be combined with another artifact mode\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		emit_llvm_ir = true;
		emit_ir = false;
	}
	unsigned int llvm_output_modes = (unsigned int)emit_llvm_ir
		+ (unsigned int)emit_llvm_bitcode + (unsigned int)emit_llvm_assembly
		+ (unsigned int)emit_llvm_object + (unsigned int)emit_llvm_executable
		+ (unsigned int)emit_llvm_staticlib + (unsigned int)emit_llvm_sharedlib
		+ (unsigned int)llvm_jit_requested;
	if (llvm_output_modes == 0 && !check_only && !editor_json
			&& !editor_query && !llvm_jit_requested) {
		/* Keep the direct compiler's historical IR-producing default while
		 * making LLVM the only native code-generation architecture. */
		emit_llvm_ir = true;
		llvm_output_modes = 1;
	}
	if (llvm_output_modes > 1) {
		fprintf(stderr, "vittec: choose only one LLVM artifact format\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
#ifdef VITTE_HAS_LLVM
	if (build_profile == VITTE_BUILD_PROFILE_SANITIZE
			&& !emit_llvm_executable) {
		fprintf(stderr,
			"vittec: build profile 'sanitize' requires --emit=exe so the selected sanitizer runtime is linked\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (!incremental_requested && vitte_hardware_profile_is_explicit()
			&& vitte_hardware_profile_current()->persistent_cache
			&& !check_only && !editor_json && !editor_query && !llvm_jit_requested
			&& (output || emit_llvm_executable || emit_llvm_staticlib
				|| emit_llvm_sharedlib))
		incremental_requested = true;
	if (llvm_optimization_set && llvm_output_modes == 0) {
		fprintf(stderr, "vittec: LLVM optimization levels require an LLVM output mode\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_debug_info_set && llvm_output_modes == 0) {
		fprintf(stderr, "vittec: LLVM debug information requires an LLVM output mode\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_security.sanitizer != VITTE_SANITIZER_NONE
			&& llvm_output_modes == 0) {
		fprintf(stderr,
			"vittec: --sanitize requires an LLVM artifact output mode\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_security.sanitizer == VITTE_SANITIZER_LEAK
			&& !emit_llvm_executable) {
		fprintf(stderr,
			"vittec: LeakSanitizer is applied at final link and requires --emit=exe\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_security.sanitizer != VITTE_SANITIZER_NONE
			&& llvm_jit_requested) {
		fprintf(stderr,
			"vittec: LLVM JIT does not load sanitizer runtimes; emit an object or executable instead\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if ((llvm_target_triple || llvm_cpu || llvm_features)
			&& llvm_output_modes == 0) {
		fprintf(stderr,
			"vittec: LLVM target, CPU and feature options require an LLVM artifact output\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if ((llvm_linker || llvm_sysroot || llvm_sdk || llvm_runtime
			|| llvm_link_arg_count || llvm_rpath_count
			|| llvm_pie != LLVM_DRIVER_PIE_DEFAULT
			|| llvm_security.relro != VITTE_RELRO_NONE
			|| llvm_security.non_executable_stack
			|| llvm_security.fortify_level != 0)
			&& !emit_llvm_executable && !emit_llvm_sharedlib) {
		fprintf(stderr, "vittec: linker, runtime, RPATH, RELRO, NX stack, Fortify, and PIE options require --emit=exe or --emit=sharedlib\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_pie != LLVM_DRIVER_PIE_DEFAULT && !emit_llvm_executable) {
		fprintf(stderr, "vittec: --pie and --no-pie require --emit=exe\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_lto != LLVM_DRIVER_LTO_OFF
			&& !emit_llvm_executable && !emit_llvm_sharedlib) {
		fprintf(stderr,
			"vittec: --lto=full/thin requires --emit=exe or --emit=sharedlib\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_thinlto_cache_dir && llvm_lto != LLVM_DRIVER_LTO_THIN) {
		fprintf(stderr, "vittec: --thinlto-cache-dir requires --lto=thin\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (llvm_pgo != LLVM_DRIVER_PGO_NONE) {
		if (llvm_lto_set && llvm_lto == LLVM_DRIVER_LTO_OFF) {
			fprintf(stderr, "vittec: PGO cannot be combined with --lto=off\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (!llvm_lto_set) llvm_lto = LLVM_DRIVER_LTO_FULL;
		if (!emit_llvm_executable
				&& !(llvm_pgo == LLVM_DRIVER_PGO_USE && emit_llvm_sharedlib)) {
			fprintf(stderr,
				"vittec: profile generation needs --emit=exe; profile use needs --emit=exe or --emit=sharedlib\n");
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (llvm_pgo == LLVM_DRIVER_PGO_USE) {
			FILE *profile = fopen(llvm_profile_path, "rb");
			if (!profile) {
				fprintf(stderr, "vittec: cannot read PGO profile '%s': %s\n",
					llvm_profile_path, strerror(errno));
				intern_finish(&itbl);
				return EXIT_USER;
			}
			(void)fclose(profile);
		}
	}
	if (incremental_requested
			&& (llvm_lto != LLVM_DRIVER_LTO_OFF
				|| llvm_pgo != LLVM_DRIVER_PGO_NONE)) {
		fprintf(stderr,
			"vittec: incremental module linking cannot combine with LTO or PGO yet\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (emit_llvm_staticlib && (llvm_linker || llvm_sysroot || llvm_sdk
			|| llvm_runtime || llvm_link_arg_count || llvm_rpath_count
			|| llvm_pie != LLVM_DRIVER_PIE_DEFAULT
			|| llvm_security.relro != VITTE_RELRO_NONE
			|| llvm_security.non_executable_stack
			|| llvm_security.fortify_level != 0)) {
		fprintf(stderr, "vittec: a static archive does not consume linker, system library, RPATH, RELRO, NX stack, Fortify, PIE, sysroot, SDK, or runtime options\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
#endif
#ifndef VITTE_HAS_LLVM
	if (llvm_output_modes != 0) {
		fprintf(stderr, "vittec: this build does not include the LLVM migration backend\n");
		intern_finish(&itbl);
		return EXIT_USER;
}
	if (llvm_target_triple || llvm_cpu || llvm_features) {
		fprintf(stderr,
			"vittec: LLVM target options are unavailable in this non-LLVM build\n");
		intern_finish(&itbl);
		return EXIT_USER;
}
#endif
	if ((editor_json && editor_query)
			|| (editor_source_path && !editor_query && !editor_json)
			|| (editor_vfs_snapshot && !editor_json)) {
		fprintf(stderr, "vittec: editor JSON and cursor query modes cannot be combined; editor source paths and VFS snapshots require an editor mode\n");
		usage(argv[0]);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (source_map_output && (check_only || emit_ir || llvm_jit_requested)) {
		fprintf(stderr, "vittec: --source-map-output requires a normal code-generation invocation\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (argc == 3 && strcmp(argv[1], "explain") == 0) {
		const char *description = diagnostic_explain(argv[2]);
		if (!description) {
			fprintf(stderr, "vittec: unknown diagnostic code: %s\n", argv[2]);
			intern_finish(&itbl);
			return EXIT_USER;
		}
		printf("%s: %s\n", argv[2], description);
		intern_finish(&itbl);
		return EXIT_SUCCESS;
	}
	if (check_only && (emit_ir || llvm_output_modes != 0)) {
		usage(argv[0]);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	const char *mainsym = "main";
	struct ident *mainident;
	const char **exports = NULL;
	size_t nexports = 0;

	int c;
	while ((c = getopt(argc, argv, "a:D:e:hM:m:o:v")) != -1) {
		switch (c) {
		case 'a':
			target = optarg;
			target_was_set = true;
			break;
		case 'D':
#ifdef VITTE_HAS_LLVM
			if (incremental_requested)
				append_cache_field(&incremental_config,
					&incremental_config_length, &incremental_config_capacity,
					"define", optarg);
			if (incremental_requested)
				append_cache_field(&incremental_module_config,
					&incremental_module_config_length,
					&incremental_module_config_capacity, "define", optarg);
#endif
			*next_def = parse_define(argv[0], optarg, &itbl, defines);
			next_def = &(*next_def)->next;
			break;
		case 'e':
			if (!valid_linker_identifier(optarg)) {
				driver_diagnostic("invalid exported C symbol '%s'", optarg);
				free(exports);
				ast_destroy_decls(defines);
				intern_finish(&itbl);
				return EXIT_USER;
			}
#ifdef VITTE_HAS_LLVM
			if (incremental_requested)
				append_cache_field(&incremental_config,
					&incremental_config_length, &incremental_config_capacity,
					"export", optarg);
			if (incremental_requested)
				append_cache_field(&incremental_module_config,
					&incremental_module_config_length,
					&incremental_module_config_capacity, "export", optarg);
#endif
			exports = xrealloc(exports, (nexports + 1) * sizeof(*exports));
			exports[nexports++] = intern_copy(&itbl, optarg);
			break;
		case 'h':
			usage(argv[0]);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_SUCCESS;
		case 'M':
			modpath = optarg;
			break;
		case 'm':
			mainsym = optarg;
			break;
		case 'o':
			output = optarg;
			break;
		case 'v':
			xfprintf(stdout, "vittec %s\n", VERSION);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_SUCCESS;
		default:
			usage(argv[0]);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}

	mainsym = intern_copy(&itbl, mainsym);
	mainident = intern_name(&itbl, mainsym);

#ifdef VITTE_HAS_LLVM
	bool llvm_native_cpu = false;
	if (llvm_output_modes != 0) {
		if (!resolve_llvm_cpu_options(&itbl, llvm_target_triple,
				&llvm_cpu, &llvm_features, &llvm_native_cpu)) {
			free(exports);
			free(incremental_config);
			free(incremental_module_config);
			intern_finish(&itbl);
			return EXIT_USER;
		}
		char *host_triple = NULL;
		const char *validation_triple = llvm_target_triple;
		if (!validation_triple) {
			host_triple = LLVMGetDefaultTargetTriple();
			validation_triple = host_triple;
		}
		char target_error[512] = {0};
		bool require_cpu_features = llvm_cpu_set && !llvm_native_cpu
			&& strcmp(llvm_cpu, "generic") != 0;
		if (llvm_target_validate_options(validation_triple, llvm_cpu,
				llvm_features, require_cpu_features, target_error,
				sizeof(target_error)) != 0) {
			driver_diagnostic("LLVM target configuration: %s",
				target_error[0] ? target_error : "invalid CPU configuration");
			if (host_triple) LLVMDisposeMessage(host_triple);
			free(exports);
			free(incremental_config);
			free(incremental_module_config);
			intern_finish(&itbl);
			return EXIT_USER;
		}
		if (host_triple) LLVMDisposeMessage(host_triple);
	}
#endif
	if (llvm_target_triple && !target_was_set) {
		const char *frontend_target =
			frontend_target_for_triple(llvm_target_triple);
		if (frontend_target) target = frontend_target;
	}
	builtin_types_init(target);
	if (incremental_requested) {
#ifdef VITTE_HAS_LLVM
		unsigned int llvm_major = 0, llvm_minor = 0, llvm_patch = 0;
		char llvm_version[64];
		char optimization_value[16];
		char relocation_value[16];
		char code_model_value[16];
		char debug_value[16];
		char module_security[48];
		char link_security[48];
		unsigned int module_sanitizer =
			llvm_security.sanitizer == VITTE_SANITIZER_THREAD
				|| llvm_security.sanitizer == VITTE_SANITIZER_MEMORY
			? (unsigned int)llvm_security.sanitizer
			: (unsigned int)VITTE_SANITIZER_NONE;
		LLVMGetVersion(&llvm_major, &llvm_minor, &llvm_patch);
		(void)snprintf(llvm_version, sizeof(llvm_version), "%u.%u.%u",
			llvm_major, llvm_minor, llvm_patch);
		(void)snprintf(optimization_value, sizeof(optimization_value), "%u",
			(unsigned int)llvm_optimization);
		(void)snprintf(relocation_value, sizeof(relocation_value), "%u",
			(unsigned int)llvm_relocation);
		(void)snprintf(code_model_value, sizeof(code_model_value), "%u",
			(unsigned int)llvm_code_model);
		(void)snprintf(debug_value, sizeof(debug_value), "%u",
			(unsigned int)llvm_debug_info);
		(void)snprintf(module_security, sizeof(module_security), "%u:%u",
			(unsigned int)llvm_security.stack_protector,
			module_sanitizer);
		(void)snprintf(link_security, sizeof(link_security), "%u:%u:%u:%u",
			(unsigned int)llvm_security.relro,
			(unsigned int)llvm_security.fortify_level,
			(unsigned int)llvm_security.non_executable_stack,
			(unsigned int)llvm_security.sanitizer);
		const char *format = emit_llvm_ir ? "llvm-ir"
			: emit_llvm_bitcode ? "llvm-bc"
			: emit_llvm_assembly ? "asm"
			: emit_llvm_executable ? "exe"
			: emit_llvm_staticlib ? "staticlib"
			: emit_llvm_sharedlib ? "sharedlib" : "obj";
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "cache-schema", "2");
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "vitte-version", VERSION);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "llvm-version", llvm_version);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "format", format);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "frontend-target", target);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "target-triple", llvm_target_triple);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "cpu", llvm_cpu);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "features", llvm_features);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "abi", llvm_abi);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "entry", mainsym);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "module-prefix", modpath);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "optimization", optimization_value);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "relocation", relocation_value);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "code-model", code_model_value);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "debug-info", debug_value);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "module-security", module_security);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "link-security", link_security);
		char *host_triple = LLVMGetDefaultTargetTriple();
		char *host_cpu = LLVMGetHostCPUName();
		char *host_features = LLVMGetHostCPUFeatures();
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "host-triple", host_triple);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "host-cpu", host_cpu);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "host-features", host_features);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "linker", llvm_linker);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "linker-env", getenv("VITTE_LINKER"));
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "pie-mode",
			llvm_pie == LLVM_DRIVER_PIE_ENABLED ? "pie"
				: llvm_pie == LLVM_DRIVER_PIE_DISABLED ? "no-pie" : "default");
		for (size_t i = 0; i < llvm_link_arg_count; ++i)
			append_cache_field(&incremental_config, &incremental_config_length,
				&incremental_config_capacity, "link-arg", llvm_link_args[i]);
		for (size_t i = 0; i < llvm_rpath_count; ++i)
			append_cache_field(&incremental_config, &incremental_config_length,
				&incremental_config_capacity, "rpath", llvm_rpaths[i]);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "sysroot", llvm_sysroot);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "sdk", llvm_sdk);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "runtime", llvm_runtime);
		append_cache_field(&incremental_config, &incremental_config_length,
			&incremental_config_capacity, "module-search-path", getenv("VITTE_PATH"));
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "cache-schema", "2");
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "vitte-version", VERSION);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "llvm-version", llvm_version);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "format", format);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "frontend-target", target);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "target-triple", llvm_target_triple);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "cpu", llvm_cpu);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "features", llvm_features);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "abi", llvm_abi);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "entry", mainsym);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "module-prefix", modpath);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "optimization", optimization_value);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "relocation", relocation_value);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "code-model", code_model_value);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "debug-info", debug_value);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "module-security",
			module_security);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "host-triple", host_triple);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "host-cpu", host_cpu);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "host-features", host_features);
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "module-search-path",
			getenv("VITTE_PATH"));
		append_cache_field(&incremental_module_config,
			&incremental_module_config_length,
			&incremental_module_config_capacity, "runtime", llvm_runtime);
		if (host_triple) LLVMDisposeMessage(host_triple);
		if (host_cpu) LLVMDisposeMessage(host_cpu);
		if (host_features) LLVMDisposeMessage(host_features);
#endif
	}

	nsources = argc - optind;
	if (nsources == 0) {
		usage(argv[0]);
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	vitte_profile_counter_set(VITTE_PROFILE_INPUT_FILES, nsources);
	vitte_profile_metadata_set(VITTE_PROFILE_META_TARGET,
		llvm_target_triple ? llvm_target_triple : target);
	if (vitte_hardware_profile_is_explicit())
		vitte_profile_gauge_set(VITTE_PROFILE_MEMORY_BUDGET_BYTES,
			vitte_hardware_profile_current()->memory_budget_bytes);
#ifdef VITTE_HAS_LLVM
	const char *statistics_optimization;
	switch (llvm_optimization) {
	case LLVM_BACKEND_O0: statistics_optimization = "O0"; break;
	case LLVM_BACKEND_O1: statistics_optimization = "O1"; break;
	case LLVM_BACKEND_O2: statistics_optimization = "O2"; break;
	case LLVM_BACKEND_O3: statistics_optimization = "O3"; break;
	case LLVM_BACKEND_OS: statistics_optimization = "Os"; break;
	case LLVM_BACKEND_OZ: statistics_optimization = "Oz"; break;
	default: statistics_optimization = "unavailable"; break;
	}
	vitte_profile_metadata_set(VITTE_PROFILE_META_OPTIMIZATION,
		statistics_optimization);
	static const char *const statistics_pipelines[] = {
		[LLVM_BACKEND_O0] = "default<O0>",
		[LLVM_BACKEND_O1] = "default<O1>",
		[LLVM_BACKEND_O2] = "default<O2>",
		[LLVM_BACKEND_O3] = "default<O3>",
		[LLVM_BACKEND_OS] = "default<O2> + optsize",
		[LLVM_BACKEND_OZ] = "default<O2> + minsize",
	};
	vitte_profile_metadata_set(VITTE_PROFILE_META_PIPELINE,
		statistics_pipelines[llvm_optimization]);
#else
	vitte_profile_metadata_set(VITTE_PROFILE_META_OPTIMIZATION, "unavailable");
	vitte_profile_metadata_set(VITTE_PROFILE_META_PIPELINE, "unavailable");
#endif
#ifdef VITTE_HAS_LLVM
	if (incremental_requested) {
		for (size_t i = 0; i < nsources; ++i) {
			if (strcmp(argv[optind + i], "-") != 0) continue;
			fprintf(stderr,
				"vittec: --incremental requires file-backed source inputs; stdin cannot be fingerprinted\n");
			free(exports);
			ast_destroy_decls(defines);
			free(incremental_config);
			free(incremental_module_config);
			free(llvm_link_args);
			free(llvm_rpaths);
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
#endif
#ifdef VITTE_HAS_LLVM
	if (!output && (emit_llvm_executable || emit_llvm_staticlib
			|| emit_llvm_sharedlib)) {
		enum llvm_driver_output kind = emit_llvm_executable
			? LLVM_DRIVER_EXECUTABLE : emit_llvm_staticlib
			? LLVM_DRIVER_STATIC_LIBRARY : LLVM_DRIVER_SHARED_LIBRARY;
		if (llvm_driver_default_output(default_output, sizeof(default_output),
				argv[optind], llvm_target_triple, kind) != 0) {
			driver_diagnostic("cannot determine default LLVM output path from '%s'",
				argv[optind]);
			ast_destroy_decls(defines);
			intern_finish(&itbl);
			return EXIT_USER;
		}
		output = default_output;
	}
	if (incremental_requested && (!output || llvm_jit_requested
			|| (!emit_llvm_ir && !emit_llvm_bitcode && !emit_llvm_assembly
				&& !emit_llvm_object && !emit_llvm_executable
				&& !emit_llvm_staticlib && !emit_llvm_sharedlib))) {
		fprintf(stderr,
			"vittec: --incremental requires an output path and an LLVM IR, bitcode, assembly, object, executable, static-library, or shared-library output\n");
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
#endif
	if (editor_query && nsources != 1) {
		fprintf(stderr, "vittec: --editor-query requires exactly one source file\n");
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (editor_source_path && (nsources != 1 || strcmp(argv[optind], "-") != 0)) {
		fprintf(stderr, "vittec: --editor-source-path is valid only for one stdin source ('-')\n");
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (editor_vfs_snapshot && !vfs_compiler_load_snapshot(editor_vfs_snapshot)) {
		fprintf(stderr, "vittec: cannot load editor VFS snapshot '%s'\n",
			editor_vfs_snapshot);
		ast_destroy_decls(defines);
		intern_finish(&itbl);
		return EXIT_USER;
	}

	struct ast_unit aunit = {0};
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	unit.ast = &aunit;
	struct ast_subunit *subunit = &aunit.subunits;

	sources = xcalloc(nsources + 2, sizeof(char **));
	memcpy((char **)sources + 1, argv + optind, sizeof(char **) * nsources);
	sources[0] = "<unknown>";

	full_sources = xcalloc(nsources + 2, sizeof(char **));
	memcpy((char **)full_sources, sources, sizeof(char **) * (nsources + 1));
	if (editor_source_path) {
		sources[1] = editor_source_path;
		full_sources[1] = editor_source_path;
	}
	source_registry_set_capacity(nsources + 2);

	if (modpath) {
		size_t modlen = strlen(modpath);
		for (size_t i = 1; i <= nsources; i++) {
			if (strncmp(sources[i], modpath, modlen) == 0) {
				sources[i] += modlen;
			}
		}
	}

	double parse_started = vitte_profile_phase_start();
	for (size_t i = 0; i < nsources; ++i) {
		FILE *in;
		const char *path = argv[optind + i];
		if (strcmp(path, "-") == 0) {
			in = stdin;
			sources[i + 1] = "<stdin>";
		} else {
			in = vfs_compiler_open_path(path, NULL);
			struct stat buf;
			if (in && fstat(fileno(in), &buf) == 0
				&& S_ISDIR(buf.st_mode) != 0) {
				driver_diagnostic("Unable to open %s for reading: Is a directory", path);
				ast_destroy(&aunit.subunits);
				ast_destroy_decls(defines);
				release_source_tables();
				intern_finish(&itbl);
				return EXIT_USER;
			}
		}

		if (!in) {
			driver_diagnostic("Unable to open %s for reading: %s",
				path, strerror(errno));
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			release_source_tables();
			intern_finish(&itbl);
			return EXIT_ABNORMAL;
		}

		if (editor_json) lex_init_tolerant(&lexer, in, i + 1, &itbl);
		else lex_init(&lexer, in, i + 1, &itbl);
		parse(&lexer, subunit);
		if (editor_json) diagnostic_flush();
		if (i + 1 < nsources) {
			subunit->next = xcalloc(1, sizeof(struct ast_subunit));
			vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
			subunit = subunit->next;
		}
		lex_finish(&lexer);
	}
	vitte_profile_phase_end("parse-and-lex", parse_started);
#ifdef VITTE_HAS_LLVM
	size_t root_source_count = nsources;
#endif

	for (size_t i = 0; i < nexports; ++i) {
		int result = mark_export(&aunit, exports[i]);
		if (result <= 0) {
			driver_diagnostic(result < 0
				? "cannot export external declaration '%s'"
				: "no Vitte procedure named '%s' to export", exports[i]);
			free(exports);
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			release_source_tables();
			intern_finish(&itbl);
			return EXIT_USER;
		}
	}
	free(exports);

	static type_store ts = {0};
	double semantic_started = vitte_profile_phase_start();
	struct scope *semantic_scope = editor_json
		? check_editor(&ts, false, mainsym, mainident, defines, &aunit,
			&unit, &itbl)
		: check(&ts, false, mainsym, mainident, defines, &aunit, &unit, &itbl);
	vitte_profile_phase_end("semantic-check", semantic_started);
	struct hir_unit hir;
	char hir_error[512] = {0};
	double hir_started = vitte_profile_phase_start();
	if (!hir_build(&hir, &unit, semantic_scope, hir_error,
			sizeof(hir_error))) {
		vitte_profile_phase_end("hir-build", hir_started);
		driver_diagnostic("semantic HIR: %s",
			hir_error[0] ? hir_error : "could not build checked source graph");
		unit_destroy(&unit);
		ast_destroy(&aunit.subunits);
		ast_destroy_decls(defines);
		if (semantic_scope) scope_free_all(semantic_scope->arena_head);
		types_finish();
		release_source_tables();
		intern_finish(&itbl);
		return EXIT_ABNORMAL;
	}
	vitte_profile_phase_end("hir-build", hir_started);
	vitte_profile_counter_set(VITTE_PROFILE_SYMBOLS, hir.symbol_count);
	vitte_profile_counter_set(VITTE_PROFILE_TYPES, hir.type_count);
	vitte_profile_counter_set(VITTE_PROFILE_MODULES, hir.module_count);
	vitte_profile_counter_set(VITTE_PROFILE_GENERIC_INSTANTIATIONS,
		hir.substitution_count);
	vitte_profile_set_hir_counts_available(true);
	if (vitte_profile_metrics_enabled()) {
		uint64_t peak = vitte_hardware_peak_rss_bytes();
		if (peak)
			vitte_profile_gauge_set(VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES, peak);
		if (peak)
			fprintf(stderr,
				"vittec-profile: frontend-through-hir-peak-rss-bytes=%llu\n",
				(unsigned long long)peak);
		else
			fputs("vittec-profile: frontend-through-hir-peak-rss-unavailable=1\n",
				stderr);
	}
	if (check_only) {
		int editor_status = editor_json
			? editor_analysis_json(stdout, &hir)
			: editor_query
				? editor_query_json(stdout, &hir, 1,
					editor_line, editor_character)
				: 0;
		hir_destroy(&hir);
		unit_destroy(&unit);
		ast_destroy(&aunit.subunits);
		ast_destroy_decls(defines);
		scope_free_all(semantic_scope->arena_head);
		types_finish();
		release_source_tables();
		intern_finish(&itbl);
		if (editor_status != 0) {
			fprintf(stderr, "vittec: cannot write semantic editor JSON\n");
			return EXIT_ABNORMAL;
		}
		return EXIT_SUCCESS;
	}

#ifdef VITTE_HAS_LLVM
	if (llvm_output_modes != 0) {
		const char *link_optimization;
		switch (llvm_optimization) {
		case LLVM_BACKEND_O0: link_optimization = "-O0"; break;
		case LLVM_BACKEND_O1: link_optimization = "-O1"; break;
		case LLVM_BACKEND_O2: link_optimization = "-O2"; break;
		case LLVM_BACKEND_O3: link_optimization = "-O3"; break;
		case LLVM_BACKEND_OS: link_optimization = "-Os"; break;
		case LLVM_BACKEND_OZ: link_optimization = "-Oz"; break;
		default: link_optimization = "-O0"; break;
		}
		struct llvm_driver_link_options link_options = {
			.lto = llvm_lto,
			.pgo = llvm_pgo,
			.pie = llvm_pie,
			.security = llvm_security,
			.cpu = llvm_cpu,
			.features = llvm_features,
			.link_args = llvm_link_args,
			.link_arg_count = llvm_link_arg_count,
			.rpaths = llvm_rpaths,
			.rpath_count = llvm_rpath_count,
			.profile_path = llvm_profile_path,
			.thinlto_cache_dir = llvm_thinlto_cache_dir,
			.optimization = link_optimization,
		};
		bool link_artifact = emit_llvm_executable || emit_llvm_staticlib
			|| emit_llvm_sharedlib;
		enum llvm_driver_output link_output = emit_llvm_executable
			? LLVM_DRIVER_EXECUTABLE : emit_llvm_staticlib
			? LLVM_DRIVER_STATIC_LIBRARY : LLVM_DRIVER_SHARED_LIBRARY;
		char *temporary_path = NULL;
		FILE *incremental_snapshot = NULL;
		char *cache_path = NULL;
		char *compiler_image = NULL;
		const char **cache_sources = NULL;
		bool incremental_cache_hit = false;
		FILE *llvm_out = llvm_jit_requested ? NULL : stdout;
		char backend_error[512] = {0};
		enum llvm_backend_result backend_result = LLVM_BACKEND_FAILURE;
		int jit_exit_status = 0;
		if (incremental_requested && link_artifact) {
			compiler_image = resolve_compiler_image(argv[0]);
			backend_result = incremental_build_linked_modules(&hir, &itbl,
				full_sources + 1, root_source_count, compiler_image,
				incremental_module_config, incremental_module_config_length, output,
				link_output, target, llvm_target_triple, llvm_cpu, llvm_features,
				llvm_abi, llvm_linker, llvm_sysroot, llvm_sdk, llvm_runtime,
				mainsym, &link_options, llvm_optimization, llvm_relocation, llvm_code_model,
				llvm_debug_info, argv[0], emit_llvm_executable,
				backend_error, sizeof(backend_error));
			free(compiler_image);
			if (backend_result != LLVM_BACKEND_SUCCESS && backend_error[0])
				driver_diagnostic("LLVM incremental build: %s", backend_error);
			hir_destroy(&hir);
			unit_destroy(&unit);
			ast_destroy(&aunit.subunits);
			ast_destroy_decls(defines);
			scope_free_all(semantic_scope->arena_head);
			types_finish();
			release_source_tables();
			free(incremental_config);
			free(incremental_module_config);
			free(llvm_link_args);
			free(llvm_rpaths);
			intern_finish(&itbl);
			return backend_result == LLVM_BACKEND_SUCCESS
				? EXIT_SUCCESS : EXIT_ABNORMAL;
		}
		if (incremental_requested) {
			incremental_snapshot = tmpfile();
			cache_path = incremental_cache_path(output, argv[optind]);
			char *cache_root = append_path_suffix(output, ".vitte-modcache");
			char cache_warning[512] = {0};
			if (cache_root && !incremental_cache_prune(cache_root,
					incremental_cache_disk_limit(), NULL, cache_warning,
					sizeof(cache_warning)))
				fprintf(stderr, "vittec: warning: %s\n", cache_warning[0]
					? cache_warning : "could not prune incremental cache");
			free(cache_root);
			compiler_image = resolve_compiler_image(argv[0]);
			if (nsources < SIZE_MAX / sizeof(*cache_sources))
				cache_sources = xcalloc(nsources + 1, sizeof(*cache_sources));
			if (!incremental_snapshot || !cache_path || !compiler_image
					|| !cache_sources) {
				fprintf(stderr,
					"vittec: warning: incremental artifact cache is unavailable; building without an artifact cache\n");
			} else {
				memcpy(cache_sources, full_sources + 1,
					nsources * sizeof(*cache_sources));
				cache_sources[nsources] = compiler_image;
				if (incremental_snapshot_write(incremental_snapshot,
						incremental_config, incremental_config_length,
						cache_sources, nsources + 1,
						backend_error, sizeof(backend_error))) {
					struct stat output_stat;
					incremental_cache_hit = stat(output, &output_stat) == 0
						&& S_ISREG(output_stat.st_mode)
						&& incremental_snapshot_matches(incremental_snapshot,
							cache_path, output);
					if (incremental_cache_hit)
						incremental_cache_touch(cache_path);
					vitte_profile_counter_add(incremental_cache_hit
						? VITTE_PROFILE_ARTIFACT_CACHE_HITS
						: VITTE_PROFILE_ARTIFACT_CACHE_MISSES, 1);
					if (incremental_cache_hit
							&& getenv("VITTEC_INCREMENTAL_TRACE")
							&& strcmp(getenv("VITTEC_INCREMENTAL_TRACE"), "1") == 0)
						fprintf(stderr,
							"vittec: incremental artifact cache hit: %s\n", output);
				} else {
					fprintf(stderr,
						"vittec: warning: incremental snapshot could not be read; building without an artifact cache\n");
					backend_error[0] = '\0';
				}
			}
		}
		if (incremental_cache_hit) llvm_out = NULL;
		if (output && !incremental_cache_hit && !backend_error[0]) {
			llvm_out = link_artifact
				? open_stable_output(output, ".vitte-link-input", &temporary_path)
				: open_temporary_output(output, &temporary_path);
			if (!llvm_out) {
				driver_diagnostic("Unable to open %s for writing: %s",
					output, strerror(errno));
				(void)snprintf(backend_error, sizeof(backend_error),
					"cannot stage output: %s", strerror(errno));
			}
		}
		if (incremental_cache_hit) {
			backend_result = LLVM_BACKEND_SUCCESS;
		} else if (!backend_error[0] && (llvm_jit_requested || llvm_out)) {
			bool report_profile_metrics = vitte_profile_metrics_enabled();
			uint64_t frontend_peak_rss = report_profile_metrics
				? vitte_hardware_peak_rss_bytes() : 0;
			backend_result = llvm_backend_emit(&hir, &itbl, target,
				llvm_target_triple, llvm_cpu, llvm_features, llvm_abi,
				mainsym, emit_llvm_executable || emit_llvm_entry_wrapper
					|| llvm_jit_requested,
				llvm_optimization,
				llvm_relocation, llvm_code_model, llvm_debug_info,
				&llvm_security,
				llvm_jit_requested ? LLVM_BACKEND_JIT
					: link_artifact && llvm_lto != LLVM_DRIVER_LTO_OFF
						? LLVM_BACKEND_BITCODE
					: link_artifact || emit_llvm_object ? LLVM_BACKEND_OBJECT
					: emit_llvm_bitcode ? LLVM_BACKEND_BITCODE
					: emit_llvm_assembly ? LLVM_BACKEND_ASSEMBLY
					: LLVM_BACKEND_IR,
				llvm_out, &jit_exit_status, backend_error, sizeof(backend_error));
			if (backend_result == LLVM_BACKEND_SUCCESS && source_map_output
					&& !write_source_map(source_map_output, &hir, full_sources,
						root_source_count)) {
				backend_result = LLVM_BACKEND_FAILURE;
				(void)snprintf(backend_error, sizeof(backend_error),
					"Unable to write source map %s: %s", source_map_output,
					strerror(errno ? errno : EIO));
			}
			if (report_profile_metrics) {
				uint64_t total_peak_rss = vitte_hardware_peak_rss_bytes();
				if (frontend_peak_rss && total_peak_rss) {
					vitte_profile_gauge_set(
						VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES, frontend_peak_rss);
					vitte_profile_gauge_set(
						VITTE_PROFILE_LLVM_ADDITIONAL_PEAK_RSS_BYTES,
						total_peak_rss > frontend_peak_rss
							? total_peak_rss - frontend_peak_rss : 0);
					fprintf(stderr,
						"vittec-profile: frontend-before-llvm-peak-rss-bytes=%llu\n",
						(unsigned long long)frontend_peak_rss);
					fprintf(stderr,
						"vittec-profile: llvm-phase-additional-peak-rss-bytes=%llu\n",
						(unsigned long long)(total_peak_rss > frontend_peak_rss
							? total_peak_rss - frontend_peak_rss : 0));
					fprintf(stderr,
						"vittec-profile: process-total-peak-rss-bytes=%llu\n",
						(unsigned long long)total_peak_rss);
				} else {
					fputs("vittec-profile: peak RSS unavailable on this host\n",
						stderr);
				}
			}
			if (llvm_jit_requested) {
				/* The JIT owns its module and returns the Vitte entry status. */
			} else if (llvm_out == stdout) {
				if (fflush(llvm_out) == EOF && backend_result == LLVM_BACKEND_SUCCESS) {
					backend_result = LLVM_BACKEND_FAILURE;
					(void)snprintf(backend_error, sizeof(backend_error),
						"could not flush LLVM output");
				}
			} else {
				if (fclose(llvm_out) == EOF
						&& backend_result == LLVM_BACKEND_SUCCESS) {
					backend_result = LLVM_BACKEND_FAILURE;
					(void)snprintf(backend_error, sizeof(backend_error),
						"could not close temporary LLVM output");
				}
				if (backend_result == LLVM_BACKEND_SUCCESS && link_artifact) {
					char *stage_directory = NULL;
					char *artifact_path = NULL;
					if (!create_stable_stage(output, ".vitte-link-stage",
							&stage_directory, &artifact_path)) {
						backend_result = LLVM_BACKEND_FAILURE;
						(void)snprintf(backend_error, sizeof(backend_error),
							"cannot stage linked output: %s", strerror(errno));
					}
					if (backend_result == LLVM_BACKEND_SUCCESS
							&& llvm_driver_build_with_options(link_output, temporary_path,
							artifact_path, output, llvm_target_triple, llvm_abi,
							llvm_linker, llvm_sysroot, llvm_sdk, llvm_runtime,
							argv[0], llvm_debug_info != LLVM_BACKEND_DEBUG_NONE,
							&link_options, backend_error,
							sizeof(backend_error)) != 0) {
						backend_result = LLVM_BACKEND_FAILURE;
					} else if (backend_result == LLVM_BACKEND_SUCCESS
							&& replace_output_file(artifact_path, output) != 0) {
						backend_result = LLVM_BACKEND_FAILURE;
						(void)snprintf(backend_error, sizeof(backend_error),
							"could not publish %.380s: %.96s", output, strerror(errno));
					}
					cleanup_stable_stage(stage_directory, artifact_path);
					free(artifact_path);
					free(stage_directory);
					if (backend_result == LLVM_BACKEND_SUCCESS
							&& remove(temporary_path) != 0 && errno != ENOENT) {
						backend_result = LLVM_BACKEND_FAILURE;
						(void)snprintf(backend_error, sizeof(backend_error),
							"could not remove staged object %s: %s",
							temporary_path, strerror(errno));
					}
				} else if (backend_result == LLVM_BACKEND_SUCCESS
						&& replace_output_file(temporary_path, output) != 0) {
					backend_result = LLVM_BACKEND_FAILURE;
					(void)snprintf(backend_error, sizeof(backend_error),
							"could not replace %.380s: %.96s", output, strerror(errno));
				}
			}
		}
		if (backend_result == LLVM_BACKEND_SUCCESS && incremental_cache_hit
				&& source_map_output
				&& !write_source_map(source_map_output, &hir, full_sources,
					root_source_count)) {
			backend_result = LLVM_BACKEND_FAILURE;
			(void)snprintf(backend_error, sizeof(backend_error),
				"Unable to write source map %s: %s", source_map_output,
				strerror(errno ? errno : EIO));
		}
		if (backend_result == LLVM_BACKEND_SUCCESS && incremental_requested
				&& !incremental_cache_hit
				&& !incremental_snapshot_publish(incremental_snapshot, cache_path,
					output))
			fprintf(stderr,
				"vittec: warning: output built, but its incremental snapshot could not be published\n");
		if (incremental_requested) {
			char *cache_root = append_path_suffix(output, ".vitte-modcache");
			char cache_warning[512] = {0};
			if (cache_root && !incremental_cache_prune(cache_root,
					incremental_cache_disk_limit(), NULL, cache_warning,
					sizeof(cache_warning)))
				fprintf(stderr, "vittec: warning: %s\n", cache_warning[0]
					? cache_warning : "could not prune incremental cache");
			free(cache_root);
		}
		if (incremental_snapshot) (void)fclose(incremental_snapshot);
		free(cache_sources);
		free(compiler_image);
		free(cache_path);
		if (temporary_path && backend_result != LLVM_BACKEND_SUCCESS) {
			if (remove(temporary_path) != 0 && errno != ENOENT) {
				driver_diagnostic("Unable to remove temporary LLVM output %s: %s",
					temporary_path, strerror(errno));
			}
		}
		free(temporary_path);
		if (backend_result != LLVM_BACKEND_SUCCESS && backend_error[0])
			driver_diagnostic(link_artifact ? "LLVM build: %s" : "LLVM backend: %s",
				backend_error);
		hir_destroy(&hir);
		unit_destroy(&unit);
		ast_destroy(&aunit.subunits);
		ast_destroy_decls(defines);
		scope_free_all(semantic_scope->arena_head);
		types_finish();
		release_source_tables();
		free(incremental_config);
		free(incremental_module_config);
		free(llvm_link_args);
		free(llvm_rpaths);
		intern_finish(&itbl);
		return backend_result == LLVM_BACKEND_SUCCESS
			? llvm_jit_requested ? (jit_exit_status & 0xff) : EXIT_SUCCESS
			: backend_result == LLVM_BACKEND_UNSUPPORTED ? EXIT_USER
			: EXIT_ABNORMAL;
	}
	if (llvm_linker || llvm_sysroot || llvm_sdk || llvm_runtime) {
		fprintf(stderr, "vittec: LLVM link options are unavailable in this non-LLVM build\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
	if (incremental_requested) {
		fprintf(stderr, "vittec: --incremental requires an LLVM-enabled build\n");
		intern_finish(&itbl);
		return EXIT_USER;
	}
#endif

	driver_diagnostic("internal error: no LLVM artifact mode was selected");
	hir_destroy(&hir);
	unit_destroy(&unit);
	ast_destroy(&aunit.subunits);
	ast_destroy_decls(defines);
	scope_free_all(semantic_scope->arena_head);
	types_finish();
	release_source_tables();
#ifdef VITTE_HAS_LLVM
	free(incremental_config);
	free(incremental_module_config);
	free(llvm_link_args);
	free(llvm_rpaths);
#endif
	intern_finish(&itbl);
	return EXIT_ABNORMAL;
}

int
main(int argc, char *argv[])
{
	vitte_profile_process_begin();
#ifdef VITTE_HAS_LLVM
	vitte_profile_set_llvm_counts_available(true);
#else
	vitte_profile_set_llvm_counts_available(false);
#endif
	int status = vittec_main(argc, argv);
	vitte_profile_counter_set(VITTE_PROFILE_DIAGNOSTICS,
		diagnostic_total_count());
	vitte_profile_process_finish(status, vitte_hardware_peak_rss_bytes());
	return status;
}
