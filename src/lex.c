// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>
#include "diagnostic.h"
#include "lex.h"
#include "profile_metrics.h"
#include "util.h"

static const char *tokens[] = {
	[T_AS]="as",
	[T_AND]="and", [T_BREAK]="break", [T_CONST]="const",
	[T_CONTINUE]="continue", [T_ELIF]="elif", [T_ELSE]="else",
	[T_EXTERN]="extern", [T_FALSE]="false", [T_FOR]="for", [T_IF]="if",
	[T_IN]="in", [T_MUT]="mut", [T_NOT]="not", [T_OR]="or",
	[T_PRINTLN]="println", [T_PRINTN]="printn", [T_PROC]="proc",
	[T_STRUCT]="struct",
	[T_RETURN]="return", [T_TRUE]="true", [T_WHILE]="while",
	[T_ARROW]="->", [T_COLON]=":", [T_COMMA]=",", [T_DIV]="/",
	[T_DIVEQ]="/=", [T_DOT]=".", [T_DOUBLE_DOT]="..", [T_EQUAL]="=",
	[T_GREATER]=">", [T_GREATEREQ]=">=", [T_LBRACKET]="[",
	[T_LEQUAL]="==", [T_LESS]="<", [T_LESSEQ]="<=",
	[T_LPAREN]="(", [T_MINUS]="-", [T_MINUSEQ]="-=", [T_MODEQ]="%=",
	[T_MODULO]="%", [T_NEQUAL]="!=", [T_PLUS]="+", [T_PLUSEQ]="+=",
	[T_RBRACKET]="]", [T_RPAREN]=")", [T_TIMES]="*",
	[T_TIMESEQ]="*=", [T_NEWLINE]="newline", [T_INDENT]="indent",
	[T_AMPERSAND]="&", [T_QUESTION]="?",
	[T_ALLOC]="alloc", [T_FREE]="free", [T_NULL]="null",
	[T_DEDENT]="dedent", [T_IMPORT]="#import",
	[T_NAME]="identifier", [T_LITERAL]="literal",
	[T_RESERVED]="reserved keyword", [T_EOF]="end of file",
	[T_NONE]="no token",
};

static const char *const reserved_keywords[] = {
	"abort", "align", "alloc", "append", "assert", "bool",
	"case", "def", "defer", "delete", "done", "enum", "export",
	"f32", "f64", "fn", "free", "i16", "i32", "i64", "i8",
	"insert", "int", "is", "len", "let", "match", "never", "nomem",
	"null", "nullable", "opaque", "rune", "static",
	"str", "switch", "type", "u16", "u32", "u64", "u8", "uint",
	"uintptr", "union", "use", "vaarg", "vaend", "valist", "vastart",
	"void", "yield", "_",
};

static bool
is_reserved_keyword(const char *word)
{
	for (size_t i = 0; i < sizeof(reserved_keywords) / sizeof(reserved_keywords[0]); ++i) {
		if (strcmp(word, reserved_keywords[i]) == 0) {
			return true;
		}
	}
	return false;
}

FORMAT(3, 4) static void
lex_error(struct lexer *lexer, struct location loc, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	diagnostic_vemitf(DIAGNOSTIC_LEXER, loc, fmt, ap);
	va_end(ap);
	if (lexer && lexer->tolerant) return;
	diagnostic_flush();
	exit(EXIT_LEX);
}

void
lex_init(struct lexer *lexer, FILE *in, int file, struct intern_table *itbl)
{
	*lexer = (struct lexer){ .in = in, .itbl = itbl,
		.loc = { .file = file, .lineno = 1, .colno = 1 },
		.indents = {0}, .nindents = 1, .at_bol = true };
}

void
lex_init_tolerant(struct lexer *lexer, FILE *in, int file,
	struct intern_table *itbl)
{
	lex_init(lexer, in, file, itbl);
	lexer->tolerant = true;
}

void
lex_init_formatter(struct lexer *lexer, FILE *in, int file,
	struct intern_table *itbl)
{
	lex_init(lexer, in, file, itbl);
	lexer->formatter_indentation = true;
}

