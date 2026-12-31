// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_LLVM_TARGET_H
#define VITTEC_LLVM_TARGET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Validate CPU names and target features against the selected LLVM target. */
int llvm_target_validate_options(const char *triple, const char *cpu,
	const char *features, int require_cpu_features,
	char *error, size_t error_size);

#ifdef __cplusplus
}
#endif

#endif
