#define _POSIX_C_SOURCE 200809L

#include "line_info.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct debug_function {
	char *name;
	char *symbol;
	size_t index;
	bool ended;
};

static void
free_functions(struct debug_function *functions, size_t count)
{
	for (size_t i = 0; i < count; ++i) {
		free(functions[i].name);
		free(functions[i].symbol);
	}
	free(functions);
}

static char *
copy_span(const char *start, size_t length)
{
	if (length == SIZE_MAX) return NULL;
	char *copy = malloc(length + 1);
	if (!copy) return NULL;
	memcpy(copy, start, length);
	copy[length] = '\0';
	return copy;
}

static bool
valid_assembler_symbol(const char *symbol)
{
	if (!symbol || !*symbol) return false;
	for (const unsigned char *cursor = (const unsigned char *)symbol;
			*cursor; ++cursor) {
		if (!( (*cursor >= 'A' && *cursor <= 'Z')
				|| (*cursor >= 'a' && *cursor <= 'z')
				|| (*cursor >= '0' && *cursor <= '9')
				|| *cursor == '_' || *cursor == '.' || *cursor == '$')) {
			return false;
		}
	}
	return true;
}

static int
append_string(FILE *out, const char *value)
{
	if (fputs(".byte ", out) == EOF) return -1;
	const unsigned char *cursor = (const unsigned char *)value;
	if (*cursor == '\0') {
		if (fputs("0\n", out) == EOF) return -1;
		return 0;
	}
	while (*cursor) {
		if (fprintf(out, "%u, ", (unsigned)*cursor++) < 0) return -1;
	}
	return fputs("0\n", out) == EOF ? -1 : 0;
}

static int
emit_dwarf(FILE *out, const struct debug_function *functions, size_t count,
		int mach_o, const char *directory)
{
	if (mach_o) {
		if (fputs(".section __DWARF,__debug_abbrev,regular,debug\n", out) == EOF) return -1;
	} else if (fputs(".section .debug_abbrev,\"\",@progbits\n", out) == EOF) {
		return -1;
	}
	/* DWARF 4 CU abbreviation: name, compilation directory, line table. */
	if (fputs(".byte 1\n.uleb128 0x11\n.byte 1\n"
			".uleb128 0x03\n.uleb128 0x08\n"
			".uleb128 0x1b\n.uleb128 0x08\n"
			".uleb128 0x10\n.uleb128 0x17\n.byte 0, 0\n"
			".byte 2\n.uleb128 0x2e\n.byte 0\n"
			".uleb128 0x03\n.uleb128 0x08\n"
			".uleb128 0x11\n.uleb128 0x01\n"
			".uleb128 0x12\n.uleb128 0x07\n.byte 0, 0\n"
			".byte 0\n", out) == EOF) return -1;
	if (mach_o) {
		if (fputs(".section __DWARF,__debug_info,regular,debug\n", out) == EOF) return -1;
	} else if (fputs(".section .debug_info,\"\",@progbits\n", out) == EOF) {
		return -1;
	}
	if (fputs("L_vitte_dbg_info_start:\n"
			".long L_vitte_dbg_info_end-L_vitte_dbg_info_start-4\n"
			".short 4\n.long 0\n.byte 8\n.byte 1\n", out) == EOF
			|| append_string(out, "Vitte") < 0
			|| append_string(out, directory) < 0
			|| fputs(".long 0\n", out) == EOF) return -1;
	for (size_t i = 0; i < count; ++i) {
		if (!functions[i].ended || !functions[i].symbol || !functions[i].name) continue;
		if (fprintf(out, ".byte 2\n") < 0
				|| append_string(out, functions[i].name) < 0
				|| fprintf(out, ".quad %s\n.quad L_vitte_dbg_end_%zu-%s\n",
					functions[i].symbol, functions[i].index,
					functions[i].symbol) < 0) return -1;
	}
	if (fputs(".byte 0\nL_vitte_dbg_info_end:\n", out) == EOF) return -1;
	return 0;
}

