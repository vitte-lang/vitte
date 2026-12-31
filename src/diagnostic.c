// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "diagnostic.h"
#include "util.h"

struct diagnostic_item {
	enum diagnostic_phase phase;
	struct location location;
	const char *code;
	char *message;
};

static struct diagnostic_item *items;
static size_t item_count;
static size_t item_capacity;
static size_t max_errors;
static size_t suppressed_errors;
static size_t total_error_count;
static enum diagnostic_format output_format = DIAGNOSTIC_TEXT;
static int color_mode; /* 0 auto, 1 always, 2 never */
static bool color_explicit;

static const char *
source_path(struct location location)
{
	if (sources && location.file > 0 && (size_t)location.file <= nsources) {
		return sources[location.file];
	}
	return "<unknown>";
}

static const char *
phase_name(enum diagnostic_phase phase)
{
	switch (phase) {
	case DIAGNOSTIC_LEXER: return "lexer";
	case DIAGNOSTIC_PARSER: return "parser";
	case DIAGNOSTIC_SEMANTIC: return "semantic";
	case DIAGNOSTIC_DRIVER: return "driver";
	}
	return "compiler";
}

static const char *
code_for(enum diagnostic_phase phase, const char *message)
{
	if (phase == DIAGNOSTIC_LEXER) {
		if (strstr(message, "invalid UTF-8")) return "E0101";
		if (strstr(message, "unexpected character")) return "E0102";
		if (strstr(message, "unterminated string")) return "E0103";
		if (strstr(message, "invalid string escape")) return "E0104";
		if (strstr(message, "numeric literal out of range")) return "E0105";
		if (strstr(message, "indentation") || strstr(message, "dedentation")
				|| strstr(message, "tabs are not allowed")) return "E0106";
		if (strstr(message, "import path")) return "E0107";
		if (strstr(message, "numeric") || strstr(message, "digits")
				|| strstr(message, "base-") || strstr(message, "exponent")) return "E0108";
		return "E0199";
	}
	if (phase == DIAGNOSTIC_PARSER) {
		if (strstr(message, "unexpected indentation")
				|| strstr(message, "unexpected dedentation")) return "E0202";
		if (strstr(message, "expected") || strstr(message, "syntax error")) {
			return "E0201";
		}
		return "E0299";
	}
	if (phase == DIAGNOSTIC_SEMANTIC) {
		if (strstr(message, "Unknown object") || strstr(message, "Unknown type")) {
			return "E0501";
		}
		if (strstr(message, "Duplicate") || strstr(message, "duplicate")) {
			return "E0502";
		}
		if (strstr(message, "nullable pointer") || strstr(message, "null pointer")) {
			return "E0701";
		}
		if (strstr(message, "read-only pointer")) return "E0702";
		if (strstr(message, "assignable") || strstr(message, "incompatible")
				|| strstr(message, "Cannot promote")
				|| strstr(message, "Cannot assign")
				|| strstr(message, "Cannot return")) return "E0401";
		if (strstr(message, "module") || strstr(message, "package")) {
			return "E0801";
		}
		return "E0300";
	}
	if (strstr(message, "Unable to open") && strstr(message, "reading")) return "E1401";
	if (strstr(message, "Unable to open") && strstr(message, "writing")) return "E1402";
	if (strstr(message, "Unable to write")) return "E1405";
	if (strstr(message, "Unsupported or unrecognized target")) return "E1403";
	if (strstr(message, "module contains no declarations")) return "E1404";
	return "E1400";
}

const char *
diagnostic_code_for(enum diagnostic_phase phase, const char *message_template)
{
	return code_for(phase, message_template ? message_template : "");
}

bool
diagnostic_set_format(const char *format)
{
	if (!format || strcmp(format, "text") == 0) {
		output_format = DIAGNOSTIC_TEXT;
	} else if (strcmp(format, "simple") == 0) {
		output_format = DIAGNOSTIC_SIMPLE;
	} else if (strcmp(format, "json") == 0) {
		output_format = DIAGNOSTIC_JSON;
	} else if (strcmp(format, "jsonl") == 0) {
		output_format = DIAGNOSTIC_JSONL;
	} else if (strcmp(format, "sarif") == 0) {
		output_format = DIAGNOSTIC_SARIF;
	} else {
		return false;
	}
	return true;
}

