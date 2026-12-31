// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "semantic_index.h"
#include "hardware_profile.h"
#include "util.h"

#define SEMANTIC_INDEX_DEFAULT_MODULES ((size_t)100000)
#define SEMANTIC_INDEX_DEFAULT_RECORDS ((size_t)5000000)
#define SEMANTIC_INDEX_DEFAULT_BYTES ((size_t)512 * 1024 * 1024)
#define SEMANTIC_INDEX_TOMBSTONE ((struct indexed_module *)(uintptr_t)1)

struct indexed_module {
	ModuleId module_id;
	FileId file_id;
	RevisionId revision_id;
	char *path;
	char *name;
	bool complete;
	semantic_index_declaration *declarations;
	size_t declaration_count;
	semantic_index_reference *references;
	size_t reference_count;
	semantic_index_import *imports;
	size_t import_count;
	semantic_index_type *types;
	size_t type_count;
	semantic_index_function *functions;
	size_t function_count;
	semantic_index_field *fields;
	size_t field_count;
	semantic_index_call *calls;
	size_t call_count;
	ModuleId *dependencies;
	size_t dependency_count;
	size_t records;
	size_t bytes;
};

struct semantic_index {
	struct indexed_module **buckets;
	size_t bucket_capacity;
	size_t bucket_used;
	size_t module_count;
	size_t record_count;
	size_t accounted_bytes;
	size_t max_modules;
	size_t max_records;
	size_t max_bytes;
	uint64_t generation;
	size_t incomplete_modules;
	bool complete;
};

static bool
add_size(size_t *value, size_t addition)
{
	if (*value > SIZE_MAX - addition) return false;
	*value += addition;
	return true;
}

static bool
add_array_bytes(size_t *bytes, size_t count, size_t item_size)
{
	return !count || (count <= SIZE_MAX / item_size
		&& add_size(bytes, count * item_size));
}

static bool
add_string_bytes(size_t *bytes, const char *text)
{
	if (!text) return true;
	size_t length = strlen(text);
	return length < SIZE_MAX && add_size(bytes, length + 1);
}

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

static size_t
module_hash(ModuleId id)
{
	uint64_t value = id.value;
	value ^= value >> 30;
	value *= UINT64_C(0xbf58476d1ce4e5b9);
	value ^= value >> 27;
	value *= UINT64_C(0x94d049bb133111eb);
	value ^= value >> 31;
	return (size_t)value;
}

static size_t
module_slot(const struct semantic_index *index, ModuleId id, bool *found)
{
	size_t slot = module_hash(id) & (index->bucket_capacity - 1);
	size_t tombstone = SIZE_MAX;
	for (;;) {
		struct indexed_module *module = index->buckets[slot];
		if (!module) {
			*found = false;
			return tombstone == SIZE_MAX ? slot : tombstone;
		}
		if (module == SEMANTIC_INDEX_TOMBSTONE) {
			if (tombstone == SIZE_MAX) tombstone = slot;
		} else if (module->module_id.value == id.value) {
			*found = true;
			return slot;
		}
		slot = (slot + 1) & (index->bucket_capacity - 1);
	}
}

static bool
resize_module_map(semantic_index *index, size_t capacity)
{
	if (capacity < 64 || (capacity & (capacity - 1)) != 0
			|| capacity > SIZE_MAX / sizeof(*index->buckets)) return false;
	size_t bytes = capacity * sizeof(*index->buckets);
	if (index->accounted_bytes > index->max_bytes
			|| bytes > index->max_bytes - index->accounted_bytes) return false;
	struct indexed_module **buckets = xcalloc(capacity, sizeof(*buckets));
	if (!buckets) return false;
	for (size_t old = 0; old < index->bucket_capacity; ++old) {
		struct indexed_module *module = index->buckets[old];
		if (!module || module == SEMANTIC_INDEX_TOMBSTONE) continue;
		size_t slot = module_hash(module->module_id) & (capacity - 1);
		while (buckets[slot]) slot = (slot + 1) & (capacity - 1);
		buckets[slot] = module;
	}
	free(index->buckets);
	index->accounted_bytes -= index->bucket_capacity * sizeof(*index->buckets);
	index->accounted_bytes += bytes;
	index->buckets = buckets;
	index->bucket_capacity = capacity;
	index->bucket_used = index->module_count;
	return true;
}

