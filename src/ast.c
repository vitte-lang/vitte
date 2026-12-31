// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdlib.h>
#include "ast.h"

static void ast_destroy_expression(struct ast_expression *expr);

static void
destroy_type(struct ast_type *type)
{
	if (type == NULL) return;
	destroy_type(type->argument);
	if (type->storage == STORAGE_ARRAY) {
		destroy_type(type->array.members);
		if (type->array.length) {
			free(type->array.length);
		}
	} else if (type->storage == STORAGE_STRUCT) {
		struct ast_struct_union_field *field = &type->struct_union.fields;
		while (field) {
			destroy_type(field->type);
			struct ast_struct_union_field *next = field->next;
			if (field != &type->struct_union.fields) free(field);
			field = next;
		}
	}
	free(type);
}

static void
destroy_expression_list(struct ast_expression_list *list)
{
	while (list) {
		struct ast_expression_list *next = list->next;
		ast_destroy_expression(list->expr);
		free(list);
		list = next;
	}
}

static void
destroy_binding_names(struct ast_binding_names *name)
{
	struct ast_binding_names *next = name->next;
	while (next) {
		struct ast_binding_names *following = next->next;
		free(next);
		next = following;
	}
}

static void
ast_destroy_expression(struct ast_expression *expr)
{
	if (expr == NULL) return;
	switch (expr->type) {
	case EXPR_ACCESS:
		if (expr->access.type == ACCESS_INDEX) {
			ast_destroy_expression(expr->access.array);
			ast_destroy_expression(expr->access.index);
		} else if (expr->access.type == ACCESS_FIELD) {
			ast_destroy_expression(expr->access._struct);
		}
		break;
	case EXPR_ASSIGN:
		ast_destroy_expression(expr->assign.object);
		ast_destroy_expression(expr->assign.value);
		break;
	case EXPR_BINARITHM:
		ast_destroy_expression(expr->binarithm.lvalue);
		ast_destroy_expression(expr->binarithm.rvalue);
		break;
	case EXPR_BINDING:
		destroy_binding_names(&expr->binding.names);
		destroy_type(expr->binding.type);
		ast_destroy_expression(expr->binding.initializer);
		break;
	case EXPR_CALL:
		ast_destroy_expression(expr->call.lvalue);
		destroy_expression_list(expr->call.args);
		break;
	case EXPR_CAST:
		ast_destroy_expression(expr->cast.value);
		destroy_type(expr->cast.target);
		break;
	case EXPR_COMPOUND: {
		struct ast_expression_list *item = &expr->compound.list;
		ast_destroy_expression(item->expr);
		item = item->next;
		while (item) {
			struct ast_expression_list *next = item->next;
			ast_destroy_expression(item->expr);
			free(item);
			item = next;
		}
		break;
	}
	case EXPR_FOR:
		ast_destroy_expression(expr->_for.bindings);
		ast_destroy_expression(expr->_for.cond);
		ast_destroy_expression(expr->_for.afterthought);
		ast_destroy_expression(expr->_for.body);
		ast_destroy_expression(expr->_for.else_branch);
		break;
	case EXPR_IF:
		ast_destroy_expression(expr->_if.cond);
		ast_destroy_expression(expr->_if.true_branch);
		ast_destroy_expression(expr->_if.false_branch);
		break;
	case EXPR_LITERAL:
		if (expr->literal.storage == STORAGE_STRING) {
			free(expr->literal.string.value);
		} else if (expr->literal.storage == STORAGE_ARRAY) {
			destroy_expression_list(expr->literal.array.exprs);
		}
		break;
	case EXPR_BREAK:
	case EXPR_RETURN:
		ast_destroy_expression(expr->control.value);
		break;
	case EXPR_UNARITHM:
		ast_destroy_expression(expr->unarithm.operand);
		break;
	case EXPR_OUTPUT:
		ast_destroy_expression(expr->output.value);
		break;
	case EXPR_CONTINUE:
	case EXPR_DEFINE:
	case EXPR_STRUCT:
	case EXPR_TUPLE:
	case EXPR_UNDEFINED:
	case EXPR_VAARG:
	case EXPR_VAEND:
	case EXPR_VASTART:
	case EXPR_YIELD:
		break;
	}
	free(expr);
}

static void
destroy_parameters(struct ast_function_parameters *parameter)
{
	while (parameter) {
		struct ast_function_parameters *next = parameter->next;
		destroy_type(parameter->type);
		free(parameter);
		parameter = next;
	}
}

static void
destroy_declarations(struct ast_decls *declaration)
{
	while (declaration) {
		struct ast_decls *next = declaration->next;
		switch (declaration->decl.decl_type) {
		case ADECL_FUNC:
			destroy_type(declaration->decl.function.prototype.result);
			destroy_parameters(declaration->decl.function.prototype.params);
			ast_destroy_expression(declaration->decl.function.body);
			break;
		case ADECL_TYPE:
			destroy_type(declaration->decl.type.type);
			break;
		case ADECL_GLOBAL:
			destroy_type(declaration->decl.global.type);
			ast_destroy_expression(declaration->decl.global.init);
			break;
		case ADECL_CONST:
			destroy_type(declaration->decl.constant.type);
			ast_destroy_expression(declaration->decl.constant.init);
			break;
		}
		free(declaration);
		declaration = next;
	}
}

void
ast_destroy_decls(struct ast_decls *declaration)
{
	destroy_declarations(declaration);
}

void
ast_destroy(struct ast_subunit *unit)
{
	bool root = true;
	while (unit) {
		struct ast_subunit *next = unit->next;
		struct ast_imports *import = unit->imports;
		while (import) {
			struct ast_imports *following = import->next;
			free((char *)import->source_path);
			free(import);
			import = following;
		}
		destroy_declarations(unit->decls);
		unit->imports = NULL;
		unit->decls = NULL;
		unit->next = NULL;
		if (!root) free(unit);
		root = false;
		unit = next;
	}
}
