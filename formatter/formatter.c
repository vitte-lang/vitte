// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include "ast.h"
#include "diagnostic.h"
#include "formatter.h"
#include "identifier.h"
#include "lex.h"
#include "parse.h"
#include "util.h"

struct output {
	char *data;
	size_t length, capacity;
};

struct source_line {
	size_t start, content_end, end;
	size_t indent_columns;
	size_t first_token, token_count;
	size_t depth, continuation_depth;
	bool has_newline, has_code;
};

struct saved_token {
	enum lexical_token kind;
	size_t start, end, line, continuation_depth;
	char *import_path;
	bool generic_angle;
};

struct token_list {
	struct saved_token *items;
	size_t length, capacity;
	enum lexical_token *layout;
	size_t layout_length, layout_capacity;
};

static void
append_bytes(struct output *out, const char *bytes, size_t length)
{
	if (length > SIZE_MAX - out->length - 1) abort();
	size_t needed = out->length + length + 1;
	if (needed > out->capacity) {
		size_t capacity = out->capacity ? out->capacity : 256;
		while (capacity < needed) {
			if (capacity > SIZE_MAX / 2) abort();
			capacity *= 2;
		}
		out->data = xrealloc(out->data, capacity);
		out->capacity = capacity;
	}
	memcpy(out->data + out->length, bytes, length);
	out->length += length;
	out->data[out->length] = '\0';
}

static void
append_char(struct output *out, char c)
{
	append_bytes(out, &c, 1);
}

static void
append_spaces(struct output *out, size_t count)
{
	static const char spaces[] = "                                ";
	while (count) {
		size_t n = count < sizeof(spaces) - 1 ? count : sizeof(spaces) - 1;
		append_bytes(out, spaces, n);
		count -= n;
	}
}

static FILE *
source_stream(const char *source, size_t length)
{
	FILE *stream = tmpfile();
	if (!stream) return NULL;
	if (length && fwrite(source, 1, length, stream) != length) {
		fclose(stream);
		return NULL;
	}
	if (fflush(stream) != 0 || fseek(stream, 0, SEEK_SET) != 0) {
		fclose(stream);
		return NULL;
	}
	return stream;
}

/* The parser reports errors with exit(), so validation runs in a child. */
static void
parse_in_child(const char *name, const char *source, size_t length)
{
	FILE *stream = source_stream(source, length);
	if (!stream) {
		fprintf(stderr, "vitte-fmt: cannot create parser input: %s\n", strerror(errno));
		_exit(2);
	}
	static const char *source_names[2];
	source_names[0] = "<unknown>";
	source_names[1] = name ? name : "<stdin>";
	sources = source_names;
	full_sources = source_names;
	nsources = 1;
	struct intern_table identifiers;
	intern_init(&identifiers);
	struct lexer lexer;
	lex_init_formatter(&lexer, stream, 1, &identifiers);
	struct ast_subunit unit = {0};
	parse(&lexer, &unit);
	lex_finish(&lexer);
	ast_destroy(&unit);
	intern_finish(&identifiers);
}

static bool
word_token(enum lexical_token kind)
{
	return (kind >= T_AND && kind <= T_WHILE)
		|| kind == T_ALLOC || kind == T_FREE || kind == T_NULL
		|| kind == T_NAME || kind == T_LITERAL || kind == T_RESERVED;
}

static void
free_tokens(struct token_list *tokens)
{
	for (size_t i = 0; i < tokens->length; ++i) free(tokens->items[i].import_path);
	free(tokens->items);
	free(tokens->layout);
	*tokens = (struct token_list){0};
}

static void
push_layout(struct token_list *tokens, enum lexical_token kind)
{
	if (tokens->layout_length == tokens->layout_capacity) {
		size_t capacity = tokens->layout_capacity ? tokens->layout_capacity * 2 : 32;
		if (capacity < tokens->layout_capacity
				|| capacity > SIZE_MAX / sizeof(*tokens->layout)) abort();
		tokens->layout = xrealloc(tokens->layout, capacity * sizeof(*tokens->layout));
		tokens->layout_capacity = capacity;
	}
	tokens->layout[tokens->layout_length++] = kind;
}

