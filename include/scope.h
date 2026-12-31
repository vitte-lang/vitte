// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_SCOPE_H
#define VITTEC_SCOPE_H
#include "expr.h"
#include "identifier.h"

#define SCOPE_BUCKETS 4096

struct ast_imports;

enum object_type {
	O_BIND,
	O_CONST,
	O_DECL,
	O_SCAN,
	O_TYPE,
};

enum scope_object_flags {
	SO_THREADLOCAL = 1 << 0,
	SO_FOR_EACH_SUBJECT = 1 << 1,
	SO_IMMUTABLE = 1 << 2,
	SO_TYPE_PARAMETER = 1 << 3,
	SO_EXTERN = 1 << 4,
};

struct scope_object {
	enum object_type otype;
	/* Source location of this binding when it originates in user source. */
	struct location loc;
	// name is the name of the object within this scope (for lookups)
	// ident is the global identifier (these may be different in some cases)
	struct ident *name;
	struct ident *ident;
	/* Direct import that exposed this object in a sub-unit scope, if any. */
	struct ast_imports *import_source;
	enum scope_object_flags flags;

	union {
		const struct type *type;
		struct expression *value; // For O_CONST
	};
	 // Cannot be in union because type and idecl are needed at the same time
	struct incomplete_decl *idecl;

	struct scope_object *lnext; // Linked list
	struct scope_object *mnext; // Hash map
};

struct incomplete_decl;
void incomplete_decl_free(struct incomplete_decl *decl);

enum scope_class {
	SCOPE_COMPOUND,
	SCOPE_ENUM,
	SCOPE_FUNC,
	SCOPE_LOOP,
	SCOPE_SUBUNIT,
	SCOPE_UNIT,
	SCOPE_DEFINES,
};

struct yield { // and break
	struct expression **expression;
	struct yield *next;
};

struct scope {
	enum scope_class class;
	const char *label;
	struct scope *parent;
	struct scope *arena_next;
	struct scope *arena_head;

	const struct type *hint;
	struct type_tagged_union results;
	struct yield *yields;

	// Linked list in insertion order
	// Used for function parameters and enum values, where order matters
	struct scope_object *objects;
	struct scope_object **next;

	// Hash map in reverse insertion order
	// Used for lookups, and accounts for shadowing
	struct scope_object *buckets[SCOPE_BUCKETS];
};

struct scope *scope_push(struct scope **stack, enum scope_class class,
	struct scope **arena);
struct scope *scope_pop(struct scope **stack);

struct scope *scope_lookup_class(struct scope *scope, enum scope_class class);
struct scope *scope_lookup_label(struct scope *scope, const char *label);

void scope_free(struct scope *scope);
void scope_free_all(struct scope *arena);

struct scope_object *scope_insert(struct scope *scope,
	enum object_type otype, struct ident *ident, struct ident *name,
	const struct type *type, struct expression *value);
struct scope_object *scope_insert_at(struct scope *scope,
	enum object_type otype, struct ident *ident, struct ident *name,
	const struct type *type, struct expression *value, struct location loc);

struct scope_object *scope_lookup_local(struct scope *scope,
	struct ident *ident);
struct scope_object *scope_lookup(struct scope *scope, struct ident *ident);

#endif
