// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <assert.h>
#include <ctype.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>
#include "diagnostic.h"
#include "ast.h"
#include "identifier.h"
#include "lex.h"
#include "parse.h"
#include "profile_metrics.h"
#include "types.h"
#include "utf8.h"
#include "util.h"

struct parser_recovery {
	jmp_buf environment;
	struct parser_recovery *previous;
	size_t delimiter_depth;
	size_t indent_depth;
	int start_line;
	int start_column;
};

static struct parser_recovery *active_recovery;
static bool tolerant_parser;
static struct token recovery_lookahead;
static bool has_recovery_lookahead;

static noreturn void
recover_lexical_error(void)
{
	if (tolerant_parser && active_recovery) {
		longjmp(active_recovery->environment, 1);
	}
	abort();
}

FORMAT(2, 3) static noreturn void
error(struct location loc, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	diagnostic_vemitf(DIAGNOSTIC_PARSER, loc, fmt, ap);
	va_end(ap);
	if (tolerant_parser && active_recovery) longjmp(active_recovery->environment, 1);
	diagnostic_flush();
	exit(EXIT_PARSE);
}

static void
synassert_msg(bool cond, const char *msg, struct token *tok)
{
	if (!cond) {
		error(tok->loc, "syntax error: %s (found '%s')",
			msg, token_str(tok));
	}
}

static noreturn void
vsynerr(struct token *tok, va_list ap)
{
	enum lexical_token t = va_arg(ap, enum lexical_token);
	char expected[1024] = {0};
	size_t used = 0;
	while (t != T_EOF) {
		int n;
		if (t == T_LITERAL || t == T_NAME) {
			n = snprintf(expected + used, sizeof(expected) - used, "%s",
				lexical_token_str(t));
		} else {
			n = snprintf(expected + used, sizeof(expected) - used, "'%s'",
				lexical_token_str(t));
		}
		if (n < 0 || (size_t)n >= sizeof(expected) - used) break;
		used += (size_t)n;
		t = va_arg(ap, enum lexical_token);
		if (t != T_EOF) {
			n = snprintf(expected + used, sizeof(expected) - used, ", ");
			if (n < 0 || (size_t)n >= sizeof(expected) - used) break;
			used += (size_t)n;
		}
	}
	diagnostic_emitf(DIAGNOSTIC_PARSER, tok->loc,
		"syntax error: expected %s, found '%s'", expected, token_str(tok));
	if (tolerant_parser && active_recovery) {
		recovery_lookahead = *tok;
		has_recovery_lookahead = true;
		longjmp(active_recovery->environment, 1);
	}
	diagnostic_flush();
	exit(EXIT_PARSE);
}

static noreturn void
synerr(struct token *tok, ...)
{
	va_list ap;
	va_start(ap, tok);
	vsynerr(tok, ap);
	va_end(ap);
}

static void
synassert(bool cond, struct token *tok, ...)
{
	if (!cond) {
		va_list ap;
		va_start(ap, tok);
		vsynerr(tok, ap);
		va_end(ap);
	}
}

// Error if the next token is not the provided type.
static void
want(struct lexer *lexer, enum lexical_token ltok, struct token *tok)
{
	struct token _tok = {0};
	struct token *out = tok ? tok : &_tok;
	lex(lexer, out);
	synassert(out->token == ltok, out, ltok, T_EOF);
}

static struct ast_expression *
mkexpr(struct location loc)
{
	struct ast_expression * volatile exp =
		xcalloc(1, sizeof(struct ast_expression));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	exp->loc = loc;
	return exp;
}

static struct ast_type *
mktype(struct location loc)
{
	struct ast_type *t = xcalloc(1, sizeof(struct ast_type));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	t->loc = loc;
	return t;
}

static struct ast_function_parameters *
mkfuncparams(struct location loc)
{
	struct ast_function_parameters *p =
		xcalloc(1, sizeof(struct ast_function_parameters));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	p->loc = loc;
	return p;
}

static void parse_program(struct lexer *lexer, struct ast_subunit *subunit);

static void
parse_separators(struct lexer *lexer)
{
	struct token tok;
	while (lex(lexer, &tok) == T_NEWLINE) ;
	unlex(lexer, &tok);
}

static struct ast_expression *
parse_expression_impl(struct lexer *lexer);
static struct ast_expression *parse_statement(struct lexer *lexer, bool *compound);
static struct ast_expression *parse_indented_block(struct lexer *lexer, bool allow_empty);

static enum type_storage
primitive_storage(const char *name)
{
	static const struct { const char *name; enum type_storage storage; } primitives[] = {
		{"Bool", STORAGE_BOOL}, {"String", STORAGE_STRING},
		{"Unit", STORAGE_VOID}, {"i32", STORAGE_I32},
		{"f32", STORAGE_F32}, {"f64", STORAGE_F64},
		{"i8", STORAGE_I8}, {"i16", STORAGE_I16},
		{"i64", STORAGE_I64}, {"int", STORAGE_INT},
		{"rune", STORAGE_RUNE}, {"size", STORAGE_SIZE},
		{"u8", STORAGE_U8}, {"u16", STORAGE_U16},
		{"u32", STORAGE_U32}, {"u64", STORAGE_U64},
		{"uint", STORAGE_UINT}, {"uintptr", STORAGE_UINTPTR},
	};
	for (size_t i = 0; i < sizeof(primitives) / sizeof(primitives[0]); ++i) {
		if (strcmp(name, primitives[i].name) == 0) {
			return primitives[i].storage;
		}
	}
	return STORAGE_ALIAS;
}

