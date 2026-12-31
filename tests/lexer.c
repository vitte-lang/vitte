// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "identifier.h"
#include "lex.h"
#include "util.h"

static const char *test_source[] = { "<lexer-test>" };
static struct intern_table identifiers;

static void
fail(const char *message)
{
	fprintf(stderr, "lexer test failed: %s\n", message);
	exit(EXIT_FAILURE);
}

static FILE *
input_from(const char *source)
{
	FILE *input = tmpfile();
	if (input == NULL || fputs(source, input) == EOF || fseek(input, 0, SEEK_SET) != 0) {
		fail("could not create lexer input");
	}
	return input;
}

static void
expect_token(struct lexer *lexer, enum lexical_token expected,
	const char *expected_text)
{
	struct token tok;
	enum lexical_token actual = lex(lexer, &tok);
	if (actual != expected) {
		fprintf(stderr, "lexer test failed: expected %s, got %s\n",
			lexical_token_str(expected), lexical_token_str(actual));
		exit(EXIT_FAILURE);
	}
	if (expected_text && strcmp(token_str(&tok), expected_text) != 0) {
		fprintf(stderr, "lexer test failed: expected token text '%s', got '%s'\n",
			expected_text, token_str(&tok));
		exit(EXIT_FAILURE);
	}
}

static void
test_keywords(void)
{
	FILE *keywords = fopen("syntax/keywords.txt", "r");
	FILE *input = tmpfile();
	char word[128];
	size_t count = 0;
	if (!keywords || !input) fail("could not open keyword test files");
	while (fgets(word, sizeof(word), keywords)) {
		word[strcspn(word, "\r\n")] = '\0';
		if (word[0] == '\0') continue;
		if (fprintf(input, "%s ", word) < 0) fail("could not write keyword input");
		count++;
	}
	if (ferror(keywords) || count == 0) fail("could not read syntax/keywords.txt");
	fclose(keywords);
	if (fseek(input, 0, SEEK_SET) != 0) fail("could not rewind keyword input");

	struct lexer lexer;
	lex_init(&lexer, input, 0, &identifiers);
	rewind(input);
	keywords = fopen("syntax/keywords.txt", "r");
	if (!keywords) fail("could not reopen syntax/keywords.txt");
	while (fgets(word, sizeof(word), keywords)) {
		word[strcspn(word, "\r\n")] = '\0';
		if (word[0] == '\0') continue;
		struct token tok;
		enum lexical_token kind = lex(&lexer, &tok);
		if (kind == T_NAME) {
			fprintf(stderr, "lexer test failed: keyword '%s' became an identifier\n", word);
			exit(EXIT_FAILURE);
		}
		if (kind == T_RESERVED) {
			if (strcmp(tok.name, word) != 0) fail("reserved keyword spelling changed");
		} else if (strcmp(lexical_token_str(kind), word) != 0) {
			fprintf(stderr, "lexer test failed: keyword '%s' maps to token '%s'\n",
				word, lexical_token_str(kind));
			exit(EXIT_FAILURE);
		}
	}
	fclose(keywords);
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_EOF, NULL);
	lex_finish(&lexer);
}

static void
test_vitte_source_tokens(void)
{
	const char *source =
		"#import <math/core.vitl>\n"
		"# a full-line comment\n"
		"proc main()\n"
		"    const message = \"Vitté\\n\\r\\t\\0\\\\\\\"\" # inline comment\n"
		"    mut amount = 12.5e+2\n"
		"    mut sum = (\n"
		"        1 +\n"
		"        2\n"
		"    )\n";
	const unsigned char message[] = {
		'V', 'i', 't', 't', 0xC3, 0xA9, '\n', '\r', '\t', '\0', '\\', '"'
	};
	struct lexer lexer;
	lex_init(&lexer, input_from(source), 0, &identifiers);

	struct token tok;
	expect_token(&lexer, T_IMPORT, "math/core.vitl");
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_PROC, NULL);
	expect_token(&lexer, T_NAME, "main");
	expect_token(&lexer, T_LPAREN, NULL);
	expect_token(&lexer, T_RPAREN, NULL);
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_INDENT, NULL);
	expect_token(&lexer, T_CONST, NULL);
	expect_token(&lexer, T_NAME, "message");
	expect_token(&lexer, T_EQUAL, NULL);
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_STRING
			|| tok.string.len != sizeof(message)
			|| memcmp(tok.string.value, message, sizeof(message)) != 0) {
		fail("UTF-8 string or escape sequence was tokenized incorrectly");
	}
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_MUT, NULL);
	expect_token(&lexer, T_NAME, "amount");
	expect_token(&lexer, T_EQUAL, NULL);
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_FCONST
			|| fabs(tok.fval - 1250.0) > 0.000001) {
		fail("scientific floating-point literal was tokenized incorrectly");
	}
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_MUT, NULL);
	expect_token(&lexer, T_NAME, "sum");
	expect_token(&lexer, T_EQUAL, NULL);
	expect_token(&lexer, T_LPAREN, NULL);
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_ICONST || tok.ival != 1)
		fail("integer literal was tokenized incorrectly");
	expect_token(&lexer, T_PLUS, NULL);
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_ICONST || tok.ival != 2)
		fail("integer literal was tokenized incorrectly");
	expect_token(&lexer, T_RPAREN, NULL);
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_DEDENT, NULL);
	expect_token(&lexer, T_EOF, NULL);
	lex_finish(&lexer);
}