static bool
prepare_module_map(semantic_index *index, bool inserting)
{
	if (!index->bucket_capacity) return resize_module_map(index, 64);
	if (!inserting) return true;
	if ((index->bucket_used + 1) * 10 < index->bucket_capacity * 7) return true;
	if (index->module_count + 1 <= index->bucket_capacity * 5 / 10)
		return resize_module_map(index, index->bucket_capacity);
	if (index->bucket_capacity > SIZE_MAX / 2) return false;
	return resize_module_map(index, index->bucket_capacity * 2);
}

static bool
checked_record_count(const semantic_index_module_input *module, size_t *count)
{
	*count = 1;
	return add_size(count, module->declaration_count)
		&& add_size(count, module->reference_count)
		&& add_size(count, module->import_count)
		&& add_size(count, module->type_count)
		&& add_size(count, module->function_count)
		&& add_size(count, module->field_count)
		&& add_size(count, module->call_count)
		&& add_size(count, module->dependency_count);
}

static bool
checked_module_bytes(const semantic_index_module_input *module, size_t *bytes,
	const semantic_index_control *control, bool *was_cancelled)
{
	*bytes = sizeof(struct indexed_module);
	if (add_array_bytes(bytes, module->declaration_count,
				sizeof(*module->declarations))
		&& add_array_bytes(bytes, module->reference_count,
				sizeof(*module->references))
		&& add_array_bytes(bytes, module->import_count, sizeof(*module->imports))
		&& add_array_bytes(bytes, module->type_count, sizeof(*module->types))
		&& add_array_bytes(bytes, module->function_count,
				sizeof(*module->functions))
		&& add_array_bytes(bytes, module->field_count, sizeof(*module->fields))
		&& add_array_bytes(bytes, module->call_count, sizeof(*module->calls))
		&& add_array_bytes(bytes, module->dependency_count,
				 sizeof(*module->dependencies))
		&& add_string_bytes(bytes, module->path)
		&& add_string_bytes(bytes, module->name)) {
		for (size_t i = 0; i < module->declaration_count; ++i) {
			if (control && control->cancelled
					&& control->cancelled(control->userdata)) {
				*was_cancelled = true; return false;
			}
			if (!add_string_bytes(bytes, module->declarations[i].name)
					|| !add_string_bytes(bytes,
						module->declarations[i].qualified_name)) return false;
		}
		for (size_t i = 0; i < module->import_count; ++i) {
			if (control && control->cancelled
					&& control->cancelled(control->userdata)) {
				*was_cancelled = true; return false;
			}
			if (!add_string_bytes(bytes, module->imports[i].name)
					|| !add_string_bytes(bytes, module->imports[i].alias)) return false;
		}
		for (size_t i = 0; i < module->type_count; ++i) {
			if (control && control->cancelled
					&& control->cancelled(control->userdata)) {
				*was_cancelled = true; return false;
			}
			if (!add_string_bytes(bytes, module->types[i].name)) return false;
		}
		for (size_t i = 0; i < module->field_count; ++i) {
			if (control && control->cancelled
					&& control->cancelled(control->userdata)) {
				*was_cancelled = true; return false;
			}
			if (!add_string_bytes(bytes, module->fields[i].name)) return false;
		}
		return true;
	}
	return false;
}

static bool
has_array(const void *array, size_t count)
{
	return !count || array != NULL;
}

static bool
index_cancelled(const semantic_index_control *control)
{
	return control && control->cancelled
		&& control->cancelled(control->userdata);
}

static void
mark_incomplete(semantic_index *index)
{
	if (index->complete && index->generation != UINT64_MAX) ++index->generation;
	index->complete = false;
}

