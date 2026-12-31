// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_SEMANTIC_IDS_H
#define VITTE_SEMANTIC_IDS_H

#include <stdbool.h>
#include <stdint.h>

/* IDs are deliberately distinct C types. Zero is reserved as invalid.
 * Values are deterministic, domain-separated 64-bit hashes of canonical keys.
 * They are identities, not array indexes; HIR's hir_id remains snapshot-local. */
#define VITTE_DECLARE_SEMANTIC_ID(name) typedef struct { uint64_t value; } name
VITTE_DECLARE_SEMANTIC_ID(FileId);
VITTE_DECLARE_SEMANTIC_ID(DocumentId);
VITTE_DECLARE_SEMANTIC_ID(ModuleId);
VITTE_DECLARE_SEMANTIC_ID(RevisionId);
VITTE_DECLARE_SEMANTIC_ID(SymbolId);
VITTE_DECLARE_SEMANTIC_ID(TypeId);
VITTE_DECLARE_SEMANTIC_ID(ScopeId);
VITTE_DECLARE_SEMANTIC_ID(FunctionId);
VITTE_DECLARE_SEMANTIC_ID(FieldId);
VITTE_DECLARE_SEMANTIC_ID(SyntaxNodeId);
VITTE_DECLARE_SEMANTIC_ID(GenericParameterId);
VITTE_DECLARE_SEMANTIC_ID(QueryId);
#undef VITTE_DECLARE_SEMANTIC_ID

typedef struct semantic_id_registry semantic_id_registry;

enum semantic_id_domain {
	SEMANTIC_ID_FILE,
	SEMANTIC_ID_DOCUMENT,
	SEMANTIC_ID_MODULE,
	SEMANTIC_ID_REVISION,
	SEMANTIC_ID_SYMBOL,
	SEMANTIC_ID_TYPE,
	SEMANTIC_ID_SCOPE,
	SEMANTIC_ID_FUNCTION,
	SEMANTIC_ID_FIELD,
	SEMANTIC_ID_SYNTAX_NODE,
	SEMANTIC_ID_GENERIC_PARAMETER,
	SEMANTIC_ID_QUERY,
	SEMANTIC_ID_DOMAIN_COUNT,
};

semantic_id_registry *semantic_ids_create(void);
void semantic_ids_destroy(semantic_id_registry *registry);

/* Keys are exact, caller-defined canonical identities. The same key in the
 * same domain returns the same nonzero ID across registries. A detected
 * 64-bit collision within a registry fails instead of aliasing identities.
 * The registry owns a copy of each key until semantic_ids_destroy(). */
#define VITTE_DECLARE_ID_INTERN(function, type) \
	bool function(semantic_id_registry *registry, const char *key, type *out)
VITTE_DECLARE_ID_INTERN(semantic_file_id, FileId);
VITTE_DECLARE_ID_INTERN(semantic_document_id, DocumentId);
VITTE_DECLARE_ID_INTERN(semantic_module_id, ModuleId);
VITTE_DECLARE_ID_INTERN(semantic_revision_id, RevisionId);
VITTE_DECLARE_ID_INTERN(semantic_symbol_id, SymbolId);
VITTE_DECLARE_ID_INTERN(semantic_type_id, TypeId);
VITTE_DECLARE_ID_INTERN(semantic_scope_id, ScopeId);
VITTE_DECLARE_ID_INTERN(semantic_function_id, FunctionId);
VITTE_DECLARE_ID_INTERN(semantic_field_id, FieldId);
VITTE_DECLARE_ID_INTERN(semantic_syntax_node_id, SyntaxNodeId);
VITTE_DECLARE_ID_INTERN(semantic_generic_parameter_id, GenericParameterId);
VITTE_DECLARE_ID_INTERN(semantic_query_id, QueryId);
#undef VITTE_DECLARE_ID_INTERN

const char *semantic_id_key(const semantic_id_registry *registry,
	enum semantic_id_domain domain, uint64_t value);

#endif
