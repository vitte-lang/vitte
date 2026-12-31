// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <limits.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hir.h"
#include "util.h"
#include "vfs.h"

struct pointer_map {
	const void **keys;
	hir_id *values;
	size_t capacity;
	size_t count;
};

struct symbol_key {
	const struct ident *ident;
	struct location location;
	hir_id id;
	bool occupied;
};

struct symbol_key_map {
	struct symbol_key *entries;
	size_t capacity;
	size_t count;
};

struct hir_indexes {
	struct pointer_map modules;
	struct pointer_map types;
	struct pointer_map scopes;
	struct pointer_map objects;
	struct pointer_map fields;
	struct symbol_key_map symbols;
	struct pointer_map declarations;
	struct pointer_map expressions;
};

struct hir_builder {
	struct hir_unit *hir;
	struct hir_indexes *indexes;
	char *error;
	size_t error_size;
	bool failed;
};

struct child_ids {
	hir_id *items;
	size_t count;
	size_t capacity;
};

static void
hir_error(struct hir_builder *builder, const char *message)
{
	if (builder->failed) return;
	builder->failed = true;
	if (builder->error && builder->error_size)
		(void)snprintf(builder->error, builder->error_size, "%s", message);
}

static char *
identity_key(const char *format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	va_list copy;
	va_copy(copy, arguments);
	int length = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	if (length < 0) { va_end(arguments); return NULL; }
	char *key = xcalloc((size_t)length + 1, 1);
	if (key) (void)vsnprintf(key, (size_t)length + 1, format, arguments);
	va_end(arguments);
	return key;
}

static const char *
module_identity_key(const struct hir_unit *hir, hir_id module_id)
{
	if (!hir || module_id == HIR_ID_NONE || module_id >= hir->module_count)
		return NULL;
	return semantic_id_key(hir->identities, SEMANTIC_ID_MODULE,
		hir->modules[module_id].stable_id.value);
}

static bool
assign_symbol_id(struct hir_builder *builder, struct hir_symbol *symbol,
	const struct ident *ident, const struct ident *local_name,
	enum object_type object_kind, hir_id module_id, hir_id scope_id,
	struct location location)
{
	char *qualified = ident ? ident_unparse(ident) : xstrdup("<anonymous>");
	char *name = local_name ? ident_unparse(local_name) : xstrdup("");
	const char *module_key = module_identity_key(builder->hir, module_id);
	uint64_t scope_value = scope_id != HIR_ID_NONE
		&& scope_id < builder->hir->scope_count
		? builder->hir->scopes[scope_id].stable_id.value : 0;
	char *key = qualified && name ? identity_key(
		"module:%s|scope:%016" PRIx64 "|kind:%u|qualified:%s|local:%s|at:%d:%d",
		module_key ? module_key : "<unknown>", scope_value,
		(unsigned)object_kind, qualified, name, location.lineno,
		location.colno) : NULL;
	bool ok = key && semantic_symbol_id(builder->hir->identities, key,
		&symbol->stable_id);
	free(qualified); free(name); free(key);
	if (!ok) hir_error(builder, "cannot assign a unique semantic symbol ID");
	return ok;
}

static char *type_identity_key_depth(const struct type *type,
	const struct type **stack, size_t depth);

static char *
type_child_key(const struct type *type, const struct type **stack, size_t depth)
{
	return type_identity_key_depth(type, stack, depth + 1);
}

/* Serialize the semantic shape instead of using gen_typename(), which omits
 * pointer qualifiers and aggregate members for display purposes. Named aliases
 * are nominal and terminate recursion through their canonical name. */
static char *
type_identity_key_depth(const struct type *type, const struct type **stack,
	size_t depth)
{
	if (!type) return xstrdup("none");
	for (size_t index = 0; index < depth; ++index)
		if (stack[index] == type)
			return identity_key("recursive-storage:%u", (unsigned)type->storage);
	if (depth >= 128)
		return identity_key("depth-limit-storage:%u", (unsigned)type->storage);
	stack[depth] = type;
	char *first = NULL;
	char *second = NULL;
	char *result = NULL;
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM:
		first = type->alias.ident ? ident_unparse(type->alias.ident)
			: type->alias.name ? ident_unparse(type->alias.name) : xstrdup("<anonymous>");
		if (type->alias.generic_argument) {
			second = type_child_key(type->alias.generic_argument, stack, depth);
			result = first && second ? identity_key("alias:%u:%s<%s>",
				(unsigned)type->storage, first, second) : NULL;
		} else {
			result = first ? identity_key("alias:%u:%s",
				(unsigned)type->storage, first) : NULL;
		}
		break;
	case STORAGE_ARRAY:
	case STORAGE_SLICE:
		first = type_child_key(type->array.members, stack, depth);
		result = first ? identity_key("sequence:%u:length:%zu:expandable:%u:%s",
			(unsigned)type->storage, type->array.length,
			(unsigned)type->array.expandable, first) : NULL;
		break;
	case STORAGE_POINTER:
		first = type_child_key(type->pointer.referent, stack, depth);
		result = first ? identity_key("pointer:nullable:%u:readonly:%u:%s",
			(unsigned)type->pointer.nullable, (unsigned)type->pointer.readonly,
			first) : NULL;
		break;
	case STORAGE_FUNCTION: {
		first = type_child_key(type->func.result, stack, depth);
		result = first ? identity_key("function:variadism:%u:result:%s",
			(unsigned)type->func.variadism, first) : NULL;
		for (const struct type_func_param *parameter = type->func.params;
				result && parameter; parameter = parameter->next) {
			second = type_child_key(parameter->type, stack, depth);
			char *joined = second ? identity_key("%s|parameter:%s", result,
				second) : NULL;
			free(second); second = NULL;
			free(result); result = joined;
		}
		break;
	}
	case STORAGE_STRUCT:
	case STORAGE_UNION: {
		result = identity_key("aggregate:%u:packed:%u", (unsigned)type->storage,
			(unsigned)type->struct_union.packed);
		for (const struct struct_field *field = type->struct_union.fields;
				result && field; field = field->next) {
			first = type_child_key(field->type, stack, depth);
			second = identity_key("%s|field:%s:%s", result,
				field->name ? field->name : "<anonymous>", first ? first : "<invalid>");
			free(first); first = NULL;
			free(result); result = second; second = NULL;
		}
		break;
	}
	case STORAGE_TAGGED:
		result = xstrdup("tagged");
		for (size_t index = 0; result && index < type->tagged.len; ++index) {
			first = type_child_key(type->tagged.types[index], stack, depth);
			second = first ? identity_key("%s|member:%s", result, first) : NULL;
			free(first); first = NULL;
			free(result); result = second; second = NULL;
		}
		break;
	case STORAGE_TUPLE:
		result = xstrdup("tuple");
		for (const struct type_tuple *field = &type->tuple;
				result && field; field = field->next) {
			first = type_child_key(field->type, stack, depth);
			second = first ? identity_key("%s|member:%s", result, first) : NULL;
			free(first); first = NULL;
			free(result); result = second; second = NULL;
		}
		break;
	case STORAGE_ERROR:
		first = type_child_key(type->error, stack, depth);
		result = first ? identity_key("error:%s", first) : NULL;
		break;
	case STORAGE_FCONST:
	case STORAGE_ICONST:
	case STORAGE_RCONST:
		result = identity_key("literal-range:%u:%" PRId64 ":%" PRId64,
			(unsigned)type->storage, type->flexible.min, type->flexible.max);
		break;
	default:
		result = identity_key("storage:%u", (unsigned)type->storage);
		break;
	}
	free(first);
	free(second);
	return result;
}