static bool
valid_module_input(const semantic_index_module_input *module,
	const semantic_index_control *control, bool *was_cancelled)
{
	if (!module || !module->module_id.value || !module->revision_id.value
			|| !has_array(module->declarations, module->declaration_count)
			|| !has_array(module->references, module->reference_count)
			|| !has_array(module->imports, module->import_count)
			|| !has_array(module->types, module->type_count)
			|| !has_array(module->functions, module->function_count)
			|| !has_array(module->fields, module->field_count)
			|| !has_array(module->calls, module->call_count)
			|| !has_array(module->dependencies, module->dependency_count)) return false;
	for (size_t i = 0; module->declarations && i < module->declaration_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		const semantic_index_declaration *item = &module->declarations[i];
		if (!item->symbol_id.value || !item->name
				|| (unsigned)item->kind > SEMANTIC_INDEX_DECL_PARAMETER) return false;
	}
	for (size_t i = 0; i < module->reference_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		const semantic_index_reference *item = &module->references[i];
		if ((!item->symbol_id.value && !item->field_id.value)
				|| (unsigned)item->kind > SEMANTIC_INDEX_REF_IMPORT) return false;
	}
	for (size_t i = 0; module->imports && i < module->import_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		const semantic_index_import *item = &module->imports[i];
		if (!item->name || (item->resolved && !item->target_module_id.value))
			return false;
	}
	for (size_t i = 0; module->types && i < module->type_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		if (!module->types[i].type_id.value
				|| (unsigned)module->types[i].kind > SEMANTIC_INDEX_TYPE_TUPLE)
			return false;
	}
	for (size_t i = 0; i < module->function_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		if (!module->functions[i].function_id.value
				|| !module->functions[i].symbol_id.value) return false;
	}
	for (size_t i = 0; module->fields && i < module->field_count; ++i)
	{
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		if (!module->fields[i].field_id.value
				|| !module->fields[i].owner_type_id.value
				|| !module->fields[i].name) return false;
	}
	for (size_t i = 0; i < module->call_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		if (module->calls[i].resolved && !module->calls[i].callee_id.value)
			return false;
	}
	for (size_t i = 0; i < module->dependency_count; ++i) {
		if (index_cancelled(control)) { *was_cancelled = true; return false; }
		if (!module->dependencies[i].value) return false;
	}
	return true;
}

static void
free_module(struct indexed_module *module)
{
	if (!module) return;
	free(module->path);
	free(module->name);
	for (size_t i = 0; i < module->declaration_count; ++i) {
		free((char *)module->declarations[i].name);
		free((char *)module->declarations[i].qualified_name);
	}
	for (size_t i = 0; i < module->import_count; ++i) {
		free((char *)module->imports[i].name);
		free((char *)module->imports[i].alias);
	}
	for (size_t i = 0; i < module->type_count; ++i)
		free((char *)module->types[i].name);
	for (size_t i = 0; i < module->field_count; ++i)
		free((char *)module->fields[i].name);
	free(module->declarations);
	free(module->references);
	free(module->imports);
	free(module->types);
	free(module->functions);
	free(module->fields);
	free(module->calls);
	free(module->dependencies);
	free(module);
}

static bool
copy_records(struct indexed_module *copy,
	const semantic_index_module_input *input,
	const semantic_index_control *control, bool *was_cancelled)
{
	size_t total = copy->records;
	size_t completed = 1;
	size_t batch = control && control->progress_batch
		? control->progress_batch : 256;
	if (control && control->progress) control->progress(control->userdata,
		completed, total);
#define CHECK_CANCEL() do { \
	if (control && control->cancelled \
			&& control->cancelled(control->userdata)) { \
			*was_cancelled = true; return false; \
	} \
} while (0)
#define REPORT_PROGRESS() do { \
	++completed; \
	if (control && control->progress \
			&& (completed % batch == 0 || completed == total)) \
		control->progress(control->userdata, completed, total); \
} while (0)
	CHECK_CANCEL();
	copy->path = copy_text(input->path, NULL);
	copy->name = copy_text(input->name, NULL);
	if ((input->path && !copy->path) || (input->name && !copy->name)) return false;

#define ALLOC_RECORDS(field, count_field, input_field, input_count, type) do { \
	if (input_count) { \
		copy->field = xcalloc(input_count, sizeof(type)); \
		if (!copy->field) return false; \
		copy->count_field = input_count; \
	} \
} while (0)
	ALLOC_RECORDS(declarations, declaration_count, declarations,
		input->declaration_count, semantic_index_declaration);
	ALLOC_RECORDS(references, reference_count, references,
		input->reference_count, semantic_index_reference);
	ALLOC_RECORDS(imports, import_count, imports, input->import_count,
		semantic_index_import);
	ALLOC_RECORDS(types, type_count, types, input->type_count,
		semantic_index_type);
	ALLOC_RECORDS(functions, function_count, functions, input->function_count,
		semantic_index_function);
	ALLOC_RECORDS(fields, field_count, fields, input->field_count,
		semantic_index_field);
	ALLOC_RECORDS(calls, call_count, calls, input->call_count,
		semantic_index_call);
	ALLOC_RECORDS(dependencies, dependency_count, dependencies,
		input->dependency_count, ModuleId);
