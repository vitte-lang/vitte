// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "editor.h"
#include "scope.h"
#include "types.h"
#include "util.h"

static const struct struct_field *find_field_named(const struct type *type,
	const char *name, size_t depth);

static char *
editor_type_name(const struct type *type)
{
	if (!type) return xstrdup("<invalid type>");
	switch (type->storage) {
	case STORAGE_BOOL: return xstrdup("Bool");
	case STORAGE_STRING: return xstrdup("String");
	case STORAGE_VOID: return xstrdup("Unit");
	default: return gen_typename(type);
	}
}

static void
json_string(FILE *out, const char *value)
{
	if (!value) {
		fputs("null", out);
		return;
	}
	fputc('"', out);
	for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
		switch (*p) {
		case '"': fputs("\\\"", out); break;
		case '\\': fputs("\\\\", out); break;
		case '\b': fputs("\\b", out); break;
		case '\f': fputs("\\f", out); break;
		case '\n': fputs("\\n", out); break;
		case '\r': fputs("\\r", out); break;
		case '\t': fputs("\\t", out); break;
		default:
			if (*p < 0x20) fprintf(out, "\\u%04x", *p);
			else fputc(*p, out);
		}
	}
	fputc('"', out);
}

static const char *
scope_class_name(enum scope_class class)
{
	switch (class) {
	case SCOPE_COMPOUND: return "compound";
	case SCOPE_ENUM: return "enum";
	case SCOPE_FUNC: return "function";
	case SCOPE_LOOP: return "loop";
	case SCOPE_SUBUNIT: return "subunit";
	case SCOPE_UNIT: return "unit";
	case SCOPE_DEFINES: return "defines";
	}
	return "unknown";
}

static const char *
object_kind(const struct scope_object *object)
{
	switch (object->otype) {
	case O_BIND: return "variable";
	case O_CONST: return "constant";
	case O_TYPE: return "type";
	case O_SCAN: return "unresolved";
	case O_DECL:
		return object->type && object->type->storage == STORAGE_FUNCTION
			? "function" : "global";
	}
	return "unknown";
}

static const struct type *
object_type(const struct scope_object *object)
{
	if (object->otype == O_CONST && object->value) return object->value->result;
	return object->type;
}

static struct location
object_location(const struct scope_object *object)
{
	if (object->loc.lineno > 0) return object->loc;
	if (object->idecl && object->idecl->type == IDECL_DECL) {
		return object->idecl->decl.loc;
	}
	if (object->idecl && object->idecl->type == IDECL_ENUM_FLD
			&& object->idecl->field && object->idecl->field->field) {
		return object->idecl->field->field->loc;
	}
	return (struct location){0};
}

static const char *
source_path(struct location loc)
{
	if (loc.file > 0 && (size_t)loc.file <= nsources && full_sources) {
		return full_sources[loc.file];
	}
	return NULL;
}

static void
emit_location(FILE *out, struct location loc)
{
	if (loc.lineno <= 0 || loc.colno <= 0) {
		fputs("null", out);
		return;
	}
	fputs("{\"path\":", out);
	json_string(out, source_path(loc));
	fprintf(out, ",\"line\":%d,\"character\":%d}",
		loc.lineno - 1, loc.colno - 1);
}

static void
emit_function_type(FILE *out, const struct type *type,
	const struct scope_object *object,
	const struct ast_function_parameters *names)
{
	if (!names && object->idecl && object->idecl->type == IDECL_DECL
			&& object->idecl->decl.decl_type == ADECL_FUNC) {
		names = object->idecl->decl.function.prototype.params;
	}
	fputs("{\"parameters\":[", out);
	const struct type_func_param *parameter = type->func.params;
	bool comma = false;
	for (; parameter; parameter = parameter->next) {
		if (comma) fputc(',', out);
		comma = true;
		fputs("{\"name\":", out);
		json_string(out, names ? names->name->name : NULL);
		fputs(",\"type\":", out);
		char *display = editor_type_name(parameter->type);
		json_string(out, display);
		free(display);
		fputc('}', out);
		if (names) names = names->next;
	}
	const char *variadism = "none";
	if (type->func.variadism == VARIADISM_C) variadism = "c";
	else if (type->func.variadism == VARIADISM_SLICE) variadism = "slice";
	fputs("],\"returnType\":", out);
	char *result = editor_type_name(type->func.result);
	json_string(out, result);
	free(result);
	fputs(",\"variadism\":", out);
	json_string(out, variadism);
	fputc('}', out);
}

static const struct type *
type_shape(const struct type *type)
{
	if (type && type->storage == STORAGE_ALIAS && type->alias.type) {
		return type->alias.type;
	}
	return type;
}

static void
emit_members(FILE *out, const struct type *type)
{
	type = type_shape(type);
	if (!type || (type->storage != STORAGE_STRUCT
			&& type->storage != STORAGE_UNION
			&& type->storage != STORAGE_ENUM)) return;
	fputs(",\"members\":[", out);
	bool comma = false;
	if (type->storage == STORAGE_STRUCT || type->storage == STORAGE_UNION) {
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			if (comma) fputc(',', out);
			comma = true;
			fputs("{\"name\":", out);
			json_string(out, field->name);
			fputs(",\"type\":", out);
			char *display = editor_type_name(field->type);
			json_string(out, display);
			free(display);
			fprintf(out, ",\"offset\":%" PRIuMAX ",\"size\":", (uintmax_t)field->offset);
			if (field->size == SIZE_UNDEFINED) fputs("null}", out);
			else fprintf(out, "%" PRIuMAX "}", (uintmax_t)field->size);
		}
	} else if (type->_enum.values) {
		for (const struct scope_object *value = type->_enum.values->objects;
				value; value = value->lnext) {
			if (comma) fputc(',', out);
			comma = true;
			fputs("{\"name\":", out);
			char *name = ident_unparse(value->name);
			json_string(out, name);
			free(name);
			fputc('}', out);
		}
	}
	fputc(']', out);
}

/*
 * Emit enough of a nested type shape for editor queries to follow pointers,
 * arrays, slices, and aliases. The depth cap also makes malformed or
 * recursive alias graphs harmless in this display-only representation.
 */
