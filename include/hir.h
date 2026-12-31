// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_HIR_H
#define VITTEC_HIR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "check.h"
#include "semantic_ids.h"

typedef uint32_t hir_id;
#define HIR_ID_NONE UINT32_MAX

/*
 * HIR is the immutable, indexed view of a completed semantic unit.  The
 * checked expression graph remains the payload so parser/checker ownership
 * and language semantics are not duplicated.  HIR IDs are stable for the
 * lifetime of one snapshot and are assigned in deterministic graph order.
 * Typed semantic IDs are content-keyed identities and have their own,
 * documented cross-snapshot stability rules.
 */
struct hir_module {
	hir_id id;
	FileId file_id;
	ModuleId stable_id;
	hir_id parent_id;
	const struct unit *checked;
	const char *source_path;
	size_t first_declaration;
	size_t declaration_count;
};

struct hir_module_edge {
	hir_id from;
	hir_id to;
	const struct ident *import_name;
};

struct hir_type {
	hir_id id;
	TypeId stable_id;
	GenericParameterId parameter_id;
	/* Type-store nodes are canonical and interned for this compiler snapshot. */
	const struct type *canonical;
	hir_id resolved_id;
	hir_id generic_argument_id;
};

struct hir_substitution {
	GenericParameterId parameter_id;
	hir_id alias_type_id;
	const struct ident *parameter;
	hir_id argument_type_id;
	hir_id resolved_type_id;
};

struct hir_scope {
	hir_id id;
	ScopeId stable_id;
	hir_id module_id;
	hir_id parent_id;
	const struct scope *checked;
};

struct hir_symbol {
	hir_id id;
	SymbolId stable_id;
	hir_id module_id;
	hir_id scope_id;
	hir_id type_id;
	const struct ident *ident;
	struct location location;
	const struct scope_object *binding;
	const struct declaration *declaration;
	const struct ast_decl *source;
};

struct hir_declaration {
	hir_id id;
	FunctionId function_id;
	hir_id module_id;
	hir_id symbol_id;
	hir_id type_id;
	hir_id body_expression_id;
	hir_id initializer_expression_id;
	struct location location;
	const struct ast_decl *source;
	const struct declaration *checked;
};

struct hir_expression {
	hir_id id;
	SyntaxNodeId syntax_id;
	FieldId field_id;
	hir_id module_id;
	hir_id scope_id;
	hir_id symbol_id;
	hir_id type_id;
	hir_id conversion_source_type_id;
	enum expr_type kind;
	enum cast_kind conversion_kind;
	bool has_conversion;
	bool conversion_is_implicit;
	struct location location;
	const struct expression *checked;
	size_t first_child;
	size_t child_count;
};

struct hir_field {
	FieldId stable_id;
	TypeId owner_type_id;
	hir_id owner_type_index;
	const struct struct_field *canonical;
	const char *name;
	struct location location;
};

struct hir_expression_edge {
	hir_id child;
};

struct hir_unit {
	const struct unit *root;
	const struct scope *semantic_scope;
	hir_id root_module_id;
	semantic_id_registry *identities;
	struct hir_module *modules;
	size_t module_count;
	size_t module_capacity;
	struct hir_module_edge *module_edges;
	size_t module_edge_count;
	size_t module_edge_capacity;
	struct hir_type *types;
	size_t type_count;
	size_t type_capacity;
	struct hir_substitution *substitutions;
	size_t substitution_count;
	size_t substitution_capacity;
	struct hir_scope *scopes;
	size_t scope_count;
	size_t scope_capacity;
	struct hir_symbol *symbols;
	size_t symbol_count;
	size_t symbol_capacity;
	struct hir_declaration *declarations;
	size_t declaration_count;
	size_t declaration_capacity;
	struct hir_expression *expressions;
	size_t expression_count;
	size_t expression_capacity;
	struct hir_expression_edge *expression_edges;
	size_t expression_edge_count;
	size_t expression_edge_capacity;
	struct hir_field *fields;
	size_t field_count;
	size_t field_capacity;
	void *indexes;
};

bool hir_build(struct hir_unit *hir, const struct unit *root,
	const struct scope *semantic_scope, char *error, size_t error_size);
bool hir_validate(const struct hir_unit *hir, char *error, size_t error_size);
void hir_destroy(struct hir_unit *hir);

hir_id hir_module_id_for_unit(const struct hir_unit *hir,
	const struct unit *unit);
hir_id hir_type_id_for_type(const struct hir_unit *hir,
	const struct type *type);
hir_id hir_scope_id_for_scope(const struct hir_unit *hir,
	const struct scope *scope);
hir_id hir_symbol_id_for_object(const struct hir_unit *hir,
	const struct scope_object *object);
hir_id hir_symbol_id_for_declaration(const struct hir_unit *hir,
	const struct declaration *declaration);
hir_id hir_expression_id_for_expression(const struct hir_unit *hir,
	const struct expression *expression);
hir_id hir_field_index_for_field(const struct hir_unit *hir,
	const struct struct_field *field);

#endif