#undef ALLOC_RECORDS

	for (size_t i = 0; i < input->declaration_count; ++i) {
		CHECK_CANCEL();
		copy->declarations[i] = input->declarations[i];
		copy->declarations[i].name = copy_text(input->declarations[i].name, NULL);
		copy->declarations[i].qualified_name = copy_text(
			input->declarations[i].qualified_name, NULL);
		if (!copy->declarations[i].name
				|| (input->declarations[i].qualified_name
					&& !copy->declarations[i].qualified_name)) return false;
		REPORT_PROGRESS();
	}
	if (copy->declarations) copy->declaration_count = input->declaration_count;
	for (size_t i = 0; i < input->reference_count; ++i) {
		CHECK_CANCEL(); copy->references[i] = input->references[i]; REPORT_PROGRESS();
	}
	if (copy->references) copy->reference_count = input->reference_count;
	for (size_t i = 0; i < input->import_count; ++i) {
		CHECK_CANCEL(); copy->imports[i] = input->imports[i];
		copy->imports[i].name = copy_text(input->imports[i].name, NULL);
		copy->imports[i].alias = copy_text(input->imports[i].alias, NULL);
		if (!copy->imports[i].name || (input->imports[i].alias
				&& !copy->imports[i].alias)) return false;
		REPORT_PROGRESS();
	}
	if (copy->imports) copy->import_count = input->import_count;
	for (size_t i = 0; i < input->type_count; ++i) {
		CHECK_CANCEL(); copy->types[i] = input->types[i];
		copy->types[i].name = copy_text(input->types[i].name, NULL);
		if (input->types[i].name && !copy->types[i].name) return false;
		REPORT_PROGRESS();
	}
	if (copy->types) copy->type_count = input->type_count;
	for (size_t i = 0; i < input->function_count; ++i) {
		CHECK_CANCEL(); copy->functions[i] = input->functions[i]; REPORT_PROGRESS();
	}
	if (copy->functions) copy->function_count = input->function_count;
	for (size_t i = 0; i < input->field_count; ++i) {
		CHECK_CANCEL(); copy->fields[i] = input->fields[i];
		copy->fields[i].name = copy_text(input->fields[i].name, NULL);
		if (!copy->fields[i].name) return false;
		REPORT_PROGRESS();
	}
	if (copy->fields) copy->field_count = input->field_count;
	for (size_t i = 0; i < input->call_count; ++i) {
		CHECK_CANCEL(); copy->calls[i] = input->calls[i]; REPORT_PROGRESS();
	}
	if (copy->calls) copy->call_count = input->call_count;
	for (size_t i = 0; i < input->dependency_count; ++i) {
		CHECK_CANCEL(); copy->dependencies[i] = input->dependencies[i]; REPORT_PROGRESS();
	}
	if (copy->dependencies) copy->dependency_count = input->dependency_count;
	if (total == 1) {
		completed = total;
		if (control && control->progress)
			control->progress(control->userdata, completed, total);
	}
	copy->complete = input->complete;
	copy->records = total;
	return true;
#undef CHECK_CANCEL
#undef REPORT_PROGRESS
}

semantic_index *
semantic_index_create(const semantic_index_options *options)
{
	const vitte_hardware_profile *profile = vitte_hardware_profile_current();
	bool use_profile = vitte_hardware_profile_is_explicit();
	semantic_index *index = xcalloc(1, sizeof(*index));
	if (!index) return NULL;
	index->max_modules = options && options->max_modules
		? options->max_modules : use_profile
			? profile->index_max_modules : SEMANTIC_INDEX_DEFAULT_MODULES;
	index->max_records = options && options->max_records
		? options->max_records : use_profile
			? profile->index_max_records : SEMANTIC_INDEX_DEFAULT_RECORDS;
	index->max_bytes = options && options->max_bytes
		? options->max_bytes : use_profile
			? profile->index_memory_bytes : SEMANTIC_INDEX_DEFAULT_BYTES;
	index->generation = 1;
	return index;
}

