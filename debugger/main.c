#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "dwarf/line_info.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

enum debugger_backend {
	BACKEND_AUTO,
	BACKEND_GDB,
	BACKEND_LLDB,
};

static void
usage(FILE *stream)
{
	fputs("Vitte native debugger frontend\n\n"
		"Usage: vitte-dbg [--backend auto|gdb|lldb] [--] PROGRAM [ARGS ...]\n"
		"       vitte-dbg --dap [--backend auto|lldb] [LLDB-DAP OPTIONS ...]\n\n"
		"Selects an installed native debugger and passes it the program and\n"
		"arguments without invoking a shell. The native debugger provides its\n"
		"own command language, stepping, registers, memory, and disassembly.\n"
		"DAP mode delegates the protocol to an installed LLDB DAP adapter.\n\n"
		"Options:\n"
		"  --backend NAME  Select auto, gdb, or lldb (default: auto)\n"
		"  --dap           Start LLDB DAP on stdin/stdout\n"
		"  --list-backends Show GDB/LLDB/LLDB-DAP availability\n"
		"  -h, --help      Show this help\n"
		"  -V, --version   Show Vitte debugger frontend version\n\n"
		"Build with 'vitte build -g1' for source lines and procedure names.\n"
		"Vitte local variables and type information are not emitted yet.\n", stream);
}

static char *find_executable(const char *name);

#ifdef __APPLE__
static char *
find_executable_path(const char *path)
{
	struct stat info;
	if (path && stat(path, &info) == 0 && S_ISREG(info.st_mode)
			&& access(path, X_OK) == 0) {
		return strdup(path);
	}
	return NULL;
}
#endif

static char *
find_lldb_dap(void)
{
	static const char *const names[] = {
		"lldb-dap", "lldb-vscode", "lldb-dap-22", "lldb-dap-21",
		"lldb-dap-20", "lldb-dap-19", "lldb-dap-18", "lldb-dap-17",
		"lldb-dap-16", "lldb-dap-15", "lldb-dap-14"
	};
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
		char *candidate = find_executable(names[i]);
		if (candidate) return candidate;
	}
#ifdef __APPLE__
	const char *developer_dir = getenv("DEVELOPER_DIR");
	static const char *const roots[] = {
		"/Applications/Xcode.app/Contents/Developer",
		"/Library/Developer/CommandLineTools"
	};
	for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]) + 1; ++i) {
		const char *root = i == 0 ? developer_dir : roots[i - 1];
		if (!root || !*root) continue;
		size_t length = strlen(root);
		static const char suffix[] = "/usr/bin/lldb-dap";
		if (length > SIZE_MAX - sizeof(suffix)) continue;
		char *path = malloc(length + sizeof(suffix));
		if (!path) return NULL;
		memcpy(path, root, length);
		memcpy(path + length, suffix, sizeof(suffix));
		char *found = find_executable_path(path);
		free(path);
		if (found) return found;
	}
#endif
	return NULL;
}

static char *
find_executable(const char *name)
{
	const char *path = getenv("PATH");
	if (!path) path = "/usr/bin:/bin";
	size_t name_len = strlen(name);
	const char *component = path;
	for (;;) {
		const char *separator = strchr(component, ':');
		size_t directory_len = separator
			? (size_t)(separator - component) : strlen(component);
		const char *directory = component;
		if (directory_len == 0) {
			directory = ".";
			directory_len = 1;
		}
		if (directory_len <= SIZE_MAX - name_len - 2) {
			size_t size = directory_len + name_len + 2;
			char *candidate = malloc(size);
			if (!candidate) return NULL;
			memcpy(candidate, directory, directory_len);
			candidate[directory_len] = '/';
			memcpy(candidate + directory_len + 1, name, name_len + 1);
			struct stat info;
			if (stat(candidate, &info) == 0 && S_ISREG(info.st_mode)
					&& access(candidate, X_OK) == 0) {
				return candidate;
			}
			free(candidate);
		}
		if (!separator) break;
		component = separator + 1;
	}
	return NULL;
}

static const char *
backend_name(enum debugger_backend backend)
{
	switch (backend) {
	case BACKEND_GDB: return "gdb";
	case BACKEND_LLDB: return "lldb";
	case BACKEND_AUTO: return "auto";
	}
	return "unknown";
}

static int
parse_backend(const char *value, enum debugger_backend *backend)
{
	if (strcmp(value, "auto") == 0) *backend = BACKEND_AUTO;
	else if (strcmp(value, "gdb") == 0) *backend = BACKEND_GDB;
	else if (strcmp(value, "lldb") == 0) *backend = BACKEND_LLDB;
	else return -1;
	return 0;
}

static bool
is_regular_readable_file(const char *path)
{
	struct stat info;
	if (stat(path, &info) < 0) return false;
	if (!S_ISREG(info.st_mode)) {
		errno = EINVAL;
		return false;
	}
	return access(path, R_OK) == 0;
}

static void
print_backends(void)
{
	char *gdb = find_executable("gdb");
	char *lldb = find_executable("lldb");
	char *dap = find_lldb_dap();
	printf("gdb: %s\n", gdb ? gdb : "unavailable");
	printf("lldb: %s\n", lldb ? lldb : "unavailable");
	printf("lldb-dap: %s\n", dap ? dap : "unavailable");
	free(gdb);
	free(lldb);
	free(dap);
}

