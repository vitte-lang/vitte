// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_EDITOR_H
#define VITTEC_EDITOR_H

#include <stdio.h>
#include "hir.h"
#include "scope.h"

/* Write a versioned, machine-readable view of a completed semantic scope. */
int editor_analysis_json(FILE *out, const struct hir_unit *hir);

/* Query the resolved identifier under a zero-based source position. */
int editor_query_json(FILE *out, const struct hir_unit *hir,
	int source_file, int line, int character);

#endif
