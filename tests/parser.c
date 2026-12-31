// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"
#include "identifier.h"
#include "lex.h"
#include "parse.h"
#include "util.h"

static void
check(bool condition, const char *message)
{
	if (!condition) {
		fprintf(stderr, "parser AST test failed: %s\n", message);
		exit(EXIT_FAILURE);
	}
}

static size_t
count_parameters(const struct ast_function_parameters *parameter)
{
	size_t count = 0;
	for (; parameter; parameter = parameter->next) count++;
	return count;
}

static size_t
count_fields(const struct ast_struct_union_field *field)
{
	size_t count = field->name ? 1 : 0;
	for (field = field->next; field; field = field->next) count++;
	return count;
}

static size_t
count_expressions(const struct ast_expression_list *expression)
{
	size_t count = 0;
	for (; expression; expression = expression->next) count++;
	return count;
}

static const struct ast_decl *
find_function(const struct ast_subunit *unit, const char *name)
{
	for (const struct ast_decls *item = unit->decls; item; item = item->next) {
		if (item->decl.decl_type == ADECL_FUNC &&
				strcmp(item->decl.function.ident->name, name) == 0) {
			return &item->decl;
		}
	}
	return NULL;
}

static const struct ast_expression *
find_binding(const struct ast_expression *body, const char *name)
{
	for (const struct ast_expression_list *item = &body->compound.list;
			item; item = item->next) {
		const struct ast_expression *expr = item->expr;
		if (expr->type == EXPR_BINDING && expr->binding.names.name &&
				strcmp(expr->binding.names.name->name, name) == 0) {
			return expr;
		}
	}
	return NULL;
}

static const struct ast_expression *
find_assignment(const struct ast_expression *body, const char *name)
{
	for (const struct ast_expression_list *item = &body->compound.list;
			item; item = item->next) {
		const struct ast_expression *expr = item->expr;
		if (expr->type == EXPR_ASSIGN && expr->assign.object &&
			expr->assign.object->type == EXPR_ACCESS &&
			strcmp(expr->assign.object->access.ident->name, name) == 0 &&
			expr->assign.op == BIN_LEQUAL) {
			return expr;
		}
	}
	return NULL;
}

static size_t
count_assignments(const struct ast_expression *body,
	enum binarithm_operator op)
{
	size_t count = 0;
	for (const struct ast_expression_list *item = &body->compound.list;
			item; item = item->next) {
		if (item->expr->type == EXPR_ASSIGN && item->expr->assign.op == op) {
			count++;
		}
	}
	return count;
}

static const struct ast_expression *
find_if_statement(const struct ast_expression *body)
{
	for (const struct ast_expression_list *item = &body->compound.list;
			item; item = item->next) {
		if (item->expr->type == EXPR_IF) return item->expr;
	}
	return NULL;
}

static const struct ast_expression *
find_expression_statement(const struct ast_expression *body,
	enum expr_type type)
{
	for (const struct ast_expression_list *item = &body->compound.list;
			item; item = item->next) {
		if (item->expr->type == type) return item->expr;
	}
	return NULL;
}

