// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "semantic_index.h"
#include "hir.h"
#include "util.h"

static char *
copy_text(const char *text, size_t *bytes)
{
	if (!text) return NULL;
	size_t length = strlen(text);
	if (length == SIZE_MAX) return NULL;
	char *copy = xcalloc(length + 1, 1);
	if (!copy) return NULL;
	memcpy(copy, text, length + 1);
	if (bytes) *bytes += length + 1;
	return copy;
}

static bool
append_item(void **items, size_t *count, size_t *capacity,
	size_t item_size, const void *item)
{
	if (*count == *capacity) {
		size_t next = *capacity ? *capacity * 2 : 16;
		if (next < *capacity || next > SIZE_MAX / item_size) return false;
		void *grown = xrealloc(*items, next * item_size);
		if (!grown) return false;
		*items = grown;
		*capacity = next;
	}
	memcpy((char *)*items + *count * item_size, item, item_size);
	++*count;
	return true;
}

static bool
hir_cancelled(const semantic_index_control *control)
{
	return control && control->cancelled
		&& control->cancelled(control->userdata);
}

static semantic_index_location
hir_location(FileId file_id, struct location location, const char *name)
{
	uint32_t length = name ? (strlen(name) > UINT32_MAX
		? UINT32_MAX : (uint32_t)strlen(name)) : 0;
	return (semantic_index_location){
		.file_id = file_id,
		.line = location.lineno > 0 ? (uint32_t)location.lineno : 0,
		.column = location.colno > 0 ? (uint32_t)location.colno : 0,
		.length = length,
	};
}

static const struct type *
hir_dealias(const struct type *type)
{
	for (size_t depth = 0; type && depth < 128; ++depth) {
		if (type->storage == STORAGE_ALIAS) type = type->alias.type;
		else if (type->storage == STORAGE_ERROR) type = type->error;
		else return type;
	}
	return type;
}

static enum semantic_index_type_kind
index_type_kind(const struct type *type)
{
	if (!type) return SEMANTIC_INDEX_TYPE_OTHER;
	switch (type->storage) {
	case STORAGE_ALIAS: return SEMANTIC_INDEX_TYPE_ALIAS;
	case STORAGE_ENUM: return SEMANTIC_INDEX_TYPE_ENUM;
	case STORAGE_FUNCTION: return SEMANTIC_INDEX_TYPE_FUNCTION;
	case STORAGE_POINTER: return SEMANTIC_INDEX_TYPE_POINTER;
	case STORAGE_ARRAY: return SEMANTIC_INDEX_TYPE_ARRAY;
	case STORAGE_SLICE: return SEMANTIC_INDEX_TYPE_SLICE;
	case STORAGE_STRUCT: return SEMANTIC_INDEX_TYPE_STRUCT;
	case STORAGE_UNION: return SEMANTIC_INDEX_TYPE_UNION;
	case STORAGE_TUPLE: return SEMANTIC_INDEX_TYPE_TUPLE;
	case STORAGE_INVALID: return SEMANTIC_INDEX_TYPE_OTHER;
	default:
		return type->storage <= STORAGE_VALIST
			? SEMANTIC_INDEX_TYPE_PRIMITIVE : SEMANTIC_INDEX_TYPE_OTHER;
	}
}

static bool
mark_type_tree(const struct hir_unit *hir, const struct type *type,
	bool *needed, size_t depth, const semantic_index_control *control)
{
	if (hir_cancelled(control)) return false;
	if (!type || depth > 128) return true;
	hir_id id = hir_type_id_for_type(hir, type);
	if (id == HIR_ID_NONE || id >= hir->type_count || needed[id]) return true;
	needed[id] = true;
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM:
		if (!mark_type_tree(hir, type->alias.type, needed, depth + 1, control)
				|| !mark_type_tree(hir, type->alias.generic_argument, needed,
					depth + 1, control)) return false;
		break;
	case STORAGE_ARRAY:
	case STORAGE_SLICE:
		if (!mark_type_tree(hir, type->array.members, needed, depth + 1, control))
			return false;
		break;
	case STORAGE_FUNCTION:
		if (!mark_type_tree(hir, type->func.result, needed, depth + 1, control))
			return false;
		for (const struct type_func_param *parameter = type->func.params;
				parameter; parameter = parameter->next)
			if (!mark_type_tree(hir, parameter->type, needed, depth + 1, control))
				return false;
		break;
	case STORAGE_POINTER:
		if (!mark_type_tree(hir, type->pointer.referent, needed, depth + 1, control))
			return false;
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next)
			if (!mark_type_tree(hir, field->type, needed, depth + 1, control))
				return false;
		break;
	case STORAGE_TAGGED:
		for (size_t index = 0; index < type->tagged.len; ++index)
			if (!mark_type_tree(hir, type->tagged.types[index], needed,
					depth + 1, control)) return false;
		break;
	case STORAGE_TUPLE:
		for (const struct type_tuple *field = &type->tuple;
				field; field = field->next)
			if (!mark_type_tree(hir, field->type, needed, depth + 1, control))
				return false;
		break;
	case STORAGE_ERROR:
		if (!mark_type_tree(hir, type->error, needed, depth + 1, control))
			return false;
		break;
	default:
		break;
	}
	return true;
}