static void
push_token(struct token_list *tokens, struct token token)
{
	if (tokens->length == tokens->capacity) {
		size_t capacity = tokens->capacity ? tokens->capacity * 2 : 128;
		if (capacity < tokens->capacity || capacity > SIZE_MAX / sizeof(*tokens->items)) abort();
		tokens->items = xrealloc(tokens->items, capacity * sizeof(*tokens->items));
		tokens->capacity = capacity;
	}
	struct saved_token saved = { .kind = token.token,
		.start = token.source_start, .end = token.source_end,
		.line = (size_t)token.loc.lineno };
	if (token.token == T_IMPORT) saved.import_path = xstrdup(token.name);
	tokens->items[tokens->length++] = saved;
}

static int
tokenize_source(const char *source, size_t length, struct token_list *tokens)
{
	FILE *stream = source_stream(source, length);
	if (!stream) return -1;
	struct intern_table identifiers;
	intern_init(&identifiers);
	struct lexer lexer;
	lex_init_formatter(&lexer, stream, 0, &identifiers);
	struct token token;
	do {
		lex(&lexer, &token);
		if (token.token == T_NEWLINE || token.token == T_INDENT
				|| token.token == T_DEDENT || token.token == T_EOF) {
			push_layout(tokens, token.token);
		} else {
			push_token(tokens, token);
		}
	} while (token.token != T_EOF);
	lex_finish(&lexer);
	intern_finish(&identifiers);
	return 0;
}

static bool
same_tokens(const char *before, const struct token_list *a,
		const char *after, const struct token_list *b)
{
	if (a->length != b->length || a->layout_length != b->layout_length) return false;
	for (size_t i = 0; i < a->layout_length; ++i) {
		if (a->layout[i] != b->layout[i]) return false;
	}
	for (size_t i = 0; i < a->length; ++i) {
		const struct saved_token *left = &a->items[i], *right = &b->items[i];
		if (left->kind != right->kind) return false;
		if (left->kind == T_IMPORT) {
			if (!left->import_path || !right->import_path
					|| strcmp(left->import_path, right->import_path) != 0) return false;
			continue;
		}
		if (left->kind == T_NEWLINE || left->kind == T_INDENT
				|| left->kind == T_DEDENT || left->kind == T_EOF) continue;
		size_t left_length = left->end - left->start;
		size_t right_length = right->end - right->start;
		if (left_length != right_length
				|| memcmp(before + left->start, after + right->start, left_length) != 0) return false;
	}
	return true;
}

static int
validate_pair(const char *name, const char *before, size_t before_length,
		const char *after, size_t after_length,
		const struct token_list *expected_tokens)
{
	int diagnostics[2];
	if (pipe(diagnostics) != 0) return -1;
	pid_t child = fork();
	if (child < 0) {
		close(diagnostics[0]); close(diagnostics[1]);
		return -1;
	}
	if (child == 0) {
		close(diagnostics[0]);
		if (dup2(diagnostics[1], STDERR_FILENO) < 0) _exit(2);
		close(diagnostics[1]);
		if (!expected_tokens) {
			parse_in_child(name, before, before_length);
			_exit(0);
		}
		parse_in_child(name, after, after_length);
		struct token_list new_tokens = {0};
		if (tokenize_source(after, after_length, &new_tokens) != 0) {
			fprintf(stderr, "vitte-fmt: unable to compare token streams\n");
			_exit(2);
		}
		bool equal = same_tokens(before, expected_tokens, after, &new_tokens);
		free_tokens(&new_tokens);
		if (!equal) {
			fprintf(stderr, "vitte-fmt: refusing output because significant tokens changed\n");
			_exit(4);
		}
		_exit(0);
	}
	close(diagnostics[1]);
	char buffer[2048];
	ssize_t count;
	while ((count = read(diagnostics[0], buffer, sizeof(buffer))) > 0) {
		ssize_t offset = 0;
		while (offset < count) {
			ssize_t written = write(STDERR_FILENO, buffer + offset, (size_t)(count - offset));
			if (written <= 0) break;
			offset += written;
		}
	}
	close(diagnostics[0]);
	int status;
	while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return -1;
	if (!WIFEXITED(status)) return 2;
	return WEXITSTATUS(status);
}