bool
diagnostic_set_color(const char *color)
{
	if (!color || strcmp(color, "auto") == 0) color_mode = 0;
	else if (strcmp(color, "always") == 0) color_mode = 1;
	else if (strcmp(color, "never") == 0) color_mode = 2;
	else return false;
	color_explicit = color && strcmp(color, "auto") != 0;
	return true;
}

bool
diagnostic_set_max_errors(size_t limit)
{
	if (limit == 0) return false;
	max_errors = limit;
	return true;
}

bool
diagnostic_color_enabled(void)
{
	if (color_explicit) return color_mode == 1;
	const char *no_color = getenv("NO_COLOR");
	if (no_color && *no_color) return false;
	const char *override = getenv("VITTEC_COLOR");
	if (override && (strcmp(override, "0") == 0
			|| strcmp(override, "never") == 0)) return false;
	if (override && (strcmp(override, "1") == 0
			|| strcmp(override, "always") == 0)) return true;
	if (color_mode == 2) return false;
	const char *term = getenv("TERM");
	return isatty(fileno(stderr)) && (!term || strcmp(term, "dumb") != 0);
}

static char *
format_message(const char *format, va_list arguments)
{
	va_list copy;
	va_copy(copy, arguments);
	int length = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	if (length < 0) return NULL;
	char *message = xcalloc((size_t)length + 1, 1);
	(void)vsnprintf(message, (size_t)length + 1, format, arguments);
	return message;
}

void
diagnostic_vemitf(enum diagnostic_phase phase, struct location location,
	const char *format, va_list arguments)
{
	char *message = format_message(format, arguments);
	if (!message) {
		(void)fputs("fatal: unable to allocate diagnostic message\n", stderr);
		return;
	}
	diagnostic_emit_coded_message(phase, location, code_for(phase, format), message);
	free(message);
}

void
diagnostic_emitf(enum diagnostic_phase phase, struct location location,
	const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	diagnostic_vemitf(phase, location, format, arguments);
	va_end(arguments);
}

void
diagnostic_emit_coded_message(enum diagnostic_phase phase,
	struct location location, const char *code, const char *message)
{
	if (max_errors && item_count >= max_errors) {
		++suppressed_errors;
		if (total_error_count != SIZE_MAX) ++total_error_count;
		return;
	}
	if (item_count == item_capacity) {
		size_t capacity = item_capacity ? item_capacity * 2 : 8;
		if (capacity < item_capacity || capacity > SIZE_MAX / sizeof(*items)) {
			++suppressed_errors;
			return;
		}
		items = xrealloc(items, capacity * sizeof(*items));
		item_capacity = capacity;
	}
	char *copy = xstrdup(message ? message : "compiler error");
	items[item_count++] = (struct diagnostic_item){
		.phase = phase,
		.location = location,
		.code = code ? code : code_for(phase, copy),
		.message = copy,
	};
	if (total_error_count != SIZE_MAX) ++total_error_count;
}

void
diagnostic_emit_message(enum diagnostic_phase phase, struct location location,
	const char *message)
{
	diagnostic_emit_coded_message(phase, location, NULL, message);
}

static void
json_string(FILE *stream, const char *value)
{
	fputc('"', stream);
	for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
		switch (*p) {
		case '"': fputs("\\\"", stream); break;
		case '\\': fputs("\\\\", stream); break;
		case '\b': fputs("\\b", stream); break;
		case '\f': fputs("\\f", stream); break;
		case '\n': fputs("\\n", stream); break;
		case '\r': fputs("\\r", stream); break;
		case '\t': fputs("\\t", stream); break;
		default:
			if (*p < 0x20) fprintf(stream, "\\u%04x", *p);
			else fputc(*p, stream);
		}
	}
	fputc('"', stream);
}