static GenericParameterId
generic_parameter_identity(struct hir_builder *builder, const struct type *type)
{
	GenericParameterId id = {0};
	if (!type || type->storage != STORAGE_ALIAS
			|| (!type->alias.generic_parameter
				&& !type->alias.generic_argument)) return id;
	char *owner = type->alias.ident ? ident_unparse(type->alias.ident)
		: type->alias.name ? ident_unparse(type->alias.name) : NULL;
	/* Vitte currently has one generic type parameter per alias. Instances carry
	 * the argument and owner identity but not the original parameter spelling. */
	char *key = owner ? identity_key("generic-owner:%s|parameter-index:0",
		owner) : NULL;
	bool ok = key && semantic_generic_parameter_id(builder->hir->identities,
		key, &id);
	free(owner); free(key);
	if (!ok) hir_error(builder, "cannot assign a unique generic parameter ID");
	return id;
}

static bool
reserve_array(void **array, size_t *capacity, size_t needed, size_t item_size)
{
	if (needed <= *capacity) return true;
	if (item_size == 0 || needed > SIZE_MAX / item_size) return false;
	size_t next = *capacity ? *capacity : 16;
	while (next < needed) {
		if (next > SIZE_MAX / 2) {
			next = needed;
			break;
		}
		next *= 2;
	}
	if (next > SIZE_MAX / item_size) return false;
	void *items = xrealloc(*array, next * item_size);
	if (!items) return false;
	*array = items;
	*capacity = next;
	return true;
}

static size_t
pointer_hash(const void *pointer)
{
	uintptr_t value = (uintptr_t)pointer;
#if UINTPTR_MAX > UINT32_MAX
	value ^= value >> 30;
	value *= (uintptr_t)0xbf58476d1ce4e5b9ULL;
	value ^= value >> 27;
	value *= (uintptr_t)0x94d049bb133111ebULL;
	value ^= value >> 31;
#else
	value ^= value >> 16;
	value *= (uintptr_t)0x7feb352dU;
	value ^= value >> 15;
	value *= (uintptr_t)0x846ca68bU;
	value ^= value >> 16;
#endif
	return (size_t)value;
}

static bool
pointer_map_resize(struct pointer_map *map, size_t capacity)
{
	const void **keys = xcalloc(capacity, sizeof(*keys));
	hir_id *values = xcalloc(capacity, sizeof(*values));
	if (!keys || !values) {
		free(keys);
		free(values);
		return false;
	}
	for (size_t index = 0; index < capacity; ++index)
		values[index] = HIR_ID_NONE;
	for (size_t index = 0; index < map->capacity; ++index) {
		if (!map->keys[index]) continue;
		size_t slot = pointer_hash(map->keys[index]) & (capacity - 1);
		while (keys[slot]) slot = (slot + 1) & (capacity - 1);
		keys[slot] = map->keys[index];
		values[slot] = map->values[index];
	}
	free(map->keys);
	free(map->values);
	map->keys = keys;
	map->values = values;
	map->capacity = capacity;
	return true;
}

static hir_id
pointer_map_get(const struct pointer_map *map, const void *key)
{
	if (!key || !map->capacity) return HIR_ID_NONE;
	size_t slot = pointer_hash(key) & (map->capacity - 1);
	while (map->keys[slot]) {
		if (map->keys[slot] == key) return map->values[slot];
		slot = (slot + 1) & (map->capacity - 1);
	}
	return HIR_ID_NONE;
}

static bool
pointer_map_set(struct pointer_map *map, const void *key, hir_id value)
{
	if (!key) return false;
	if (!map->capacity && !pointer_map_resize(map, 32)) return false;
	if ((map->count + 1) * 10 >= map->capacity * 7
			&& !pointer_map_resize(map, map->capacity * 2)) return false;
	size_t slot = pointer_hash(key) & (map->capacity - 1);
	while (map->keys[slot]) {
		if (map->keys[slot] == key) {
			map->values[slot] = value;
			return true;
		}
		slot = (slot + 1) & (map->capacity - 1);
	}
	map->keys[slot] = key;
	map->values[slot] = value;
	++map->count;
	return true;
}

static size_t
symbol_key_hash(const struct ident *ident, struct location location)
{
	uint64_t value = ident_hash(0, ident);
	value ^= (uint64_t)(uint32_t)location.file * UINT64_C(0x9e3779b185ebca87);
	value ^= (uint64_t)(uint32_t)location.lineno * UINT64_C(0xc2b2ae3d27d4eb4f);
	value ^= (uint64_t)(uint32_t)location.colno * UINT64_C(0x165667b19e3779f9);
	value ^= value >> 33;
	value *= UINT64_C(0xff51afd7ed558ccd);
	value ^= value >> 33;
	value *= UINT64_C(0xc4ceb9fe1a85ec53);
	value ^= value >> 33;
	return (size_t)value;
}

static bool
symbol_key_equal(const struct symbol_key *entry, const struct ident *ident,
	struct location location)
{
	return entry->occupied && ident_equal(entry->ident, ident)
		&& entry->location.file == location.file
		&& entry->location.lineno == location.lineno
		&& entry->location.colno == location.colno;
}

static bool
symbol_key_map_resize(struct symbol_key_map *map, size_t capacity)
{
	struct symbol_key *entries = xcalloc(capacity, sizeof(*entries));
	if (!entries) return false;
	for (size_t index = 0; index < map->capacity; ++index) {
		struct symbol_key entry = map->entries[index];
		if (!entry.occupied) continue;
		size_t slot = symbol_key_hash(entry.ident, entry.location)
			& (capacity - 1);
		while (entries[slot].occupied) slot = (slot + 1) & (capacity - 1);
		entries[slot] = entry;
	}
	free(map->entries);
	map->entries = entries;
	map->capacity = capacity;
	return true;
}

static hir_id
symbol_key_map_get(const struct symbol_key_map *map, const struct ident *ident,
	struct location location)
{
	if (!ident || !map->capacity) return HIR_ID_NONE;
	size_t slot = symbol_key_hash(ident, location) & (map->capacity - 1);
	while (map->entries[slot].occupied) {
		if (symbol_key_equal(&map->entries[slot], ident, location))
			return map->entries[slot].id;
		slot = (slot + 1) & (map->capacity - 1);
	}
	return HIR_ID_NONE;
}

static bool
symbol_key_map_set(struct symbol_key_map *map, const struct ident *ident,
	struct location location, hir_id id)
{
	if (!ident) return true;
	if (!map->capacity && !symbol_key_map_resize(map, 32)) return false;
	if ((map->count + 1) * 10 >= map->capacity * 7
			&& !symbol_key_map_resize(map, map->capacity * 2)) return false;
	size_t slot = symbol_key_hash(ident, location) & (map->capacity - 1);
	while (map->entries[slot].occupied) {
		if (symbol_key_equal(&map->entries[slot], ident, location)) {
			map->entries[slot].id = id;
			return true;
		}
		slot = (slot + 1) & (map->capacity - 1);
	}
	map->entries[slot] = (struct symbol_key){
		.ident = ident, .location = location, .id = id, .occupied = true,
	};
	++map->count;
	return true;
}

