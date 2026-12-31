// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_SEMANTIC_INDEX_H
#define VITTEC_SEMANTIC_INDEX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "semantic_ids.h"

struct hir_unit;

typedef struct semantic_index semantic_index;

enum semantic_index_status {
	SEMANTIC_INDEX_OK,
	SEMANTIC_INDEX_CANCELLED,
	SEMANTIC_INDEX_LIMIT,
	SEMANTIC_INDEX_INVALID,
	SEMANTIC_INDEX_OUT_OF_MEMORY,
	SEMANTIC_INDEX_NOT_FOUND,
};

enum semantic_index_declaration_kind {
	SEMANTIC_INDEX_DECL_OTHER,
	SEMANTIC_INDEX_DECL_FUNCTION,
	SEMANTIC_INDEX_DECL_TYPE,
	SEMANTIC_INDEX_DECL_STRUCT,
	SEMANTIC_INDEX_DECL_UNION,
	SEMANTIC_INDEX_DECL_GLOBAL,
	SEMANTIC_INDEX_DECL_CONSTANT,
	SEMANTIC_INDEX_DECL_LOCAL,
	SEMANTIC_INDEX_DECL_PARAMETER,
};

enum semantic_index_type_kind {
	SEMANTIC_INDEX_TYPE_OTHER,
	SEMANTIC_INDEX_TYPE_PRIMITIVE,
	SEMANTIC_INDEX_TYPE_ALIAS,
	SEMANTIC_INDEX_TYPE_ENUM,
	SEMANTIC_INDEX_TYPE_FUNCTION,
	SEMANTIC_INDEX_TYPE_POINTER,
	SEMANTIC_INDEX_TYPE_ARRAY,
	SEMANTIC_INDEX_TYPE_SLICE,
	SEMANTIC_INDEX_TYPE_STRUCT,
	SEMANTIC_INDEX_TYPE_UNION,
	SEMANTIC_INDEX_TYPE_TUPLE,
};

enum semantic_index_reference_kind {
	SEMANTIC_INDEX_REF_READ,
	SEMANTIC_INDEX_REF_WRITE,
	SEMANTIC_INDEX_REF_CALL,
	SEMANTIC_INDEX_REF_TYPE,
	SEMANTIC_INDEX_REF_FIELD,
	SEMANTIC_INDEX_REF_IMPORT,
};

typedef struct semantic_index_location {
	FileId file_id;
	uint32_t line;
	uint32_t column;
	uint32_t length;
} semantic_index_location;

typedef struct semantic_index_declaration {
	SymbolId symbol_id;
	FunctionId function_id;
	TypeId type_id;
	enum semantic_index_declaration_kind kind;
	const char *name;
	const char *qualified_name;
	semantic_index_location location;
	bool exported;
	bool has_definition;
} semantic_index_declaration;

typedef struct semantic_index_reference {
	SymbolId symbol_id;
	FieldId field_id;
	SyntaxNodeId syntax_id;
	enum semantic_index_reference_kind kind;
	semantic_index_location location;
} semantic_index_reference;

typedef struct semantic_index_import {
	ModuleId target_module_id;
	const char *name;
	const char *alias;
	semantic_index_location location;
	bool resolved;
	bool exported;
} semantic_index_import;

typedef struct semantic_index_type {
	TypeId type_id;
	enum semantic_index_type_kind kind;
	const char *name;
	semantic_index_location location;
	bool exported;
} semantic_index_type;

typedef struct semantic_index_function {
	FunctionId function_id;
	SymbolId symbol_id;
	TypeId type_id;
	semantic_index_location location;
	bool exported;
	bool has_definition;
} semantic_index_function;

typedef struct semantic_index_field {
	FieldId field_id;
	TypeId owner_type_id;
	TypeId type_id;
	const char *name;
	semantic_index_location location;
} semantic_index_field;

typedef struct semantic_index_call {
	FunctionId caller_id;
	FunctionId callee_id;
	SymbolId target_symbol_id;
	SyntaxNodeId syntax_id;
	semantic_index_location location;
	bool resolved;
} semantic_index_call;