static size_t
line_count(const char *source, size_t length)
{
	if (!length) return 0;
	size_t count = 0;
	for (size_t i = 0; i < length; ++i) {
		if (source[i] == '\n' || source[i] == '\r') {
			++count;
			if (source[i] == '\r' && i + 1 < length && source[i + 1] == '\n') ++i;
		}
	}
	if (source[length - 1] != '\n' && source[length - 1] != '\r') ++count;
	return count;
}

static struct source_line *
make_lines(const char *source, size_t length, size_t count)
{
	struct source_line *lines = xcalloc(count ? count : 1, sizeof(*lines));
	size_t start = 0, index = 0;
	while (start < length && index < count) {
		size_t end = start;
		while (end < length && source[end] != '\n' && source[end] != '\r') ++end;
		lines[index].start = start;
		lines[index].content_end = end;
		lines[index].end = end;
		if (end < length) {
			if (source[end] == '\r' && end + 1 < length && source[end + 1] == '\n') end += 2;
			else ++end;
			lines[index].end = end;
			lines[index].has_newline = true;
		}
		start = end;
		++index;
	}
	return lines;
}

static void
measure_indentation(const char *source, struct source_line *line)
{
	size_t offset = line->start;
	while (offset < line->content_end && (source[offset] == ' ' || source[offset] == '\t')) {
		if (source[offset] == '\t') line->indent_columns = ((line->indent_columns / 4) + 1) * 4;
		else ++line->indent_columns;
		++offset;
	}
}

static bool
is_open(enum lexical_token kind)
{
	return kind == T_LPAREN || kind == T_LBRACKET;
}

static bool
is_close(enum lexical_token kind)
{
	return kind == T_RPAREN || kind == T_RBRACKET;
}

static bool
ends_expression(enum lexical_token kind)
{
	return kind == T_NAME || kind == T_LITERAL || kind == T_TRUE || kind == T_FALSE
		|| kind == T_NULL || kind == T_RPAREN || kind == T_RBRACKET || kind == T_QUESTION;
}

static bool
binary_operator(enum lexical_token kind)
{
	switch (kind) {
	case T_EQUAL: case T_PLUSEQ: case T_MINUSEQ: case T_TIMESEQ: case T_DIVEQ:
	case T_MODEQ: case T_ARROW: case T_AND: case T_OR: case T_IN: case T_LESS:
	case T_GREATER: case T_LESSEQ: case T_GREATEREQ: case T_LEQUAL: case T_NEQUAL:
	case T_PLUS: case T_MINUS: case T_TIMES: case T_DIV: case T_MODULO:
	case T_DOUBLE_DOT:
		return true;
	default:
		return false;
	}
}

static bool
is_unary_at(const struct token_list *tokens, size_t index)
{
	enum lexical_token kind = tokens->items[index].kind;
	if (kind == T_NOT) return true;
	if (kind != T_PLUS && kind != T_MINUS && kind != T_TIMES && kind != T_AMPERSAND) return false;
	if (!index) return true;
	if (tokens->items[index - 1].line != tokens->items[index].line
			&& tokens->items[index].continuation_depth == 0) return true;
	enum lexical_token previous = tokens->items[index - 1].kind;
	if (ends_expression(previous)) return false;
	return true;
}