/* type_name ::= primitive_type | identifier */
static struct ast_type *
parse_type_name(struct lexer *lexer)
{
	struct token tok;
	enum lexical_token kind = lex(lexer, &tok);
	if (kind == T_NONE && tolerant_parser) recover_lexical_error();
	if (kind != T_NAME && kind != T_RESERVED) {
		synerr(&tok, T_NAME, T_EOF);
	}
	enum type_storage storage = primitive_storage(tok.name);
	if (kind == T_RESERVED && storage == STORAGE_ALIAS) {
		synerr(&tok, T_NAME, T_EOF);
	}
	struct ast_type *type = mktype(tok.loc);
	type->storage = storage;
	type->alias = intern_name(lexer->itbl, tok.name);
	return type;
}

static struct ast_type *
parse_value_type(struct lexer *lexer)
{
	struct token tok;
	if (lex(lexer, &tok) == T_TIMES) {
		struct ast_type *pointer = mktype(tok.loc);
		pointer->storage = STORAGE_POINTER;
		if (lex(lexer, &tok) == T_CONST) {
			pointer->pointer.readonly = true;
		} else {
			unlex(lexer, &tok);
		}
		pointer->pointer.referent = parse_value_type(lexer);
		if (lex(lexer, &tok) == T_QUESTION) {
			pointer->pointer.nullable = true;
		} else {
			unlex(lexer, &tok);
		}
		return pointer;
	}
	unlex(lexer, &tok);
	struct ast_type *type = parse_type_name(lexer);
	if (lex(lexer, &tok) == T_LESS) {
		if (type->storage != STORAGE_ALIAS) {
			synassert_msg(false, "only named struct types accept a type argument", &tok);
		}
		type->argument = parse_value_type(lexer);
		want(lexer, T_GREATER, NULL);
	} else {
		unlex(lexer, &tok);
	}
	struct ast_type *array_root = NULL;
	struct ast_type *array_tail = NULL;
	for (;;) {
		if (lex(lexer, &tok) != T_LBRACKET) {
			unlex(lexer, &tok);
			break;
		}
		struct token length;
		if (lex(lexer, &length) == T_RBRACKET) {
			/* An unsized array type is the source spelling for a slice. */
			struct ast_type *array = mktype(type->loc);
			array->storage = STORAGE_ARRAY;
			array->array.length = NULL;
			if (array_tail) {
				array_tail->array.members = array;
			} else {
				array_root = array;
			}
			array_tail = array;
			continue;
		}
		if (length.token != T_LITERAL ||
		    (length.storage != STORAGE_ICONST && length.storage != STORAGE_U64)) {
			synassert_msg(false, "expected fixed array length", &length);
		}
		want(lexer, T_RBRACKET, NULL);
		struct ast_type *array = mktype(type->loc);
		array->storage = STORAGE_ARRAY;
		array->array.length = mkexpr(length.loc);
		array->array.length->type = EXPR_LITERAL;
		array->array.length->literal.storage = length.storage;
		array->array.length->literal.ival = length.ival;
		array->array.length->literal.uval = length.uval;
		if (array_tail) {
			array_tail->array.members = array;
		} else {
			array_root = array;
		}
		array_tail = array;
	}
	if (array_tail) {
		array_tail->array.members = type;
		return array_root;
	}
	return type;
}

static struct ast_expression *
parse_name_expression(struct lexer *lexer, struct token tok, const char *name)
{
	struct ast_expression *expr = mkexpr(tok.loc);
	expr->type = EXPR_ACCESS;
	expr->access.type = ACCESS_IDENTIFIER;
	expr->access.ident = intern_name(lexer->itbl, name ? name : tok.name);
	return expr;
}

static enum binarithm_operator
binary_operator(enum lexical_token token)
{
	switch (token) {
	case T_OR: return BIN_LOR;
	case T_AND: return BIN_LAND;
	case T_LEQUAL: return BIN_LEQUAL;
	case T_NEQUAL: return BIN_NEQUAL;
	case T_LESS: return BIN_LESS;
	case T_LESSEQ: return BIN_LESSEQ;
	case T_GREATER: return BIN_GREATER;
	case T_GREATEREQ: return BIN_GREATEREQ;
	case T_PLUS: return BIN_PLUS;
	case T_MINUS: return BIN_MINUS;
	case T_TIMES: return BIN_TIMES;
	case T_DIV: return BIN_DIV;
	case T_MODULO: return BIN_MODULO;
	default: abort();
	}
}

static struct ast_expression_list *
parse_arguments(struct lexer *lexer, enum lexical_token closing)
{
	struct ast_expression_list *head = NULL;
	struct ast_expression_list **next = &head;
	struct token tok;
	if (lex(lexer, &tok) == closing) {
		return NULL;
	}
	unlex(lexer, &tok);
	for (;;) {
		struct ast_expression_list *argument =
			xcalloc(1, sizeof(struct ast_expression_list));
		vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
		*next = argument;
		argument->expr = parse_expression_impl(lexer);
		next = &argument->next;
		if (lex(lexer, &tok) == closing) {
			break;
		}
		if (closing == T_RPAREN) {
			if (tok.token != T_COMMA) synerr(&tok, T_COMMA, T_RPAREN, T_EOF);
		} else if (tok.token != T_COMMA) {
			synerr(&tok, T_COMMA, T_RBRACKET, T_EOF);
		}
		if (lex(lexer, &tok) == closing) {
			break;
		}
		unlex(lexer, &tok);
	}
	return head;
}