void
semantic_index_destroy(semantic_index *index)
{
	if (!index) return;
	for (size_t i = 0; i < index->bucket_capacity; ++i)
		if (index->buckets[i] && index->buckets[i] != SEMANTIC_INDEX_TOMBSTONE)
			free_module(index->buckets[i]);
	free(index->buckets);
	free(index);
}

enum semantic_index_status
semantic_index_publish_module(semantic_index *index,
	const semantic_index_module_input *input,
	const semantic_index_control *control)
{
	if (!index) return SEMANTIC_INDEX_INVALID;
	bool was_cancelled = false;
	if (!valid_module_input(input, control, &was_cancelled)) {
		mark_incomplete(index);
		return was_cancelled ? SEMANTIC_INDEX_CANCELLED : SEMANTIC_INDEX_INVALID;
	}
	if (index->generation == UINT64_MAX) {
		index->complete = false;
		return SEMANTIC_INDEX_LIMIT;
	}
	bool found = false;
	if (index->bucket_capacity)
		(void)module_slot(index, input->module_id, &found);
	if (!found && index->module_count >= index->max_modules) {
		mark_incomplete(index);
		return SEMANTIC_INDEX_LIMIT;
	}
	size_t records, bytes;
	if (!checked_record_count(input, &records)
			|| !checked_module_bytes(input, &bytes, control, &was_cancelled)) {
		mark_incomplete(index);
		return was_cancelled ? SEMANTIC_INDEX_CANCELLED : SEMANTIC_INDEX_LIMIT;
	}
	struct indexed_module *old = NULL;
	if (found) old = index->buckets[module_slot(index, input->module_id,
		&found)];
	if (found && !old) {
		mark_incomplete(index);
		return SEMANTIC_INDEX_INVALID;
	}
	size_t final_records = index->record_count - (old ? old->records : 0);
	if (!add_size(&final_records, records) || final_records > index->max_records
			|| index->accounted_bytes > index->max_bytes
			|| bytes > index->max_bytes - index->accounted_bytes) {
		mark_incomplete(index);
		return SEMANTIC_INDEX_LIMIT;
	}
	if (!found && !prepare_module_map(index, true)) {
		mark_incomplete(index);
		return index->accounted_bytes >= index->max_bytes
			? SEMANTIC_INDEX_LIMIT : SEMANTIC_INDEX_OUT_OF_MEMORY;
	}
	if (bytes > index->max_bytes - index->accounted_bytes) {
		mark_incomplete(index);
		return SEMANTIC_INDEX_LIMIT;
	}
	struct indexed_module *staged = xcalloc(1, sizeof(*staged));
	if (!staged) {
		mark_incomplete(index);
		return SEMANTIC_INDEX_OUT_OF_MEMORY;
	}
	staged->module_id = input->module_id;
	staged->file_id = input->file_id;
	staged->revision_id = input->revision_id;
	staged->bytes = bytes;
	staged->records = records;
	was_cancelled = false;
	bool copied = copy_records(staged, input, control, &was_cancelled);
	if (!copied) {
		free_module(staged);
		mark_incomplete(index);
		return was_cancelled ? SEMANTIC_INDEX_CANCELLED
			: SEMANTIC_INDEX_OUT_OF_MEMORY;
	}
	if (found) {
		if (old->complete) --index->incomplete_modules;
		index->record_count -= old->records;
		index->accounted_bytes -= old->bytes;
		size_t slot = module_slot(index, input->module_id, &found);
		index->buckets[slot] = staged;
		free_module(old);
	} else {
		bool now_found = false;
		size_t slot = module_slot(index, input->module_id, &now_found);
		if (now_found) {
			free_module(staged);
			mark_incomplete(index);
			return SEMANTIC_INDEX_INVALID;
		}
		if (!index->buckets[slot]) ++index->bucket_used;
		index->buckets[slot] = staged;
		++index->module_count;
	}
	if (!staged->complete) ++index->incomplete_modules;
	index->record_count += records;
	index->accounted_bytes += bytes;
	index->complete = false;
	++index->generation;
	return SEMANTIC_INDEX_OK;
}

