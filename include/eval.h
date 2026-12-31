// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_EVAL_H
#define VITTEC_EVAL_H
#include <stdbool.h>

struct expression;
struct context;

// Evaluates an expression at compile time.
bool eval_expr(struct context *ctx, const struct expression *restrict in,
	struct expression *restrict out);

#endif