static struct ast_expression *
parse_primary_expression(struct lexer *lexer)
{
	struct token tok;
	struct ast_expression *expr;
	switch (lex(lexer, &tok)) {
	case T_LITERAL:
		expr = mkexpr(tok.loc);
		expr->type = EXPR_LITERAL;
		expr->literal.storage = tok.storage;
		switch (tok.storage) {
		case STORAGE_STRING:
			expr->literal.string.value = xcalloc(tok.string.len + 1, 1);
			memcpy(expr->literal.string.value, tok.string.value, tok.string.len);
			expr->literal.string.len = tok.string.len;
			break;
		case STORAGE_FCONST: case STORAGE_F32: case STORAGE_F64:
			expr->literal.fval = tok.fval; break;
		case STORAGE_U8: case STORAGE_U16: case STORAGE_U32: case STORAGE_U64:
		case STORAGE_UINT: case STORAGE_UINTPTR: case STORAGE_SIZE:
			expr->literal.uval = tok.uval; break;
		default:
			expr->literal.ival = tok.ival; break;
		}
		break;
	case T_TRUE: case T_FALSE:
		expr = mkexpr(tok.loc);
		expr->type = EXPR_LITERAL;
		expr->literal.storage = STORAGE_BOOL;
		expr->literal.bval = tok.token == T_TRUE;
		break;
	case T_NAME:
		expr = parse_name_expression(lexer, tok, NULL); break;
	case T_NULL:
		expr = mkexpr(tok.loc);
		expr->type = EXPR_LITERAL;
		expr->literal.storage = STORAGE_NULL;
		break;
	case T_NONE:
		if (!tolerant_parser) synerr(&tok, T_LITERAL, T_TRUE, T_FALSE,
			T_NAME, T_LPAREN, T_LBRACKET, T_EOF);
		recover_lexical_error();
	case T_LPAREN:
		expr = parse_expression_impl(lexer);
		want(lexer, T_RPAREN, NULL);
		break;
	case T_LBRACKET:;
		expr = mkexpr(tok.loc);
		expr->type = EXPR_LITERAL;
		expr->literal.storage = STORAGE_ARRAY;
		expr->literal.array.exprs = parse_arguments(lexer, T_RBRACKET);
		break;
	default:
		synerr(&tok, T_LITERAL, T_TRUE, T_FALSE, T_NAME,
			T_LPAREN, T_LBRACKET, T_EOF);
	}
	return expr;
}

static struct ast_expression *
parse_postfix_expression(struct lexer *lexer)
{
	struct ast_expression *expr = parse_primary_expression(lexer);
	struct token tok;
	for (;;) {
		if (lex(lexer, &tok) == T_LPAREN) {
			struct ast_expression *call = mkexpr(expr->loc);
			call->type = EXPR_CALL;
			call->call.lvalue = expr;
			call->call.args = parse_arguments(lexer, T_RPAREN);
			expr = call;
			continue;
		}
		if (tok.token == T_LBRACKET) {
			struct ast_expression *index = mkexpr(expr->loc);
			index->type = EXPR_ACCESS;
			index->access.type = ACCESS_INDEX;
			index->access.array = expr;
			index->access.index = parse_expression_impl(lexer);
			want(lexer, T_RBRACKET, NULL);
			expr = index;
			continue;
		}
		if (tok.token == T_DOT) {
			struct token field;
			if (lex(lexer, &field) != T_NAME) {
				synerr(&field, T_NAME, T_EOF);
			}
			struct ast_expression *access = mkexpr(expr->loc);
			access->type = EXPR_ACCESS;
			access->access.type = ACCESS_FIELD;
			access->access._struct = expr;
			access->access.field = intern_name(lexer->itbl, field.name);
			access->access.field_loc = field.loc;
			expr = access;
			continue;
		}
		unlex(lexer, &tok);
		return expr;
	}
}

static struct ast_expression *
parse_cast_expression(struct lexer *lexer)
{
	struct ast_expression *expr = parse_postfix_expression(lexer);
	struct token tok;
	while (lex(lexer, &tok) == T_AS) {
		struct ast_expression *cast = mkexpr(expr->loc);
		cast->type = EXPR_CAST;
		cast->cast.value = expr;
		cast->cast.target = parse_value_type(lexer);
		expr = cast;
	}
	unlex(lexer, &tok);
	return expr;
}

static struct ast_expression *
parse_unary_expression(struct lexer *lexer)
{
	struct token tok;
	enum lexical_token kind = lex(lexer, &tok);
	if (kind == T_PLUS || kind == T_MINUS || kind == T_NOT
			|| kind == T_AMPERSAND || kind == T_TIMES) {
		struct ast_expression *expr = mkexpr(tok.loc);
		expr->type = EXPR_UNARITHM;
		if (kind == T_AMPERSAND) {
			expr->unarithm.op = AST_UN_ADDRESS;
			struct token qualifier;
			if (lex(lexer, &qualifier) == T_MUT) {
				expr->unarithm.readonly = false;
			} else {
				expr->unarithm.readonly = true;
				unlex(lexer, &qualifier);
			}
		} else {
			expr->unarithm.op = kind == T_PLUS ? AST_UN_PLUS :
				kind == T_MINUS ? AST_UN_MINUS :
				kind == T_TIMES ? AST_UN_DEREF : AST_UN_NOT;
		}
		expr->unarithm.operand = parse_unary_expression(lexer);
		return expr;
	}
	unlex(lexer, &tok);
	return parse_cast_expression(lexer);
}

