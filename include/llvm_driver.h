// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_LLVM_DRIVER_H
#define VITTEC_LLVM_DRIVER_H

#include <stdbool.h>
#include <stddef.h>

#include "build_security.h"

enum llvm_driver_output {
	LLVM_DRIVER_EXECUTABLE,
	LLVM_DRIVER_STATIC_LIBRARY,
	LLVM_DRIVER_SHARED_LIBRARY,
};

enum llvm_driver_lto_mode {
	LLVM_DRIVER_LTO_OFF,
	LLVM_DRIVER_LTO_FULL,
	LLVM_DRIVER_LTO_THIN,
};

enum llvm_driver_pgo_mode {
	LLVM_DRIVER_PGO_NONE,
	LLVM_DRIVER_PGO_GENERATE,
	LLVM_DRIVER_PGO_USE,
};

enum llvm_driver_pie_mode {
	LLVM_DRIVER_PIE_DEFAULT,
	LLVM_DRIVER_PIE_ENABLED,
	LLVM_DRIVER_PIE_DISABLED,
};

struct llvm_driver_link_options {
	enum llvm_driver_lto_mode lto;
	enum llvm_driver_pgo_mode pgo;
	enum llvm_driver_pie_mode pie;
	vitte_build_security security;
	const char *cpu;
	const char *features;
	const char *const *link_args;
	size_t link_arg_count;
	const char *const *rpaths;
	size_t rpath_count;
	const char *profile_path;
	const char *thinlto_cache_dir;
	const char *optimization;
};

int llvm_driver_build(enum llvm_driver_output output,
	const char *object_path, const char *artifact_path,
	const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info,
	char *error, size_t error_size);

int llvm_driver_build_many(enum llvm_driver_output output,
	const char *const *object_paths, size_t object_count,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info, char *error,
	size_t error_size);

int llvm_driver_build_many_with_options(enum llvm_driver_output output,
	const char *const *object_paths, size_t object_count,
	const char *artifact_path, const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info,
	const struct llvm_driver_link_options *options,
	char *error, size_t error_size);

int llvm_driver_build_with_options(enum llvm_driver_output output,
	const char *object_path, const char *artifact_path,
	const char *final_artifact_path,
	const char *target_triple, const char *abi, const char *linker,
	const char *sysroot, const char *sdk, const char *runtime_dir,
	const char *compiler_path, bool debug_info,
	const struct llvm_driver_link_options *options,
	char *error, size_t error_size);

int llvm_driver_default_output(char *buffer, size_t buffer_size,
	const char *source_path, const char *target_triple,
	enum llvm_driver_output output);

#endif