static bool
append_module_edge(struct hir_builder *builder, hir_id from, hir_id to,
	const struct ident *import_name)
{
	struct hir_unit *hir = builder->hir;
	if (!reserve_array((void **)&hir->module_edges, &hir->module_edge_capacity,
			hir->module_edge_count + 1, sizeof(*hir->module_edges))) {
		hir_error(builder, "out of memory while indexing HIR module relations");
		return false;
	}
	hir->module_edges[hir->module_edge_count++] = (struct hir_module_edge){
		.from = from, .to = to, .import_name = import_name,
	};
	return true;
}

static hir_id add_type(struct hir_builder *, const struct type *);
static hir_id add_scope(struct hir_builder *, const struct scope *, hir_id);
static hir_id add_expression(struct hir_builder *, const struct expression *,
	hir_id, hir_id);
static hir_id add_module(struct hir_builder *, const struct unit *, hir_id);

static const struct ast_decl *
object_source_decl(const struct scope_object *object)
{
	if (!object || !object->idecl || object->idecl->type != IDECL_DECL)
		return NULL;
	return &object->idecl->decl;
}

static hir_id
add_object_symbol(struct hir_builder *builder,
	const struct scope_object *object, hir_id module_id, hir_id scope_id)
{
	if (!object || object->otype == O_SCAN) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->objects, object);
	if (found != HIR_ID_NONE) {
		struct hir_symbol *symbol = &hir->symbols[found];
		if (symbol->module_id == HIR_ID_NONE && module_id != HIR_ID_NONE)
			symbol->module_id = module_id;
		if (symbol->scope_id == HIR_ID_NONE && scope_id != HIR_ID_NONE)
			symbol->scope_id = scope_id;
		return found;
	}
	found = symbol_key_map_get(&builder->indexes->symbols, object->ident,
		object->loc);
	if (found != HIR_ID_NONE) {
		struct hir_symbol *existing = &hir->symbols[found];
		const struct ast_decl *source = object_source_decl(object);
		if (source && !existing->source) existing->source = source;
		if (!existing->binding || (source
				&& !object_source_decl(existing->binding)))
			existing->binding = object;
		if (existing->module_id == HIR_ID_NONE && module_id != HIR_ID_NONE)
			existing->module_id = module_id;
		if (existing->scope_id == HIR_ID_NONE && scope_id != HIR_ID_NONE)
			existing->scope_id = scope_id;
		if (existing->type_id == HIR_ID_NONE && object->type)
			existing->type_id = add_type(builder, object->type);
		if (!pointer_map_set(&builder->indexes->objects, object, existing->id)) {
			hir_error(builder,
				"out of memory while indexing HIR symbol identities");
			return HIR_ID_NONE;
		}
		return existing->id;
	}
	if (hir->symbol_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->symbols, &hir->symbol_capacity,
				hir->symbol_count + 1, sizeof(*hir->symbols))) {
		hir_error(builder, "out of memory while indexing HIR symbols");
		return HIR_ID_NONE;
	}
	hir_id id = (hir_id)hir->symbol_count++;
	hir->symbols[id] = (struct hir_symbol){
		.id = id,
		.module_id = module_id,
		.scope_id = scope_id,
		.type_id = HIR_ID_NONE,
		.ident = object->ident,
		.location = object->loc,
		.binding = object,
		.declaration = NULL,
		.source = object_source_decl(object),
	};
	if (!assign_symbol_id(builder, &hir->symbols[id], object->ident,
			object->name, object->otype, module_id, scope_id, object->loc))
		return HIR_ID_NONE;
	if (!pointer_map_set(&builder->indexes->objects, object, id)) {
		hir_error(builder, "out of memory while indexing HIR symbol identities");
		return HIR_ID_NONE;
	}
	if (!symbol_key_map_set(&builder->indexes->symbols, object->ident,
			object->loc, id)) {
		hir_error(builder,
			"out of memory while indexing HIR symbol locations");
		return HIR_ID_NONE;
	}
	if (object->type) hir->symbols[id].type_id = add_type(builder, object->type);
	return builder->failed ? HIR_ID_NONE : id;
}

static hir_id
add_declaration_symbol(struct hir_builder *builder,
	const struct declaration *declaration, hir_id module_id, hir_id type_id,
	struct location location, const struct ast_decl *source)
{
	if (!declaration) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->declarations,
		declaration);
	if (found != HIR_ID_NONE) return found;
	found = symbol_key_map_get(&builder->indexes->symbols,
		declaration->ident, location);
	if (found != HIR_ID_NONE) {
		struct hir_symbol *symbol = &hir->symbols[found];
		if (!symbol->declaration) symbol->declaration = declaration;
		if (!symbol->source) symbol->source = source;
		if (symbol->module_id == HIR_ID_NONE) symbol->module_id = module_id;
		if (symbol->type_id == HIR_ID_NONE) symbol->type_id = type_id;
		if (!pointer_map_set(&builder->indexes->declarations, declaration, found)) {
			hir_error(builder,
				"out of memory while indexing HIR declaration identities");
			return HIR_ID_NONE;
		}
		return found;
	}
	if (hir->symbol_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->symbols, &hir->symbol_capacity,
				hir->symbol_count + 1, sizeof(*hir->symbols))) {
		hir_error(builder, "out of memory while indexing HIR declarations");
		return HIR_ID_NONE;
	}
	hir_id id = (hir_id)hir->symbol_count++;
	hir->symbols[id] = (struct hir_symbol){
		.id = id,
		.module_id = module_id,
		.scope_id = HIR_ID_NONE,
		.type_id = type_id,
		.ident = declaration->ident,
		.location = location,
		.binding = NULL,
		.declaration = declaration,
		.source = source,
	};
	enum object_type object_kind = declaration->decl_type == DECL_FUNC ? O_DECL
		: declaration->decl_type == DECL_TYPE ? O_TYPE
		: declaration->decl_type == DECL_CONST ? O_CONST : O_BIND;
	if (!assign_symbol_id(builder, &hir->symbols[id], declaration->ident,
			declaration->ident, object_kind, module_id, HIR_ID_NONE, location))
		return HIR_ID_NONE;
	if (!pointer_map_set(&builder->indexes->declarations, declaration, id)) {
		hir_error(builder, "out of memory while indexing HIR declaration identities");
		return HIR_ID_NONE;
	}
	if (!symbol_key_map_set(&builder->indexes->symbols, declaration->ident,
			location, id)) {
		hir_error(builder,
			"out of memory while indexing HIR declaration locations");
		return HIR_ID_NONE;
	}
	return id;
}