static struct ast_expression *
make_binary_expression(struct token tok, struct ast_expression *left,
	struct ast_expression *right)
{
	struct ast_expression *expr = mkexpr(tok.loc);
	expr->type = EXPR_BINARITHM;
	expr->binarithm.op = binary_operator(tok.token);
	expr->binarithm.lvalue = left;
	expr->binarithm.rvalue = right;
	return expr;
}

static struct ast_expression *
parse_multiplicative_expression(struct lexer *lexer)
{
	struct ast_expression *left = parse_unary_expression(lexer);
	struct token tok;
	for (;;) {
		enum lexical_token kind = lex(lexer, &tok);
		if (kind != T_TIMES && kind != T_DIV && kind != T_MODULO) {
			unlex(lexer, &tok);
			return left;
		}
		left = make_binary_expression(tok, left,
			parse_unary_expression(lexer));
	}
}

static struct ast_expression *
parse_additive_expression(struct lexer *lexer)
{
	struct ast_expression *left = parse_multiplicative_expression(lexer);
	struct token tok;
	for (;;) {
		enum lexical_token kind = lex(lexer, &tok);
		if (kind != T_PLUS && kind != T_MINUS) {
			unlex(lexer, &tok);
			return left;
		}
		left = make_binary_expression(tok, left,
			parse_multiplicative_expression(lexer));
	}
}

static bool
is_comparison_operator(enum lexical_token token)
{
	switch (token) {
	case T_LEQUAL: case T_NEQUAL: case T_LESS: case T_LESSEQ:
	case T_GREATER: case T_GREATEREQ:
		return true;
	default:
		return false;
}
}

static struct ast_expression *
parse_comparison_expression(struct lexer *lexer)
{
	struct ast_expression *left = parse_additive_expression(lexer);
	struct token tok;
	for (;;) {
		if (!is_comparison_operator(lex(lexer, &tok))) {
			unlex(lexer, &tok);
			return left;
		}
		left = make_binary_expression(tok, left,
			parse_additive_expression(lexer));
	}
}

static struct ast_expression *
parse_and_expression(struct lexer *lexer)
{
	struct ast_expression *left = parse_comparison_expression(lexer);
	struct token tok;
	for (;;) {
		if (lex(lexer, &tok) != T_AND) {
			unlex(lexer, &tok);
			return left;
		}
		left = make_binary_expression(tok, left,
			parse_comparison_expression(lexer));
}
}

static struct ast_expression *
parse_or_expression(struct lexer *lexer)
{
	struct ast_expression *left = parse_and_expression(lexer);
	struct token tok;
	for (;;) {
		if (lex(lexer, &tok) != T_OR) {
			unlex(lexer, &tok);
			return left;
		}
		left = make_binary_expression(tok, left, parse_and_expression(lexer));
}
}

static struct ast_expression *
parse_expression_impl(struct lexer *lexer)
{
	return parse_or_expression(lexer);
}

static bool
recovery_keyword(enum lexical_token token)
{
	switch (token) {
	case T_PROC: case T_EXTERN: case T_STRUCT: case T_CONST: case T_MUT:
	case T_IMPORT: case T_IF: case T_ELIF: case T_ELSE: case T_WHILE:
	case T_FOR: case T_PRINTN: case T_PRINTLN: case T_RETURN:
	case T_BREAK: case T_CONTINUE:
		return true;
	default:
		return false;
	}
}

static void
recover_parser(struct lexer *lexer, const struct parser_recovery *frame)
{
	lexer->nun = 0;
	lexer->ndelimiters = frame->delimiter_depth;
	if (has_recovery_lookahead) {
		struct token token = recovery_lookahead;
		has_recovery_lookahead = false;
		if (token.token == T_NEWLINE || token.token == T_DEDENT
				|| token.token == T_EOF
				|| (token.loc.lineno > frame->start_line
					&& (recovery_keyword(token.token)
						|| (frame->start_column > 0
							&& token.loc.colno <= frame->start_column)))) {
			unlex(lexer, &token);
			return;
		}
	}
	for (;;) {
		struct token token;
		enum lexical_token kind = lex(lexer, &token);
		if (kind == T_EOF) { unlex(lexer, &token); return; }
		if (kind == T_DEDENT) {
			if (lexer->nindents < frame->indent_depth) {
				unlex(lexer, &token);
				return;
			}
			continue;
		}
		if (kind == T_NEWLINE && lexer->nindents <= frame->indent_depth)
			return;
		if (token.loc.lineno > frame->start_line
				&& (recovery_keyword(kind)
					|| (frame->start_column > 0
						&& token.loc.colno <= frame->start_column))) {
			unlex(lexer, &token);
			return;
		}
	}
}

static void
parser_recovered_error(struct location loc, const char *message)
{
	if (tolerant_parser) diagnostic_emitf(DIAGNOSTIC_PARSER, loc, "%s", message);
	else error(loc, "%s", message);
}

static void
skip_indented_region(struct lexer *lexer)
{
	size_t target_depth = lexer->nindents ? lexer->nindents - 1 : 0;
	struct token tok;
	for (;;) {
		enum lexical_token kind = lex(lexer, &tok);
		if (kind == T_EOF) { unlex(lexer, &tok); return; }
		if (kind == T_DEDENT && lexer->nindents <= target_depth) {
			if (lexer->nindents < target_depth) unlex(lexer, &tok);
			return;
		}
	}
}