static void
test_operator_tokens(void)
{
	const char *source =
		"-> : , / /= .. = > >= ( [ == < <= - -= %= % != + += * *= & ? ] )\n";
	const enum lexical_token expected[] = {
		T_ARROW, T_COLON, T_COMMA, T_DIV, T_DIVEQ, T_DOUBLE_DOT, T_EQUAL,
		T_GREATER, T_GREATEREQ, T_LPAREN, T_LBRACKET, T_LEQUAL, T_LESS,
		T_LESSEQ, T_MINUS, T_MINUSEQ, T_MODEQ, T_MODULO, T_NEQUAL,
		T_PLUS, T_PLUSEQ, T_TIMES, T_TIMESEQ, T_AMPERSAND, T_QUESTION,
		T_RBRACKET, T_RPAREN,
		T_NEWLINE, T_EOF,
	};
	struct lexer lexer;
	lex_init(&lexer, input_from(source), 0, &identifiers);
	for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
		expect_token(&lexer, expected[i], NULL);
	lex_finish(&lexer);
}

static void
test_source_offsets(void)
{
	const char *source = "#import <io>\nproc main()\n    const message = \"é\"\n";
	struct lexer lexer;
	lex_init(&lexer, input_from(source), 0, &identifiers);
	struct token tok;
	if (lex(&lexer, &tok) != T_IMPORT || tok.source_start != 0
			|| tok.source_end != strlen("#import <io>")) {
		fail("import token source byte range is incorrect");
	}
	if (lex(&lexer, &tok) != T_NEWLINE || tok.source_start != strlen("#import <io>")
			|| tok.source_end != strlen("#import <io>\n")) {
		fail("newline token source byte range is incorrect");
	}
	if (lex(&lexer, &tok) != T_PROC || tok.source_start != strlen("#import <io>\n")
			|| tok.source_end != strlen("#import <io>\nproc")) {
		fail("declaration token source byte range is incorrect");
	}
	lex_finish(&lexer);
}

static void
test_formatter_indentation_mode(void)
{
	struct lexer lexer;
	lex_init_formatter(&lexer, input_from("proc p()\n\tconst x=1\n    return\n"),
		0, &identifiers);
	expect_token(&lexer, T_PROC, NULL);
	expect_token(&lexer, T_NAME, "p");
	expect_token(&lexer, T_LPAREN, NULL);
	expect_token(&lexer, T_RPAREN, NULL);
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_INDENT, NULL);
	expect_token(&lexer, T_CONST, NULL);
	expect_token(&lexer, T_NAME, "x");
	lex_finish(&lexer);
}

static void
test_identifiers_and_number_limits(void)
{
	const char *source =
		"alpha_2 _private X9 trueish Mut _\n"
		"9223372036854775807 18446744073709551615 0.25e-2\n";
	struct lexer lexer;
	lex_init(&lexer, input_from(source), 0, &identifiers);
	expect_token(&lexer, T_NAME, "alpha_2");
	expect_token(&lexer, T_NAME, "_private");
	expect_token(&lexer, T_NAME, "X9");
	expect_token(&lexer, T_NAME, "trueish");
	expect_token(&lexer, T_NAME, "Mut");
	expect_token(&lexer, T_RESERVED, "_");
	expect_token(&lexer, T_NEWLINE, NULL);
	struct token tok;
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_ICONST
			|| tok.ival != INT64_MAX) {
		fail("signed integer boundary was tokenized incorrectly");
	}
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_U64
			|| tok.uval != UINT64_MAX) {
		fail("unsigned integer boundary was tokenized incorrectly");
	}
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_FCONST
			|| fabs(tok.fval - 0.0025) > 0.000000001) {
		fail("negative scientific exponent was tokenized incorrectly");
	}
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_EOF, NULL);
	lex_finish(&lexer);
}

static void
test_eof_layout(void)
{
	const char *source = "proc p()\n    mut x = 1";
	struct lexer lexer;
	lex_init(&lexer, input_from(source), 0, &identifiers);
	expect_token(&lexer, T_PROC, NULL);
	expect_token(&lexer, T_NAME, "p");
	expect_token(&lexer, T_LPAREN, NULL);
	expect_token(&lexer, T_RPAREN, NULL);
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_INDENT, NULL);
	expect_token(&lexer, T_MUT, NULL);
	expect_token(&lexer, T_NAME, "x");
	expect_token(&lexer, T_EQUAL, NULL);
	struct token tok;
	if (lex(&lexer, &tok) != T_LITERAL || tok.storage != STORAGE_ICONST || tok.ival != 1)
		fail("integer literal before EOF was tokenized incorrectly");
	expect_token(&lexer, T_NEWLINE, NULL);
	expect_token(&lexer, T_DEDENT, NULL);
	expect_token(&lexer, T_EOF, NULL);
	lex_finish(&lexer);
}

int
main(void)
{
	sources = test_source;
	full_sources = test_source;
	nsources = 1;
	intern_init(&identifiers);
	test_keywords();
	test_vitte_source_tokens();
	test_operator_tokens();
	test_source_offsets();
	test_formatter_indentation_mode();
	test_identifiers_and_number_limits();
	test_eof_layout();
	intern_finish(&identifiers);
	puts("Vitte lexer tests passed");
	return EXIT_SUCCESS;
}