static void
emit_nested_type(FILE *out, const struct type *type, size_t depth)
{
	if (!type || depth >= 8) {
		fputs("null", out);
		return;
	}
	char *display = editor_type_name(type);
	fputs("{\"kind\":", out);
	json_string(out, type_storage_unparse(type->storage));
	fputs(",\"display\":", out);
	json_string(out, display);
	free(display);
	if (type->storage == STORAGE_ALIAS && type->alias.type) {
		fputs(",\"underlying\":", out);
		emit_nested_type(out, type->alias.type, depth + 1);
	} else if (type->storage == STORAGE_POINTER) {
		fputs(",\"referent\":", out);
		emit_nested_type(out, type->pointer.referent, depth + 1);
	} else if (type->storage == STORAGE_ARRAY || type->storage == STORAGE_SLICE) {
		fputs(",\"element\":", out);
		emit_nested_type(out, type->array.members, depth + 1);
	}
	emit_members(out, type);
	fputc('}', out);
}

static void
emit_type_with_parameter_names(FILE *out, const struct scope_object *object,
	const struct ast_function_parameters *parameter_names)
{
	const struct type *type = object_type(object);
	if (!type) {
		fputs("null", out);
		return;
	}
	char *display = editor_type_name(type);
	fputs("{\"kind\":", out);
	json_string(out, type_storage_unparse(type->storage));
	fputs(",\"display\":", out);
	json_string(out, display);
	free(display);
	bool unresolved_generic_layout = type->storage == STORAGE_ALIAS
		&& type->alias.generic_type && type->size == 0;
	fputs(",\"size\":", out);
	if (type->size == SIZE_UNDEFINED || unresolved_generic_layout) fputs("null", out);
	else fprintf(out, "%" PRIuMAX, (uintmax_t)type->size);
	fputs(",\"alignment\":", out);
	if (type->align == ALIGN_UNDEFINED || unresolved_generic_layout) fputs("null", out);
	else fprintf(out, "%" PRIuMAX, (uintmax_t)type->align);
	if (type->storage == STORAGE_FUNCTION) {
		fputs(",\"function\":", out);
		emit_function_type(out, type, object, parameter_names);
	}
	if (type->storage == STORAGE_ALIAS && type->alias.type) {
		fputs(",\"underlying\":", out);
		emit_nested_type(out, type->alias.type, 1);
	} else if (type->storage == STORAGE_POINTER) {
		fputs(",\"referent\":", out);
		emit_nested_type(out, type->pointer.referent, 1);
	} else if (type->storage == STORAGE_ARRAY || type->storage == STORAGE_SLICE) {
		fputs(",\"element\":", out);
		emit_nested_type(out, type->array.members, 1);
	}
	emit_members(out, type);
	fputc('}', out);
}

static void
emit_type(FILE *out, const struct scope_object *object)
{
	emit_type_with_parameter_names(out, object, NULL);
}

static const struct ast_function_parameters *
hir_symbol_parameter_names(const struct hir_unit *hir,
	const struct hir_symbol *symbol)
{
	if (!hir || !symbol) return NULL;
	if (symbol->source && symbol->source->decl_type == ADECL_FUNC)
		return symbol->source->function.prototype.params;
	for (size_t index = 0; index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if (!declaration->source
				|| declaration->source->decl_type != ADECL_FUNC)
			continue;
		bool same_declaration = declaration->checked == symbol->declaration;
		bool same_resolved_name = symbol->ident && declaration->checked->ident
			&& ident_equal(symbol->ident, declaration->checked->ident)
			&& (symbol->module_id == HIR_ID_NONE
				|| symbol->module_id == declaration->module_id);
		if (!same_declaration && !same_resolved_name) continue;
		return declaration->source->function.prototype.params;
	}
	return NULL;
}

static bool
object_exported(const struct scope_object *object)
{
	return object->idecl && object->idecl->type == IDECL_DECL
		&& object->idecl->decl.exported;
}

static void
emit_semantic_id(FILE *out, const char *domain, uint64_t value)
{
	if (!value) {
		fputs("null", out);
		return;
	}
	fprintf(out, "\"%s:%016" PRIx64 "\"", domain, value);
}

static uint64_t
stable_type_id_for_type(const struct hir_unit *hir, const struct type *type)
{
	hir_id type_index = hir_type_id_for_type(hir, type);
	return type_index < hir->type_count
		? hir->types[type_index].stable_id.value : 0;
}

static void emit_analysis_occurrences(FILE *out, const struct hir_unit *hir);
static bool emit_analysis_calls(FILE *out, const struct hir_unit *hir);