static struct ast_expression *
parse_indented_block(struct lexer *lexer, bool allow_empty)
{
	struct token tok;
	want(lexer, T_NEWLINE, &tok);
	if (lex(lexer, &tok) != T_INDENT) {
		if (!allow_empty) synerr(&tok, T_INDENT, T_EOF);
		unlex(lexer, &tok);
		struct ast_expression *empty = mkexpr(tok.loc);
		empty->type = EXPR_COMPOUND;
		empty->compound.list.expr = mkexpr(tok.loc);
		empty->compound.list.expr->type = EXPR_YIELD;
		return empty;
	}
	if (tolerant_parser && lexer->nindents > 1
			&& lexer->indents[lexer->nindents - 1]
				!= lexer->indents[lexer->nindents - 2] + 4) {
		parser_recovered_error(tok.loc,
			"block indentation must increase by four spaces");
	}
	struct ast_expression *block = mkexpr(tok.loc);
	block->type = EXPR_COMPOUND;
	struct ast_expression_list *head = NULL;
	struct ast_expression_list **tail = &head;
	for (;;) {
		enum lexical_token kind = lex(lexer, &tok);
		if (kind == T_DEDENT) {
			break;
		}
		if (kind == T_EOF) synerr(&tok, T_DEDENT, T_EOF);
		if (kind == T_INDENT) {
			if (!tolerant_parser) error(tok.loc, "unexpected indentation inside block");
			parser_recovered_error(tok.loc, "unexpected indentation inside block");
			skip_indented_region(lexer);
			continue;
		}
		if (kind == T_NEWLINE) continue;
		unlex(lexer, &tok);
		struct parser_recovery frame = {
			.previous = active_recovery,
			.delimiter_depth = lexer->ndelimiters,
			.indent_depth = lexer->nindents,
			.start_line = tok.loc.lineno,
			.start_column = tok.loc.colno,
		};
		struct ast_expression *statement = NULL;
		bool compound = false;
		has_recovery_lookahead = false;
		active_recovery = &frame;
		if (setjmp(frame.environment) != 0) {
			active_recovery = frame.previous;
			recover_parser(lexer, &frame);
			continue;
		}
		statement = parse_statement(lexer, &compound);
		active_recovery = frame.previous;
		struct ast_expression_list *item =
			xcalloc(1, sizeof(struct ast_expression_list));
		vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
		item->expr = statement;
		*tail = item;
		tail = &item->next;
		if (!compound) {
			kind = lex(lexer, &tok);
			if (kind == T_DEDENT) {
				break;
			}
			if (kind == T_INDENT) {
				if (!tolerant_parser)
					error(tok.loc,
						"unexpected indentation after a simple statement");
				parser_recovered_error(tok.loc,
					"unexpected indentation after a simple statement");
				skip_indented_region(lexer);
				continue;
			}
			if (kind != T_NEWLINE) synerr(&tok, T_NEWLINE, T_DEDENT, T_EOF);
		}
	}
	if (head == NULL) {
		struct ast_expression *yield = mkexpr(block->loc);
		yield->type = EXPR_YIELD;
		block->compound.list.expr = yield;
	} else {
		block->compound.list = *head;
		free(head);
	}
	return block;
}

static struct ast_expression *
parse_if_statement(struct lexer *lexer, struct token first)
{
	struct ast_expression *expr = mkexpr(first.loc);
	expr->type = EXPR_IF;
	expr->_if.cond = parse_expression_impl(lexer);
	expr->_if.true_branch = parse_indented_block(lexer, false);
	struct token tok, separator = {0};
	while (lex(lexer, &tok) == T_NEWLINE) separator = tok;
	if (tok.token == T_ELIF) {
		expr->_if.false_branch = parse_if_statement(lexer, tok);
	} else if (tok.token == T_ELSE) {
		expr->_if.false_branch = parse_indented_block(lexer, false);
	} else {
		unlex(lexer, &tok);
		if (separator.token == T_NEWLINE) unlex(lexer, &separator);
	}
	return expr;
}

static struct ast_expression *
parse_while_statement(struct lexer *lexer, struct token tok)
{
	struct ast_expression *loop = mkexpr(tok.loc);
	loop->type = EXPR_FOR;
	loop->_for.kind = FOR_ACCUMULATOR;
	loop->_for.cond = parse_expression_impl(lexer);
	loop->_for.body = parse_indented_block(lexer, false);
	return loop;
}

static struct ast_expression *
parse_for_statement(struct lexer *lexer, struct token tok)
{
	struct token name;
	if (lex(lexer, &name) != T_NAME) synerr(&name, T_NAME, T_EOF);
	struct ident *ident = intern_name(lexer->itbl, name.name);
	struct token in;
	if (lex(lexer, &in) != T_IN) synerr(&in, T_IN, T_EOF);
	struct ast_expression *lower = parse_expression_impl(lexer);
	struct token dots;
	if (lex(lexer, &dots) != T_DOUBLE_DOT) synerr(&dots, T_DOUBLE_DOT, T_EOF);
	struct ast_expression *upper = parse_expression_impl(lexer);
	struct ast_expression *loop = mkexpr(tok.loc);
	loop->type = EXPR_FOR;
	loop->_for.kind = FOR_ACCUMULATOR;
	loop->_for.bindings = mkexpr(name.loc);
	loop->_for.bindings->type = EXPR_BINDING;
	loop->_for.bindings->binding.names.name = ident;
	loop->_for.bindings->binding.names.loc = name.loc;
	loop->_for.bindings->binding.is_mutable = true;
	loop->_for.bindings->binding.initializer = lower;
	struct ast_expression *access = mkexpr(name.loc);
	access->type = EXPR_ACCESS;
	access->access.type = ACCESS_IDENTIFIER;
	access->access.ident = ident;
	loop->_for.cond = mkexpr(name.loc);
	loop->_for.cond->type = EXPR_BINARITHM;
	loop->_for.cond->binarithm.op = BIN_LESS;
	loop->_for.cond->binarithm.lvalue = access;
	loop->_for.cond->binarithm.rvalue = upper;
	struct ast_expression *step = mkexpr(name.loc);
	step->type = EXPR_ASSIGN;
	step->assign.op = BIN_PLUS;
	step->assign.object = mkexpr(name.loc);
	step->assign.object->type = EXPR_ACCESS;
	step->assign.object->access.type = ACCESS_IDENTIFIER;
	step->assign.object->access.ident = ident;
	step->assign.value = mkexpr(name.loc);
	step->assign.value->type = EXPR_LITERAL;
	step->assign.value->literal.storage = STORAGE_ICONST;
	step->assign.value->literal.ival = 1;
	loop->_for.afterthought = step;
	loop->_for.body = parse_indented_block(lexer, false);
	return loop;
}