static void
check_production_ast(const struct ast_subunit *unit)
{
	size_t declarations = 0;
	size_t imports = 0;
	const struct ast_decl *box = NULL;
	const struct ast_decl *global_values = NULL;
	const struct ast_decl *global_count = NULL;
	for (const struct ast_imports *import = unit->imports;
			import; import = import->next) {
		imports++;
		check(import->ident != NULL && import->source_path != NULL,
			"import declaration did not populate the Vitte import AST");
	}
	for (const struct ast_decls *item = unit->decls; item; item = item->next) {
		declarations++;
		if (item->decl.decl_type == ADECL_TYPE) box = &item->decl;
		if (item->decl.decl_type == ADECL_CONST) global_values = &item->decl;
		if (item->decl.decl_type == ADECL_GLOBAL) global_count = &item->decl;
	}
	check(imports == 1, "expected one parsed import");
	check(declarations == 8, "top-level declarations were lost or duplicated");
	check(global_values && global_values->constant.init &&
		global_values->constant.init->type == EXPR_LITERAL &&
		global_values->constant.init->literal.storage == STORAGE_ARRAY &&
		count_expressions(global_values->constant.init->literal.array.exprs) == 3,
		"global array declaration was not parsed");
	check(global_count && global_count->global.type &&
		global_count->global.type->storage == STORAGE_I64 &&
		global_count->global.init == NULL,
		"typed uninitialized global was not parsed");
	check(box && box->type.parameter && box->type.type &&
		box->type.type->storage == STORAGE_STRUCT &&
		count_fields(&box->type.type->struct_union.fields) == 2,
		"generic structure declaration or fields were not parsed");
	const struct ast_decl *host = find_function(unit, "host_value");
	check(host && host->function.body == NULL &&
		count_parameters(host->function.prototype.params) == 2 &&
		host->function.prototype.result->storage == STORAGE_BOOL,
		"external procedure signature was not parsed");
	const struct ast_decl *square = find_function(unit, "square");
	check(square && square->function.body &&
		count_parameters(square->function.prototype.params) == 1 &&
		square->function.prototype.result->storage == STORAGE_I32,
		"procedure signature or body was not parsed");
	const struct ast_decl *declaration_only =
		find_function(unit, "declaration_only");
	check(declaration_only && declaration_only->function.body &&
		declaration_only->function.body->type == EXPR_COMPOUND &&
		declaration_only->function.body->compound.list.expr &&
		declaration_only->function.body->compound.list.expr->type == EXPR_YIELD,
		"procedure with an omitted body was not parsed");
	const struct ast_decl *main = find_function(unit, "main");
	check(main && main->function.body &&
		main->function.body->type == EXPR_COMPOUND &&
		main->function.body->compound.list.expr != NULL,
		"indented procedure body was not parsed");
	const struct ast_expression *values =
		find_binding(main->function.body, "values");
	check(values && values->binding.type &&
		values->binding.type->storage == STORAGE_ARRAY &&
		count_expressions(values->binding.initializer->literal.array.exprs) == 3,
		"fixed array type or trailing-comma array literal was not parsed");
	const struct ast_expression *bool_boxes =
		find_binding(main->function.body, "bool_boxes");
	check(bool_boxes && bool_boxes->binding.type &&
		bool_boxes->binding.type->storage == STORAGE_ARRAY &&
		bool_boxes->binding.type->array.members->storage == STORAGE_ALIAS &&
		bool_boxes->binding.type->array.members->argument &&
		bool_boxes->binding.type->array.members->argument->storage == STORAGE_BOOL,
		"primitive generic type argument was not parsed as a type name");
	const struct ast_expression *uninitialized =
		find_binding(main->function.body, "uninitialized");
	check(uninitialized && uninitialized->binding.is_mutable &&
		uninitialized->binding.type && !uninitialized->binding.initializer,
		"typed uninitialized local variable was not parsed");
	const struct ast_expression *assignment =
		find_assignment(main->function.body, "number");
	const struct ast_expression *modulo = assignment
		? assignment->assign.value->binarithm.rvalue : NULL;
	const struct ast_expression *division = modulo && modulo->type == EXPR_BINARITHM
		? modulo->binarithm.lvalue : NULL;
	const struct ast_expression *product = division && division->type == EXPR_BINARITHM
		? division->binarithm.lvalue : NULL;
	check(assignment && assignment->assign.value->type == EXPR_BINARITHM &&
		assignment->assign.value->binarithm.op == BIN_MINUS &&
		assignment->assign.value->binarithm.lvalue->type == EXPR_UNARITHM &&
		assignment->assign.value->binarithm.lvalue->unarithm.op == AST_UN_PLUS &&
		modulo && modulo->type == EXPR_BINARITHM &&
		modulo->binarithm.op == BIN_MODULO &&
		division && division->type == EXPR_BINARITHM &&
		division->binarithm.op == BIN_DIV &&
		product && product->type == EXPR_BINARITHM &&
		product->binarithm.op == BIN_TIMES &&
		product->binarithm.lvalue->type == EXPR_UNARITHM &&
		product->binarithm.lvalue->unarithm.op == AST_UN_MINUS,
		"binary operator precedence was not preserved in the AST");
	const struct ast_expression *if_statement = find_if_statement(main->function.body);
	check(if_statement && if_statement->_if.cond->type == EXPR_BINARITHM &&
		if_statement->_if.cond->binarithm.op == BIN_LOR &&
		if_statement->_if.cond->binarithm.rvalue->type == EXPR_BINARITHM &&
		if_statement->_if.cond->binarithm.rvalue->binarithm.op == BIN_LAND,
		"logical operator precedence was not preserved in the AST");
	check(if_statement->_if.false_branch &&
		if_statement->_if.false_branch->type == EXPR_IF &&
		if_statement->_if.false_branch->_if.cond->type == EXPR_UNARITHM &&
		if_statement->_if.false_branch->_if.cond->unarithm.op == AST_UN_NOT &&
		if_statement->_if.false_branch->_if.false_branch &&
		if_statement->_if.false_branch->_if.false_branch->type == EXPR_COMPOUND,
		"elif and else branches were not associated with their if");
	const struct ast_expression *range_loop =
		if_statement->_if.false_branch->_if.false_branch->compound.list.expr;
	check(range_loop && range_loop->type == EXPR_FOR &&
		range_loop->_for.bindings && range_loop->_for.afterthought &&
		range_loop->_for.body &&
		range_loop->_for.body->compound.list.expr &&
		range_loop->_for.body->compound.list.expr->type == EXPR_FOR &&
		!range_loop->_for.body->compound.list.expr->_for.bindings &&
		!range_loop->_for.body->compound.list.expr->_for.afterthought,
		"for-range and nested while blocks were not parsed");
	check(count_assignments(main->function.body, BIN_PLUS) == 1 &&
		count_assignments(main->function.body, BIN_MINUS) == 1 &&
		count_assignments(main->function.body, BIN_TIMES) == 1 &&
		count_assignments(main->function.body, BIN_DIV) == 1 &&
		count_assignments(main->function.body, BIN_MODULO) == 1,
		"compound assignment operators were not preserved in the AST");
	const struct ast_expression *result =
		find_binding(main->function.body, "result");
	check(result && result->binding.initializer->type == EXPR_CALL &&
		result->binding.initializer->call.args &&
		result->binding.initializer->call.args->expr->type == EXPR_ACCESS &&
		result->binding.initializer->call.args->expr->access.type == ACCESS_INDEX,
		"procedure call arguments or array indexing were not parsed");
	check(find_expression_statement(main->function.body, EXPR_CALL) != NULL,
		"expression statement production was not parsed");
	check(square->function.body->compound.list.expr->type == EXPR_RETURN,
		"return statement production was not parsed");
}

int
main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s source.vit\n", argv[0]);
		return EXIT_FAILURE;
	}
	FILE *input = fopen(argv[1], "r");
	if (!input) {
		perror(argv[1]);
		return EXIT_FAILURE;
	}
	const char *source_name = argv[1];
	sources = &source_name;
	full_sources = &source_name;
	nsources = 1;
	struct intern_table identifiers;
	intern_init(&identifiers);
	struct lexer lexer;
	lex_init(&lexer, input, 0, &identifiers);
	struct ast_subunit unit = {0};
	parse(&lexer, &unit);
	lex_finish(&lexer);
	const char *base = strrchr(argv[1], '/');
	base = base ? base + 1 : argv[1];
	if (strcmp(base, "productions.vit") == 0) check_production_ast(&unit);
	ast_destroy(&unit);
	return EXIT_SUCCESS;
}