static hir_id
add_scope(struct hir_builder *builder, const struct scope *scope,
	hir_id module_id)
{
	if (!scope) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->scopes, scope);
	if (found != HIR_ID_NONE) {
		if (hir->scopes[found].module_id == HIR_ID_NONE
				&& module_id != HIR_ID_NONE)
			hir->scopes[found].module_id = module_id;
		return found;
	}
	hir_id parent_id = add_scope(builder, scope->parent, module_id);
	if (builder->failed) return HIR_ID_NONE;
	if (hir->scope_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->scopes, &hir->scope_capacity,
				hir->scope_count + 1, sizeof(*hir->scopes))) {
		hir_error(builder, "out of memory while indexing HIR scopes");
		return HIR_ID_NONE;
	}
	const char *module_key = module_identity_key(hir, module_id);
	char *scope_key = identity_key("module:%s|scope-slot:%u|class:%u",
		module_key ? module_key : "<unknown>", (unsigned)hir->scope_count,
		(unsigned)scope->class);
	ScopeId stable_scope_id = {0};
	bool has_scope_id = scope_key && semantic_scope_id(hir->identities,
		scope_key, &stable_scope_id);
	free(scope_key);
	if (!has_scope_id) {
		hir_error(builder, "cannot assign a unique semantic scope ID");
		return HIR_ID_NONE;
	}
	hir_id id = (hir_id)hir->scope_count++;
	hir->scopes[id] = (struct hir_scope){
		.id = id, .stable_id = stable_scope_id,
		.module_id = module_id, .parent_id = parent_id,
		.checked = scope,
	};
	if (!pointer_map_set(&builder->indexes->scopes, scope, id)) {
		hir_error(builder, "out of memory while indexing HIR scope identities");
		return HIR_ID_NONE;
	}
	for (const struct scope_object *object = scope->objects;
			object && !builder->failed; object = object->lnext)
		(void)add_object_symbol(builder, object, module_id, id);
	return builder->failed ? HIR_ID_NONE : id;
}

static hir_id
add_type(struct hir_builder *builder, const struct type *type)
{
	if (!type) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->types, type);
	if (found != HIR_ID_NONE) return found;
	if (hir->type_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->types, &hir->type_capacity,
				hir->type_count + 1, sizeof(*hir->types))) {
		hir_error(builder, "out of memory while indexing HIR types");
		return HIR_ID_NONE;
	}
	const struct type *type_stack[128];
	char *type_key = type_identity_key_depth(type, type_stack, 0);
	TypeId stable_type_id = {0};
	bool has_stable_type_id = type_key && semantic_type_id(
		builder->hir->identities, type_key, &stable_type_id);
	free(type_key);
	if (!has_stable_type_id) {
		hir_error(builder, "cannot assign a unique semantic type ID");
		return HIR_ID_NONE;
	}
	GenericParameterId generic_parameter_id = generic_parameter_identity(
		builder, type);
	if (builder->failed) return HIR_ID_NONE;
	hir_id id = (hir_id)hir->type_count++;
	hir->types[id] = (struct hir_type){
		.id = id, .stable_id = stable_type_id,
		.parameter_id = generic_parameter_id,
		.canonical = type, .resolved_id = id,
		.generic_argument_id = HIR_ID_NONE,
	};
	if (!pointer_map_set(&builder->indexes->types, type, id)) {
		hir_error(builder, "out of memory while indexing HIR type identities");
		return HIR_ID_NONE;
	}

	hir_id resolved_id = HIR_ID_NONE;
	hir_id generic_argument_id = HIR_ID_NONE;
	switch (type->storage) {
	case STORAGE_ALIAS:
		resolved_id = add_type(builder, type->alias.type);
		generic_argument_id = add_type(builder, type->alias.generic_argument);
		if (type->alias.generic_argument) {
			if (!reserve_array((void **)&hir->substitutions,
					&hir->substitution_capacity, hir->substitution_count + 1,
					sizeof(*hir->substitutions))) {
				hir_error(builder,
					"out of memory while indexing HIR generic substitutions");
				return HIR_ID_NONE;
			}
			if (!generic_parameter_id.value) {
				hir_error(builder,
					"cannot assign a unique generic parameter ID");
				return HIR_ID_NONE;
			}
			hir->substitutions[hir->substitution_count++] =
				(struct hir_substitution){
					.parameter_id = generic_parameter_id,
					.alias_type_id = id,
					.parameter = type->alias.generic_parameter,
					.argument_type_id = generic_argument_id,
					.resolved_type_id = resolved_id,
				};
		}
		break;
	case STORAGE_ARRAY:
	case STORAGE_SLICE:
		(void)add_type(builder, type->array.members);
		break;
	case STORAGE_ENUM:
		(void)add_scope(builder, type->_enum.values, HIR_ID_NONE);
		break;
	case STORAGE_FUNCTION:
		(void)add_type(builder, type->func.result);
		for (const struct type_func_param *parameter = type->func.params;
				parameter; parameter = parameter->next)
			(void)add_type(builder, parameter->type);
		break;
	case STORAGE_POINTER:
		(void)add_type(builder, type->pointer.referent);
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		{
			size_t ordinal = 0;
			for (const struct struct_field *field = type->struct_union.fields;
					field; field = field->next, ++ordinal) {
				const char *name = field->name ? field->name : "<anonymous>";
				char *field_key = identity_key(
					"owner-type:%016" PRIx64 "|field:%zu:%s",
					stable_type_id.value, ordinal, name);
				FieldId field_id = {0};
				bool has_field_id = field_key && semantic_field_id(
					builder->hir->identities, field_key, &field_id);
				free(field_key);
				if (!has_field_id || hir->field_count >= HIR_ID_NONE
						|| !reserve_array((void **)&hir->fields,
						&hir->field_capacity, hir->field_count + 1,
						sizeof(*hir->fields))) {
					hir_error(builder, "cannot assign a unique semantic field ID");
					return HIR_ID_NONE;
				}
				size_t field_index = hir->field_count++;
				hir->fields[field_index] = (struct hir_field){
					.stable_id = field_id, .owner_type_id = stable_type_id,
					.owner_type_index = id,
					.canonical = field,
					.name = name,
					.location = {.file = field->name_file,
						.lineno = field->name_lineno,
						.colno = field->name_colno},
				};
			(void)add_type(builder, field->type);
			if (!pointer_map_set(&builder->indexes->fields, field,
					(hir_id)field_index)) {
				hir_error(builder, "out of memory while indexing HIR field identities");
				return HIR_ID_NONE;
			}
			}
		}
		break;
	case STORAGE_TAGGED:
		for (size_t index = 0; index < type->tagged.len; ++index)
			(void)add_type(builder, type->tagged.types[index]);
		break;
	case STORAGE_TUPLE:
		for (const struct type_tuple *field = &type->tuple;
				field; field = field->next)
			(void)add_type(builder, field->type);
		break;
	case STORAGE_ERROR:
		(void)add_type(builder, type->error);
		break;
	default:
		break;
	}
	if (builder->failed) return HIR_ID_NONE;
	if (resolved_id != HIR_ID_NONE) hir->types[id].resolved_id = resolved_id;
	if (generic_argument_id != HIR_ID_NONE)
		hir->types[id].generic_argument_id = generic_argument_id;
	return id;
}

static bool
append_child_id(struct hir_builder *builder, struct child_ids *children,
	const struct expression *child, hir_id module_id, hir_id scope_id)
{
	if (!child) return true;
	hir_id id = add_expression(builder, child, module_id, scope_id);
	if (builder->failed || id == HIR_ID_NONE) return false;
	if (!reserve_array((void **)&children->items, &children->capacity,
			children->count + 1, sizeof(*children->items))) {
		hir_error(builder, "out of memory while indexing HIR expression edges");
		return false;
	}
	children->items[children->count++] = id;
	return true;
}