static bool
parse_assignment_operator(enum lexical_token token, enum binarithm_operator *op)
{
	switch (token) {
	case T_EQUAL: *op = BIN_LEQUAL; return true;
	case T_PLUSEQ: *op = BIN_PLUS; return true;
	case T_MINUSEQ: *op = BIN_MINUS; return true;
	case T_TIMESEQ: *op = BIN_TIMES; return true;
	case T_DIVEQ: *op = BIN_DIV; return true;
	case T_MODEQ: *op = BIN_MODULO; return true;
	default: return false;
	}
}

static struct ast_expression *
parse_statement(struct lexer *lexer, bool *compound)
{
	struct token tok;
	enum lexical_token kind = lex(lexer, &tok);
	*compound = false;
	if (kind == T_PRINTN || kind == T_PRINTLN) {
		struct ast_expression *output = mkexpr(tok.loc);
		output->type = EXPR_OUTPUT;
		output->output.newline = kind == T_PRINTLN;
		want(lexer, T_LPAREN, NULL);
		struct token next;
		if (lex(lexer, &next) == T_RPAREN)
			synerr(&next, T_LITERAL, T_NAME, T_LPAREN, T_LBRACKET, T_EOF);
		unlex(lexer, &next);
		output->output.value = parse_expression_impl(lexer);
		if (lex(lexer, &next) == T_COMMA) {
			want(lexer, T_RPAREN, NULL);
		} else if (next.token != T_RPAREN) {
			synerr(&next, T_COMMA, T_RPAREN, T_EOF);
		}
		return output;
	}
	if (kind == T_CONST || kind == T_MUT) {
		struct ast_expression *decl = mkexpr(tok.loc);
		decl->type = EXPR_BINDING;
		struct ast_expression_binding *binding = &decl->binding;
		binding->is_mutable = kind == T_MUT;
		if (lex(lexer, &tok) != T_NAME) synerr(&tok, T_NAME, T_EOF);
		binding->names.name = intern_name(lexer->itbl, tok.name);
		binding->names.loc = tok.loc;
		if (lex(lexer, &tok) == T_COLON) binding->type = parse_value_type(lexer);
		else unlex(lexer, &tok);
		if (lex(lexer, &tok) == T_EQUAL) {
			binding->initializer = parse_expression_impl(lexer);
		} else {
			unlex(lexer, &tok);
			if (!binding->is_mutable || !binding->type)
				synerr(&tok, T_EQUAL, T_EOF);
		}
		return decl;
	}
	if (kind == T_RETURN || kind == T_BREAK || kind == T_CONTINUE) {
		struct ast_expression *control = mkexpr(tok.loc);
		control->type = kind == T_RETURN ? EXPR_RETURN :
			kind == T_BREAK ? EXPR_BREAK : EXPR_CONTINUE;
		if (kind == T_RETURN) {
			lex(lexer, &tok);
			if (tok.token != T_NEWLINE && tok.token != T_DEDENT && tok.token != T_EOF) {
				unlex(lexer, &tok);
				control->control.value = parse_expression_impl(lexer);
			} else unlex(lexer, &tok);
		}
		return control;
	}
	if (kind == T_IF) { *compound = true; return parse_if_statement(lexer, tok); }
	if (kind == T_WHILE) { *compound = true; return parse_while_statement(lexer, tok); }
	if (kind == T_FOR) { *compound = true; return parse_for_statement(lexer, tok); }
	if (kind == T_PROC) error(tok.loc, "nested procedures are not implemented");
	unlex(lexer, &tok);
	struct ast_expression *left = parse_expression_impl(lexer);
	lex(lexer, &tok);
	if (tolerant_parser && tok.token == T_NONE) {
		recover_lexical_error();
	}
	enum binarithm_operator op;
	if (!parse_assignment_operator(tok.token, &op)) { unlex(lexer, &tok); return left; }
	struct ast_expression *assign = mkexpr(tok.loc);
	assign->type = EXPR_ASSIGN;
	assign->assign.op = op;
	assign->assign.object = left;
	assign->assign.value = parse_expression_impl(lexer);
	return assign;
}

