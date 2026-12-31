// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_MOD_H
#define VITTE_MOD_H
#include <stdbool.h>

struct ast_decls;
struct context;
struct ident;
struct unit;

struct scope *module_resolve(struct context *ctx,
	const struct ast_decls *defines, struct ident *ident,
	const char *source_path, struct unit **unit, bool *cyclic);

#endif
