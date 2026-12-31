// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTEC_MIR_H
#define VITTEC_MIR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hir.h"

typedef uint32_t mir_id;
typedef uint32_t mir_value_id;

#define MIR_ID_NONE UINT32_MAX
#define MIR_VALUE_NONE UINT32_MAX
#define MIR_USE_NONE SIZE_MAX

/*
 * MIR is a typed, target-independent control-flow form. It contains no LLVM
 * handles, pointer types, calling conventions, or target layout decisions.
 */
enum mir_opcode {
	MIR_CONSTANT,
	MIR_SYMBOL,
	MIR_LOAD,
	MIR_STORE,
	MIR_ALLOC,
	MIR_UNARY,
	MIR_BINARY,
	MIR_CONVERT,
	MIR_CALL,
	MIR_MEMORY,
	MIR_AGGREGATE,
	MIR_OUTPUT,
	MIR_HIR_VALUE,
	MIR_PARAMETER,
	MIR_LIFETIME_START,
	MIR_LIFETIME_END,
	MIR_PHI,
	MIR_BRANCH,
	MIR_COND_BRANCH,
	MIR_RETURN,
	MIR_UNREACHABLE,
};

struct mir_value {
	mir_value_id id;
	hir_id type_id;
	mir_id definition;
	size_t first_use;
	size_t use_count;
};

struct mir_instruction {
	mir_id id;
	mir_id block_id;
	enum mir_opcode opcode;
	mir_value_id result;
	hir_id type_id;
	hir_id symbol_id;
	hir_id source_expression_id;
	int32_t operation;
	int64_t immediate;
	size_t first_operand;
	size_t operand_count;
	size_t first_target;
	size_t target_count;
	struct location location;
};

struct mir_block {
	mir_id id;
	mir_id function_id;
	size_t first_instruction;
	size_t instruction_count;
	size_t first_predecessor;
	size_t predecessor_count;
	size_t successor_count;
	bool has_instructions;
	bool terminated;
	bool reachable;
	bool loop_header;
};

struct mir_function {
	mir_id id;
	hir_id declaration_id;
	hir_id type_id;
	mir_id entry_block;
	size_t first_block;
	size_t block_count;
};

struct mir_use {
	mir_value_id value;
	mir_id instruction;
	size_t next_for_value;
};

struct mir_unit {
	const struct hir_unit *hir;
	struct mir_function *functions;
	size_t function_count;
	size_t function_capacity;
	struct mir_block *blocks;
	size_t block_count;
	size_t block_capacity;
	struct mir_instruction *instructions;
	size_t instruction_count;
	size_t instruction_capacity;
	struct mir_value *values;
	size_t value_count;
	size_t value_capacity;
	mir_value_id *operands;
	size_t operand_count;
	size_t operand_capacity;
	mir_id *targets;
	size_t target_count;
	size_t target_capacity;
	mir_id *predecessors;
	size_t predecessor_count;
	struct mir_use *uses;
	size_t use_count;
	size_t use_capacity;
};

bool mir_build(struct mir_unit *mir, const struct hir_unit *hir,
	char *error, size_t error_size);
bool mir_validate(const struct mir_unit *mir, char *error, size_t error_size);
void mir_destroy(struct mir_unit *mir);

#endif
