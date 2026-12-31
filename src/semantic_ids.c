// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "semantic_ids.h"

#include <stdlib.h>
#include <string.h>

struct semantic_id_entry {
	enum semantic_id_domain domain;
	uint64_t value;
	char *key;
};

struct semantic_id_registry {
	struct semantic_id_entry *entries;
	size_t count;
	size_t capacity;
	size_t *buckets;
	size_t bucket_capacity;
};

semantic_id_registry *
semantic_ids_create(void)
{
	return calloc(1, sizeof(semantic_id_registry));
}

void
semantic_ids_destroy(semantic_id_registry *registry)
{
	if (!registry) return;
	for (size_t index = 0; index < registry->count; ++index)
		free(registry->entries[index].key);
	free(registry->entries);
	free(registry->buckets);
	free(registry);
}

static size_t
registry_bucket(enum semantic_id_domain domain, uint64_t value, size_t capacity)
{
	uint64_t hash = value ^ ((uint64_t)(unsigned)domain
		* UINT64_C(0x9e3779b97f4a7c15));
	hash ^= hash >> 30;
	hash *= UINT64_C(0xbf58476d1ce4e5b9);
	hash ^= hash >> 27;
	hash *= UINT64_C(0x94d049bb133111eb);
	hash ^= hash >> 31;
	return (size_t)hash & (capacity - 1);
}

static bool
registry_rehash(semantic_id_registry *registry, size_t capacity)
{
	if (capacity < 64 || (capacity & (capacity - 1)) != 0
			|| capacity > SIZE_MAX / sizeof(*registry->buckets)) return false;
	size_t *buckets = calloc(capacity, sizeof(*buckets));
	if (!buckets) return false;
	for (size_t index = 0; index < registry->count; ++index) {
		const struct semantic_id_entry *entry = &registry->entries[index];
		size_t slot = registry_bucket(entry->domain, entry->value, capacity);
		while (buckets[slot]) slot = (slot + 1) & (capacity - 1);
		buckets[slot] = index + 1;
	}
	free(registry->buckets);
	registry->buckets = buckets;
	registry->bucket_capacity = capacity;
	return true;
}

static bool
registry_prepare_insert(semantic_id_registry *registry)
{
	if (!registry->bucket_capacity) return registry_rehash(registry, 64);
	if (registry->count + 1 <= registry->bucket_capacity * 7 / 10) return true;
	if (registry->bucket_capacity > SIZE_MAX / 2) return false;
	return registry_rehash(registry, registry->bucket_capacity * 2);
}

static uint64_t
identity_hash(enum semantic_id_domain domain, const char *key)
{
	/* Domain separated FNV-1a. Exact key comparison and collision rejection
	 * keep a digest collision from merging semantic identities. */
	uint64_t hash = UINT64_C(14695981039346656037);
	for (unsigned shift = 0; shift < 32; shift += 8) {
		hash ^= (unsigned char)((unsigned)domain >> shift);
		hash *= UINT64_C(1099511628211);
	}
	for (const unsigned char *cursor = (const unsigned char *)key;
			*cursor; ++cursor) {
		hash ^= *cursor;
		hash *= UINT64_C(1099511628211);
	}
	return hash ? hash : UINT64_C(1);
}

static bool
intern_identity(semantic_id_registry *registry, enum semantic_id_domain domain,
	const char *key, uint64_t *value)
{
	if (!registry || !key || !*key || !value
			|| (unsigned)domain >= SEMANTIC_ID_DOMAIN_COUNT) return false;
	uint64_t hash = identity_hash(domain, key);
	if (!registry_prepare_insert(registry)) return false;
	size_t slot = registry_bucket(domain, hash, registry->bucket_capacity);
	while (registry->buckets[slot]) {
		const struct semantic_id_entry *entry =
			&registry->entries[registry->buckets[slot] - 1];
		if (entry->domain == domain && entry->value == hash) {
			if (strcmp(entry->key, key) != 0) return false;
			*value = hash;
			return true;
		}
		slot = (slot + 1) & (registry->bucket_capacity - 1);
	}
	if (registry->count == registry->capacity) {
		size_t capacity = registry->capacity ? registry->capacity * 2 : 32;
		if (capacity < registry->capacity
				|| capacity > SIZE_MAX / sizeof(*registry->entries)) return false;
		struct semantic_id_entry *grown = realloc(registry->entries,
			capacity * sizeof(*grown));
		if (!grown) return false;
		registry->entries = grown;
		registry->capacity = capacity;
	}
	size_t length = strlen(key);
	if (length == SIZE_MAX) return false;
	char *copy = malloc(length + 1);
	if (!copy) return false;
	memcpy(copy, key, length + 1);
	size_t entry_index = registry->count++;
	registry->entries[entry_index] = (struct semantic_id_entry){
		.domain = domain, .value = hash, .key = copy,
	};
	registry->buckets[slot] = entry_index + 1;
	*value = hash;
	return true;
}

#define DEFINE_ID_INTERN(function, type, domain_value) \
	bool function(semantic_id_registry *registry, const char *key, type *out) \
	{ \
		uint64_t value; \
		if (!out || !intern_identity(registry, domain_value, key, &value)) \
			return false; \
		out->value = value; \
		return true; \
	}

DEFINE_ID_INTERN(semantic_file_id, FileId, SEMANTIC_ID_FILE)
DEFINE_ID_INTERN(semantic_document_id, DocumentId, SEMANTIC_ID_DOCUMENT)
DEFINE_ID_INTERN(semantic_module_id, ModuleId, SEMANTIC_ID_MODULE)
DEFINE_ID_INTERN(semantic_revision_id, RevisionId, SEMANTIC_ID_REVISION)
DEFINE_ID_INTERN(semantic_symbol_id, SymbolId, SEMANTIC_ID_SYMBOL)
DEFINE_ID_INTERN(semantic_type_id, TypeId, SEMANTIC_ID_TYPE)
DEFINE_ID_INTERN(semantic_scope_id, ScopeId, SEMANTIC_ID_SCOPE)
DEFINE_ID_INTERN(semantic_function_id, FunctionId, SEMANTIC_ID_FUNCTION)
DEFINE_ID_INTERN(semantic_field_id, FieldId, SEMANTIC_ID_FIELD)
DEFINE_ID_INTERN(semantic_syntax_node_id, SyntaxNodeId, SEMANTIC_ID_SYNTAX_NODE)
DEFINE_ID_INTERN(semantic_generic_parameter_id, GenericParameterId,
	SEMANTIC_ID_GENERIC_PARAMETER)
DEFINE_ID_INTERN(semantic_query_id, QueryId, SEMANTIC_ID_QUERY)
#undef DEFINE_ID_INTERN

const char *
semantic_id_key(const semantic_id_registry *registry,
	enum semantic_id_domain domain, uint64_t value)
{
	if (!registry || !value || (unsigned)domain >= SEMANTIC_ID_DOMAIN_COUNT)
		return NULL;
	if (!registry->bucket_capacity) return NULL;
	size_t slot = registry_bucket(domain, value, registry->bucket_capacity);
	while (registry->buckets[slot]) {
		const struct semantic_id_entry *entry =
			&registry->entries[registry->buckets[slot] - 1];
		if (entry->domain == domain && entry->value == value) return entry->key;
		slot = (slot + 1) & (registry->bucket_capacity - 1);
	}
	return NULL;
}