static void
append_binding_children(struct hir_builder *builder, struct child_ids *children,
	const struct expression_binding *binding, hir_id module_id, hir_id scope_id)
{
	while (binding && !builder->failed) {
		(void)add_object_symbol(builder, binding->object, module_id, scope_id);
		for (const struct binding_unpack *item = binding->unpack;
				item; item = item->next)
			(void)add_object_symbol(builder, item->object, module_id, scope_id);
		(void)append_child_id(builder, children, binding->initializer,
			module_id, scope_id);
		binding = binding->next;
	}
}

static hir_id
add_expression(struct hir_builder *builder, const struct expression *expression,
	hir_id module_id, hir_id scope_id)
{
	if (!expression) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->expressions, expression);
	if (found != HIR_ID_NONE) return found;
	if (!expression->result) {
		hir_error(builder, "checked expression has no semantic result type");
		return HIR_ID_NONE;
	}
	if (hir->expression_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->expressions,
				&hir->expression_capacity, hir->expression_count + 1,
				sizeof(*hir->expressions))) {
		hir_error(builder, "out of memory while indexing HIR expressions");
		return HIR_ID_NONE;
	}
	hir_id symbol_id = HIR_ID_NONE;
	FieldId field_id = {0};
	if (expression->symbol)
		symbol_id = add_object_symbol(builder, expression->symbol,
			module_id, scope_id);
	if (expression->type == EXPR_ACCESS
			&& expression->access.type == ACCESS_IDENTIFIER) {
		symbol_id = add_object_symbol(builder, expression->access.object,
			module_id, scope_id);
	} else if (expression->type == EXPR_ACCESS
			&& expression->access.type == ACCESS_FIELD) {
		if (expression->access._struct)
			(void)add_type(builder, expression->access._struct->result);
		hir_id field_index = pointer_map_get(&builder->indexes->fields,
			expression->access.field);
		if (field_index != HIR_ID_NONE && field_index < hir->field_count)
			field_id = hir->fields[field_index].stable_id;
	}
	hir_id expression_scope = scope_id;
	if (expression->type == EXPR_COMPOUND && expression->compound.scope)
		expression_scope = add_scope(builder, expression->compound.scope,
			module_id);
	else if (expression->type == EXPR_FOR && expression->_for.scope)
		expression_scope = add_scope(builder, expression->_for.scope,
			module_id);
	else if ((expression->type == EXPR_BREAK
			|| expression->type == EXPR_CONTINUE
			|| expression->type == EXPR_YIELD)
			&& expression->control.scope)
		expression_scope = add_scope(builder, expression->control.scope,
			module_id);
	if (builder->failed) return HIR_ID_NONE;
	hir_id type_id = add_type(builder, expression->result);
	if (builder->failed || type_id == HIR_ID_NONE) return HIR_ID_NONE;
	hir_id conversion_source_type_id = HIR_ID_NONE;
	bool has_conversion = expression->type == EXPR_CAST;
	if (has_conversion && expression->cast.value
			&& expression->cast.value->result)
		conversion_source_type_id = add_type(builder,
			expression->cast.value->result);
	if (builder->failed) return HIR_ID_NONE;
	hir_id id = (hir_id)hir->expression_count++;
	const char *module_key = module_identity_key(hir, module_id);
	char *syntax_key = identity_key(
		"module:%s|node:%u|kind:%u|at:%d:%d",
		module_key ? module_key : "<unknown>", (unsigned)id,
		(unsigned)expression->type, expression->loc.lineno,
		expression->loc.colno);
	SyntaxNodeId syntax_id = {0};
	if (!syntax_key || !semantic_syntax_node_id(hir->identities,
			syntax_key, &syntax_id)) {
		free(syntax_key);
		hir_error(builder, "cannot assign a unique syntax node ID");
		return HIR_ID_NONE;
	}
	free(syntax_key);
	hir->expressions[id] = (struct hir_expression){
		.id = id,
		.syntax_id = syntax_id,
		.field_id = field_id,
		.module_id = module_id,
		.scope_id = expression_scope,
		.symbol_id = symbol_id,
		.type_id = type_id,
		.conversion_source_type_id = conversion_source_type_id,
		.kind = expression->type,
		.conversion_kind = has_conversion
			? expression->cast.kind : C_CAST,
		.has_conversion = has_conversion,
		.conversion_is_implicit = has_conversion && expression->cast.lowered,
		.location = expression->loc,
		.checked = expression,
		.first_child = 0,
		.child_count = 0,
	};
	if (!pointer_map_set(&builder->indexes->expressions, expression, id)) {
		hir_error(builder, "out of memory while indexing HIR expression identities");
		return HIR_ID_NONE;
	}

	struct child_ids children = {0};
	switch (expression->type) {
	case EXPR_ACCESS:
		switch (expression->access.type) {
		case ACCESS_IDENTIFIER:
			break;
		case ACCESS_INDEX:
			(void)append_child_id(builder, &children,
				expression->access.array, module_id, expression_scope);
			(void)append_child_id(builder, &children,
				expression->access.index, module_id, expression_scope);
			break;
		case ACCESS_FIELD:
			(void)append_child_id(builder, &children,
				expression->access._struct, module_id, expression_scope);
			break;
		case ACCESS_TUPLE:
			(void)append_child_id(builder, &children,
				expression->access.tuple, module_id, expression_scope);
			break;
		}
		break;
	case EXPR_ASSIGN:
		(void)append_child_id(builder, &children, expression->assign.object,
			module_id, expression_scope);
		(void)append_child_id(builder, &children, expression->assign.value,
			module_id, expression_scope);
		break;
	case EXPR_BINARITHM:
		(void)append_child_id(builder, &children, expression->binarithm.lvalue,
			module_id, expression_scope);
		(void)append_child_id(builder, &children, expression->binarithm.rvalue,
			module_id, expression_scope);
		break;
	case EXPR_BINDING:
	case EXPR_DEFINE:
		append_binding_children(builder, &children, &expression->binding,
			module_id, expression_scope);
		break;
	case EXPR_BREAK:
	case EXPR_YIELD:
		(void)append_child_id(builder, &children, expression->control.value,
			module_id, expression_scope);
		break;
	case EXPR_CALL:
		(void)append_child_id(builder, &children, expression->call.lvalue,
			module_id, expression_scope);
		for (const struct call_argument *argument = expression->call.args;
				argument; argument = argument->next)
			(void)append_child_id(builder, &children, argument->value,
				module_id, expression_scope);
		break;
	case EXPR_CAST:
		(void)add_type(builder, expression->cast.secondary);
		(void)append_child_id(builder, &children, expression->cast.value,
			module_id, expression_scope);
		break;
	case EXPR_COMPOUND:
		for (const struct expressions *item = &expression->compound.exprs;
				item && item->expr; item = item->next)
			(void)append_child_id(builder, &children, item->expr,
				module_id, expression_scope);
		break;
	case EXPR_CONTINUE:
		break;
	case EXPR_FOR: {
		hir_id loop_scope = expression_scope;
		(void)append_child_id(builder, &children, expression->_for.bindings,
			module_id, loop_scope);
		(void)append_child_id(builder, &children, expression->_for.cond,
			module_id, loop_scope);
		(void)append_child_id(builder, &children, expression->_for.body,
			module_id, loop_scope);
		(void)append_child_id(builder, &children, expression->_for.afterthought,
			module_id, loop_scope);
		(void)append_child_id(builder, &children, expression->_for.else_branch,
			module_id, scope_id);
		break;
	}
	case EXPR_IF:
		(void)append_child_id(builder, &children, expression->_if.cond,
			module_id, expression_scope);
		(void)append_child_id(builder, &children,
			expression->_if.true_branch, module_id, expression_scope);
		(void)append_child_id(builder, &children,
			expression->_if.false_branch, module_id, expression_scope);
		break;
	case EXPR_LITERAL: {
		const struct type *type = expression->result;
		while (type && (type->storage == STORAGE_ALIAS
				|| type->storage == STORAGE_ERROR))
			type = type->storage == STORAGE_ALIAS
				? type->alias.type : type->error;
		if (type && (type->storage == STORAGE_ARRAY
				|| type->storage == STORAGE_SLICE)) {
				for (const struct array_literal *item = expression->literal.array;
						item; item = item->next)
					(void)append_child_id(builder, &children, item->value,
						module_id, expression_scope);
		} else if (type && (type->storage == STORAGE_STRUCT
				|| type->storage == STORAGE_UNION)) {
				for (const struct struct_literal *item =
						expression->literal._struct; item; item = item->next)
					(void)append_child_id(builder, &children, item->value,
						module_id, expression_scope);
		} else if (type && type->storage == STORAGE_TUPLE) {
			for (const struct tuple_literal *item = expression->literal.tuple;
					item; item = item->next)
					(void)append_child_id(builder, &children, item->value,
						module_id, expression_scope);
		} else if (type && type->storage == STORAGE_TAGGED) {
			(void)append_child_id(builder, &children,
				expression->literal.tagged.value, module_id, expression_scope);
		}
		break;
	}
	case EXPR_RETURN:
		(void)append_child_id(builder, &children, expression->_return.value,
			module_id, expression_scope);
		break;
	case EXPR_STRUCT:
		for (const struct expr_struct_field *field = expression->_struct.fields;
				field; field = field->next)
			(void)append_child_id(builder, &children, field->value,
				module_id, expression_scope);
		break;
	case EXPR_TUPLE:
		for (const struct expression_tuple *item = &expression->tuple;
				item; item = item->next)
			(void)append_child_id(builder, &children, item->value,
				module_id, expression_scope);
		break;
	case EXPR_UNARITHM:
		(void)append_child_id(builder, &children,
			expression->unarithm.operand, module_id, expression_scope);
		break;
	case EXPR_UNDEFINED:
		break;
	case EXPR_OUTPUT:
		(void)append_child_id(builder, &children, expression->output.value,
			module_id, expression_scope);
		break;
	case EXPR_VAARG:
		(void)append_child_id(builder, &children, expression->vaarg.ap,
			module_id, expression_scope);
		break;
	case EXPR_VAEND:
	case EXPR_VASTART:
		break;
	}
	if (!builder->failed && children.count) {
		if (!reserve_array((void **)&hir->expression_edges,
				&hir->expression_edge_capacity,
				hir->expression_edge_count + children.count,
				sizeof(*hir->expression_edges))) {
			hir_error(builder, "out of memory while storing HIR expression edges");
		} else {
			hir->expressions[id].first_child = hir->expression_edge_count;
			hir->expressions[id].child_count = children.count;
			for (size_t index = 0; index < children.count; ++index)
				hir->expression_edges[hir->expression_edge_count++] =
					(struct hir_expression_edge){children.items[index]};
		}
	}
	free(children.items);
	return builder->failed ? HIR_ID_NONE : id;
}