enum semantic_index_status
semantic_index_remove_module(semantic_index *index, ModuleId module_id)
{
	if (!index || !module_id.value) return SEMANTIC_INDEX_INVALID;
	if (!index->bucket_capacity) return SEMANTIC_INDEX_NOT_FOUND;
	bool found = false;
	size_t slot = module_slot(index, module_id, &found);
	if (!found) return SEMANTIC_INDEX_NOT_FOUND;
	if (index->generation == UINT64_MAX) {
		index->complete = false;
		return SEMANTIC_INDEX_LIMIT;
	}
	struct indexed_module *module = index->buckets[slot];
	index->record_count -= module->records;
	index->accounted_bytes -= module->bytes;
	if (!module->complete) --index->incomplete_modules;
	free_module(module);
	index->buckets[slot] = SEMANTIC_INDEX_TOMBSTONE;
	--index->module_count;
	index->complete = false;
	++index->generation;
	return SEMANTIC_INDEX_OK;
}

bool
semantic_index_mark_inventory_complete(semantic_index *index)
{
	if (!index || index->incomplete_modules || index->generation == UINT64_MAX)
		return false;
	index->complete = true;
	++index->generation;
	return true;
}

void
semantic_index_mark_incomplete(semantic_index *index)
{
	if (index) mark_incomplete(index);
}

bool
semantic_index_get_module(const semantic_index *index, ModuleId module_id,
	semantic_index_module_view *view)
{
	if (!index || !view || !module_id.value || !index->bucket_capacity)
		return false;
	bool found = false;
	size_t slot = module_slot(index, module_id, &found);
	if (!found) return false;
	const struct indexed_module *module = index->buckets[slot];
	*view = (semantic_index_module_view){
		.module_id = module->module_id, .file_id = module->file_id,
		.revision_id = module->revision_id, .path = module->path,
		.name = module->name, .complete = module->complete,
		.declarations = module->declarations,
		.declaration_count = module->declaration_count,
		.references = module->references,
		.reference_count = module->reference_count,
		.imports = module->imports, .import_count = module->import_count,
		.types = module->types, .type_count = module->type_count,
		.functions = module->functions,
		.function_count = module->function_count,
		.fields = module->fields, .field_count = module->field_count,
		.calls = module->calls, .call_count = module->call_count,
		.dependencies = module->dependencies,
		.dependency_count = module->dependency_count,
	};
	return true;
}

void
semantic_index_get_stats(const semantic_index *index,
	semantic_index_stats *stats)
{
	if (!stats) return;
	*stats = index ? (semantic_index_stats){
		.module_count = index->module_count,
		.record_count = index->record_count,
		.accounted_bytes = index->accounted_bytes,
		.max_modules = index->max_modules,
		.max_records = index->max_records,
		.max_bytes = index->max_bytes,
		.generation = index->generation,
		.complete = index->complete,
	} : (semantic_index_stats){0};
}

static bool
take_work(size_t *remaining)
{
	if (*remaining == SIZE_MAX) return true;
	if (!*remaining) return false;
	--*remaining;
	return true;
}

static int
compare_location(semantic_index_location left, semantic_index_location right)
{
	if (left.file_id.value != right.file_id.value)
		return left.file_id.value < right.file_id.value ? -1 : 1;
	if (left.line != right.line) return left.line < right.line ? -1 : 1;
	if (left.column != right.column) return left.column < right.column ? -1 : 1;
	return 0;
}

static int
compare_references(const void *left, const void *right)
{
	const semantic_index_reference *a = left, *b = right;
	int location = compare_location(a->location, b->location);
	if (location) return location;
	if (a->syntax_id.value != b->syntax_id.value)
		return a->syntax_id.value < b->syntax_id.value ? -1 : 1;
	return 0;
}

static semantic_index_query_result
scan_references(const semantic_index *index, SymbolId symbol_id, FieldId field_id,
	semantic_index_reference *results, size_t result_capacity, size_t work_budget)
{
	semantic_index_query_result result = {
		.generation = index ? index->generation : 0,
	};
	if (!index || (!symbol_id.value && !field_id.value)
			|| (result_capacity && !results)) return result;
	size_t remaining = work_budget;
	for (size_t slot = 0; slot < index->bucket_capacity; ++slot) {
		if (!take_work(&remaining)) return result;
		++result.examined;
		const struct indexed_module *module = index->buckets[slot];
		if (!module || module == SEMANTIC_INDEX_TOMBSTONE) continue;
		for (size_t i = 0; i < module->reference_count; ++i) {
			if (!take_work(&remaining)) return result;
			++result.examined;
			const semantic_index_reference *reference = &module->references[i];
			bool matches = symbol_id.value
				? reference->symbol_id.value == symbol_id.value
				: reference->field_id.value == field_id.value;
			if (!matches) continue;
			if (result.count == result_capacity) {
				result.truncated = true;
				return result;
			}
			results[result.count++] = *reference;
		}
	}
	if (result.count > 1)
		qsort(results, result.count, sizeof(*results), compare_references);
	result.complete = index->complete && !result.truncated;
	return result;
}