int
main(int argc, char **argv)
{
	if (argc == 5 && strcmp(argv[1], "--emit-dwarf-assembly") == 0) {
		int mach_o;
		if (strcmp(argv[4], "mach-o") == 0) mach_o = 1;
		else if (strcmp(argv[4], "elf") == 0) mach_o = 0;
		else {
			fprintf(stderr, "vitte-dbg: unsupported object format for debug info: %s\n", argv[4]);
			return 2;
		}
		return vitte_emit_dwarf_line_unit(argv[2], argv[3], mach_o);
	}
	enum debugger_backend requested = BACKEND_AUTO;
	bool dap_mode = false;
	int index = 1;
	while (index < argc) {
		if (strcmp(argv[index], "--backend") == 0) {
			if (index + 1 >= argc) {
				fprintf(stderr, "vitte-dbg: --backend requires auto, gdb, or lldb\n");
				return 2;
			}
			if (parse_backend(argv[index + 1], &requested) < 0) {
				fprintf(stderr, "vitte-dbg: unsupported backend: %s\n", argv[index + 1]);
				return 2;
			}
			index += 2;
			continue;
		}
		if (strncmp(argv[index], "--backend=", 10) == 0) {
			if (parse_backend(argv[index] + 10, &requested) < 0) {
				fprintf(stderr, "vitte-dbg: unsupported backend: %s\n", argv[index] + 10);
				return 2;
			}
			++index;
			continue;
		}
		if (strcmp(argv[index], "--") == 0) {
			++index;
			break;
		}
		if (strcmp(argv[index], "--help") == 0 || strcmp(argv[index], "-h") == 0) {
			usage(stdout);
			return 0;
		}
		if (strcmp(argv[index], "--version") == 0 || strcmp(argv[index], "-V") == 0) {
			printf("vitte-dbg %s\n", VERSION);
			return 0;
		}
		if (strcmp(argv[index], "--list-backends") == 0) {
			print_backends();
			return 0;
		}
		if (strcmp(argv[index], "--dap") == 0) {
			dap_mode = true;
			++index;
			continue;
		}
		if (strcmp(argv[index], "--tui") == 0
				|| strcmp(argv[index], "--attach") == 0 || strcmp(argv[index], "--core") == 0) {
			fprintf(stderr, "vitte-dbg: %s is not implemented\n", argv[index]);
			return 2;
		}
		break;
	}
	if (dap_mode) {
		if (requested == BACKEND_GDB) {
			fputs("vitte-dbg: DAP mode currently requires the LLDB DAP adapter; GDB DAP is not supported\n", stderr);
			return 2;
		}
		char *adapter = find_lldb_dap();
		if (!adapter) {
			fputs("vitte-dbg: LLDB DAP adapter (lldb-dap) is not available; install LLDB with DAP support\n", stderr);
			return 1;
		}
		size_t forwarded = (size_t)(argc - index);
		char **child_argv = calloc(forwarded + 2, sizeof(*child_argv));
		if (!child_argv) {
			fprintf(stderr, "vitte-dbg: cannot allocate DAP adapter arguments: %s\n", strerror(errno));
			free(adapter);
			return 1;
		}
		child_argv[0] = adapter;
		for (size_t i = 0; i < forwarded; ++i) child_argv[i + 1] = argv[index + (int)i];
		fprintf(stderr, "vitte-dbg: DAP adapter=lldb (%s)\n", adapter);
		execv(adapter, child_argv);
		fprintf(stderr, "vitte-dbg: cannot start LLDB DAP adapter: %s\n", strerror(errno));
		free(child_argv);
		free(adapter);
		return 1;
	}
	if (index >= argc) {
		fprintf(stderr, "vitte-dbg: a readable executable path is required\n");
		usage(stderr);
		return 2;
	}
	const char *program = argv[index];
	if (!is_regular_readable_file(program)) {
		fprintf(stderr, "vitte-dbg: cannot read program '%s': %s\n",
				program, strerror(errno));
		return 1;
	}

	enum debugger_backend selected = requested;
#ifdef __APPLE__
	static const enum debugger_backend preferred[] = { BACKEND_LLDB, BACKEND_GDB };
#else
	static const enum debugger_backend preferred[] = { BACKEND_GDB, BACKEND_LLDB };
#endif
	char *debugger = NULL;
	if (requested == BACKEND_AUTO) {
		for (size_t i = 0; i < sizeof(preferred) / sizeof(preferred[0]); ++i) {
			const char *name = backend_name(preferred[i]);
			debugger = find_executable(name);
			if (debugger) {
				selected = preferred[i];
				break;
			}
		}
	} else {
		debugger = find_executable(backend_name(requested));
	}
	if (!debugger) {
		if (requested == BACKEND_AUTO) {
			fputs("vitte-dbg: neither gdb nor lldb is available in PATH\n", stderr);
		} else {
			fprintf(stderr, "vitte-dbg: requested backend '%s' is not available in PATH\n",
					backend_name(requested));
		}
		return 1;
	}

	size_t target_argc = (size_t)(argc - index);
	char **child_argv = calloc(target_argc + 3, sizeof(*child_argv));
	if (!child_argv) {
		fprintf(stderr, "vitte-dbg: cannot allocate backend arguments: %s\n", strerror(errno));
		free(debugger);
		return 1;
	}
	child_argv[0] = debugger;
	child_argv[1] = selected == BACKEND_GDB ? "--args" : "--";
	for (size_t i = 0; i < target_argc; ++i) {
		child_argv[i + 2] = argv[index + (int)i];
	}

	fprintf(stderr, "vitte-dbg: backend=%s (%s)\n", backend_name(selected), debugger);
	execv(debugger, child_argv);
	fprintf(stderr, "vitte-dbg: cannot start %s: %s\n", debugger, strerror(errno));
	free(child_argv);
	free(debugger);
	return 1;
}