int
editor_analysis_json(FILE *out, const struct hir_unit *hir)
{
	if (!out || !hir || !hir->semantic_scope || !hir->root) return -1;
	fputs("{\"schema\":\"vitte.semantic-analysis\",\"schemaVersion\":2,\"complete\":true,\"scopes\":[", out);
	bool comma = false;
	for (size_t index = 0; index < hir->scope_count; ++index) {
		const struct hir_scope *scope_ref = &hir->scopes[index];
		const struct scope *scope = scope_ref->checked;
		if (comma) fputc(',', out);
		comma = true;
		fprintf(out, "{\"id\":%" PRIuMAX ",\"kind\":",
			(uintmax_t)scope_ref->id);
		json_string(out, scope_class_name(scope->class));
		fputs(",\"parent\":", out);
		if (scope_ref->parent_id == HIR_ID_NONE) fputs("null", out);
		else fprintf(out, "%" PRIuMAX, (uintmax_t)scope_ref->parent_id);
		fputc('}', out);
	}
	fputs("],\"symbols\":[", out);
	if (hir->symbol_count > SIZE_MAX / sizeof(FunctionId)) return -1;
	FunctionId *function_ids = hir->symbol_count
		? xcalloc(hir->symbol_count, sizeof(*function_ids)) : NULL;
	for (size_t index = 0; index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if (declaration->symbol_id < hir->symbol_count && declaration->function_id.value)
			function_ids[declaration->symbol_id] = declaration->function_id;
	}
	comma = false;
	for (size_t index = 0; index < hir->symbol_count; ++index) {
		const struct hir_symbol *symbol = &hir->symbols[index];
		const struct scope_object *object = symbol->binding;
		if (!object || object->otype == O_SCAN
				|| symbol->scope_id == HIR_ID_NONE
				|| symbol->scope_id >= hir->scope_count
				|| hir->scopes[symbol->scope_id].checked->class == SCOPE_DEFINES)
			continue;
		if (comma) fputc(',', out);
		comma = true;
		fprintf(out, "{\"id\":%" PRIuMAX ",\"scope\":%" PRIuMAX ",\"name\":",
			(uintmax_t)symbol->id, (uintmax_t)symbol->scope_id);
		char *name = ident_unparse(object->name);
		char *qualified = ident_unparse(object->ident);
		json_string(out, name);
		fputs(",\"stableId\":", out);
		emit_semantic_id(out, "symbol", symbol->stable_id.value);
		fputs(",\"typeId\":", out);
		uint64_t stable_type = symbol->type_id < hir->type_count
			? hir->types[symbol->type_id].stable_id.value : 0;
		emit_semantic_id(out, "type", stable_type);
		fputs(",\"functionId\":", out);
		FunctionId function_id = symbol->id < hir->symbol_count
			? function_ids[symbol->id] : (FunctionId){0};
		emit_semantic_id(out, "function", function_id.value);
		fputs(",\"qualifiedName\":", out);
		json_string(out, qualified);
		fputs(",\"kind\":", out);
		json_string(out, object_kind(object));
		fputs(",\"type\":", out);
		emit_type_with_parameter_names(out, object,
			hir_symbol_parameter_names(hir, symbol));
		struct location loc = object_location(object);
		fprintf(out, ",\"mutable\":%s,\"exported\":%s,\"threadLocal\":%s,\"location\":",
			object->otype == O_BIND && !(object->flags & SO_IMMUTABLE) ? "true" : "false",
			object_exported(object) ? "true" : "false",
			object->flags & SO_THREADLOCAL ? "true" : "false");
		emit_location(out, loc);
		fputc('}', out);
		free(name);
		free(qualified);
	}
	free(function_ids);
	fputs("],\"imports\":[", out);
	bool import_comma = false;
	const struct unit *unit = hir->root;
	if (unit->ast) {
		for (const struct ast_subunit *subunit = &unit->ast->subunits;
				subunit; subunit = subunit->next) {
			for (const struct ast_imports *import = subunit->imports;
					import; import = import->next) {
				if (import_comma) fputc(',', out);
				import_comma = true;
				char *module_path = ident_unparse(import->ident);
				fputs("{\"modulePath\":", out);
				json_string(out, module_path);
				fputs(",\"resolvedPath\":", out);
				json_string(out, import->resolved_path);
				fprintf(out, ",\"resolved\":%s,\"used\":%s,\"ambiguous\":%s,\"location\":",
					import->resolved ? "true" : "false",
					import->used ? "true" : "false",
					import->ambiguous ? "true" : "false");
				emit_location(out, import->loc);
				fputc('}', out);
				free(module_path);
			}
		}
	}
	fputs("],\"occurrences\":[", out);
	emit_analysis_occurrences(out, hir);
	fputs("],\"calls\":[", out);
	if (!emit_analysis_calls(out, hir)) return -1;
	fputs("]}\n", out);
	return ferror(out) ? -1 : 0;
}

struct analysis_occurrence_writer;

struct editor_query {
	int source_file;
	int line;
	int character;
	const struct scope_object *target;
	const struct struct_field *target_field;
	struct struct_field generic_field;
	struct location target_field_location;
	bool target_field_exported;
	const struct type *expression_type;
	const struct type *call_type;
	const char *expression_kind;
	bool capture_expression;
	bool position_match_found;
	FILE *out;
	bool comma;
	const struct unit **seen;
	size_t seen_count;
	size_t seen_capacity;
	struct analysis_occurrence_writer *occurrence_writer;
};

static bool
location_contains(struct location loc, int file, int line, int character,
	size_t length)
{
	if (loc.file != file || loc.lineno <= 0 || loc.colno <= 0
			|| line != loc.lineno - 1 || character < loc.colno - 1) return false;
	size_t offset = (size_t)(character - (loc.colno - 1));
	return offset < length;
}

static size_t
object_name_length(const struct scope_object *object)
{
	return object && object->name && object->name->name
		? strlen(object->name->name) : 0;
}

static size_t
field_name_length(const struct struct_field *field)
{
	return field && field->name ? strlen(field->name) : 0;
}

static bool
same_field_symbol(const struct struct_field *left, struct location left_loc,
	const struct struct_field *right, struct location right_loc)
{
	if (!left || !right || !left->name || !right->name) return false;
	return left_loc.file == right_loc.file
		&& left_loc.lineno == right_loc.lineno
		&& left_loc.colno == right_loc.colno
		&& strcmp(left->name, right->name) == 0;
}

static bool
same_scope_symbol(const struct scope_object *left,
	const struct scope_object *right)
{
	if (left == right) return true;
	if (!left || !right || !left->ident || !right->ident
			|| !ident_equal(left->ident, right->ident)) return false;
	struct location left_loc = object_location(left);
	struct location right_loc = object_location(right);
	return left_loc.file == right_loc.file
		&& left_loc.lineno == right_loc.lineno
		&& left_loc.colno == right_loc.colno;
}

typedef void (*editor_access_visitor)(
	void *context, const struct scope_object *object,
	const struct struct_field *field, struct location declaration,
	struct location location);

static void visit_accesses(const struct expression *expr, size_t depth,
	editor_access_visitor visit, void *context);

static void
match_query_position(void *context, const struct scope_object *object,
	const struct struct_field *field, struct location declaration,
	struct location location)
{
	struct editor_query *query = context;
	(void)declaration;
	const size_t length = object ? object_name_length(object)
		: field_name_length(field);
	if (location_contains(location, query->source_file, query->line,
			query->character, length)) {
		query->position_match_found = true;
	}
}

static bool
expression_contains_query_position(const struct expression *expr,
	struct editor_query *query)
{
	const bool capture = query->capture_expression;
	query->capture_expression = false;
	const bool previous_match = query->position_match_found;
	query->position_match_found = false;
	visit_accesses(expr, 0, match_query_position, query);
	const bool found = query->position_match_found;
	query->position_match_found = previous_match;
	query->capture_expression = capture;
	return found;
}