semantic_index_query_result
semantic_index_find_references(const semantic_index *index, SymbolId symbol_id,
	semantic_index_reference *results, size_t result_capacity, size_t work_budget)
{
	return scan_references(index, symbol_id, (FieldId){0}, results,
		result_capacity, work_budget);
}

semantic_index_query_result
semantic_index_find_field_references(const semantic_index *index,
	FieldId field_id, semantic_index_reference *results,
	size_t result_capacity, size_t work_budget)
{
	return scan_references(index, (SymbolId){0}, field_id, results,
		result_capacity, work_budget);
}

static int
compare_declarations(const void *left, const void *right)
{
	const semantic_index_declaration *a = left, *b = right;
	int location = compare_location(a->location, b->location);
	if (location) return location;
	int names = strcmp(a->qualified_name ? a->qualified_name : a->name,
		b->qualified_name ? b->qualified_name : b->name);
	return names;
}

semantic_index_query_result
semantic_index_find_declarations(const semantic_index *index,
	const char *name_substring, uint64_t kind_mask,
	semantic_index_declaration *results, size_t result_capacity,
	size_t work_budget)
{
	semantic_index_query_result result = {
		.generation = index ? index->generation : 0,
	};
	if (!index || (result_capacity && !results)) return result;
	size_t remaining = work_budget;
	for (size_t slot = 0; slot < index->bucket_capacity; ++slot) {
		if (!take_work(&remaining)) return result;
		++result.examined;
		const struct indexed_module *module = index->buckets[slot];
		if (!module || module == SEMANTIC_INDEX_TOMBSTONE) continue;
		for (size_t i = 0; i < module->declaration_count; ++i) {
			if (!take_work(&remaining)) return result;
			++result.examined;
			const semantic_index_declaration *declaration = &module->declarations[i];
			bool kind_matches = !kind_mask
				|| (kind_mask & (UINT64_C(1) << declaration->kind));
			bool name_matches = !name_substring
				|| strstr(declaration->name, name_substring) != NULL
				|| (declaration->qualified_name
					&& strstr(declaration->qualified_name, name_substring) != NULL);
			if (!kind_matches || !name_matches) continue;
			if (result.count == result_capacity) {
				result.truncated = true;
				return result;
			}
			results[result.count++] = *declaration;
		}
	}
	if (result.count > 1)
		qsort(results, result.count, sizeof(*results), compare_declarations);
	result.complete = index->complete && !result.truncated;
	return result;
}

semantic_index_query_result
semantic_index_find_calls(const semantic_index *index, FunctionId function_id,
	bool find_callers, semantic_index_call *results, size_t result_capacity,
	size_t work_budget)
{
	semantic_index_query_result result = {
		.generation = index ? index->generation : 0,
	};
	if (!index || !function_id.value || (result_capacity && !results)) return result;
	size_t remaining = work_budget;
	for (size_t slot = 0; slot < index->bucket_capacity; ++slot) {
		if (!take_work(&remaining)) return result;
		++result.examined;
		const struct indexed_module *module = index->buckets[slot];
		if (!module || module == SEMANTIC_INDEX_TOMBSTONE) continue;
		for (size_t i = 0; i < module->call_count; ++i) {
			if (!take_work(&remaining)) return result;
			++result.examined;
			const semantic_index_call *call = &module->calls[i];
			uint64_t related = find_callers ? call->callee_id.value
				: call->caller_id.value;
			if (related != function_id.value) continue;
			if (result.count == result_capacity) {
				result.truncated = true;
				return result;
			}
			results[result.count++] = *call;
		}
	}
	result.complete = index->complete && !result.truncated;
	return result;
}