struct function_lookup {
	uint64_t symbol_id;
	FunctionId function_id;
};

static int
compare_function_lookup(const void *left, const void *right)
{
	const struct function_lookup *a = left, *b = right;
	return a->symbol_id < b->symbol_id ? -1 : a->symbol_id > b->symbol_id;
}

static FunctionId
function_for_symbol(const struct function_lookup *functions, size_t count,
	SymbolId symbol_id)
{
	FunctionId none = {0};
	if (!symbol_id.value) return none;
	size_t low = 0, high = count;
	while (low < high) {
		size_t middle = low + (high - low) / 2;
		if (functions[middle].symbol_id < symbol_id.value) low = middle + 1;
		else high = middle;
	}
	return low < count && functions[low].symbol_id == symbol_id.value
		? functions[low].function_id : none;
}

static void
free_hir_input(semantic_index_module_input *input)
{
	for (size_t i = 0; i < input->declaration_count; ++i) {
		free((char *)input->declarations[i].name);
		free((char *)input->declarations[i].qualified_name);
	}
	for (size_t i = 0; i < input->import_count; ++i) {
		free((char *)input->imports[i].name);
		free((char *)input->imports[i].alias);
	}
	for (size_t i = 0; i < input->type_count; ++i)
		free((char *)input->types[i].name);
	for (size_t i = 0; i < input->field_count; ++i)
		free((char *)input->fields[i].name);
	free((char *)input->path);
	free((char *)input->name);
	free((void *)input->declarations);
	free((void *)input->references);
	free((void *)input->imports);
	free((void *)input->types);
	free((void *)input->functions);
	free((void *)input->fields);
	free((void *)input->calls);
	free((void *)input->dependencies);
}