typedef struct semantic_index_module_input {
	ModuleId module_id;
	FileId file_id;
	RevisionId revision_id;
	const char *path;
	const char *name;
	bool complete;
	const semantic_index_declaration *declarations;
	size_t declaration_count;
	const semantic_index_reference *references;
	size_t reference_count;
	const semantic_index_import *imports;
	size_t import_count;
	const semantic_index_type *types;
	size_t type_count;
	const semantic_index_function *functions;
	size_t function_count;
	const semantic_index_field *fields;
	size_t field_count;
	const semantic_index_call *calls;
	size_t call_count;
	const ModuleId *dependencies;
	size_t dependency_count;
} semantic_index_module_input;

typedef struct semantic_index_module_view {
	ModuleId module_id;
	FileId file_id;
	RevisionId revision_id;
	const char *path;
	const char *name;
	bool complete;
	const semantic_index_declaration *declarations;
	size_t declaration_count;
	const semantic_index_reference *references;
	size_t reference_count;
	const semantic_index_import *imports;
	size_t import_count;
	const semantic_index_type *types;
	size_t type_count;
	const semantic_index_function *functions;
	size_t function_count;
	const semantic_index_field *fields;
	size_t field_count;
	const semantic_index_call *calls;
	size_t call_count;
	const ModuleId *dependencies;
	size_t dependency_count;
} semantic_index_module_view;

typedef struct semantic_index_options {
	size_t max_modules;
	size_t max_records;
	size_t max_bytes;
} semantic_index_options;

typedef struct semantic_index_control {
	bool (*cancelled)(void *userdata);
	void (*progress)(void *userdata, size_t completed, size_t total);
	void *userdata;
	size_t progress_batch;
} semantic_index_control;

typedef struct semantic_index_query_result {
	size_t count;
	size_t examined;
	uint64_t generation;
	bool complete;
	bool truncated;
} semantic_index_query_result;

typedef struct semantic_index_stats {
	size_t module_count;
	size_t record_count;
	size_t accounted_bytes;
	size_t max_modules;
	size_t max_records;
	size_t max_bytes;
	uint64_t generation;
	bool complete;
} semantic_index_stats;

semantic_index *semantic_index_create(const semantic_index_options *options);
void semantic_index_destroy(semantic_index *index);

/* A module update is staged and published atomically. Cancellation or a budget
 * failure leaves its prior revision intact and marks the workspace incomplete. */
enum semantic_index_status semantic_index_publish_module(
	semantic_index *index, const semantic_index_module_input *module,
	const semantic_index_control *control);
enum semantic_index_status semantic_index_remove_module(semantic_index *index,
	ModuleId module_id);
/* Only the workspace enumerator may mark inventory complete. This fails if any
 * indexed module itself has incomplete semantic data. */
bool semantic_index_mark_inventory_complete(semantic_index *index);
void semantic_index_mark_incomplete(semantic_index *index);
bool semantic_index_get_module(const semantic_index *index, ModuleId module_id,
	semantic_index_module_view *view);
void semantic_index_get_stats(const semantic_index *index,
	semantic_index_stats *stats);

/* Queries have a caller-provided result buffer and explicit work limit.
 * complete=false means results are partial or the workspace inventory is not
 * known complete. Work counts map probes and records inspected. SIZE_MAX is
 * the unlimited work value. Returned names are borrowed until the next write. */
semantic_index_query_result semantic_index_find_references(
	const semantic_index *index, SymbolId symbol_id,
	semantic_index_reference *results, size_t result_capacity,
	size_t work_budget);
semantic_index_query_result semantic_index_find_field_references(
	const semantic_index *index, FieldId field_id,
	semantic_index_reference *results, size_t result_capacity,
	size_t work_budget);
semantic_index_query_result semantic_index_find_declarations(
	const semantic_index *index, const char *name_substring,
	uint64_t kind_mask, semantic_index_declaration *results,
	size_t result_capacity, size_t work_budget);
semantic_index_query_result semantic_index_find_calls(
	const semantic_index *index, FunctionId function_id, bool find_callers,
	semantic_index_call *results, size_t result_capacity, size_t work_budget);

/* One HIR module can be indexed at a time; revision is supplied by the VFS. */
enum semantic_index_status semantic_index_publish_hir_module(
	semantic_index *index, const struct hir_unit *hir, ModuleId module_id,
	RevisionId revision_id, const semantic_index_control *control);

#endif