void
lex_finish(struct lexer *lexer)
{
	fclose(lexer->in);
	free(lexer->buf);
}

static uint32_t
peek(struct lexer *lexer, size_t index)
{
	assert(index < sizeof(lexer->c) / sizeof(lexer->c[0]));
	while (lexer->nlook <= index) {
		uint32_t c = utf8_get(lexer->in);
		if (c == UTF8_INVALID) {
			lex_error(lexer, lexer->loc, "invalid UTF-8");
			c = 0xfffd;
		}
		lexer->c[lexer->nlook++] = c;
	}
	return lexer->c[index];
}

static uint32_t
take(struct lexer *lexer)
{
	uint32_t c = peek(lexer, 0);
	for (size_t i = 1; i < lexer->nlook; i++) lexer->c[i - 1] = lexer->c[i];
	lexer->nlook--;
	if (c != C_EOF) {
		char encoded[UTF8_MAX_SIZE];
		lexer->byte_offset += utf8_encode(encoded, c);
	}
	if (c == '\n') { lexer->loc.lineno++; lexer->loc.colno = 1; }
	else if (c == '\t') lexer->loc.colno = ((lexer->loc.colno - 1) / 8 + 1) * 8 + 1;
	else if (c != C_EOF) lexer->loc.colno++;
	return c;
}

static void
newline(struct lexer *lexer)
{
	if (take(lexer) == '\r') {
		if (peek(lexer, 0) == '\n') take(lexer);
		else { lexer->loc.lineno++; lexer->loc.colno = 1; }
	}
}

static bool
import_ahead(struct lexer *lexer)
{
	static const char directive[] = "#import";
	for (size_t i = 0; i < sizeof(directive) - 1; ++i) {
		if (peek(lexer, i) != (unsigned char)directive[i]) {
			return false;
		}
	}
	uint32_t next = peek(lexer, sizeof(directive) - 1);
	bool identifier_char = (next >= 'a' && next <= 'z')
		|| (next >= 'A' && next <= 'Z')
		|| (next >= '0' && next <= '9') || next == '_';
	return !identifier_char;
}

static void
skip_comment(struct lexer *lexer)
{
	while (peek(lexer, 0) != C_EOF && peek(lexer, 0) != '\n'
			&& peek(lexer, 0) != '\r') {
		take(lexer);
	}
}

static void
emit_token_state(struct lexer *lexer, struct token *out)
{
	out->source_end = lexer->byte_offset;
	if (out->token != T_NEWLINE && out->token != T_INDENT
			&& out->token != T_DEDENT && out->token != T_EOF) {
		lexer->line_has_tokens = true;
	}
	switch (out->token) {
	case T_LPAREN: case T_LBRACKET:
		if (lexer->ndelimiters ==
				sizeof(lexer->delimiters) / sizeof(lexer->delimiters[0])) {
			lex_error(lexer, out->loc, "maximum expression nesting exceeded");
			break;
		}
		lexer->delimiters[lexer->ndelimiters++] = out->token;
		break;
	case T_RPAREN:
		if (lexer->ndelimiters &&
				lexer->delimiters[lexer->ndelimiters - 1] == T_LPAREN) {
			lexer->ndelimiters--;
		}
		break;
	case T_RBRACKET:
		if (lexer->ndelimiters &&
				lexer->delimiters[lexer->ndelimiters - 1] == T_LBRACKET) {
			lexer->ndelimiters--;
		}
		break;
	case T_NEWLINE: case T_INDENT: case T_DEDENT: case T_EOF:
		break;
	default:
		break;
	}
}

