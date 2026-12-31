// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "semantic_index.h"
#include "hir.h"
#include "diagnostic.h"
#include "util.h"

bool
diagnostic_color_enabled(void)
{
	return false;
}

hir_id
hir_type_id_for_type(const struct hir_unit *hir, const struct type *type)
{
	for (size_t i = 0; i < hir->type_count; ++i)
		if (hir->types[i].canonical == type) return (hir_id)i;
	return HIR_ID_NONE;
}

char *
ident_unparse(const struct ident *ident)
{
	if (!ident) return NULL;
	char *prefix = ident->ns ? ident_unparse(ident->ns) : NULL;
	const char *name = ident->name ? ident->name : "";
	size_t prefix_size = prefix ? strlen(prefix) : 0;
	size_t name_size = strlen(name);
	char *result = xcalloc(prefix_size + (prefix ? 2 : 0) + name_size + 1, 1);
	if (!result) { free(prefix); return NULL; }
	if (prefix) {
		memcpy(result, prefix, prefix_size);
		result[prefix_size] = ':';
		result[prefix_size + 1] = ':';
	}
	memcpy(result + prefix_size + (prefix ? 2 : 0), name, name_size + 1);
	free(prefix);
	return result;
}

bool
ident_equal(const struct ident *left, const struct ident *right)
{
	if (!left || !right) return left == right;
	return ((!left->name && !right->name)
		|| (left->name && right->name && strcmp(left->name, right->name) == 0))
		&& ident_equal(left->ns, right->ns);
}

const char *
type_storage_unparse(enum type_storage storage)
{
	(void)storage;
	return "type";
}

int
main(void)
{
	struct ident module_name = {.name = "sample"};
	struct ident type_name = {.name = "Record", .ns = &module_name};
	struct type integer_type = {.storage = STORAGE_INT};
	struct struct_field member = {
		.name = "value", .name_lineno = 3, .name_colno = 5,
		.type = &integer_type,
	};
	struct type record_type = {
		.storage = STORAGE_STRUCT,
		.struct_union = {.fields = &member},
	};
	struct declaration checked_declaration = {
		.decl_type = DECL_TYPE, .ident = &type_name, .exported = true,
		.type = &record_type,
	};
	struct unit checked_unit = {
		.ns = &module_name, .source_path = "/workspace/sample.vit",
	};
	struct hir_module module = {
		.id = 0, .file_id = {.value = 11}, .stable_id = {.value = 21},
		.parent_id = HIR_ID_NONE, .checked = &checked_unit,
		.source_path = checked_unit.source_path,
	};
	struct hir_type types[] = {
		{.id = 0, .stable_id = {.value = 31}, .canonical = &record_type},
		{.id = 1, .stable_id = {.value = 32}, .canonical = &integer_type},
	};
	struct hir_symbol symbol = {
		.id = 0, .stable_id = {.value = 41}, .module_id = 0,
		.scope_id = HIR_ID_NONE, .type_id = 0, .ident = &type_name,
		.declaration = &checked_declaration,
	};
	struct hir_declaration declaration = {
		.id = 0, .module_id = 0, .symbol_id = 0, .type_id = 0,
		.body_expression_id = HIR_ID_NONE,
		.location = {.lineno = 2, .colno = 1},
		.checked = &checked_declaration,
	};
	struct hir_field field = {
		.stable_id = {.value = 51}, .owner_type_id = {.value = 31},
		.owner_type_index = 0, .canonical = &member, .name = "value",
		.location = {.lineno = 3, .colno = 5},
	};
	struct hir_unit hir = {
		.modules = &module, .module_count = 1,
		.types = types, .type_count = 2,
		.symbols = &symbol, .symbol_count = 1,
		.declarations = &declaration, .declaration_count = 1,
		.fields = &field, .field_count = 1,
	};
	semantic_index *index = semantic_index_create(NULL);
	if (!index) {
		fputs("semantic-index-hir-test: could not allocate index\n", stderr);
		return 1;
	}
	if (semantic_index_publish_hir_module(index, &hir, module.stable_id,
			(RevisionId){.value = 7}, NULL) != SEMANTIC_INDEX_OK) {
		fputs("semantic-index-hir-test: HIR module projection failed\n", stderr);
		semantic_index_destroy(index);
		return 1;
	}
	if (!semantic_index_mark_inventory_complete(index)) {
		fputs("semantic-index-hir-test: projected workspace was not complete\n", stderr);
		semantic_index_destroy(index);
		return 1;
	}

	semantic_index_declaration found[2];
	semantic_index_query_result declarations = semantic_index_find_declarations(
		index, "Record", 0, found, 2, SIZE_MAX);
	if (!declarations.complete || declarations.count != 1
			|| found[0].symbol_id.value != symbol.stable_id.value
			|| found[0].kind != SEMANTIC_INDEX_DECL_STRUCT || !found[0].exported) {
		fputs("semantic-index-hir-test: declaration identity/export was lost\n", stderr);
		semantic_index_destroy(index);
		return 1;
	}
	semantic_index_module_view view;
	if (!semantic_index_get_module(index, module.stable_id, &view)
			|| view.type_count != 2 || view.field_count != 1
			|| view.fields[0].field_id.value != field.stable_id.value
			|| view.fields[0].owner_type_id.value != types[0].stable_id.value) {
		fputs("semantic-index-hir-test: type or field identities were lost\n", stderr);
		semantic_index_destroy(index);
		return 1;
	}

	semantic_index_destroy(index);
	puts("semantic-index-hir-test: HIR declarations, exports, types, and fields passed");
	return 0;
}