static void
visit_accesses(const struct expression *expr, size_t depth,
	editor_access_visitor visit, void *context)
{
	if (!expr || depth > 4096) return;
	struct editor_query *query = context;
	switch (expr->type) {
	case EXPR_ACCESS:
		switch (expr->access.type) {
		case ACCESS_IDENTIFIER:
			if (expr->access.object) visit(context, expr->access.object,
				NULL, (struct location){0}, expr->loc);
			break;
		case ACCESS_INDEX:
			visit_accesses(expr->access.array, depth + 1, visit, context);
			visit_accesses(expr->access.index, depth + 1, visit, context);
			break;
		case ACCESS_FIELD:
			if (expr->access.field) {
				visit(context, NULL, expr->access.field,
					expr->access.field_decl_loc,
					expr->access.field_loc);
			}
			visit_accesses(expr->access._struct, depth + 1, visit, context);
			break;
		case ACCESS_TUPLE:
			visit_accesses(expr->access.tuple, depth + 1, visit, context);
			break;
		}
		break;
	case EXPR_ASSIGN:
		visit_accesses(expr->assign.object, depth + 1, visit, context);
		visit_accesses(expr->assign.value, depth + 1, visit, context);
		break;
	case EXPR_BINARITHM:
		visit_accesses(expr->binarithm.lvalue, depth + 1, visit, context);
		visit_accesses(expr->binarithm.rvalue, depth + 1, visit, context);
		break;
	case EXPR_BINDING:
	case EXPR_DEFINE:
		for (const struct expression_binding *binding = &expr->binding;
				binding; binding = binding->next) {
			visit_accesses(binding->initializer, depth + 1, visit, context);
		}
		break;
	case EXPR_BREAK:
	case EXPR_CONTINUE:
	case EXPR_YIELD:
		visit_accesses(expr->control.value, depth + 1, visit, context);
		break;
	case EXPR_CALL:
		visit_accesses(expr->call.lvalue, depth + 1, visit, context);
		for (const struct call_argument *argument = expr->call.args;
				argument; argument = argument->next) {
			visit_accesses(argument->value, depth + 1, visit, context);
		}
		break;
	case EXPR_CAST:
		visit_accesses(expr->cast.value, depth + 1, visit, context);
		break;
	case EXPR_COMPOUND:
		for (const struct expressions *item = &expr->compound.exprs;
				item; item = item->next) {
			visit_accesses(item->expr, depth + 1, visit, context);
		}
		break;
	case EXPR_FOR:
		visit_accesses(expr->_for.bindings, depth + 1, visit, context);
		visit_accesses(expr->_for.cond, depth + 1, visit, context);
		visit_accesses(expr->_for.afterthought, depth + 1, visit, context);
		visit_accesses(expr->_for.body, depth + 1, visit, context);
		visit_accesses(expr->_for.else_branch, depth + 1, visit, context);
		break;
	case EXPR_IF:
		visit_accesses(expr->_if.cond, depth + 1, visit, context);
		visit_accesses(expr->_if.true_branch, depth + 1, visit, context);
		visit_accesses(expr->_if.false_branch, depth + 1, visit, context);
		break;
	case EXPR_LITERAL:
		if (expr->symbol) visit(context, expr->symbol, NULL,
			(struct location){0}, expr->loc);
		break;
	case EXPR_RETURN:
		visit_accesses(expr->_return.value, depth + 1, visit, context);
		break;
	case EXPR_STRUCT:
		for (const struct expr_struct_field *field = expr->_struct.fields;
				field; field = field->next) {
			visit_accesses(field->value, depth + 1, visit, context);
		}
		break;
	case EXPR_TUPLE:
		for (const struct expression_tuple *item = &expr->tuple;
				item; item = item->next) {
			visit_accesses(item->value, depth + 1, visit, context);
		}
		break;
	case EXPR_UNARITHM:
		visit_accesses(expr->unarithm.operand, depth + 1, visit, context);
		break;
	case EXPR_OUTPUT:
		visit_accesses(expr->output.value, depth + 1, visit, context);
		break;
	case EXPR_VAARG:
		visit_accesses(expr->vaarg.ap, depth + 1, visit, context);
		break;
	case EXPR_VAEND:
	case EXPR_VASTART:
	case EXPR_UNDEFINED:
		break;
	}
	if (!query->capture_expression || !expr->result) return;
	const struct expression *subject = expr;
	const char *kind = NULL;
	switch (expr->type) {
	case EXPR_CALL:
		// A call result is useful when the cursor is on its resolved callee.
		subject = expr->call.lvalue;
		kind = "call";
		if (expression_contains_query_position(subject, query)) {
			query->call_type = expr->result;
		}
		break;
	case EXPR_ACCESS:
		if (expr->access.type == ACCESS_FIELD) kind = "field";
		else if (expr->access.type == ACCESS_INDEX) kind = "index";
		break;
	default:
		break;
	}
	if (kind && expression_contains_query_position(subject, query)) {
		query->expression_type = expr->result;
		query->expression_kind = kind;
	}
}

static bool
unit_seen(struct editor_query *query, const struct unit *unit)
{
	for (size_t i = 0; i < query->seen_count; ++i) {
		if (query->seen[i] == unit) return true;
	}
	if (query->seen_count == query->seen_capacity) {
		size_t capacity = query->seen_capacity ? query->seen_capacity * 2 : 8;
		if (capacity < query->seen_capacity
				|| capacity > SIZE_MAX / sizeof(*query->seen)) return true;
		query->seen = xrealloc(query->seen, capacity * sizeof(*query->seen));
		query->seen_capacity = capacity;
	}
	query->seen[query->seen_count++] = unit;
	return false;
}

static void visit_ast_type_accesses(struct editor_query *query,
	const struct ast_type *type, editor_access_visitor visit, size_t depth);