static void
emit_json(void)
{
	fputs("{\"schemaVersion\":1,\"diagnostics\":[", stderr);
	for (size_t i = 0; i < item_count; ++i) {
		const struct diagnostic_item *item = &items[i];
		if (i) fputc(',', stderr);
		fputs("{\"code\":", stderr); json_string(stderr, item->code);
		fputs(",\"severity\":\"error\",\"category\":", stderr);
		json_string(stderr, phase_name(item->phase));
		fputs(",\"message\":", stderr); json_string(stderr, item->message);
		fputs(",\"file\":", stderr); json_string(stderr, source_path(item->location));
		fprintf(stderr,
			",\"range\":{\"start\":{\"line\":%d,\"column\":%d},"
			"\"end\":{\"line\":%d,\"column\":%d}},\"notes\":[],"
			"\"suggestions\":[]}",
			item->location.lineno, item->location.colno,
			item->location.lineno, item->location.colno);
	}
	fputs("]", stderr);
	if (suppressed_errors) fprintf(stderr, ",\"suppressedCount\":%" PRIuMAX, (uintmax_t)suppressed_errors);
	fputs("}\n", stderr);
}

static void
emit_jsonl(void)
{
	for (size_t i = 0; i < item_count; ++i) {
		const struct diagnostic_item *item = &items[i];
		fputs("{\"code\":", stderr); json_string(stderr, item->code);
		fputs(",\"severity\":\"error\",\"category\":", stderr);
		json_string(stderr, phase_name(item->phase));
		fputs(",\"message\":", stderr); json_string(stderr, item->message);
		fputs(",\"file\":", stderr); json_string(stderr, source_path(item->location));
		fprintf(stderr,
			",\"range\":{\"start\":{\"line\":%d,\"column\":%d},"
			"\"end\":{\"line\":%d,\"column\":%d}}}\n",
			item->location.lineno, item->location.colno,
			item->location.lineno, item->location.colno);
	}
	if (suppressed_errors) {
		fprintf(stderr, "{\"code\":\"E0002\",\"severity\":\"note\","
			"\"message\":\"%" PRIuMAX " additional error(s) suppressed\"}\n",
			(uintmax_t)suppressed_errors);
	}
}

static bool
code_seen_before(size_t index)
{
	for (size_t i = 0; i < index; ++i) {
		if (strcmp(items[i].code, items[index].code) == 0) return true;
	}
	return false;
}

static void
emit_sarif(void)
{
	fputs("{\"version\":\"2.1.0\","
		"\"$schema\":\"https://json.schemastore.org/sarif-2.1.0.json\","
		"\"runs\":[{\"tool\":{\"driver\":{\"name\":\"vitte\","
		"\"rules\":[", stderr);
	bool comma = false;
	for (size_t i = 0; i < item_count; ++i) {
		if (code_seen_before(i)) continue;
		if (comma) fputc(',', stderr);
		fputs("{\"id\":", stderr); json_string(stderr, items[i].code);
		fputs(",\"shortDescription\":{\"text\":", stderr);
		const char *description = diagnostic_explain(items[i].code);
		json_string(stderr, description ? description : items[i].message);
		fputs("}}", stderr);
		comma = true;
	}
	fputs("]}},\"results\":[", stderr);
	for (size_t i = 0; i < item_count; ++i) {
		const struct diagnostic_item *item = &items[i];
		if (i) fputc(',', stderr);
		fputs("{\"ruleId\":", stderr); json_string(stderr, item->code);
		fputs(",\"level\":\"error\",\"message\":{\"text\":", stderr);
		json_string(stderr, item->message);
		fputs("}", stderr);
		if (item->location.file > 0 && item->location.lineno > 0) {
			fputs(",\"locations\":[{\"physicalLocation\":{\"artifactLocation\":{\"uri\":",
				stderr);
			json_string(stderr, source_path(item->location));
			fprintf(stderr,
				"},\"region\":{\"startLine\":%d,\"startColumn\":%d}}}]",
				item->location.lineno, item->location.colno);
		}
		fputc('}', stderr);
	}
	fputs("]", stderr);
	if (suppressed_errors) {
		fprintf(stderr,
			",\"invocations\":[{\"toolExecutionNotifications\":[{"
			"\"level\":\"warning\",\"message\":{\"text\":\"%" PRIuMAX " additional error(s) suppressed\"}}]}]",
			(uintmax_t)suppressed_errors);
	}
	fputs("}]}\n", stderr);
}