static bool
pointer_type_star(const struct token_list *tokens, size_t index)
{
	if (tokens->items[index].kind != T_TIMES || index + 1 >= tokens->length) return false;
	if (index == 0) return false;
	enum lexical_token previous = tokens->items[index - 1].kind;
	return previous == T_COLON || previous == T_COMMA || previous == T_LPAREN
		|| previous == T_ARROW;
}

static bool
generic_context(const struct token_list *tokens, size_t angle)
{
	for (size_t cursor = angle; cursor > 0;) {
		--cursor;
		enum lexical_token kind = tokens->items[cursor].kind;
		if (kind == T_STRUCT || kind == T_COLON || kind == T_ARROW) return true;
		if (kind == T_NEWLINE || kind == T_INDENT || kind == T_DEDENT
				|| kind == T_EQUAL || kind == T_PLUSEQ || kind == T_MINUSEQ
				|| kind == T_IF || kind == T_ELIF || kind == T_WHILE
				|| kind == T_FOR || kind == T_RETURN || kind == T_AND || kind == T_OR) return false;
		if (kind == T_LESS && tokens->items[cursor].generic_angle) return true;
	}
	return false;
}

static bool
type_name_token(enum lexical_token kind)
{
	return kind == T_NAME || kind == T_RESERVED || kind == T_TIMES;
}

static void
mark_generic_angles(struct token_list *tokens)
{
	for (size_t i = 1; i + 1 < tokens->length; ++i) {
		if (tokens->items[i].kind != T_LESS
				|| tokens->items[i - 1].kind != T_NAME
				|| !type_name_token(tokens->items[i + 1].kind)
				|| !generic_context(tokens, i)) continue;
		size_t depth = 0;
		for (size_t j = i; j < tokens->length; ++j) {
			enum lexical_token kind = tokens->items[j].kind;
			if (kind == T_NEWLINE || kind == T_INDENT || kind == T_DEDENT
					|| kind == T_EOF || kind == T_EQUAL || kind == T_PLUS
					|| kind == T_MINUS || kind == T_RPAREN || kind == T_RBRACKET) break;
			if (kind == T_LESS && (j == i || depth > 0)) {
				tokens->items[j].generic_angle = true;
				++depth;
			} else if (kind == T_GREATER && depth) {
				tokens->items[j].generic_angle = true;
				if (--depth == 0) break;
			}
		}
	}
}

static bool
space_between(const struct token_list *tokens, size_t current)
{
	enum lexical_token previous = tokens->items[current - 1].kind;
	enum lexical_token next = tokens->items[current].kind;
	if (tokens->items[current - 1].generic_angle || tokens->items[current].generic_angle) return false;
	bool previous_unary = is_unary_at(tokens, current - 1);
	bool next_unary = is_unary_at(tokens, current);
	if (previous == T_IMPORT) return false;
	if (next == T_COMMA || next == T_COLON || next == T_RPAREN || next == T_RBRACKET
		|| next == T_QUESTION) {
		return false;
	}
	if (next == T_LPAREN || next == T_LBRACKET) {
		if (previous == T_COMMA || (binary_operator(previous) && !previous_unary) || previous == T_NOT
				|| previous == T_IF || previous == T_WHILE || previous == T_FOR
				|| previous == T_RETURN) return true;
		return false;
	}
	if (previous == T_LPAREN || previous == T_LBRACKET) return false;
	if (previous == T_COMMA || previous == T_COLON) return true;
	if ((binary_operator(previous) && !previous_unary)
			|| (binary_operator(next) && !next_unary)) return true;
	if (previous == T_NOT) return true;
	if (next_unary) {
		return previous != T_LPAREN && previous != T_LBRACKET;
	}
	if (previous_unary) {
		if (tokens->items[current - 1].kind == T_NOT) return true;
		if (pointer_type_star(tokens, current - 1) && next == T_CONST) return false;
		return false;
	}
	if (word_token(previous) && word_token(next)) return true;
	if ((previous == T_RPAREN || previous == T_RBRACKET) && word_token(next)) return true;
	if (word_token(previous) && (next == T_IF || next == T_FOR || next == T_WHILE
			|| next == T_RETURN || next == T_CONST || next == T_MUT)) return true;
	return false;
}