static void
visit_ast_expression_types(struct editor_query *query,
	const struct ast_expression *expr, editor_access_visitor visit,
	size_t depth)
{
	if (!expr || depth > 4096) return;
	switch (expr->type) {
	case EXPR_ACCESS:
		switch (expr->access.type) {
		case ACCESS_INDEX:
			visit_ast_expression_types(query, expr->access.array, visit, depth + 1);
			visit_ast_expression_types(query, expr->access.index, visit, depth + 1);
			break;
		case ACCESS_FIELD:
			visit_ast_expression_types(query, expr->access._struct, visit, depth + 1);
			break;
		case ACCESS_IDENTIFIER:
		case ACCESS_TUPLE:
			break;
		}
		break;
	case EXPR_ASSIGN:
		visit_ast_expression_types(query, expr->assign.object, visit, depth + 1);
		visit_ast_expression_types(query, expr->assign.value, visit, depth + 1);
		break;
	case EXPR_BINARITHM:
		visit_ast_expression_types(query, expr->binarithm.lvalue, visit, depth + 1);
		visit_ast_expression_types(query, expr->binarithm.rvalue, visit, depth + 1);
		break;
	case EXPR_BINDING:
	case EXPR_DEFINE:
		for (const struct ast_expression_binding *binding = &expr->binding;
				binding; binding = binding->next) {
			visit_ast_type_accesses(query, binding->type, visit, depth + 1);
			visit_ast_expression_types(query, binding->initializer,
				visit, depth + 1);
		}
		break;
	case EXPR_BREAK:
	case EXPR_CONTINUE:
	case EXPR_RETURN:
	case EXPR_YIELD:
		visit_ast_expression_types(query, expr->control.value, visit, depth + 1);
		break;
	case EXPR_CALL:
		visit_ast_expression_types(query, expr->call.lvalue, visit, depth + 1);
		for (const struct ast_expression_list *argument = expr->call.args;
				argument; argument = argument->next) {
			visit_ast_expression_types(query, argument->expr, visit, depth + 1);
		}
		break;
	case EXPR_CAST:
		visit_ast_type_accesses(query, expr->cast.target, visit, depth + 1);
		visit_ast_expression_types(query, expr->cast.value, visit, depth + 1);
		break;
	case EXPR_COMPOUND:
		for (const struct ast_expression_list *item = &expr->compound.list;
				item; item = item->next) {
			visit_ast_expression_types(query, item->expr, visit, depth + 1);
		}
		break;
	case EXPR_FOR:
		visit_ast_expression_types(query, expr->_for.bindings, visit, depth + 1);
		visit_ast_expression_types(query, expr->_for.cond, visit, depth + 1);
		visit_ast_expression_types(query, expr->_for.afterthought, visit, depth + 1);
		visit_ast_expression_types(query, expr->_for.body, visit, depth + 1);
		visit_ast_expression_types(query, expr->_for.else_branch, visit, depth + 1);
		break;
	case EXPR_IF:
		visit_ast_expression_types(query, expr->_if.cond, visit, depth + 1);
		visit_ast_expression_types(query, expr->_if.true_branch, visit, depth + 1);
		visit_ast_expression_types(query, expr->_if.false_branch, visit, depth + 1);
		break;
	case EXPR_LITERAL:
		if (expr->literal.storage == STORAGE_ARRAY) {
			for (const struct ast_expression_list *item = expr->literal.array.exprs;
					item; item = item->next) {
				visit_ast_expression_types(query, item->expr, visit, depth + 1);
			}
		}
		break;
	case EXPR_UNARITHM:
		visit_ast_expression_types(query, expr->unarithm.operand, visit, depth + 1);
		break;
	case EXPR_OUTPUT:
		visit_ast_expression_types(query, expr->output.value, visit, depth + 1);
		break;
	case EXPR_STRUCT:
	case EXPR_TUPLE:
	case EXPR_UNDEFINED:
	case EXPR_VAARG:
	case EXPR_VAEND:
	case EXPR_VASTART:
		break;
	}
}

static void
visit_ast_type_accesses(struct editor_query *query, const struct ast_type *type,
	editor_access_visitor visit, size_t depth)
{
	if (!type || depth > 256) return;
	if (type->storage == STORAGE_ALIAS && type->resolved_symbol) {
		visit(query, type->resolved_symbol, NULL, (struct location){0}, type->loc);
	}
	visit_ast_type_accesses(query, type->argument, visit, depth + 1);
	switch (type->storage) {
	case STORAGE_ARRAY:
		visit_ast_expression_types(query, type->array.length, visit, depth + 1);
		visit_ast_type_accesses(query, type->array.members, visit, depth + 1);
		break;
	case STORAGE_ERROR:
		visit_ast_type_accesses(query, type->error, visit, depth + 1);
		break;
	case STORAGE_FUNCTION:
		visit_ast_type_accesses(query, type->func.result, visit, depth + 1);
		for (const struct ast_function_parameters *parameter = type->func.params;
				parameter; parameter = parameter->next) {
			visit_ast_type_accesses(query, parameter->type, visit, depth + 1);
		}
		break;
	case STORAGE_POINTER:
		visit_ast_type_accesses(query, type->pointer.referent, visit, depth + 1);
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		for (const struct ast_struct_union_field *field =
				&type->struct_union.fields; field; field = field->next) {
			visit_ast_type_accesses(query, field->type, visit, depth + 1);
		}
		break;
	case STORAGE_TAGGED:
		for (const struct ast_tagged_union_type *member = &type->tagged;
				member; member = member->next) {
			visit_ast_type_accesses(query, member->type, visit, depth + 1);
		}
		break;
	case STORAGE_TUPLE:
		for (const struct ast_tuple_type *member = &type->tuple;
				member; member = member->next) {
			visit_ast_type_accesses(query, member->type, visit, depth + 1);
		}
		break;
	default:
		break;
	}
}

static void
visit_unit_ast_types(struct editor_query *query, const struct unit *unit,
	editor_access_visitor visit)
{
	if (!unit->ast) return;
	for (const struct ast_subunit *subunit = &unit->ast->subunits;
			subunit; subunit = subunit->next) {
		for (const struct ast_decls *item = subunit->decls;
				item; item = item->next) {
			const struct ast_decl *decl = &item->decl;
			switch (decl->decl_type) {
			case ADECL_CONST:
			case ADECL_GLOBAL:
				visit_ast_type_accesses(query, decl->global.type, visit, 0);
				visit_ast_expression_types(query, decl->global.init, visit, 0);
				break;
			case ADECL_FUNC:
				visit_ast_type_accesses(query,
					decl->function.prototype.result, visit, 0);
				for (const struct ast_function_parameters *parameter =
						decl->function.prototype.params; parameter;
						parameter = parameter->next) {
					visit_ast_type_accesses(query, parameter->type, visit, 0);
				}
				visit_ast_expression_types(query, decl->function.body, visit, 0);
				break;
			case ADECL_TYPE:
				visit_ast_type_accesses(query, decl->type.type, visit, 0);
				break;
			}
		}
	}
}

static void
visit_unit_accesses(struct editor_query *query, const struct unit *unit,
	editor_access_visitor visit, size_t depth)
{
	if (!unit || depth > 1024 || unit_seen(query, unit)) return;
	for (const struct declarations *decl = unit->declarations;
			decl; decl = decl->next) {
		switch (decl->decl.decl_type) {
		case DECL_FUNC:
			visit_accesses(decl->decl.func.body, 0, visit, query);
			break;
		case DECL_CONST:
			visit_accesses((const struct expression *)decl->decl.constant.value,
				0, visit, query);
			break;
		case DECL_GLOBAL:
			visit_accesses(decl->decl.global.value, 0, visit, query);
			break;
		case DECL_TYPE:
			break;
		}
	}
	visit_unit_ast_types(query, unit, visit);
	for (const struct units *module = unit->modules; module;
			module = module->next) {
		visit_unit_accesses(query, module->unit, visit, depth + 1);
	}
}

