// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_AST_H
#define VITTE_AST_H
#include <stdbool.h>
#include <stdint.h>
#include "expr.h"
#include "identifier.h"
#include "lex.h"
#include "types.h"

struct ast_type;

struct ast_imports {
	struct location loc;
	const char *source_path;
	const char *resolved_path;
	struct ident *ident;
	bool resolved;
	bool used;
	bool ambiguous;
	struct ast_imports *next;
};

struct ast_array_type {
	struct ast_expression *length; // NULL for unbounded arrays
	struct ast_type *members;
	bool contextual;
};

struct ast_enum_field {
	struct location loc;
	struct ident *name;
	struct ast_expression *value;
	struct ast_enum_field *next;
};

struct ast_enum_type {
	enum type_storage storage;
	struct ast_enum_field *values;
};

struct ast_function_parameters {
	struct location loc;
	struct ident *name;
	struct ast_type *type;
	struct ast_function_parameters *next;
};

struct ast_function_type {
	struct ast_type *result;
	struct ast_function_parameters *params;
};

struct ast_pointer_type {
	struct ast_type *referent;
	bool nullable;
	bool readonly;
};

struct ast_tagged_union_type {
	struct ast_type *type;
	bool unwrap;
	struct ast_tagged_union_type *next;
};

struct ast_tuple_type {
	struct ast_type *type;
	struct ast_tuple_type *next;
};

struct ast_struct_union_field {
	struct ast_struct_union_field *next;
	const char *name; // null if embed, may be "_"
	struct location name_loc;
	struct ast_type *type;
};

struct ast_struct_union_type {
	struct ast_struct_union_field fields;
	bool packed;
};

struct ast_type {
	struct location loc;
	/* Resolved alias symbol retained for editor reference queries. */
	const struct scope_object *resolved_symbol;
	enum type_storage storage;
	struct ast_type *argument;
	union {
		struct ast_array_type array;
		struct ast_type *error;
		struct ast_function_type func;
		struct ast_pointer_type pointer;
		struct ast_struct_union_type struct_union;
		struct ast_tagged_union_type tagged;
		struct ast_tuple_type tuple;
		struct {
			struct ident *alias;
			// Only valid for enums
			struct ast_enum_type _enum;
		};
	};
};

struct ast_types {
	const struct ast_type *type;
	struct ast_types *next;
};

struct ast_expression_list {
	struct ast_expression *expr;
	struct ast_expression_list *next;
};

struct ast_expression_access {
	enum access_type type;
	union {
		struct ident *ident;
		struct {
			struct ast_expression *array;
			struct ast_expression *index;
		};
		struct {
			struct ast_expression *_struct;
			struct ident *field;
			struct location field_loc;
		};
	};
};

struct ast_expression_assign {
	enum binarithm_operator op;
	// object == NULL for discarding assignment (`_ = foo`)
	struct ast_expression *object, *value;
};

struct ast_expression_binarithm {
	enum binarithm_operator op;
	struct ast_expression *lvalue, *rvalue;
};

struct ast_binding_names {
	struct ident *name; // NULL for _
	struct location loc;
	struct ast_binding_names *next;
};

struct ast_expression_binding {
	// more than one name means tuple unpacking,
	// otherwise it's a regular binding
	struct ast_binding_names names;
	struct ast_type *type;
	bool is_static, is_mutable;
	struct ast_expression *initializer;
	struct ast_expression_binding *next;
};

struct ast_expression_output {
	struct ast_expression *value;
	bool newline;
};

struct ast_expression_call {
	struct ast_expression *lvalue;
	struct ast_expression_list *args;
	bool variadic; // last argument is a variadic argument list
};

struct ast_expression_cast {
	struct ast_expression *value;
	struct ast_type *target;
};

struct ast_expression_literal {
	enum type_storage storage;
	union {
		int64_t ival;
		uint64_t uval;
		double fval;
		uint32_t rune;
		bool bval;
		struct {
			size_t len;
			char *value;
		} string;
		struct {
			struct ast_expression_list *exprs;
			bool expand;
		} array;
	};
};

struct ast_expression_control {
	struct ast_expression *value; // Never set for continue
};

struct ast_expression_for {
	enum for_kind kind;
	struct ast_expression *bindings;
	struct ast_expression *cond;
	struct ast_expression *afterthought;
	struct ast_expression *body;
	struct ast_expression *else_branch;
};

struct ast_expression_if {
	struct ast_expression *cond;
	struct ast_expression *true_branch, *false_branch;
};

struct ast_expression_compound {
	struct ast_expression_list list;
};

enum ast_unarithm_operator {
	AST_UN_ADDRESS,
	AST_UN_DEREF,
	AST_UN_PLUS,
	AST_UN_MINUS,
	AST_UN_NOT,
};

struct ast_expression_unarithm {
	enum ast_unarithm_operator op;
	struct ast_expression *operand;
	bool readonly;
};

struct ast_expression {
	struct location loc;
	enum expr_type type;
	union {
		struct ast_expression_access access;
		struct ast_expression_assign assign;
		struct ast_expression_binarithm binarithm;
		struct ast_expression_binding binding;
		struct ast_expression_call call;
		struct ast_expression_cast cast;
		struct ast_expression_compound compound;
		struct ast_expression_control control;
		struct ast_expression_for _for;
		struct ast_expression_if _if;
		struct ast_expression_literal literal;
		struct ast_expression_unarithm unarithm;
		struct ast_expression_output output;
	};
};

struct ast_global_decl {
	const char *symbol;
	bool threadlocal;
	struct ident *ident;
	struct ast_type *type;
	struct ast_expression *init;
};

struct ast_type_decl {
	struct ident *ident;
	struct ident *parameter;
	struct ast_type *type;
};

enum func_decl_flags {
	FN_FINI = 1 << 0,
	FN_INIT = 1 << 1,
	FN_TEST = 1 << 2,
};

struct ast_function_decl {
	const char *symbol;
	struct ident *ident;
	struct ast_function_type prototype;
	struct ast_expression *body;
	enum func_decl_flags flags;
};

enum ast_decl_type {
	ADECL_FUNC,
	ADECL_TYPE,
	ADECL_GLOBAL,
	ADECL_CONST,
};

struct ast_decl {
	struct location loc;
	struct location name_loc;
	enum ast_decl_type decl_type;
	bool exported;
	union {
		struct ast_global_decl global;
		struct ast_global_decl constant;
		struct ast_type_decl type;
		struct ast_function_decl function;
	};
};

struct ast_decls {
	struct ast_decl decl;
	struct ast_decls *next;
};

struct ast_subunit {
	struct ast_imports *imports;
	struct ast_decls *decls;
	struct ast_subunit *next;
};

struct ast_unit {
	struct ident *ns;
	struct ast_subunit subunits;
};

/* Release parser-owned nodes and strings for a subunit chain. The first
 * subunit may be embedded in an ast_unit and is not itself freed. */
void ast_destroy(struct ast_subunit *unit);
void ast_destroy_decls(struct ast_decls *declaration);

#endif