static bool
collect_layout(const char *source, size_t length, struct token_list *tokens,
		struct source_line *lines, size_t count)
{
	FILE *stream = source_stream(source, length);
	if (!stream) return false;
	struct intern_table identifiers;
	intern_init(&identifiers);
	struct lexer lexer;
	lex_init_formatter(&lexer, stream, 0, &identifiers);
	size_t depth = 0, continuation = 0;
	struct token token;
	do {
		lex(&lexer, &token);
		if (token.token == T_INDENT) {
			push_layout(tokens, token.token);
			++depth;
			continue;
		}
		if (token.token == T_DEDENT) {
			push_layout(tokens, token.token);
			if (depth) --depth;
			continue;
		}
		if (token.token == T_EOF || token.token == T_NEWLINE) {
			push_layout(tokens, token.token);
			continue;
		}
		size_t line_index = token.loc.lineno > 0 ? (size_t)token.loc.lineno - 1 : 0;
		if (line_index < count) {
			struct source_line *line = &lines[line_index];
			if (!line->has_code) {
				line->depth = depth;
				line->continuation_depth = continuation;
				line->has_code = true;
				line->first_token = tokens->length;
			}
			++line->token_count;
		}
		push_token(tokens, token);
		tokens->items[tokens->length - 1].continuation_depth = continuation;
		if (is_open(token.token)) ++continuation;
		else if (is_close(token.token) && continuation) --continuation;
	} while (token.token != T_EOF);
	lex_finish(&lexer);
	intern_finish(&identifiers);
	return true;
}

static void
append_token_text(struct output *out, const char *source,
		const struct saved_token *token)
{
	if (token->kind == T_IMPORT) {
		append_bytes(out, "#import <", 9);
		append_bytes(out, token->import_path, strlen(token->import_path));
		append_char(out, '>');
	} else {
		append_bytes(out, source + token->start, token->end - token->start);
	}
}

static const char *
newline_for_line(const char *source, const struct source_line *line,
		const char *fallback, size_t *length)
{
	if (!line->has_newline) { *length = 0; return fallback; }
	if (line->content_end < line->end && source[line->content_end] == '\r'
			&& line->content_end + 1 < line->end && source[line->content_end + 1] == '\n') {
		*length = 2;
		return "\r\n";
	}
	*length = 1;
	return source[line->content_end] == '\r' ? "\r" : "\n";
}

