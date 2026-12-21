#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "editor.h"
#include "scope.h"
#include "types.h"
#include "util.h"

struct scope_ref {
	const struct scope *scope;
	size_t id;
};

static size_t
scope_hash(const struct scope *scope)
{
	uintptr_t value = (uintptr_t)scope;
	value >>= 4;
	value *= (uintptr_t)11400714819323198485ull;
	return (size_t)value;
}

static size_t
scope_id(const struct scope_ref *map, size_t capacity,
	const struct scope *scope)
{
	if (!scope) return SIZE_MAX;
	size_t slot = scope_hash(scope) & (capacity - 1);
	while (map[slot].scope) {
		if (map[slot].scope == scope) return map[slot].id;
		slot = (slot + 1) & (capacity - 1);
	}
	return SIZE_MAX;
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
	const struct scope_object *object)
{
	const struct ast_function_parameters *names = NULL;
	if (object->idecl && object->idecl->type == IDECL_DECL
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
		char *display = gen_typename(parameter->type);
		json_string(out, display);
		free(display);
		fputc('}', out);
		if (names) names = names->next;
	}
	const char *variadism = "none";
	if (type->func.variadism == VARIADISM_C) variadism = "c";
	else if (type->func.variadism == VARIADISM_SLICE) variadism = "slice";
	fputs("],\"returnType\":", out);
	char *result = gen_typename(type->func.result);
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
			char *display = gen_typename(field->type);
			json_string(out, display);
			free(display);
			fprintf(out, ",\"offset\":%zu,\"size\":", field->offset);
			if (field->size == SIZE_UNDEFINED) fputs("null}", out);
			else fprintf(out, "%zu}", field->size);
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
	char *display = gen_typename(type);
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
emit_type(FILE *out, const struct scope_object *object)
{
	const struct type *type = object_type(object);
	if (!type) {
		fputs("null", out);
		return;
	}
	char *display = gen_typename(type);
	fputs("{\"kind\":", out);
	json_string(out, type_storage_unparse(type->storage));
	fputs(",\"display\":", out);
	json_string(out, display);
	free(display);
	bool unresolved_generic_layout = type->storage == STORAGE_ALIAS
		&& type->alias.generic_type && type->size == 0;
	fputs(",\"size\":", out);
	if (type->size == SIZE_UNDEFINED || unresolved_generic_layout) fputs("null", out);
	else fprintf(out, "%zu", type->size);
	fputs(",\"alignment\":", out);
	if (type->align == ALIGN_UNDEFINED || unresolved_generic_layout) fputs("null", out);
	else fprintf(out, "%zu", type->align);
	if (type->storage == STORAGE_FUNCTION) {
		fputs(",\"function\":", out);
		emit_function_type(out, type, object);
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

static bool
object_exported(const struct scope_object *object)
{
	return object->idecl && object->idecl->type == IDECL_DECL
		&& object->idecl->decl.exported;
}

int
editor_analysis_json(FILE *out, const struct scope *root)
{
	if (!out || !root) return -1;
	const struct scope *arena = root->arena_head;
	size_t count = 0;
	for (const struct scope *scope = arena; scope; scope = scope->arena_next) {
		if (count == SIZE_MAX) return -1;
		++count;
	}
	if (count == 0 || count > SIZE_MAX / 2) return -1;
	size_t capacity = 8;
	while (capacity < count * 2) {
		if (capacity > SIZE_MAX / 2) return -1;
		capacity *= 2;
	}
	const struct scope **scopes = xcalloc(count, sizeof(*scopes));
	struct scope_ref *map = xcalloc(capacity, sizeof(*map));
	size_t index = 0;
	scopes[index++] = root;
	for (const struct scope *scope = arena; scope; scope = scope->arena_next) {
		if (scope != root) scopes[index++] = scope;
	}
	for (size_t id = 0; id < count; ++id) {
		size_t slot = scope_hash(scopes[id]) & (capacity - 1);
		while (map[slot].scope) slot = (slot + 1) & (capacity - 1);
		map[slot] = (struct scope_ref){scopes[id], id};
	}

	fputs("{\"schema\":\"vitte.semantic-analysis\",\"schemaVersion\":1,\"complete\":true,\"scopes\":[", out);
	for (size_t id = 0; id < count; ++id) {
		if (id) fputc(',', out);
		const struct scope *scope = scopes[id];
		size_t parent = scope_id(map, capacity, scope->parent);
		fprintf(out, "{\"id\":%zu,\"kind\":", id);
		json_string(out, scope_class_name(scope->class));
		fputs(",\"parent\":", out);
		if (parent == SIZE_MAX) fputs("null", out);
		else fprintf(out, "%zu", parent);
		fputc('}', out);
	}
	fputs("],\"symbols\":[", out);
	bool comma = false;
	size_t symbol_id = 0;
	for (size_t id = 0; id < count; ++id) {
		const struct scope *scope = scopes[id];
		if (scope->class == SCOPE_DEFINES) continue;
		for (const struct scope_object *object = scope->objects;
				object; object = object->lnext) {
			if (object->otype == O_SCAN) continue;
			if (comma) fputc(',', out);
			comma = true;
			/* IDs are unique within one response and do not imply source order. */
			fprintf(out, "{\"id\":%zu,\"scope\":%zu,\"name\":", symbol_id++, id);
			char *name = ident_unparse(object->name);
			char *qualified = ident_unparse(object->ident);
			json_string(out, name);
			fputs(",\"qualifiedName\":", out);
			json_string(out, qualified);
			fputs(",\"kind\":", out);
			json_string(out, object_kind(object));
			fputs(",\"type\":", out);
			emit_type(out, object);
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
	}
	fputs("]}\n", out);
	free(map);
	free(scopes);
	return ferror(out) ? -1 : 0;
}