static struct ast_function_parameters *
parse_parameters(struct lexer *lexer)
{
	struct ast_function_parameters *head = NULL;
	struct ast_function_parameters **next = &head;
	struct token tok;
	want(lexer, T_LPAREN, NULL);
	if (lex(lexer, &tok) == T_RPAREN) {
		return NULL;
	}
	unlex(lexer, &tok);
	for (;;) {
		struct ast_function_parameters *parameter = mkfuncparams(lexer->loc);
		*next = parameter;
		if (lex(lexer, &tok) != T_NAME) synerr(&tok, T_NAME, T_EOF);
		parameter->loc = tok.loc;
		parameter->name = intern_name(lexer->itbl, tok.name);
		want(lexer, T_COLON, NULL);
		parameter->type = parse_value_type(lexer);
		next = &parameter->next;
		if (lex(lexer, &tok) == T_RPAREN) {
			break;
		}
		if (tok.token != T_COMMA) synerr(&tok, T_COMMA, T_RPAREN, T_EOF);
		if (lex(lexer, &tok) == T_RPAREN) {
			break;
		}
		unlex(lexer, &tok);
	}
	return head;
}

static void
parse_procedure(struct lexer *lexer, struct ast_decl *decl, bool external,
	struct location loc)
{
	struct token tok;
	decl->loc = loc;
	decl->decl_type = ADECL_FUNC;
	if (lex(lexer, &tok) != T_NAME) synerr(&tok, T_NAME, T_EOF);
	decl->name_loc = tok.loc;
	decl->function.ident = intern_name(lexer->itbl, tok.name);
	if (strcmp(tok.name, "main") == 0) decl->exported = true;
	decl->function.prototype.params = parse_parameters(lexer);
	if (lex(lexer, &tok) == T_ARROW) {
		decl->function.prototype.result = parse_value_type(lexer);
	} else {
		unlex(lexer, &tok);
		decl->function.prototype.result = mktype(loc);
		decl->function.prototype.result->storage = STORAGE_VOID;
	}
	if (external) {
		decl->function.body = NULL;
	} else {
		decl->function.body = parse_indented_block(lexer, true);
	}
}

static struct ast_type *
parse_struct_fields(struct lexer *lexer)
{
	struct token tok;
	struct ast_type *type = mktype(lexer->loc);
	type->storage = STORAGE_STRUCT;
	if (lex(lexer, &tok) != T_NEWLINE) synerr(&tok, T_NEWLINE, T_EOF);
	if (lex(lexer, &tok) != T_INDENT) {
		unlex(lexer, &tok);
		return type;
	}
	if (tolerant_parser && lexer->nindents > 1
			&& lexer->indents[lexer->nindents - 1]
				!= lexer->indents[lexer->nindents - 2] + 4) {
		parser_recovered_error(tok.loc,
			"struct field indentation must increase by four spaces");
	}
	struct ast_struct_union_field *head = NULL;
	struct ast_struct_union_field **next = &head;
	for (;;) {
		enum lexical_token kind = lex(lexer, &tok);
		if (kind == T_DEDENT) break;
		if (kind == T_NEWLINE) continue;
		if (kind == T_INDENT) {
			if (!tolerant_parser)
				error(tok.loc, "unexpected indentation in struct declaration");
			parser_recovered_error(tok.loc,
				"unexpected indentation in struct declaration");
			skip_indented_region(lexer);
			continue;
		}
		if (kind != T_NAME) synerr(&tok, T_NAME, T_DEDENT, T_EOF);
		struct ast_struct_union_field *field = xcalloc(1, sizeof(*field));
		vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
		*next = field;
		next = &field->next;
		field->name = tok.name;
		field->name_loc = tok.loc;
		want(lexer, T_COLON, NULL);
		field->type = parse_value_type(lexer);
		kind = lex(lexer, &tok);
		if (kind == T_COMMA) {
			kind = lex(lexer, &tok);
			if (kind == T_NAME) unlex(lexer, &tok);
			else if (kind == T_NEWLINE || kind == T_DEDENT) {
				if (kind == T_DEDENT) break;
				continue;
			} else synerr(&tok, T_NAME, T_NEWLINE, T_DEDENT, T_EOF);
		} else if (kind == T_NEWLINE) {
			continue;
		} else if (kind == T_DEDENT) {
			break;
		} else {
			synerr(&tok, T_COMMA, T_NEWLINE, T_DEDENT, T_EOF);
		}
	}
	if (head) {
		type->struct_union.fields = *head;
		free(head);
	}
	return type;
}

static struct ident *
parse_import_path_identifier(struct lexer *lexer, const char *path)
{
	size_t len = strlen(path);
	if (len > 5 && strcmp(path + len - 5, ".vitl") == 0) len -= 5;
	char *copy = xcalloc(len + 1, 1);
	memcpy(copy, path, len);
	struct ident *ident = NULL;
	char *part = copy;
	for (size_t i = 0; i <= len; i++) {
		if (copy[i] == '/' || copy[i] == '\0' ||
		    (copy[i] == ':' && copy[i + 1] == ':')) {
			char end = copy[i];
			copy[i] = '\0';
			ident = intern_ident(lexer->itbl,
				intern_copy(lexer->itbl, part), ident);
			if (end == ':') { copy[++i] = '\0'; }
			part = copy + i + 1;
		}
	}
	free(copy);
	return ident;
}

static struct ast_imports *
parse_import_declaration(struct lexer *lexer, struct token directive)
{
	struct ast_imports *import = xcalloc(1, sizeof(*import));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	import->loc = directive.loc;
	const char *path = full_sources && directive.loc.file >= 0
		? full_sources[directive.loc.file] : sources[directive.loc.file];
	import->source_path = xstrdup(path);
	import->ident = parse_import_path_identifier(lexer, directive.name);
	return import;
}