/* Prepare one physical line and emit its indentation change, if any. */
static bool
prepare_line(struct lexer *lexer, struct token *out)
{
	while (lexer->at_bol) {
		out->source_start = lexer->byte_offset;
		out->loc = lexer->loc;
		size_t indent = 0;
		bool has_tab = false;
		while (peek(lexer, 0) == ' ' || peek(lexer, 0) == '\t') {
			if (peek(lexer, 0) == '\t') {
				has_tab = true;
				indent = lexer->formatter_indentation
					? ((indent / 4) + 1) * 4 : indent + 1;
			} else {
				indent++;
			}
			take(lexer);
		}

		uint32_t c = peek(lexer, 0);
		if (c == '\n' || c == '\r') {
			newline(lexer);
			continue;
		}
		if (c == C_EOF) {
			lexer->at_bol = false;
			if (lexer->nindents > 1) {
				lexer->pending_dedents = lexer->nindents - 2;
				lexer->nindents = 1;
				lexer->layout_loc = lexer->loc;
				out->loc = lexer->loc;
				out->token = T_DEDENT;
				out->source_start = out->source_end = lexer->byte_offset;
				return true;
			}
			out->loc = lexer->loc;
			out->token = T_EOF;
			out->source_start = out->source_end = lexer->byte_offset;
			return true;
		}
		if (c == '#' && !import_ahead(lexer)) {
			skip_comment(lexer);
			if (peek(lexer, 0) == '\n' || peek(lexer, 0) == '\r') {
				newline(lexer);
			}
			continue;
		}

		if (lexer->ndelimiters == 0) {
			if (has_tab && !lexer->formatter_indentation && !lexer->tolerant) {
				lex_error(lexer, out->loc,
					"tabs are not allowed in indentation; use four spaces");
			}
			if (!lexer->formatter_indentation && !lexer->tolerant
					&& indent % 4 != 0) {
				lex_error(lexer, out->loc,
					"indentation must use multiples of four spaces");
			}
			size_t current = lexer->indents[lexer->nindents - 1];
			if (indent > current) {
				if (lexer->nindents ==
						sizeof(lexer->indents) / sizeof(lexer->indents[0])) {
					lex_error(lexer, out->loc,
						"maximum indentation nesting exceeded");
					lexer->at_bol = false;
					return false;
				}
				if (!lexer->formatter_indentation && !lexer->tolerant
						&& indent != current + 4) {
					lex_error(lexer, out->loc,
						"unexpected indentation; indent blocks by four spaces");
				}
				lexer->indents[lexer->nindents++] = indent;
				lexer->at_bol = false;
				out->token = T_INDENT;
				out->source_start = out->source_end = lexer->byte_offset;
				return true;
			}
			if (indent < current) {
				size_t target = lexer->nindents;
				for (size_t i = 0; i < lexer->nindents; ++i) {
					if (lexer->indents[i] <= indent
							&& (target == lexer->nindents
								|| lexer->indents[i] > lexer->indents[target]))
						target = i;
				}
				if (target == lexer->nindents || lexer->indents[target] != indent) {
					lex_error(lexer, out->loc,
						"dedentation does not match an earlier indentation level");
					if (target == lexer->nindents) target = 0;
					if (lexer->tolerant) lexer->discard_line = true;
				}
				lexer->pending_dedents = lexer->nindents - target - 2;
				lexer->nindents = target + 1;
				lexer->layout_loc = out->loc;
				lexer->at_bol = false;
				out->token = T_DEDENT;
				out->source_start = out->source_end = lexer->byte_offset;
				return true;
			}
		}
		lexer->at_bol = false;
		return false;
	}
	return false;
}

static void
append(struct lexer *lexer, uint32_t c)
{
	char buf[UTF8_MAX_SIZE];
	size_t len = utf8_encode(buf, c);
	append_buffer(&lexer->buf, &lexer->buflen, &lexer->bufsz, buf, len);
}

static const char *
terminate(struct lexer *lexer)
{
	append(lexer, 0);
	lexer->buflen--;
	return lexer->buf;
}

static bool digit(uint32_t c) { return c >= '0' && c <= '9'; }
static bool letter(uint32_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }

static unsigned
digit_value(uint32_t c)
{
	if (c >= '0' && c <= '9') return (unsigned)(c - '0');
	if (c >= 'a' && c <= 'f') return (unsigned)(c - 'a') + 10;
	if (c >= 'A' && c <= 'F') return (unsigned)(c - 'A') + 10;
	return UINT_MAX;
}