static hir_id
declaration_type(struct hir_builder *builder,
	const struct declaration *declaration)
{
	const struct type *type = NULL;
	switch (declaration->decl_type) {
	case DECL_FUNC:
		type = declaration->func.type;
		break;
	case DECL_TYPE:
		type = declaration->type;
		break;
	case DECL_GLOBAL:
		type = declaration->global.type;
		break;
	case DECL_CONST:
		type = declaration->constant.type;
		break;
	}
	return add_type(builder, type);
}

static bool
ast_decl_matches(const struct ast_decl *ast, const struct declaration *decl)
{
	if (!ast || !decl) return false;
	struct ident *ident = NULL;
	switch (ast->decl_type) {
	case ADECL_FUNC:
		if (decl->decl_type != DECL_FUNC) return false;
		ident = ast->function.ident;
		break;
	case ADECL_TYPE:
		if (decl->decl_type != DECL_TYPE) return false;
		ident = ast->type.ident;
		break;
	case ADECL_GLOBAL:
		if (decl->decl_type != DECL_GLOBAL) return false;
		ident = ast->global.ident;
		break;
	case ADECL_CONST:
		if (decl->decl_type != DECL_CONST) return false;
		ident = ast->constant.ident;
		break;
	}
	if (!ident || !decl->ident) return false;
	if (ident_equal(ident, decl->ident)) return true;
	const struct ident *leaf = decl->ident;
	while (leaf->ns) leaf = leaf->ns;
	return ident->name && leaf->name && strcmp(ident->name, leaf->name) == 0;
}

static const struct ast_decl *
declaration_source(const struct unit *unit,
	const struct declaration *declaration)
{
	if (!unit->ast) return NULL;
	for (const struct ast_subunit *subunit = &unit->ast->subunits;
			subunit; subunit = subunit->next) {
		for (const struct ast_decls *item = subunit->decls;
				item; item = item->next) {
			if (ast_decl_matches(&item->decl, declaration))
				return &item->decl;
		}
	}
	return NULL;
}