static void
parse_struct_declaration(struct lexer *lexer, struct ast_decl *decl,
	struct token keyword)
{
	struct token name;
	if (lex(lexer, &name) != T_NAME) synerr(&name, T_NAME, T_EOF);
	decl->decl_type = ADECL_TYPE;
	decl->name_loc = name.loc;
	decl->type.ident = intern_name(lexer->itbl, name.name);
	struct token maybe_generic;
	if (lex(lexer, &maybe_generic) == T_LESS) {
		struct token parameter;
		if (lex(lexer, &parameter) != T_NAME) synerr(&parameter, T_NAME, T_EOF);
		decl->type.parameter = intern_name(lexer->itbl, parameter.name);
		want(lexer, T_GREATER, NULL);
	} else {
		unlex(lexer, &maybe_generic);
	}
	decl->type.type = parse_struct_fields(lexer);
	decl->loc = keyword.loc;
}

static void
parse_global_declaration(struct lexer *lexer, struct ast_decl *decl,
	enum lexical_token kind)
{
	struct ast_global_decl *global;
	if (kind == T_CONST) {
		decl->decl_type = ADECL_CONST;
		global = &decl->constant;
	} else {
		decl->decl_type = ADECL_GLOBAL;
		global = &decl->global;
	}
	struct token tok;
	if (lex(lexer, &tok) != T_NAME) synerr(&tok, T_NAME, T_EOF);
	decl->name_loc = tok.loc;
	global->ident = intern_name(lexer->itbl, tok.name);
	if (lex(lexer, &tok) == T_COLON) global->type = parse_value_type(lexer);
	else unlex(lexer, &tok);
	if (lex(lexer, &tok) == T_EQUAL) {
		global->init = parse_expression_impl(lexer);
	} else {
		unlex(lexer, &tok);
		if (kind == T_CONST || !global->type) {
			error(tok.loc,
				"global const needs an initializer; global mut needs a type or initializer");
		}
	}
}

static void
parse_program(struct lexer *lexer, struct ast_subunit *subunit)
{
	struct ast_decls ** volatile next_decl = &subunit->decls;
	struct ast_imports ** volatile next_import = &subunit->imports;
	for (;;) {
		parse_separators(lexer);
		struct parser_recovery frame = {
			.previous = active_recovery,
			.delimiter_depth = lexer->ndelimiters,
			.indent_depth = lexer->nindents,
			.start_line = lexer->loc.lineno,
		};
		has_recovery_lookahead = false;
		active_recovery = &frame;
		if (setjmp(frame.environment) != 0) {
			active_recovery = frame.previous;
			recover_parser(lexer, &frame);
			continue;
		}
		struct token tok;
		enum lexical_token kind = lex(lexer, &tok);
		if (kind == T_EOF) {
			active_recovery = frame.previous;
			break;
		}
		if (kind == T_NONE) {
			active_recovery = frame.previous;
			recover_parser(lexer, &frame);
			continue;
		}
		if (kind == T_INDENT) {
			error(tok.loc, "unexpected indentation at top level");
		}
		if (kind == T_DEDENT) {
			error(tok.loc, "unexpected dedentation at top level");
		}
		bool compound = kind == T_PROC || kind == T_STRUCT;
		struct ast_imports *parsed_import = NULL;
		struct ast_decl parsed_decl = {0};
		if (kind == T_IMPORT) {
			if (tok.name && tok.name[0])
				parsed_import = parse_import_declaration(lexer, tok);
		} else {
			parsed_decl.loc = tok.loc;
			if (kind == T_EXTERN) {
				struct token proc;
				if (lex(lexer, &proc) != T_PROC) synerr(&proc, T_PROC, T_EOF);
				parse_procedure(lexer, &parsed_decl, true, tok.loc);
			} else if (kind == T_PROC) {
				parse_procedure(lexer, &parsed_decl, false, tok.loc);
			} else if (kind == T_STRUCT) {
				parse_struct_declaration(lexer, &parsed_decl, tok);
			} else if (kind == T_CONST || kind == T_MUT) {
				parse_global_declaration(lexer, &parsed_decl, kind);
			} else {
				synerr(&tok, T_PROC, T_EXTERN, T_STRUCT, T_CONST, T_MUT,
					T_IMPORT, T_EOF);
			}
		}
		kind = lex(lexer, &tok);
		if (kind == T_NEWLINE || kind == T_EOF) {
			unlex(lexer, &tok);
		} else if (compound) {
			unlex(lexer, &tok);
		} else {
			synerr(&tok, T_NEWLINE, T_EOF);
		}
		active_recovery = frame.previous;
		if (parsed_import) {
			*next_import = parsed_import;
			next_import = &parsed_import->next;
		} else if (kind != T_IMPORT) {
			struct ast_decls *item = xcalloc(1, sizeof(*item));
			vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
			item->decl = parsed_decl;
			*next_decl = item;
			next_decl = &item->next;
		}
	}
}

void
parse(struct lexer *lexer, struct ast_subunit *subunit)
{
	tolerant_parser = lexer->tolerant;
	active_recovery = NULL;
	parse_program(lexer, subunit);
	active_recovery = NULL;
	tolerant_parser = false;
}

struct ident *
parse_identifier(struct lexer *lexer, const char *name, bool *trailing)
{
	struct token tok;
	if (!name) { want(lexer, T_NAME, &tok); name = tok.name; }
	if (trailing) *trailing = false;
	return intern_name(lexer->itbl, name);
}

struct ast_type *parse_type(struct lexer *lexer) { return parse_value_type(lexer); }
struct ast_expression *parse_expression(struct lexer *lexer) { return parse_expression_impl(lexer); }
