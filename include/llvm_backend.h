// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_LLVM_BACKEND_H
#define VITTEC_LLVM_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#include "build_security.h"

struct intern_table;
struct hir_unit;
struct unit;

enum llvm_backend_output {
	LLVM_BACKEND_IR,
	LLVM_BACKEND_BITCODE,
	LLVM_BACKEND_ASSEMBLY,
	LLVM_BACKEND_OBJECT,
	LLVM_BACKEND_JIT,
};

enum llvm_backend_result {
	LLVM_BACKEND_SUCCESS,
	LLVM_BACKEND_UNSUPPORTED,
	LLVM_BACKEND_FAILURE,
};

enum llvm_backend_optimization {
	LLVM_BACKEND_O0,
	LLVM_BACKEND_O1,
	LLVM_BACKEND_O2,
	LLVM_BACKEND_O3,
	LLVM_BACKEND_OS,
	LLVM_BACKEND_OZ,
};

enum llvm_backend_relocation_model {
	LLVM_BACKEND_RELOC_DEFAULT,
	LLVM_BACKEND_RELOC_STATIC,
	LLVM_BACKEND_RELOC_PIC,
	LLVM_BACKEND_RELOC_DYNAMIC_NO_PIC,
	LLVM_BACKEND_RELOC_ROPI,
	LLVM_BACKEND_RELOC_RWPI,
	LLVM_BACKEND_RELOC_ROPI_RWPI,
};

enum llvm_backend_code_model {
	LLVM_BACKEND_CODE_DEFAULT,
	LLVM_BACKEND_CODE_JIT_DEFAULT,
	LLVM_BACKEND_CODE_TINY,
	LLVM_BACKEND_CODE_SMALL,
	LLVM_BACKEND_CODE_KERNEL,
	LLVM_BACKEND_CODE_MEDIUM,
	LLVM_BACKEND_CODE_LARGE,
};

enum llvm_backend_debug_info {
	LLVM_BACKEND_DEBUG_NONE,
	LLVM_BACKEND_DEBUG_LINES,
	LLVM_BACKEND_DEBUG_FULL,
};

void llvm_backend_list_targets(FILE *stream);
enum llvm_backend_result llvm_backend_target_info(const char *triple,
	FILE *stream, char *error, size_t error_size);

enum llvm_backend_result llvm_backend_emit(const struct hir_unit *hir,
	struct intern_table *itbl, const char *requested_target,
	const char *requested_triple, const char *requested_cpu,
	const char *requested_features, const char *requested_abi,
	const char *entry_symbol, bool wrap_entry,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation_model,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info,
	const vitte_build_security *security,
	enum llvm_backend_output output, FILE *stream,
	int *jit_exit_status,
	char *error, size_t error_size);

/* Emit one linked unit as an object, retaining declarations for the full graph. */
enum llvm_backend_result llvm_backend_emit_module(const struct hir_unit *hir,
	const struct unit *selected, struct intern_table *itbl,
	const char *requested_target, const char *requested_triple,
	const char *requested_cpu, const char *requested_features,
	const char *requested_abi, const char *entry_symbol, bool wrap_entry,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation_model,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info,
	const vitte_build_security *security, FILE *object_stream,
	FILE *bitcode_stream, char *error, size_t error_size);

#endif