struct analysis_occurrence_writer {
	FILE *out;
	const struct hir_unit *hir;
	bool comma;
};

static void
emit_analysis_occurrence(struct analysis_occurrence_writer *writer,
	const struct scope_object *object, const struct struct_field *field,
	struct location declaration, struct location location, bool is_declaration)
{
	const char *name = object && object->name ? object->name->name
		: field ? field->name : NULL;
	size_t length = name ? strlen(name) : 0;
	if (!name || !length || declaration.lineno <= 0 || declaration.colno <= 0
			|| location.lineno <= 0 || location.colno <= 0) return;
	hir_id symbol_id = object ? hir_symbol_id_for_object(writer->hir, object)
		: HIR_ID_NONE;
	if (object && symbol_id == HIR_ID_NONE) return;
	uint64_t stable_symbol = object
		? writer->hir->symbols[symbol_id].stable_id.value : 0;
	uint64_t stable_field = 0;
	const struct type *occurrence_type = object ? object_type(object)
		: field ? field->type : NULL;
	if (field) {
		hir_id field_index = hir_field_index_for_field(writer->hir, field);
		if (field_index < writer->hir->field_count)
			stable_field = writer->hir->fields[field_index].stable_id.value;
	}
	if (writer->comma) fputc(',', writer->out);
	writer->comma = true;
	fputs("{\"name\":", writer->out);
	json_string(writer->out, name);
	fputs(",\"kind\":", writer->out);
	json_string(writer->out, object ? object_kind(object) : "field");
	fputs(",\"symbolId\":", writer->out);
	if (symbol_id == HIR_ID_NONE) fputs("null", writer->out);
	else fprintf(writer->out, "%" PRIuMAX, (uintmax_t)symbol_id);
	fputs(",\"stableId\":", writer->out);
	if (object) emit_semantic_id(writer->out, "symbol", stable_symbol);
	else emit_semantic_id(writer->out, "field", stable_field);
	fputs(",\"typeId\":", writer->out);
	emit_semantic_id(writer->out, "type",
		stable_type_id_for_type(writer->hir, occurrence_type));
	fputs(",\"definition\":", writer->out);
	emit_location(writer->out, declaration);
	fputs(",\"location\":", writer->out);
	emit_location(writer->out, location);
	fprintf(writer->out, ",\"length\":%" PRIuMAX
		",\"declaration\":%s,\"type\":",
		(uintmax_t)length, is_declaration ? "true" : "false");
	if (object) emit_type(writer->out, object);
	else emit_nested_type(writer->out, field->type, 0);
	fputc('}', writer->out);
}

static void
emit_analysis_occurrence_access(void *context,
	const struct scope_object *object, const struct struct_field *field,
	struct location declaration, struct location location)
{
	struct editor_query *query = context;
	struct analysis_occurrence_writer *writer = query->occurrence_writer;
	if (object) declaration = object_location(object);
	emit_analysis_occurrence(writer, object, field, declaration, location, false);
}

static void
emit_analysis_occurrences(FILE *out, const struct hir_unit *hir)
{
	struct analysis_occurrence_writer writer = { .out = out, .hir = hir };
	for (size_t i = 0; i < hir->symbol_count; ++i) {
		const struct scope_object *object = hir->symbols[i].binding;
		if (!object || object->otype == O_SCAN) continue;
		struct location location = object_location(object);
		emit_analysis_occurrence(&writer, object, NULL, location, location, true);
	}
	for (const struct scope *scope = hir->semantic_scope->arena_head; scope;
			scope = scope->arena_next) {
		for (const struct scope_object *object = scope->objects; object;
				object = object->lnext) {
			if (!object->idecl || object->idecl->type != IDECL_DECL
					|| object->idecl->decl.decl_type != ADECL_TYPE) continue;
			const struct ast_type *type = object->idecl->decl.type.type;
			if (!type || (type->storage != STORAGE_STRUCT
					&& type->storage != STORAGE_UNION)) continue;
			for (const struct ast_struct_union_field *field =
					&type->struct_union.fields; field; field = field->next) {
				if (!field->name || strcmp(field->name, "_") == 0) continue;
				const struct struct_field *resolved = find_field_named(
					object->type, field->name, 0);
				struct struct_field unresolved = {
					.name = field->name,
					.name_file = field->name_loc.file,
					.name_lineno = field->name_loc.lineno,
					.name_colno = field->name_loc.colno,
				};
				emit_analysis_occurrence(&writer, NULL,
					resolved ? resolved : &unresolved,
					field->name_loc, field->name_loc, true);
			}
		}
	}
	struct editor_query query = { .occurrence_writer = &writer };
	visit_unit_accesses(&query, hir->root, emit_analysis_occurrence_access,
		0);
	free(query.seen);
}