enum semantic_index_status
semantic_index_publish_hir_module(semantic_index *index,
	const struct hir_unit *hir, ModuleId module_id, RevisionId revision_id,
	const semantic_index_control *control)
{
	if (!index || !hir || !module_id.value || !revision_id.value)
		return SEMANTIC_INDEX_INVALID;
	hir_id module_index = HIR_ID_NONE;
	for (size_t i = 0; i < hir->module_count; ++i)
		if (hir->modules[i].stable_id.value == module_id.value) {
			module_index = (hir_id)i;
			break;
		}
	if (module_index == HIR_ID_NONE) return SEMANTIC_INDEX_NOT_FOUND;
	if (hir_cancelled(control)) {
		semantic_index_mark_incomplete(index);
		return SEMANTIC_INDEX_CANCELLED;
	}
	const struct hir_module *module = &hir->modules[module_index];
	const struct unit *unit = module->checked;
	semantic_index_module_input input = {
		.module_id = module->stable_id, .file_id = module->file_id,
		.revision_id = revision_id, .path = copy_text(module->source_path, NULL),
		.name = unit && unit->ns ? ident_unparse(unit->ns) : NULL,
		.complete = true,
	};
	size_t declaration_capacity = 0, reference_capacity = 0;
	size_t import_capacity = 0, type_capacity = 0;
	size_t function_capacity = 0, field_capacity = 0;
	size_t call_capacity = 0, dependency_capacity = 0;
	if ((module->source_path && !input.path) || (unit && unit->ns && !input.name))
		goto hir_oom;

	struct function_lookup *function_map = hir->declaration_count
		? xcalloc(hir->declaration_count, sizeof(*function_map)) : NULL;
	if (hir->declaration_count && !function_map) goto hir_oom;
	size_t function_map_count = 0;
	for (size_t i = 0; i < hir->declaration_count; ++i) {
		const struct hir_declaration *declaration = &hir->declarations[i];
		if (!declaration->function_id.value || declaration->symbol_id >= hir->symbol_count)
			continue;
		function_map[function_map_count++] = (struct function_lookup){
			.symbol_id = hir->symbols[declaration->symbol_id].stable_id.value,
			.function_id = declaration->function_id,
		};
	}
	if (function_map_count > 1)
		qsort(function_map, function_map_count, sizeof(*function_map),
			compare_function_lookup);

	bool *needed_types = hir->type_count
		? xcalloc(hir->type_count, sizeof(*needed_types)) : NULL;
	bool *call_callees = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*call_callees)) : NULL;
	bool *write_targets = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*write_targets)) : NULL;
	if ((hir->type_count && !needed_types)
			|| (hir->expression_count && (!call_callees || !write_targets))) {
		free(needed_types); free(call_callees); free(write_targets);
		free(function_map); goto hir_oom;
	}

	for (size_t i = 0; i < hir->declaration_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_declaration *declaration = &hir->declarations[i];
		if (declaration->module_id != module_index
				|| declaration->type_id == HIR_ID_NONE
				|| declaration->type_id >= hir->type_count) continue;
		if (!mark_type_tree(hir, hir->types[declaration->type_id].canonical,
				needed_types, 0, control)) goto hir_cancel;
	}
	for (size_t i = 0; i < hir->symbol_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_symbol *symbol = &hir->symbols[i];
		if (symbol->module_id != module_index || symbol->type_id == HIR_ID_NONE
				|| symbol->type_id >= hir->type_count) continue;
		if (!mark_type_tree(hir, hir->types[symbol->type_id].canonical,
				needed_types, 0, control)) goto hir_cancel;
	}
	for (size_t i = 0; i < hir->expression_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_expression *expression = &hir->expressions[i];
		if (expression->module_id != module_index) continue;
		if (expression->type_id < hir->type_count
				&& !mark_type_tree(hir, hir->types[expression->type_id].canonical,
					needed_types, 0, control)) goto hir_cancel;
		if (expression->conversion_source_type_id < hir->type_count
				&& !mark_type_tree(hir,
				hir->types[expression->conversion_source_type_id].canonical,
				needed_types, 0, control)) goto hir_cancel;
		if (expression->kind == EXPR_CALL && expression->child_count) {
			hir_id child = hir->expression_edges[expression->first_child].child;
			if (child < hir->expression_count) call_callees[child] = true;
		}
		if (expression->kind == EXPR_ASSIGN && expression->child_count) {
			hir_id child = hir->expression_edges[expression->first_child].child;
			if (child < hir->expression_count) write_targets[child] = true;
		}
	}

	for (size_t i = 0; i < hir->declaration_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_declaration *declaration = &hir->declarations[i];
		if (declaration->module_id != module_index
				|| declaration->symbol_id >= hir->symbol_count) continue;
		const struct hir_symbol *symbol = &hir->symbols[declaration->symbol_id];
		const char *local_name = symbol->ident && symbol->ident->name
			? symbol->ident->name : "<anonymous>";
		char *qualified = symbol->ident ? ident_unparse(symbol->ident) : NULL;
		enum semantic_index_declaration_kind kind = SEMANTIC_INDEX_DECL_OTHER;
		bool exported = declaration->checked->exported;
		bool has_definition = declaration->checked->decl_type != DECL_FUNC
			|| declaration->body_expression_id != HIR_ID_NONE;
		switch (declaration->checked->decl_type) {
		case DECL_FUNC: kind = SEMANTIC_INDEX_DECL_FUNCTION; break;
		case DECL_TYPE: {
			const struct type *base = hir_dealias(declaration->checked->type);
			kind = base && base->storage == STORAGE_STRUCT
				? SEMANTIC_INDEX_DECL_STRUCT
				: base && base->storage == STORAGE_UNION
					? SEMANTIC_INDEX_DECL_UNION : SEMANTIC_INDEX_DECL_TYPE;
			break;
		}
		case DECL_GLOBAL: kind = SEMANTIC_INDEX_DECL_GLOBAL; break;
		case DECL_CONST: kind = SEMANTIC_INDEX_DECL_CONSTANT; break;
		}
		semantic_index_declaration item = {
			.symbol_id = symbol->stable_id,
			.function_id = declaration->function_id,
			.type_id = declaration->type_id < hir->type_count
				? hir->types[declaration->type_id].stable_id : (TypeId){0},
			.kind = kind, .name = copy_text(local_name, NULL),
			.qualified_name = qualified,
			.location = hir_location(module->file_id, declaration->location,
				local_name),
			.exported = exported, .has_definition = has_definition,
		};
		if (!item.name || !item.qualified_name
				|| !append_item((void **)&input.declarations,
					&input.declaration_count, &declaration_capacity,
					sizeof(item), &item)) {
			free((char *)item.name); free((char *)item.qualified_name);
			goto hir_oom_cleanup;
		}
	}

	/* Add local bindings as declarations while imports stay in the import list. */
	for (size_t i = 0; i < hir->symbol_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_symbol *symbol = &hir->symbols[i];
		if (symbol->module_id != module_index || !symbol->binding
				|| symbol->declaration || symbol->binding->import_source) continue;
		const struct scope_object *binding = symbol->binding;
		const char *local_name = binding->name ? binding->name->name : "<anonymous>";
		char *qualified = symbol->ident ? ident_unparse(symbol->ident) : NULL;
		bool parameter = symbol->scope_id < hir->scope_count
			&& hir->scopes[symbol->scope_id].checked->class == SCOPE_FUNC;
		enum semantic_index_declaration_kind kind = parameter
			? SEMANTIC_INDEX_DECL_PARAMETER : SEMANTIC_INDEX_DECL_LOCAL;
		if (binding->otype == O_TYPE) kind = SEMANTIC_INDEX_DECL_TYPE;
		else if (binding->otype == O_CONST) kind = SEMANTIC_INDEX_DECL_CONSTANT;
		semantic_index_declaration item = {
			.symbol_id = symbol->stable_id,
			.type_id = symbol->type_id < hir->type_count
				? hir->types[symbol->type_id].stable_id : (TypeId){0},
			.kind = kind, .name = copy_text(local_name, NULL),
			.qualified_name = qualified,
			.location = hir_location(module->file_id, symbol->location, local_name),
			.exported = binding->idecl && binding->idecl->type == IDECL_DECL
				&& binding->idecl->decl.exported,
			.has_definition = true,
		};
		if (!item.name || !item.qualified_name
				|| !append_item((void **)&input.declarations,
					&input.declaration_count, &declaration_capacity,
					sizeof(item), &item)) {
			free((char *)item.name); free((char *)item.qualified_name);
			goto hir_oom_cleanup;
		}
	}

	for (size_t i = 0; i < hir->type_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		if (!needed_types[i]) continue;
		const struct type *type = hir->types[i].canonical;
		char *name = type->storage == STORAGE_ALIAS || type->storage == STORAGE_ENUM
			? type->alias.ident ? ident_unparse(type->alias.ident) : NULL
			: copy_text(type_storage_unparse(type->storage), NULL);
		bool exported = false;
		const struct type *base = hir_dealias(type);
		for (size_t declaration_index = 0;
				declaration_index < hir->declaration_count; ++declaration_index) {
			const struct hir_declaration *declaration =
				&hir->declarations[declaration_index];
			if (declaration->module_id != module_index
					|| declaration->checked->decl_type != DECL_TYPE
					|| !declaration->checked->exported
					|| declaration->type_id >= hir->type_count) continue;
			if (hir_dealias(hir->types[declaration->type_id].canonical) == base)
				exported = true;
		}
		semantic_index_type item = {
			.type_id = hir->types[i].stable_id,
			.kind = index_type_kind(type), .name = name,
			.location = {.file_id = module->file_id}, .exported = exported,
		};
		if (!append_item((void **)&input.types, &input.type_count,
				&type_capacity, sizeof(item), &item)) {
			free(name); goto hir_oom_cleanup;
		}
	}
	for (size_t i = 0; i < hir->field_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_field *field = &hir->fields[i];
		if (field->owner_type_index >= hir->type_count
				|| !needed_types[field->owner_type_index]) continue;
		hir_id field_type = hir_type_id_for_type(hir, field->canonical->type);
		semantic_index_field item = {
			.field_id = field->stable_id,
			.owner_type_id = field->owner_type_id,
			.type_id = field_type < hir->type_count
				? hir->types[field_type].stable_id : (TypeId){0},
			.name = copy_text(field->name, NULL),
			.location = hir_location(module->file_id, field->location, field->name),
		};
		if (!item.name || !append_item((void **)&input.fields,
				&input.field_count, &field_capacity, sizeof(item), &item)) {
			free((char *)item.name); goto hir_oom_cleanup;
		}
	}

	for (size_t i = 0; i < hir->declaration_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_declaration *declaration = &hir->declarations[i];
		if (declaration->module_id != module_index
				|| !declaration->function_id.value
				|| declaration->symbol_id >= hir->symbol_count) continue;
		const struct hir_symbol *symbol = &hir->symbols[declaration->symbol_id];
		semantic_index_function item = {
			.function_id = declaration->function_id,
			.symbol_id = symbol->stable_id,
			.type_id = declaration->type_id < hir->type_count
				? hir->types[declaration->type_id].stable_id : (TypeId){0},
			.location = hir_location(module->file_id, declaration->location,
				symbol->ident ? symbol->ident->name : NULL),
			.exported = declaration->checked->exported,
			.has_definition = declaration->body_expression_id != HIR_ID_NONE,
		};
		if (!append_item((void **)&input.functions, &input.function_count,
				&function_capacity, sizeof(item), &item)) goto hir_oom_cleanup;
	}

	if (unit && unit->ast) {
		for (const struct ast_subunit *subunit = &unit->ast->subunits;
				subunit; subunit = subunit->next) {
			for (const struct ast_imports *import = subunit->imports;
					import; import = import->next) {
				if (hir_cancelled(control)) goto hir_cancel;
				char *name = import->ident ? ident_unparse(import->ident) : NULL;
				ModuleId target = {0};
				for (size_t candidate = 0; candidate < hir->module_count; ++candidate) {
					const struct hir_module *target_module = &hir->modules[candidate];
					if (import->ident && target_module->checked
							&& target_module->checked->ns
							&& ident_equal(import->ident, target_module->checked->ns)) {
						target = target_module->stable_id;
						break;
					}
					if (import->resolved_path && target_module->source_path
							&& strcmp(import->resolved_path,
								target_module->source_path) == 0) {
						target = target_module->stable_id;
						break;
					}
				}
				semantic_index_import item = {
					.target_module_id = target, .name = name,
					.location = hir_location(module->file_id, import->loc, name),
					.resolved = import->resolved && target.value,
				};
				if (!name || !append_item((void **)&input.imports,
						&input.import_count, &import_capacity,
						sizeof(item), &item)) {
					free(name); goto hir_oom_cleanup;
				}
				if (item.resolved) {
					bool duplicate = false;
					for (size_t dependency = 0;
							dependency < input.dependency_count; ++dependency)
						if (input.dependencies[dependency].value == target.value)
							duplicate = true;
					if (!duplicate && !append_item((void **)&input.dependencies,
							&input.dependency_count, &dependency_capacity,
							sizeof(target), &target)) goto hir_oom_cleanup;
				}
			}
		}
	}

	uint64_t *seen = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*seen)) : NULL;
	hir_id *stack = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*stack)) : NULL;
	if (hir->expression_count && (!seen || !stack)) {
		free(seen); free(stack); goto hir_oom_cleanup;
	}
	uint64_t epoch = 0;
	for (size_t declaration_index = 0;
			declaration_index < hir->declaration_count; ++declaration_index) {
		const struct hir_declaration *declaration =
			&hir->declarations[declaration_index];
		if (declaration->module_id != module_index
				|| !declaration->function_id.value
				|| declaration->body_expression_id == HIR_ID_NONE) continue;
		if (hir_cancelled(control)) { free(seen); free(stack); goto hir_cancel; }
		++epoch;
		size_t stack_count = 0;
		stack[stack_count++] = declaration->body_expression_id;
		seen[declaration->body_expression_id] = epoch;
		while (stack_count) {
			if (hir_cancelled(control)) {
				free(seen); free(stack); goto hir_cancel;
			}
			hir_id expression_id = stack[--stack_count];
			const struct hir_expression *expression = &hir->expressions[expression_id];
			if (expression->kind == EXPR_CALL) {
				SymbolId target_symbol = {0};
				if (expression->child_count) {
					hir_id child_id = hir->expression_edges[
						expression->first_child].child;
					if (child_id < hir->expression_count) {
						const struct hir_expression *child = &hir->expressions[child_id];
						if (child->symbol_id < hir->symbol_count)
							target_symbol = hir->symbols[child->symbol_id].stable_id;
					}
				}
				FunctionId callee = function_for_symbol(function_map,
					function_map_count, target_symbol);
				semantic_index_call call = {
					.caller_id = declaration->function_id,
					.callee_id = callee, .target_symbol_id = target_symbol,
					.syntax_id = expression->syntax_id,
					.location = hir_location(module->file_id, expression->location, NULL),
					.resolved = callee.value != 0,
				};
				if (!append_item((void **)&input.calls, &input.call_count,
						&call_capacity, sizeof(call), &call)) {
					free(seen); free(stack); goto hir_oom_cleanup;
				}
			}
			for (size_t child_index = 0; child_index < expression->child_count;
					++child_index) {
				hir_id child = hir->expression_edges[
					expression->first_child + child_index].child;
				if (child >= hir->expression_count || seen[child] == epoch) continue;
				seen[child] = epoch;
				stack[stack_count++] = child;
			}
		}
	}
	free(seen); free(stack);

	for (size_t i = 0; i < hir->expression_count; ++i) {
		if (hir_cancelled(control)) goto hir_cancel;
		const struct hir_expression *expression = &hir->expressions[i];
		if (expression->module_id != module_index) continue;
		SymbolId symbol = {0};
		FieldId field = {0};
		if (expression->symbol_id < hir->symbol_count)
			symbol = hir->symbols[expression->symbol_id].stable_id;
		field = expression->field_id;
		if (expression->kind == EXPR_CALL && expression->child_count) {
			hir_id child_id = hir->expression_edges[expression->first_child].child;
			if (child_id < hir->expression_count) {
				const struct hir_expression *child = &hir->expressions[child_id];
				if (child->symbol_id < hir->symbol_count)
					symbol = hir->symbols[child->symbol_id].stable_id;
				if (child->field_id.value) field = child->field_id;
			}
		} else if (call_callees[i]) {
			continue;
		}
		if (!symbol.value && !field.value) continue;
		const char *reference_name = NULL;
		struct location reference_location = expression->location;
		if (expression->checked->type == EXPR_ACCESS
				&& expression->checked->access.type == ACCESS_IDENTIFIER
				&& expression->checked->access.object
				&& expression->checked->access.object->name)
			reference_name = expression->checked->access.object->name->name;
		else if (expression->checked->type == EXPR_ACCESS
				&& expression->checked->access.type == ACCESS_FIELD) {
			reference_location = expression->checked->access.field_loc;
			reference_name = expression->checked->access.field
				? expression->checked->access.field->name : NULL;
		}
		semantic_index_reference reference = {
			.symbol_id = symbol, .field_id = field,
			.syntax_id = expression->syntax_id,
			.kind = expression->kind == EXPR_CALL ? SEMANTIC_INDEX_REF_CALL
				: write_targets[i] ? SEMANTIC_INDEX_REF_WRITE
				: field.value ? SEMANTIC_INDEX_REF_FIELD : SEMANTIC_INDEX_REF_READ,
			.location = hir_location(module->file_id, reference_location,
				reference_name),
		};
		if (!append_item((void **)&input.references, &input.reference_count,
				&reference_capacity, sizeof(reference), &reference))
			goto hir_oom_cleanup;
	}

	free(needed_types); free(call_callees); free(write_targets);
	free(function_map);
	enum semantic_index_status status = semantic_index_publish_module(index,
		&input, control);
	free_hir_input(&input);
	return status;

hir_cancel:
	free(needed_types); free(call_callees); free(write_targets);
	free(function_map); free_hir_input(&input);
	semantic_index_mark_incomplete(index);
	return SEMANTIC_INDEX_CANCELLED;
hir_oom_cleanup:
	free(needed_types); free(call_callees); free(write_targets);
	free(function_map);
hir_oom:
	free_hir_input(&input);
	semantic_index_mark_incomplete(index);
	return SEMANTIC_INDEX_OUT_OF_MEMORY;
}
