#ifndef VITTEC_DIAGNOSTIC_H
#define VITTEC_DIAGNOSTIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>
#include "lex.h"

enum diagnostic_phase {
	DIAGNOSTIC_LEXER,
	DIAGNOSTIC_PARSER,
	DIAGNOSTIC_SEMANTIC,
	DIAGNOSTIC_DRIVER,
};

enum diagnostic_format {
	DIAGNOSTIC_TEXT,
	DIAGNOSTIC_SIMPLE,
	DIAGNOSTIC_JSON,
	DIAGNOSTIC_JSONL,
	DIAGNOSTIC_SARIF,
};

bool diagnostic_set_format(const char *format);
bool diagnostic_set_color(const char *color);
bool diagnostic_set_max_errors(size_t limit);
bool diagnostic_color_enabled(void);
const char *diagnostic_code_for(enum diagnostic_phase phase,
	const char *message_template);
void diagnostic_emit_message(enum diagnostic_phase phase,
	struct location location, const char *message);
void diagnostic_emit_coded_message(enum diagnostic_phase phase,
	struct location location, const char *code, const char *message);
void diagnostic_emitf(enum diagnostic_phase phase,
	struct location location, const char *format, ...);
void diagnostic_vemitf(enum diagnostic_phase phase,
	struct location location, const char *format, va_list arguments);
void diagnostic_flush(void);
const char *diagnostic_explain(const char *code);

#endif