static void
number(struct lexer *lexer, struct token *out)
{
	lexer->buflen = 0;
	unsigned base = 10;
	bool floating = false;
	if (peek(lexer, 0) == '0') {
		uint32_t marker = peek(lexer, 1);
		if (marker == 'x' || marker == 'X'
				|| marker == 'b' || marker == 'B'
				|| marker == 'o' || marker == 'O') {
			take(lexer);
			take(lexer);
			base = marker == 'x' || marker == 'X' ? 16
				: marker == 'b' || marker == 'B' ? 2 : 8;
			size_t digits = 0;
			while (digit_value(peek(lexer, 0)) < base) {
				append(lexer, take(lexer));
				digits++;
			}
			if (digits == 0) {
				lex_error(lexer, out->loc,
					"expected base-%u digits after integer prefix", base);
			}
			if (digit(peek(lexer, 0)) && digit_value(peek(lexer, 0)) >= base) {
				lex_error(lexer, out->loc,
					"invalid digit in base-%u integer literal", base);
				if (lexer->tolerant)
					while (digit(peek(lexer, 0)) || letter(peek(lexer, 0))) take(lexer);
			}
			if (letter(peek(lexer, 0))) {
				lex_error(lexer, out->loc, "invalid numeric suffix or base digit");
				if (lexer->tolerant)
					while (digit(peek(lexer, 0)) || letter(peek(lexer, 0))) take(lexer);
			}
		} else {
			while (digit(peek(lexer, 0))) append(lexer, take(lexer));
		}
	} else {
		while (digit(peek(lexer, 0))) append(lexer, take(lexer));
	}
	if (base == 10 && peek(lexer, 0) == '.' && digit(peek(lexer, 1))) {
		floating = true;
		append(lexer, take(lexer));
		while (digit(peek(lexer, 0))) append(lexer, take(lexer));
	}
	if (base == 10 && (peek(lexer, 0) == 'e' || peek(lexer, 0) == 'E')) {
		floating = true;
		append(lexer, take(lexer));
		if (peek(lexer, 0) == '+' || peek(lexer, 0) == '-') append(lexer, take(lexer));
		if (!digit(peek(lexer, 0)))
			lex_error(lexer, out->loc, "expected exponent digits");
		while (digit(peek(lexer, 0))) append(lexer, take(lexer));
	}
	if (letter(peek(lexer, 0))) {
		lex_error(lexer, out->loc, "invalid numeric suffix or base prefix");
		if (lexer->tolerant)
			while (digit(peek(lexer, 0)) || letter(peek(lexer, 0))) take(lexer);
	}
	terminate(lexer);
	errno = 0;
	out->token = T_LITERAL;
	if (floating) {
		out->storage = STORAGE_FCONST;
		out->fval = strtod(lexer->buf, NULL);
	} else {
		out->uval = strtoumax(lexer->buf, NULL, base);
		out->storage = out->uval > INT64_MAX ? STORAGE_U64 : STORAGE_ICONST;
	}
	if (errno == ERANGE && !(floating && out->fval != 0.0 && isfinite(out->fval))) {
		lex_error(lexer, out->loc, "numeric literal out of range");
	}
}

static void
string(struct lexer *lexer, struct token *out)
{
	take(lexer);
	lexer->buflen = 0;
	bool stop_after_escape = false;
	for (;;) {
		uint32_t c = peek(lexer, 0);
		if (c == C_EOF || c == '\n' || c == '\r') {
			lex_error(lexer, out->loc, "unterminated string");
			break;
		}
		c = take(lexer);
		if (c == '"') break;
		if (c == '\\') {
			if (peek(lexer, 0) == C_EOF || peek(lexer, 0) == '\n'
					|| peek(lexer, 0) == '\r') {
				lex_error(lexer, out->loc, "unterminated string escape");
				break;
			}
			c = take(lexer);
			switch (c) {
			case 'n': c = '\n'; break;
			case 'r': c = '\r'; break;
			case 't': c = '\t'; break;
			case '0': c = 0; break;
			case '\\': case '"': break;
			case 'x': {
				uint32_t high_char = peek(lexer, 0);
				unsigned high = digit_value(high_char);
				if (high_char != C_EOF && high_char != '\n' && high_char != '\r')
					take(lexer);
				uint32_t low_char = peek(lexer, 0);
				unsigned low = digit_value(low_char);
				if (low_char != C_EOF && low_char != '\n' && low_char != '\r')
					take(lexer);
				if (high > 15 || low > 15) {
					lex_error(lexer, out->loc,
						"\\x escape requires exactly two hexadecimal digits");
					if (lexer->tolerant) {
						c = '?';
						stop_after_escape = low_char == C_EOF
							|| low_char == '\n' || low_char == '\r';
					}
					else c = high * 16 + low;
				} else {
					c = high * 16 + low;
				}
				break;
			}
			default:
				lex_error(lexer, out->loc, "invalid string escape");
				if (lexer->tolerant) c = 0xfffd;
				break;
			}
		}
		append(lexer, c);
		if (stop_after_escape) break;
	}
	out->token = T_LITERAL;
	out->storage = STORAGE_STRING;
	out->string.value = terminate(lexer);
	out->string.len = lexer->buflen;
}