static hir_id
add_module(struct hir_builder *builder, const struct unit *unit, hir_id parent_id)
{
	if (!unit) return HIR_ID_NONE;
	struct hir_unit *hir = builder->hir;
	hir_id found = pointer_map_get(&builder->indexes->modules, unit);
	if (found != HIR_ID_NONE) {
		if (parent_id != HIR_ID_NONE)
			(void)append_module_edge(builder, parent_id, found, unit->ns);
		return found;
	}
	if (hir->module_count >= HIR_ID_NONE
			|| !reserve_array((void **)&hir->modules, &hir->module_capacity,
				hir->module_count + 1, sizeof(*hir->modules))) {
		hir_error(builder, "out of memory while indexing HIR modules");
		return HIR_ID_NONE;
	}
	const char *source_path = unit->source_path ? unit->source_path : "<synthetic>";
	char *canonical_path = source_path[0] == '<' ? NULL
		: vfs_path_canonicalize(source_path);
	if (canonical_path) source_path = canonical_path;
	char *namespace_name = unit->ns ? ident_unparse(unit->ns) : xstrdup("");
	char *file_key = identity_key("path:%s", source_path);
	char *module_key = namespace_name
		? identity_key("source:%s|namespace:%s", source_path, namespace_name)
		: NULL;
	FileId file_id = {0};
	ModuleId stable_id = {0};
	bool has_file_id = file_key && semantic_file_id(builder->hir->identities,
		file_key, &file_id);
	bool has_module_id = module_key && semantic_module_id(
		builder->hir->identities, module_key, &stable_id);
	free(namespace_name); free(file_key); free(module_key); free(canonical_path);
	if (!has_file_id || !has_module_id) {
		hir_error(builder, "cannot assign a unique semantic module ID");
		return HIR_ID_NONE;
	}
	hir_id id = (hir_id)hir->module_count++;
	hir->modules[id] = (struct hir_module){
		.id = id,
		.file_id = file_id,
		.stable_id = stable_id,
		.parent_id = parent_id,
		.checked = unit,
		.source_path = unit->source_path,
		.first_declaration = hir->declaration_count,
		.declaration_count = 0,
	};
	if (!pointer_map_set(&builder->indexes->modules, unit, id)) {
		hir_error(builder, "out of memory while indexing HIR module identities");
		return HIR_ID_NONE;
	}
	if (parent_id != HIR_ID_NONE)
		(void)append_module_edge(builder, parent_id, id, unit->ns);
	for (const struct declarations *item = unit->declarations;
			item && !builder->failed; item = item->next) {
		const struct declaration *declaration = &item->decl;
		hir_id type_id = declaration_type(builder, declaration);
		const struct ast_decl *source = declaration_source(unit, declaration);
		struct location location = source ? source->name_loc
			: (struct location){.file = declaration->file};
		hir_id symbol_id = add_declaration_symbol(builder, declaration, id,
			type_id, location, source);
		if (builder->failed || hir->declaration_count >= HIR_ID_NONE
				|| !reserve_array((void **)&hir->declarations,
					&hir->declaration_capacity, hir->declaration_count + 1,
					sizeof(*hir->declarations))) {
			hir_error(builder, "out of memory while indexing HIR declarations");
			break;
		}
		hir_id declaration_id = (hir_id)hir->declaration_count++;
		FunctionId function_id = {0};
		if (declaration->decl_type == DECL_FUNC) {
			const SymbolId symbol_identity = hir->symbols[symbol_id].stable_id;
			char *function_key = identity_key("function:symbol:%016" PRIx64,
				symbol_identity.value);
			if (!function_key || !semantic_function_id(hir->identities,
					function_key, &function_id)) {
				free(function_key);
				hir_error(builder, "cannot assign a unique semantic function ID");
				break;
			}
			free(function_key);
		}
		hir->declarations[declaration_id] = (struct hir_declaration){
			.id = declaration_id, .function_id = function_id,
			.module_id = id, .symbol_id = symbol_id,
			.type_id = type_id, .location = location, .source = source,
			.body_expression_id = HIR_ID_NONE,
			.initializer_expression_id = HIR_ID_NONE,
			.checked = declaration,
		};
		++hir->modules[id].declaration_count;
		if (declaration->decl_type == DECL_FUNC) {
			hir_id scope_id = add_scope(builder, declaration->func.scope, id);
			hir->declarations[declaration_id].body_expression_id =
				add_expression(builder, declaration->func.body, id, scope_id);
		} else if (declaration->decl_type == DECL_GLOBAL) {
			hir->declarations[declaration_id].initializer_expression_id =
				add_expression(builder, declaration->global.value, id,
					HIR_ID_NONE);
		} else if (declaration->decl_type == DECL_CONST) {
			hir->declarations[declaration_id].initializer_expression_id =
				add_expression(builder, declaration->constant.value, id,
					HIR_ID_NONE);
		}
	}
	for (const struct units *module = unit->modules;
			module && !builder->failed; module = module->next)
		(void)add_module(builder, module->unit, id);
	return builder->failed ? HIR_ID_NONE : id;
}

static void
pointer_map_destroy(struct pointer_map *map)
{
	free(map->keys);
	free(map->values);
	memset(map, 0, sizeof(*map));
}

bool
hir_validate(const struct hir_unit *hir, char *error, size_t error_size)
{
	const char *problem = NULL;
	if (!hir || !hir->root || !hir->semantic_scope
			|| hir->root_module_id == HIR_ID_NONE
			|| hir->root_module_id >= hir->module_count) {
		problem = "HIR has no valid root unit or module";
	} else if (hir->modules[hir->root_module_id].checked != hir->root) {
		problem = "HIR root module does not refer to the checked root unit";
	}
	for (size_t index = 0; !problem && index < hir->module_count; ++index) {
		const struct hir_module *module = &hir->modules[index];
		if (module->id != index || !module->file_id.value
				|| !module->stable_id.value || !module->checked
				|| module->first_declaration > hir->declaration_count
				|| module->declaration_count
					> hir->declaration_count - module->first_declaration)
			problem = "HIR module index or declaration range is invalid";
	}
	for (size_t index = 0; !problem && index < hir->module_edge_count; ++index) {
		if (hir->module_edges[index].from >= hir->module_count
				|| hir->module_edges[index].to >= hir->module_count)
			problem = "HIR module relation references a missing module";
	}
	for (size_t index = 0; !problem && index < hir->type_count; ++index) {
		const struct hir_type *type = &hir->types[index];
		bool has_generic_parameter = type->canonical
			&& type->canonical->storage == STORAGE_ALIAS
			&& (type->canonical->alias.generic_parameter
				|| type->canonical->alias.generic_argument);
		if (type->id != index || !type->stable_id.value || !type->canonical
				|| (has_generic_parameter != (type->parameter_id.value != 0))
				|| (type->resolved_id != HIR_ID_NONE
					&& type->resolved_id >= hir->type_count)
				|| (type->generic_argument_id != HIR_ID_NONE
					&& type->generic_argument_id >= hir->type_count))
			problem = "HIR type identity or substitution is invalid";
	}
	for (size_t index = 0; !problem && index < hir->substitution_count; ++index) {
		const struct hir_substitution *substitution = &hir->substitutions[index];
		if (!substitution->parameter_id.value
				|| substitution->alias_type_id >= hir->type_count
				|| substitution->argument_type_id >= hir->type_count
				|| (substitution->resolved_type_id != HIR_ID_NONE
					&& substitution->resolved_type_id >= hir->type_count))
			problem = "HIR generic substitution references a missing type";
	}
	for (size_t index = 0; !problem && index < hir->scope_count; ++index) {
		const struct hir_scope *scope = &hir->scopes[index];
		if (scope->id != index || !scope->stable_id.value || !scope->checked
				|| (scope->module_id != HIR_ID_NONE
					&& scope->module_id >= hir->module_count)
				|| (scope->parent_id != HIR_ID_NONE
					&& scope->parent_id >= hir->scope_count))
			problem = "HIR scope identity or parent relation is invalid";
	}
	for (size_t index = 0; !problem && index < hir->symbol_count; ++index) {
		const struct hir_symbol *symbol = &hir->symbols[index];
		if (symbol->id != index || !symbol->stable_id.value
				|| (symbol->module_id != HIR_ID_NONE
					&& symbol->module_id >= hir->module_count)
				|| (symbol->scope_id != HIR_ID_NONE
					&& symbol->scope_id >= hir->scope_count)
				|| (symbol->type_id != HIR_ID_NONE
					&& symbol->type_id >= hir->type_count)
				|| (!symbol->binding && !symbol->declaration))
			problem = "HIR symbol identity or semantic reference is invalid";
	}
	for (size_t index = 0; !problem && index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if (declaration->id != index || !declaration->checked
				|| (declaration->checked->decl_type == DECL_FUNC
					&& !declaration->function_id.value)
				|| (declaration->checked->decl_type != DECL_FUNC
					&& declaration->function_id.value)
				|| declaration->module_id >= hir->module_count
				|| declaration->symbol_id >= hir->symbol_count
				|| (declaration->type_id != HIR_ID_NONE
					&& declaration->type_id >= hir->type_count)
				|| (declaration->body_expression_id != HIR_ID_NONE
					&& (declaration->body_expression_id >= hir->expression_count
						|| declaration->checked->decl_type != DECL_FUNC))
				|| (declaration->initializer_expression_id != HIR_ID_NONE
					&& (declaration->initializer_expression_id
						>= hir->expression_count
						|| (declaration->checked->decl_type != DECL_GLOBAL
							&& declaration->checked->decl_type != DECL_CONST)))
				|| (declaration->body_expression_id != HIR_ID_NONE
					&& declaration->initializer_expression_id != HIR_ID_NONE))
			problem = "HIR declaration identity or semantic reference is invalid";
	}
	for (size_t index = 0; !problem && index < hir->expression_count; ++index) {
		const struct hir_expression *expression = &hir->expressions[index];
		bool field_found = !expression->field_id.value;
		for (size_t field_index = 0; !field_found
				&& field_index < hir->field_count; ++field_index)
			if (hir->fields[field_index].stable_id.value
					== expression->field_id.value) field_found = true;
		if (expression->id != index || !expression->syntax_id.value
				|| !expression->checked
				|| expression->module_id >= hir->module_count
				|| expression->type_id >= hir->type_count
				|| (expression->has_conversion
					&& (expression->kind != EXPR_CAST
						|| expression->conversion_source_type_id >= hir->type_count
						|| expression->conversion_kind > C_TEST))
				|| (!expression->has_conversion
					&& expression->conversion_source_type_id != HIR_ID_NONE)
				|| (expression->scope_id != HIR_ID_NONE
					&& expression->scope_id >= hir->scope_count)
				|| (expression->symbol_id != HIR_ID_NONE
					&& expression->symbol_id >= hir->symbol_count)
				|| !field_found
				|| expression->first_child > hir->expression_edge_count
				|| expression->child_count > hir->expression_edge_count
					- expression->first_child)
			problem = "HIR expression identity or child range is invalid";
	}
	for (size_t index = 0; !problem && index < hir->field_count; ++index) {
		const struct hir_field *field = &hir->fields[index];
		bool owner_found = false;
		for (size_t type_index = 0; type_index < hir->type_count; ++type_index)
			if (hir->types[type_index].stable_id.value
					== field->owner_type_id.value) owner_found = true;
		if (!field->stable_id.value || !owner_found || !field->name
				|| field->owner_type_index >= hir->type_count
				|| hir->types[field->owner_type_index].stable_id.value
					!= field->owner_type_id.value || !field->canonical)
			problem = "HIR field identity or owner type is invalid";
	}
	for (size_t index = 0; !problem && index < hir->expression_edge_count; ++index) {
		if (hir->expression_edges[index].child >= hir->expression_count)
			problem = "HIR expression edge references a missing expression";
	}
	for (size_t index = 0; !problem && index < hir->declaration_count; ++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if ((declaration->body_expression_id != HIR_ID_NONE
				&& hir->expressions[declaration->body_expression_id].module_id
					!= declaration->module_id)
				|| (declaration->initializer_expression_id != HIR_ID_NONE
					&& hir->expressions[declaration->initializer_expression_id].module_id
						!= declaration->module_id))
			problem = "HIR declaration expression belongs to a different module";
	}
	if (problem) {
		if (error && error_size) (void)snprintf(error, error_size, "%s", problem);
		return false;
	}
	return true;
}

