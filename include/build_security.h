// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_BUILD_SECURITY_H
#define VITTEC_BUILD_SECURITY_H

#include <stdbool.h>
#include <stdint.h>

enum vitte_stack_protector_mode {
	VITTE_STACK_PROTECTOR_NONE,
	VITTE_STACK_PROTECTOR_STRONG,
	VITTE_STACK_PROTECTOR_ALL,
};

enum vitte_relro_mode {
	VITTE_RELRO_NONE,
	VITTE_RELRO_PARTIAL,
	VITTE_RELRO_FULL,
};

/* Sanitizers applied to Vitte IR. Address and undefined checks are not yet
 * supported by the LLVM C pipeline; compiler-self instrumentation is separate
 * and configured by VITTE_COMPILER_SANITIZER in the Makefile. */
enum vitte_sanitizer_mode {
	VITTE_SANITIZER_NONE,
	VITTE_SANITIZER_LEAK,
	VITTE_SANITIZER_THREAD,
	VITTE_SANITIZER_MEMORY,
};

typedef struct vitte_build_security {
	enum vitte_stack_protector_mode stack_protector;
	enum vitte_relro_mode relro;
	enum vitte_sanitizer_mode sanitizer;
	uint8_t fortify_level;
	bool non_executable_stack;
} vitte_build_security;

#endif