int
vitte_emit_dwarf_line_unit(const char *input_path, const char *output_path,
		int mach_o)
{
	FILE *input = fopen(input_path, "r");
	if (!input) {
		fprintf(stderr, "vitte-dbg: cannot read generated assembly '%s': %s\n",
				input_path, strerror(errno));
		return 1;
	}
	FILE *output = fopen(output_path, "w");
	if (!output) {
		fprintf(stderr, "vitte-dbg: cannot write debug assembly '%s': %s\n",
				output_path, strerror(errno));
		fclose(input);
		return 1;
	}
	struct debug_function *functions = NULL;
	size_t count = 0;
	struct debug_function *current = NULL;
	char *line = NULL;
	size_t capacity = 0;
	ssize_t length;
	int status = 0;
	while ((length = getline(&line, &capacity, input)) >= 0) {
		const char *section = strstr(line, ".section");
		const char *text_section = strstr(line, "\".text.");
		if (section && text_section && section < text_section) {
			if (current && !current->ended) {
				fprintf(stderr, "vitte-dbg: malformed QBE assembly; function has no end marker\n");
				status = 1;
				break;
			}
			if (count == SIZE_MAX / sizeof(*functions)) {
				fprintf(stderr, "vitte-dbg: too many generated functions\n");
				status = 1;
				break;
			}
			struct debug_function *resized = realloc(functions,
					(count + 1) * sizeof(*functions));
			if (!resized) {
				fprintf(stderr, "vitte-dbg: cannot allocate function debug records\n");
				status = 1;
				break;
			}
			functions = resized;
			current = &functions[count];
			*current = (struct debug_function){ .index = count };
			++count;
		}
		if (current && !current->symbol) {
			char *trimmed = line;
			while (*trimmed == ' ' || *trimmed == '\t') ++trimmed;
			if (*trimmed && *trimmed != '.' && *trimmed != '#' && *trimmed != '/') {
				char *colon = strchr(trimmed, ':');
				if (colon) {
					char *tail = colon + 1;
					while (*tail == ' ' || *tail == '\t' || *tail == '\r' || *tail == '\n') ++tail;
					if (*tail == '\0') {
						char *symbol = copy_span(trimmed, (size_t)(colon - trimmed));
						if (!symbol || !valid_assembler_symbol(symbol)) {
							free(symbol);
						fprintf(stderr, "vitte-dbg: unsupported assembler function symbol in debug build\n");
							status = 1;
							break;
						}
						current->symbol = symbol;
					}
				}
			}
		}
		const char *end = strstr(line, "/* end function ");
		if (end && current) {
			const char *name = end + strlen("/* end function ");
			const char *finish = strstr(name, " */");
			if (!current->symbol || !finish) {
				fprintf(stderr, "vitte-dbg: malformed QBE function boundary in debug build\n");
				status = 1;
				break;
			}
			current->name = copy_span(name, (size_t)(finish - name));
			if (!current->name) {
				fprintf(stderr, "vitte-dbg: cannot allocate function name\n");
				status = 1;
				break;
			}
			if (fprintf(output, "L_vitte_dbg_end_%zu:\n", current->index) < 0) {
				status = 1;
				break;
			}
			current->ended = true;
			current = NULL;
		}
		if (fwrite(line, 1, (size_t)length, output) != (size_t)length) {
			fprintf(stderr, "vitte-dbg: failed while writing debug assembly\n");
			status = 1;
			break;
		}
	}
	if (!status && ferror(input)) {
		fprintf(stderr, "vitte-dbg: failed while reading generated assembly\n");
		status = 1;
	}
	if (!status && current) {
		fprintf(stderr, "vitte-dbg: malformed QBE assembly; function has no end marker\n");
		status = 1;
	}
	if (!status && count == 0) {
		fprintf(stderr, "vitte-dbg: QBE generated no named text functions for DWARF\n");
		status = 1;
	}
	char directory[PATH_MAX];
	if (!status && !getcwd(directory, sizeof(directory))) {
		fprintf(stderr, "vitte-dbg: cannot read current directory: %s\n", strerror(errno));
		status = 1;
	}
	if (!status && emit_dwarf(output, functions, count, mach_o, directory) < 0) {
		fprintf(stderr, "vitte-dbg: failed while writing DWARF compilation unit\n");
		status = 1;
	}
	free(line);
	free_functions(functions, count);
	if (fclose(input) != 0 && !status) status = 1;
	if (fclose(output) != 0 && !status) status = 1;
	return status;
}