void
diagnostic_flush(void)
{
	if (!item_count && !suppressed_errors) return;
	if (output_format == DIAGNOSTIC_JSON) {
		emit_json();
	} else if (output_format == DIAGNOSTIC_JSONL) {
		emit_jsonl();
	} else if (output_format == DIAGNOSTIC_SARIF) {
		emit_sarif();
	} else {
		for (size_t i = 0; i < item_count; ++i) {
			const struct diagnostic_item *item = &items[i];
			const char *path = source_path(item->location);
			if (item->phase == DIAGNOSTIC_DRIVER || item->location.lineno <= 0) {
				fprintf(stderr, "error[%s]: %s\n", item->code, item->message);
				continue;
			}
			if (output_format == DIAGNOSTIC_SIMPLE) {
				fprintf(stderr, "%s:%d:%d: error[%s]: %s\n", path,
					item->location.lineno, item->location.colno,
					item->code, item->message);
				continue;
			}
			if (diagnostic_color_enabled()) {
				fprintf(stderr, "error[\033[31m%s\033[0m]: %s\n --> %s:%d:%d\n",
					item->code, item->message, path,
					item->location.lineno, item->location.colno);
			} else {
				fprintf(stderr, "error[%s]: %s\n --> %s:%d:%d\n",
					item->code, item->message, path,
					item->location.lineno, item->location.colno);
			}
			errline(item->location);
		}
	}
	if (suppressed_errors && (output_format == DIAGNOSTIC_TEXT
			|| output_format == DIAGNOSTIC_SIMPLE)) {
		fprintf(stderr, "error[E0002]: diagnostic limit reached; %" PRIuMAX " additional error(s) suppressed\n",
			(uintmax_t)suppressed_errors);
	}
	for (size_t i = 0; i < item_count; ++i) free(items[i].message);
	free(items);
	items = NULL;
	item_count = item_capacity = suppressed_errors = 0;
}

size_t
diagnostic_total_count(void)
{
	return total_error_count;
}

const char *
diagnostic_explain(const char *code)
{
	if (strcmp(code, "E0001") == 0) return "internal compiler error";
	if (strcmp(code, "E0002") == 0) return "diagnostic limit reached";
	if (strcmp(code, "E0101") == 0) return "source contains invalid UTF-8";
	if (strcmp(code, "E0102") == 0) return "the lexer found an unsupported character";
	if (strcmp(code, "E0103") == 0) return "a string literal is not terminated";
	if (strcmp(code, "E0104") == 0) return "the string contains an unsupported escape";
	if (strcmp(code, "E0105") == 0) return "a numeric literal is outside its supported range";
	if (strcmp(code, "E0106") == 0) return "indentation does not follow Vitte's four-space layout";
	if (strcmp(code, "E0107") == 0) return "an import directive has an invalid or unterminated path";
	if (strcmp(code, "E0108") == 0) return "a numeric literal has invalid digits, suffix, or exponent";
	if (strcmp(code, "E0199") == 0) return "other lexical error; see the diagnostic message";
	if (strcmp(code, "E0201") == 0) return "the parser expected a different token";
	if (strcmp(code, "E0202") == 0) return "indentation is invalid at this syntax location";
	if (strcmp(code, "E0299") == 0) return "other parser error; see the diagnostic message";
	if (strcmp(code, "E0300") == 0) return "semantic analysis rejected this program";
	if (strcmp(code, "E0401") == 0) return "the source and destination types are incompatible";
	if (strcmp(code, "E0501") == 0) return "a referenced symbol is not in scope";
	if (strcmp(code, "E0502") == 0) return "a symbol is declared more than once";
	if (strcmp(code, "E0701") == 0) return "a nullable pointer cannot be dereferenced without a non-null proof";
	if (strcmp(code, "E0702") == 0) return "a read-only pointer cannot be written through";
	if (strcmp(code, "E0801") == 0) return "a requested module or package could not be resolved";
	if (strcmp(code, "E1400") == 0) return "invalid compiler command-line usage";
	if (strcmp(code, "E1401") == 0) return "an input path could not be opened";
	if (strcmp(code, "E1402") == 0) return "an output path could not be opened";
	if (strcmp(code, "E1403") == 0) return "the requested compiler target is unsupported";
	if (strcmp(code, "E1404") == 0) return "the module contains no declarations";
	if (strcmp(code, "E1405") == 0) return "the compiler could not write its output";
	return NULL;
}