static bool
emit_analysis_calls(FILE *out, const struct hir_unit *hir)
{
	if (hir->symbol_count > SIZE_MAX / sizeof(FunctionId)
			|| hir->expression_count > SIZE_MAX / sizeof(hir_id)
			|| hir->expression_count > SIZE_MAX / sizeof(uint64_t)) return false;
	FunctionId *functions = hir->symbol_count
		? xcalloc(hir->symbol_count, sizeof(*functions)) : NULL;
	uint64_t *seen = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*seen)) : NULL;
	hir_id *stack = hir->expression_count
		? xcalloc(hir->expression_count, sizeof(*stack)) : NULL;
	for (size_t index = 0; index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if (declaration->symbol_id < hir->symbol_count)
			functions[declaration->symbol_id] = declaration->function_id;
	}
	uint64_t epoch = 0;
	bool comma = false;
	for (size_t index = 0; index < hir->declaration_count; ++index) {
		const struct hir_declaration *caller = &hir->declarations[index];
		if (!caller->function_id.value
				|| caller->body_expression_id >= hir->expression_count) continue;
		if (epoch == UINT64_MAX) {
			memset(seen, 0, hir->expression_count * sizeof(*seen));
			epoch = 0;
		}
		++epoch;
		size_t stack_count = 0;
		stack[stack_count++] = caller->body_expression_id;
		seen[caller->body_expression_id] = epoch;
		while (stack_count) {
			hir_id expression_id = stack[--stack_count];
			const struct hir_expression *expression = &hir->expressions[expression_id];
			if (expression->first_child > hir->expression_edge_count
					|| expression->child_count > hir->expression_edge_count
						- expression->first_child)
				continue;
			if (expression->kind == EXPR_CALL && expression->child_count) {
				hir_id callee_expression_id = hir->expression_edges[
					expression->first_child].child;
				if (callee_expression_id < hir->expression_count) {
					const struct hir_expression *callee_expression =
						&hir->expressions[callee_expression_id];
					hir_id target_index = callee_expression->symbol_id;
					if (target_index < hir->symbol_count
							&& functions[target_index].value) {
						const struct hir_symbol *target = &hir->symbols[target_index];
						const char *name = target->binding && target->binding->name
							? target->binding->name->name : NULL;
						if (comma) fputc(',', out);
						comma = true;
						fputs("{\"callerId\":", out);
						emit_semantic_id(out, "function", caller->function_id.value);
						fputs(",\"calleeId\":", out);
						emit_semantic_id(out, "function", functions[target_index].value);
						fputs(",\"targetSymbolId\":", out);
						emit_semantic_id(out, "symbol", target->stable_id.value);
						fputs(",\"calleeName\":", out);
						json_string(out, name);
						fprintf(out, ",\"length\":%" PRIuMAX ",\"location\":",
							(uintmax_t)(name ? strlen(name) : 0));
						emit_location(out, expression->location);
						fputc('}', out);
					}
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
	free(functions); free(seen); free(stack);
	return !ferror(out);
}

static void
find_query_target(void *context, const struct scope_object *object,
	const struct struct_field *field, struct location declaration,
	struct location location)
{
	struct editor_query *query = context;
	if (query->target || query->target_field) return;
	size_t length = object ? object_name_length(object) : field_name_length(field);
	if (!location_contains(location, query->source_file, query->line,
			query->character, length)) return;
	if (object) {
		query->target = object;
	} else if (field && field->name) {
		query->target_field = field;
		query->target_field_location = declaration;
	}
}

static void
emit_reference_location(struct editor_query *query,
	const struct scope_object *object, const struct struct_field *field,
	struct location location,
	bool declaration)
{
	if (location.file <= 0 || location.lineno <= 0 || location.colno <= 0) return;
	if (query->comma) fputc(',', query->out);
	query->comma = true;
	fputs("{\"path\":", query->out);
	json_string(query->out, source_path(location));
	size_t length = object ? object_name_length(object) : field_name_length(field);
	fprintf(query->out, ",\"line\":%d,\"character\":%d,\"length\":%" PRIuMAX ",\"declaration\":%s}",
		location.lineno - 1, location.colno - 1,
		(uintmax_t)length, declaration ? "true" : "false");
}

static void
emit_matching_reference(void *context, const struct scope_object *object,
	const struct struct_field *field, struct location declaration,
	struct location location)
{
	struct editor_query *query = context;
	if (query->target && same_scope_symbol(object, query->target)) {
		emit_reference_location(query, object, NULL, location, false);
	} else if (query->target_field && same_field_symbol(field, declaration,
			query->target_field, query->target_field_location)) {
		emit_reference_location(query, NULL, field, location, false);
	}
}

static void
emit_query_symbol(FILE *out, const struct hir_unit *hir,
	const struct scope_object *object, size_t id)
{
	fputs("{\"id\":", out);
	fprintf(out, "%" PRIuMAX ",\"name\":", (uintmax_t)id);
	char *name = ident_unparse(object->name);
	char *qualified = ident_unparse(object->ident);
	json_string(out, name);
	fputs(",\"qualifiedName\":", out);
	json_string(out, qualified);
	fputs(",\"kind\":", out);
	json_string(out, object_kind(object));
	hir_id symbol_index = hir_symbol_id_for_object(hir, object);
	fputs(",\"stableId\":", out);
	if (symbol_index < hir->symbol_count)
		emit_semantic_id(out, "symbol", hir->symbols[symbol_index].stable_id.value);
	else fputs("null", out);
	fputs(",\"typeId\":", out);
	emit_semantic_id(out, "type", stable_type_id_for_type(hir, object_type(object)));
	fputs(",\"type\":", out);
	emit_type(out, object);
	fprintf(out, ",\"mutable\":%s,\"exported\":%s,\"location\":",
		object->otype == O_BIND && !(object->flags & SO_IMMUTABLE) ? "true" : "false",
		object_exported(object) ? "true" : "false");
	emit_location(out, object_location(object));
	fputc('}', out);
	free(name);
	free(qualified);
}

static void
emit_query_field(FILE *out, const struct hir_unit *hir,
	const struct struct_field *field,
	struct location declaration, bool exported)
{
	fputs("{\"id\":0,\"name\":", out);
	json_string(out, field->name);
	fputs(",\"qualifiedName\":", out);
	json_string(out, field->name);
	fputs(",\"kind\":\"field\",\"stableId\":", out);
	hir_id field_index = hir_field_index_for_field(hir, field);
	if (field_index < hir->field_count)
		emit_semantic_id(out, "field", hir->fields[field_index].stable_id.value);
	else fputs("null", out);
	fputs(",\"typeId\":", out);
	emit_semantic_id(out, "type", stable_type_id_for_type(hir, field->type));
	fprintf(out, ",\"exported\":%s,\"type\":",
		exported ? "true" : "false");
	emit_nested_type(out, field->type, 0);
	fputs(",\"location\":", out);
	emit_location(out, declaration);
	fputc('}', out);
}

static const struct struct_field *
find_field_named(const struct type *type, const char *name, size_t depth)
{
	if (!type || depth >= 64) return NULL;
	if (type->storage == STORAGE_ALIAS && type->alias.type) {
		return find_field_named(type->alias.type, name, depth + 1);
	}
	if (type->storage == STORAGE_POINTER) {
		return find_field_named(type->pointer.referent, name, depth + 1);
	}
	if (type->storage == STORAGE_ARRAY || type->storage == STORAGE_SLICE) {
		return find_field_named(type->array.members, name, depth + 1);
	}
	if (type->storage != STORAGE_STRUCT && type->storage != STORAGE_UNION) {
		return NULL;
	}
	for (const struct struct_field *field = type->struct_union.fields;
			field; field = field->next) {
		if (field->name && strcmp(field->name, name) == 0) return field;
		if (!field->name) {
			const struct struct_field *nested = find_field_named(field->type,
				name, depth + 1);
			if (nested) return nested;
		}
	}
	return NULL;
}

static const struct struct_field *
find_field_at_location(const struct scope_object *object,
	struct editor_query *query, struct location *declaration)
{
	if (!object->idecl || object->idecl->type != IDECL_DECL
			|| object->idecl->decl.decl_type != ADECL_TYPE) return NULL;
	const struct ast_type *type = object->idecl->decl.type.type;
	if (!type || (type->storage != STORAGE_STRUCT
			&& type->storage != STORAGE_UNION)) return NULL;
	for (const struct ast_struct_union_field *field =
			&type->struct_union.fields; field; field = field->next) {
		if (!field->name || strcmp(field->name, "_") == 0) continue;
		if (location_contains(field->name_loc, query->source_file,
				query->line, query->character, strlen(field->name))) {
			*declaration = field->name_loc;
			const struct struct_field *resolved = find_field_named(
				object_type(object), field->name, 0);
			if (resolved) return resolved;
			const struct type *object_type_value = object_type(object);
			if (!object_type_value || object_type_value->storage != STORAGE_ALIAS
					|| !object_type_value->alias.generic_type) return NULL;
			/* Generic declarations have a template but no concrete struct
			 * layout until a type argument is instantiated. Keep the source
			 * identity available for definition and reference queries. */
			query->generic_field = (struct struct_field){
				.name = field->name,
				.name_file = field->name_loc.file,
				.name_lineno = field->name_loc.lineno,
				.name_colno = field->name_loc.colno,
			};
			return &query->generic_field;
		}
	}
	return NULL;
}

static bool
object_declares_field_at(const struct scope_object *object,
	struct location target)
{
	if (!object->idecl || object->idecl->type != IDECL_DECL
			|| object->idecl->decl.decl_type != ADECL_TYPE) return false;
	const struct ast_type *type = object->idecl->decl.type.type;
	if (!type || (type->storage != STORAGE_STRUCT
			&& type->storage != STORAGE_UNION)) return false;
	for (const struct ast_struct_union_field *field =
			&type->struct_union.fields; field; field = field->next) {
		if (field->name && field->name_loc.file == target.file
				&& field->name_loc.lineno == target.lineno
				&& field->name_loc.colno == target.colno) return true;
	}
	return false;
}

int
editor_query_json(FILE *out, const struct hir_unit *hir,
	int source_file, int line, int character)
{
	if (!out || !hir || !hir->semantic_scope || !hir->root
			|| source_file <= 0 || line < 0 || character < 0) {
		return -1;
	}
	const struct scope *root = hir->semantic_scope;
	const struct unit *unit = hir->root;
	size_t count = 0;
	for (const struct scope *scope = root->arena_head; scope;
			scope = scope->arena_next) {
		if (scope->class == SCOPE_DEFINES) continue;
		for (const struct scope_object *object = scope->objects;
				object; object = object->lnext) {
			if (object->otype != O_SCAN) {
				if (count == SIZE_MAX) return -1;
				++count;
			}
		}
	}
	if (count > hir->symbol_count) return -1;

	struct editor_query query = {
		.source_file = source_file,
		.line = line,
		.character = character,
	};
	for (const struct scope *scope = root->arena_head;
			scope && !query.target && !query.target_field;
			scope = scope->arena_next) {
		if (scope->class == SCOPE_DEFINES) continue;
		for (const struct scope_object *object = scope->objects;
				object && !query.target && !query.target_field;
				object = object->lnext) {
			if (location_contains(object_location(object), source_file, line,
					character, object_name_length(object))) {
				query.target = object;
			} else {
				struct location declaration = {0};
				query.target_field = find_field_at_location(object, &query,
					&declaration);
				if (query.target_field) {
					query.target_field_location = declaration;
					query.target_field_exported = object_exported(object);
				}
			}
		}
	}
	if (!query.target && !query.target_field) {
		visit_unit_accesses(&query, unit, find_query_target, 0);
	}
	if (query.target_field) {
		for (const struct scope *scope = root->arena_head; scope;
				scope = scope->arena_next) {
			for (const struct scope_object *object = scope->objects;
					object; object = object->lnext) {
				if (object_declares_field_at(object,
						query.target_field_location)) {
					query.target_field_exported = object_exported(object);
					goto found_field_owner;
				}
			}
		}
	found_field_owner:
		;
	}
	if (query.target || query.target_field) {
		query.capture_expression = true;
		query.seen_count = 0;
		visit_unit_accesses(&query, unit, find_query_target, 0);
		query.capture_expression = false;
	}
	query.seen_count = 0;
	query.out = out;

	fputs("{\"schema\":\"vitte.semantic-query\",\"schemaVersion\":1,\"complete\":true,\"position\":{\"line\":", out);
	fprintf(out, "%d,\"character\":%d},\"symbol\":", line, character);
	if (!query.target && !query.target_field) {
		fputs("null,\"references\":[]}\n", out);
	} else if (query.target_field) {
		emit_query_field(out, hir, query.target_field,
			query.target_field_location,
			query.target_field_exported);
		if (query.expression_type) {
			fputs(",\"expression\":{\"kind\":", out);
			json_string(out, query.expression_kind);
			fputs(",\"type\":", out);
			emit_nested_type(out, query.expression_type, 0);
			fputc('}', out);
		}
		if (query.call_type) {
			fputs(",\"call\":{\"type\":", out);
			emit_nested_type(out, query.call_type, 0);
			fputc('}', out);
		}
		fputs(",\"references\":[", out);
		emit_reference_location(&query, NULL, query.target_field,
			query.target_field_location, true);
		query.seen_count = 0;
		visit_unit_accesses(&query, unit, emit_matching_reference, 0);
		fputs("]}\n", out);
	} else {
		hir_id id = hir_symbol_id_for_object(hir, query.target);
		if (id == HIR_ID_NONE) {
			fputs("null,\"references\":[]}\n", out);
		} else {
			emit_query_symbol(out, hir, query.target, id);
			if (query.expression_type) {
				fputs(",\"expression\":{\"kind\":", out);
				json_string(out, query.expression_kind);
				fputs(",\"type\":", out);
				emit_nested_type(out, query.expression_type, 0);
				fputc('}', out);
			}
			if (query.call_type) {
				fputs(",\"call\":{\"type\":", out);
				emit_nested_type(out, query.call_type, 0);
				fputc('}', out);
			}
			fputs(",\"references\":[", out);
			struct location declaration = object_location(query.target);
			emit_reference_location(&query, query.target, NULL, declaration, true);
			query.seen_count = 0;
			visit_unit_accesses(&query, unit, emit_matching_reference, 0);
			fputs("]}\n", out);
		}
	}
	free(query.seen);
	return ferror(out) ? -1 : 0;
}