static int
format_lines(const char *source, size_t length, struct source_line *lines,
		size_t line_total, struct token_list *tokens, struct output *out)
{
	const char *fallback = "\n";
	for (size_t i = 0; i < length; ++i) {
		if (source[i] == '\r' && i + 1 < length && source[i + 1] == '\n') { fallback = "\r\n"; break; }
		if (source[i] == '\n') break;
	}
	size_t blank_run = 0;
	for (size_t i = 0; i < line_total; ++i) {
		struct source_line *line = &lines[i];
		measure_indentation(source, line);
		size_t first = line->start;
		while (first < line->content_end && (source[first] == ' ' || source[first] == '\t')) ++first;
		bool is_blank = first == line->content_end;
		bool has_comment = !is_blank && source[first] == '#';
		if (is_blank) {
			if (++blank_run > 2) continue;
		} else blank_run = 0;
		size_t indent_depth = line->depth;
		if (!line->has_code && !is_blank) {
			size_t best_distance = SIZE_MAX;
			bool found = false;
			for (size_t j = 0; j < line_total; ++j) {
				if (!lines[j].has_code || lines[j].indent_columns != line->indent_columns) continue;
				size_t distance = j > i ? j - i : i - j;
				if (distance < best_distance) {
					best_distance = distance;
					indent_depth = lines[j].depth;
					found = true;
				}
			}
			if (!found) {
				for (size_t j = i + 1; j < line_total; ++j) if (lines[j].has_code) { indent_depth = lines[j].depth; found = true; break; }
				if (!found) for (size_t j = i; j > 0; --j) if (lines[j - 1].has_code) { indent_depth = lines[j - 1].depth; break; }
			}
		}
		if (!is_blank) indent_depth += line->continuation_depth;
		if (!is_blank) append_spaces(out, indent_depth * 4);
		if (line->has_code) {
			if (line->token_count == 0 || line->first_token > tokens->length
					|| line->token_count > tokens->length - line->first_token)
				return 2;
			for (size_t j = 0; j < line->token_count; ++j) {
				size_t token_index = line->first_token + j;
				if (j && space_between(tokens, token_index)) append_char(out, ' ');
				append_token_text(out, source, &tokens->items[token_index]);
			}
			size_t tail = tokens->items[line->first_token + line->token_count - 1].end;
			if (tail < line->content_end) {
				size_t comment = tail;
				while (comment < line->content_end && source[comment] != '#') ++comment;
				if (comment < line->content_end) {
					append_bytes(out, "  ", 2);
					append_bytes(out, source + comment, line->content_end - comment);
				}
			}
		} else if (has_comment) {
			append_bytes(out, source + first, line->content_end - first);
		}
		size_t newline_length;
		const char *newline = newline_for_line(source, line, fallback, &newline_length);
		if (newline_length) append_bytes(out, newline, newline_length);
	}
	if (line_total && out->length && out->data[out->length - 1] != '\n' && out->data[out->length - 1] != '\r') {
		append_bytes(out, fallback, strlen(fallback));
	}
	if (!out->data) {
		out->data = xcalloc(1, 1);
		out->capacity = 1;
	}
	(void)length;
	return 0;
}

int
vitte_format_source(const char *source_name, const char *source,
		size_t source_length, char **formatted, size_t *formatted_length)
{
	if (!source || !formatted || !formatted_length) return 2;
	*formatted = NULL;
	*formatted_length = 0;
	static const char bom[] = "\xef\xbb\xbf";
	bool has_bom = source_length >= 3 && memcmp(source, bom, 3) == 0;
	if (has_bom) { source += 3; source_length -= 3; }
	/* Syntax validation is isolated because the shared parser uses exit() on errors. */
	int validation = validate_pair(source_name, source, source_length,
		source, source_length, NULL);
	if (validation != 0) return validation == 2 || validation == 3 ? 3 : 2;
	size_t count = line_count(source, source_length);
	struct source_line *lines = make_lines(source, source_length, count);
	struct token_list tokens = {0};
	if (!collect_layout(source, source_length, &tokens, lines, count)) {
		free(lines); free_tokens(&tokens); return 2;
	}
	mark_generic_angles(&tokens);
	struct output out = {0};
	int format_status = format_lines(source, source_length, lines, count,
		&tokens, &out);
	free(lines);
	if (format_status != 0) {
		free_tokens(&tokens);
		free(out.data);
		return format_status;
	}
	int equivalence = validate_pair(source_name, source, source_length,
		out.data, out.length, &tokens);
	free_tokens(&tokens);
	if (equivalence != 0) {
		free(out.data);
		return equivalence == 2 || equivalence == 3 || equivalence == 4 ? 4 : 2;
	}
	if (has_bom) {
		struct output with_bom = {0};
		append_bytes(&with_bom, bom, 3);
		append_bytes(&with_bom, out.data, out.length);
		free(out.data);
		out = with_bom;
	}
	*formatted = out.data;
	*formatted_length = out.length;
	return 0;
}
