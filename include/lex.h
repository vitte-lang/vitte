// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_LEX_H
#define VITTE_LEX_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "types.h"
#include "utf8.h"
#define C_EOF UTF8_EOF

enum lexical_token {
	T_AND,
	T_BREAK,
	T_CONST,
	T_CONTINUE,
	T_ELIF,
	T_ELSE,
	T_EXTERN,
	T_FALSE,
	T_FOR,
	T_IF,
	T_IN,
	T_MUT,
	T_NOT,
	T_OR,
	T_PRINTLN,
	T_PRINTN,
	T_PROC,
	T_STRUCT,
	T_RETURN,
	T_TRUE,
	T_WHILE,
	T_AS,
	/* Existing reserved words promoted to syntax by Vitte. */
	T_ALLOC,
	T_FREE,
	T_NULL,
	T_ARROW,
	T_COLON,
	T_COMMA,
	T_DIV,
	T_DIVEQ,
	T_DOT,
	T_DOUBLE_DOT,
	T_EQUAL,
	T_GREATER,
	T_GREATEREQ,
	T_LBRACKET,
	T_LEQUAL,
	T_LESS,
	T_LESSEQ,
	T_LPAREN,
	T_MINUS,
	T_MINUSEQ,
	T_MODEQ,
	T_MODULO,
	T_NEQUAL,
	T_PLUS,
	T_PLUSEQ,
	T_RBRACKET,
	T_RPAREN,
	T_TIMES,
	T_TIMESEQ,
	T_AMPERSAND,
	T_QUESTION,
	T_NEWLINE,
	T_INDENT,
	T_DEDENT,
	T_IMPORT,
	T_NAME,
	T_LITERAL,
	T_RESERVED,
	T_EOF,
	T_NONE,
};

struct location {
	int file;
	int lineno, colno;
};

struct token {
	struct location loc;
	size_t source_start, source_end;
	enum lexical_token token;
	enum type_storage storage;
	union {
		const char *name;
		uint32_t rune;
		int64_t ival;
		uint64_t uval;
		double fval;
		struct {
			size_t len;
			const char *value;
		} string;
	};
};

struct lexer {
	FILE *in;
	size_t byte_offset;
	char *buf;
	size_t bufsz, buflen;
	uint32_t c[8];
	size_t nlook, nun;
	struct token un[2];
	struct location loc;
	struct location layout_loc;
	struct intern_table *itbl;
	size_t indents[256];
	size_t nindents;
	size_t pending_dedents;
	enum lexical_token delimiters[256];
	size_t ndelimiters;
	bool at_bol;
	bool formatter_indentation;
	bool tolerant;
	bool discard_line;
	bool line_has_tokens;
	bool eof_newline_emitted;
};

void lex_init(struct lexer *, FILE *, int, struct intern_table *);
void lex_init_tolerant(struct lexer *, FILE *, int, struct intern_table *);
void lex_init_formatter(struct lexer *, FILE *, int, struct intern_table *);
void lex_finish(struct lexer *);
enum lexical_token lex(struct lexer *, struct token *);
void unlex(struct lexer *, const struct token *);
const char *token_str(const struct token *);
const char *lexical_token_str(enum lexical_token);
#endif