static enum lexical_token
lex_next(struct lexer *lexer, struct token *out)
{
	if (lexer->nun) { *out = lexer->un[--lexer->nun]; return out->token; }
	*out = (struct token){0};
	for (;;) {
		if (lexer->pending_dedents) {
			lexer->pending_dedents--;
			out->loc = lexer->layout_loc;
			out->source_start = out->source_end = lexer->byte_offset;
			return out->token = T_DEDENT;
		}
		if (lexer->discard_line) {
			while (peek(lexer, 0) != C_EOF && peek(lexer, 0) != '\n'
					&& peek(lexer, 0) != '\r') take(lexer);
			lexer->discard_line = false;
			lexer->line_has_tokens = false;
			if (peek(lexer, 0) == '\n' || peek(lexer, 0) == '\r') {
				out->loc = lexer->loc;
				out->source_start = lexer->byte_offset;
				newline(lexer);
				out->source_end = lexer->byte_offset;
				lexer->at_bol = true;
				return out->token = T_NEWLINE;
			}
		}
		if (prepare_line(lexer, out)) {
			return out->token;
		}
		uint32_t c = peek(lexer, 0);
		if (c == ' ' || c == '\t') { take(lexer); continue; }
		out->loc = lexer->loc;
		if (c == C_EOF) {
			if (lexer->tolerant) lexer->ndelimiters = 0;
			if (lexer->line_has_tokens && !lexer->eof_newline_emitted
					&& lexer->ndelimiters == 0) {
				lexer->line_has_tokens = false;
				lexer->eof_newline_emitted = true;
				lexer->at_bol = true;
				out->source_start = out->source_end = lexer->byte_offset;
				return out->token = T_NEWLINE;
			}
			if (lexer->nindents > 1) {
				lexer->pending_dedents = lexer->nindents - 2;
				lexer->nindents = 1;
				lexer->layout_loc = out->loc;
				out->source_start = out->source_end = lexer->byte_offset;
				return out->token = T_DEDENT;
			}
			out->source_start = out->source_end = lexer->byte_offset;
			return out->token = T_EOF;
		}
		if (c == '\n' || c == '\r') {
			out->source_start = lexer->byte_offset;
			newline(lexer);
			out->source_end = lexer->byte_offset;
			lexer->at_bol = true;
			if (lexer->ndelimiters == 0 && lexer->line_has_tokens) {
				lexer->line_has_tokens = false;
				out->token = T_NEWLINE;
				return out->token;
			}
			continue;
		}
		out->source_start = lexer->byte_offset;
		if (c != '#') break;
		take(lexer);
		lexer->buflen = 0;
		while (letter(peek(lexer, 0)) || digit(peek(lexer, 0))) append(lexer, take(lexer));
		if (strcmp(terminate(lexer), "import") == 0) {
			while (peek(lexer, 0) == ' ' || peek(lexer, 0) == '\t') take(lexer);
			if (peek(lexer, 0) != '<') {
				lex_error(lexer, out->loc, "expected '<' after #import");
				if (lexer->tolerant) {
					out->name = intern_copy(lexer->itbl, "");
					out->token = T_IMPORT;
					emit_token_state(lexer, out);
					return out->token;
				}
			}
			take(lexer);
			lexer->buflen = 0;
			while (peek(lexer, 0) != '>') {
				c = peek(lexer, 0);
				if (c == C_EOF || c == '\n' || c == '\r' || c == '<') {
					lex_error(lexer, out->loc,
						"invalid or unterminated import path");
					if (lexer->tolerant) {
						out->name = intern_copy(lexer->itbl, "");
						out->token = T_IMPORT;
						emit_token_state(lexer, out);
						return out->token;
					}
				}
				append(lexer, take(lexer));
			}
			take(lexer);
			out->name = intern_copy(lexer->itbl, terminate(lexer));
			out->token = T_IMPORT;
			emit_token_state(lexer, out);
			return out->token;
		}
		skip_comment(lexer);
	}
	uint32_t c = peek(lexer, 0);
	if (digit(c)) { number(lexer, out); emit_token_state(lexer, out); return out->token; }
	if (c == '"') { string(lexer, out); emit_token_state(lexer, out); return out->token; }
	if (letter(c)) {
		lexer->buflen = 0;
		while (letter(peek(lexer, 0)) || digit(peek(lexer, 0))) append(lexer, take(lexer));
		terminate(lexer);
		for (int i = T_AND; i <= T_AS; i++) {
			if (strcmp(tokens[i], lexer->buf) == 0) {
				out->token = i;
				emit_token_state(lexer, out);
				return out->token;
			}
		}
		if (strcmp(lexer->buf, "alloc") == 0) {
			out->token = T_ALLOC;
			emit_token_state(lexer, out);
			return out->token;
		}
		if (strcmp(lexer->buf, "free") == 0) {
			out->token = T_FREE;
			emit_token_state(lexer, out);
			return out->token;
		}
		if (strcmp(lexer->buf, "null") == 0) {
			out->token = T_NULL;
			emit_token_state(lexer, out);
			return out->token;
		}
		if (is_reserved_keyword(lexer->buf)) {
			out->name = intern_copy(lexer->itbl, lexer->buf);
			out->token = T_RESERVED;
			emit_token_state(lexer, out);
			return out->token;
		}
		out->name = intern_copy(lexer->itbl, lexer->buf);
		out->token = T_NAME;
		emit_token_state(lexer, out);
		return out->token;
	}
	/* Match two-character Vitte operators before single-character operators. */
	for (int i = T_ARROW; i <= T_QUESTION; i++) {
		if (tokens[i][0] == (char)c && tokens[i][1] && (uint32_t)tokens[i][1] == peek(lexer, 1)) {
			take(lexer); take(lexer); out->token = i;
			emit_token_state(lexer, out); return out->token;
		}
	}
	for (int i = T_ARROW; i <= T_QUESTION; i++) {
		if (tokens[i][0] == (char)c && !tokens[i][1]) {
			take(lexer); out->token = i;
			emit_token_state(lexer, out); return out->token;
		}
	}
	lex_error(lexer, out->loc, "unexpected character U+%04" PRIX32, c);
	if (lexer->tolerant) {
		take(lexer);
		out->token = T_NONE;
		emit_token_state(lexer, out);
		return out->token;
	}
	return T_NONE;
}

enum lexical_token
lex(struct lexer *lexer, struct token *out)
{
	bool replaying = lexer->nun != 0;
	enum lexical_token token = lex_next(lexer, out);
	if (!replaying && token != T_EOF && token != T_NONE)
		vitte_profile_counter_add(VITTE_PROFILE_TOKENS, 1);
	return token;
}

void
unlex(struct lexer *lexer, const struct token *tok)
{
	assert(lexer->nun < 2);
	lexer->un[lexer->nun++] = *tok;
}

const char *
lexical_token_str(enum lexical_token token)
{
	assert(token <= T_NONE);
	return tokens[token];
}

const char *
token_str(const struct token *tok)
{
	return tok->token == T_NAME || tok->token == T_IMPORT ||
		tok->token == T_RESERVED ? tok->name : lexical_token_str(tok->token);
}