bool
hir_build(struct hir_unit *hir, const struct unit *root,
	const struct scope *semantic_scope, char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!hir || !root || !semantic_scope) {
		if (error && error_size)
			(void)snprintf(error, error_size,
				"HIR construction requires a checked unit and semantic scope");
		return false;
	}
	memset(hir, 0, sizeof(*hir));
	struct hir_indexes *indexes = xcalloc(1, sizeof(*indexes));
	if (!indexes) {
		if (error && error_size)
			(void)snprintf(error, error_size,
				"out of memory while creating HIR indexes");
		return false;
	}
	hir->root = root;
	hir->semantic_scope = semantic_scope;
	hir->root_module_id = HIR_ID_NONE;
	hir->identities = semantic_ids_create();
	if (!hir->identities) {
		if (error && error_size)
			(void)snprintf(error, error_size,
				"out of memory while creating semantic ID registry");
		free(indexes);
		memset(hir, 0, sizeof(*hir));
		return false;
	}
	hir->indexes = indexes;
	struct hir_builder builder = {
		.hir = hir, .indexes = indexes, .error = error,
		.error_size = error_size, .failed = false,
	};
	hir->root_module_id = add_module(&builder, root, HIR_ID_NONE);
	if (!builder.failed) {
		(void)add_scope(&builder, semantic_scope, hir->root_module_id);
		for (const struct scope *scope = semantic_scope->arena_head;
				scope && !builder.failed; scope = scope->arena_next)
			(void)add_scope(&builder, scope, HIR_ID_NONE);
	}
	if (!builder.failed && !hir_validate(hir, error, error_size))
		builder.failed = true;
	if (builder.failed) {
		if (error && error_size && !error[0])
			(void)snprintf(error, error_size, "HIR construction failed");
		hir_destroy(hir);
		return false;
	}
	return true;
}

void
hir_destroy(struct hir_unit *hir)
{
	if (!hir) return;
	struct hir_indexes *indexes = hir->indexes;
	if (indexes) {
		pointer_map_destroy(&indexes->modules);
		pointer_map_destroy(&indexes->types);
		pointer_map_destroy(&indexes->scopes);
		pointer_map_destroy(&indexes->objects);
		pointer_map_destroy(&indexes->fields);
		free(indexes->symbols.entries);
		pointer_map_destroy(&indexes->declarations);
		pointer_map_destroy(&indexes->expressions);
		free(indexes);
	}
	free(hir->modules);
	free(hir->module_edges);
	free(hir->types);
	free(hir->substitutions);
	free(hir->scopes);
	free(hir->symbols);
	free(hir->declarations);
	free(hir->expressions);
	free(hir->expression_edges);
	free(hir->fields);
	semantic_ids_destroy(hir->identities);
	memset(hir, 0, sizeof(*hir));
}

static hir_id
lookup_index(const struct hir_unit *hir, const void *pointer,
	const struct pointer_map *map)
{
	return hir && hir->indexes
		? pointer_map_get(map, pointer) : HIR_ID_NONE;
}

hir_id
hir_module_id_for_unit(const struct hir_unit *hir, const struct unit *unit)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, unit, &indexes->modules) : HIR_ID_NONE;
}

hir_id
hir_type_id_for_type(const struct hir_unit *hir, const struct type *type)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, type, &indexes->types) : HIR_ID_NONE;
}

hir_id
hir_scope_id_for_scope(const struct hir_unit *hir, const struct scope *scope)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, scope, &indexes->scopes) : HIR_ID_NONE;
}

hir_id
hir_symbol_id_for_object(const struct hir_unit *hir,
	const struct scope_object *object)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, object, &indexes->objects) : HIR_ID_NONE;
}

hir_id
hir_symbol_id_for_declaration(const struct hir_unit *hir,
	const struct declaration *declaration)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, declaration, &indexes->declarations)
		: HIR_ID_NONE;
}

hir_id
hir_expression_id_for_expression(const struct hir_unit *hir,
	const struct expression *expression)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, expression, &indexes->expressions)
		: HIR_ID_NONE;
}

hir_id
hir_field_index_for_field(const struct hir_unit *hir,
	const struct struct_field *field)
{
	const struct hir_indexes *indexes = hir ? hir->indexes : NULL;
	return indexes ? lookup_index(hir, field, &indexes->fields) : HIR_ID_NONE;
}
