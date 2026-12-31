// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mir.h"
#include "util.h"

struct mir_loop_frame {
	const struct scope *scope;
	mir_id break_block;
	mir_id continue_block;
	bool has_break;
	struct mir_loop_frame *previous;
};

struct mir_scope_frame {
	const struct scope *scope;
	mir_id end_block;
	mir_value_id *values;
	mir_id *predecessors;
	size_t incoming_count;
	size_t incoming_capacity;
	struct mir_scope_frame *previous;
};

struct mir_builder {
	struct mir_unit *mir;
	struct mir_function *function;
	mir_id current_block;
	struct mir_loop_frame *loops;
	struct mir_scope_frame *scopes;
	char *error;
	size_t error_size;
	bool failed;
};

static bool
mir_error(struct mir_builder *builder, const char *format, ...)
{
	if (builder->failed) return false;
	builder->failed = true;
	if (builder->error && builder->error_size) {
		va_list arguments;
		va_start(arguments, format);
		(void)vsnprintf(builder->error, builder->error_size, format, arguments);
		va_end(arguments);
	}
	return false;
}

static bool
reserve(void **items, size_t *capacity, size_t needed, size_t item_size)
{
	if (needed <= *capacity) return true;
	if (!item_size || needed > SIZE_MAX / item_size) return false;
	size_t next = *capacity ? *capacity : 16;
	while (next < needed) {
		if (next > SIZE_MAX / 2) {
			next = needed;
			break;
		}
		next *= 2;
	}
	if (next > SIZE_MAX / item_size) return false;
	void *grown = xrealloc(*items, next * item_size);
	if (!grown) return false;
	*items = grown;
	*capacity = next;
	return true;
}

static struct mir_block *
current_block(struct mir_builder *builder)
{
	if (builder->current_block >= builder->mir->block_count) return NULL;
	return &builder->mir->blocks[builder->current_block];
}

static mir_id
new_block(struct mir_builder *builder, bool loop_header)
{
	struct mir_unit *mir = builder->mir;
	if (mir->block_count >= MIR_ID_NONE
			|| !reserve((void **)&mir->blocks, &mir->block_capacity,
				mir->block_count + 1, sizeof(*mir->blocks))) {
		mir_error(builder, "out of memory while creating MIR basic blocks");
		return MIR_ID_NONE;
	}
	mir_id id = (mir_id)mir->block_count++;
	mir->blocks[id] = (struct mir_block){
		.id = id,
		.function_id = builder->function->id,
		.first_instruction = mir->instruction_count,
		.loop_header = loop_header,
	};
	++builder->function->block_count;
	return id;
}

static mir_value_id
emit_instruction(struct mir_builder *builder, enum mir_opcode opcode,
	hir_id type_id, hir_id symbol_id, hir_id source_expression_id,
	int32_t operation, int64_t immediate, const mir_value_id *operands,
	size_t operand_count, const mir_id *targets, size_t target_count,
	bool produces_value, struct location location)
{
	struct mir_unit *mir = builder->mir;
	struct mir_block *block = current_block(builder);
	if (!block || block->terminated) {
		mir_error(builder, "MIR instruction emitted after a block terminator");
		return MIR_VALUE_NONE;
	}
	if (mir->instruction_count >= MIR_ID_NONE
			|| operand_count > SIZE_MAX - mir->operand_count
			|| target_count > SIZE_MAX - mir->target_count
			|| !reserve((void **)&mir->instructions, &mir->instruction_capacity,
				mir->instruction_count + 1, sizeof(*mir->instructions))
			|| !reserve((void **)&mir->operands, &mir->operand_capacity,
				mir->operand_count + operand_count, sizeof(*mir->operands))
			|| !reserve((void **)&mir->targets, &mir->target_capacity,
				mir->target_count + target_count, sizeof(*mir->targets))) {
		mir_error(builder, "out of memory while appending MIR instructions");
		return MIR_VALUE_NONE;
	}
	mir_value_id result = MIR_VALUE_NONE;
	if (produces_value) {
		if (mir->value_count >= MIR_VALUE_NONE
				|| !reserve((void **)&mir->values, &mir->value_capacity,
					mir->value_count + 1, sizeof(*mir->values))) {
			mir_error(builder, "out of memory while creating MIR temporaries");
			return MIR_VALUE_NONE;
		}
	}
	size_t first_operand = mir->operand_count;
	for (size_t index = 0; index < operand_count; ++index) {
		if (operands[index] >= mir->value_count) {
			mir_error(builder, "MIR instruction uses an undefined temporary");
			return MIR_VALUE_NONE;
		}
		if (mir->use_count == SIZE_MAX
				|| mir->values[operands[index]].use_count == SIZE_MAX) {
			mir_error(builder, "MIR def-use index is too large");
			return MIR_VALUE_NONE;
		}
		if (!reserve((void **)&mir->uses, &mir->use_capacity,
				mir->use_count + 1, sizeof(*mir->uses))) {
			mir_error(builder, "out of memory while recording MIR def-use edges");
			return MIR_VALUE_NONE;
		}
		size_t use_id = mir->use_count++;
		struct mir_value *value = &mir->values[operands[index]];
		mir->uses[use_id] = (struct mir_use){
			.value = operands[index],
			.instruction = (mir_id)mir->instruction_count,
			.next_for_value = value->first_use,
		};
		value->first_use = use_id;
		++value->use_count;
		mir->operands[mir->operand_count++] = operands[index];
	}
	size_t first_target = mir->target_count;
	for (size_t index = 0; index < target_count; ++index)
		mir->targets[mir->target_count++] = targets[index];
	mir_id instruction_id = (mir_id)mir->instruction_count++;
	if (produces_value) result = (mir_value_id)mir->value_count++;
	mir->instructions[instruction_id] = (struct mir_instruction){
		.id = instruction_id,
		.block_id = block->id,
		.opcode = opcode,
		.result = result,
		.type_id = type_id,
		.symbol_id = symbol_id,
		.source_expression_id = source_expression_id,
		.operation = operation,
		.immediate = immediate,
		.first_operand = first_operand,
		.operand_count = operand_count,
		.first_target = first_target,
		.target_count = target_count,
		.location = location,
	};
	if (!block->has_instructions) {
		block->first_instruction = instruction_id;
		block->has_instructions = true;
	}
	++block->instruction_count;
	if (produces_value)
		mir->values[result] = (struct mir_value){
			.id = result, .type_id = type_id, .definition = instruction_id,
			.first_use = MIR_USE_NONE,
		};
	if (opcode == MIR_BRANCH || opcode == MIR_COND_BRANCH
			|| opcode == MIR_RETURN || opcode == MIR_UNREACHABLE) {
		block->terminated = true;
		block->successor_count = opcode == MIR_BRANCH ? 1
			: opcode == MIR_COND_BRANCH ? 2 : 0;
	}
	return result;
}

static bool
terminate_branch(struct mir_builder *builder, mir_id target,
	struct location location)
{
	return emit_instruction(builder, MIR_BRANCH, HIR_ID_NONE, HIR_ID_NONE,
		HIR_ID_NONE, 0, 0, NULL, 0, &target, 1, false, location)
		== MIR_VALUE_NONE && !builder->failed;
}

static bool
terminate_conditional(struct mir_builder *builder, mir_value_id condition,
	mir_id when_true, mir_id when_false, struct location location)
{
	mir_value_id operands[] = {condition};
	mir_id targets[] = {when_true, when_false};
	(void)emit_instruction(builder, MIR_COND_BRANCH, HIR_ID_NONE, HIR_ID_NONE,
		HIR_ID_NONE, 0, 0, operands, 1, targets, 2, false, location);
	return !builder->failed;
}

static bool
terminate_return(struct mir_builder *builder, mir_value_id value,
	struct location location)
{
	size_t count = value == MIR_VALUE_NONE ? 0 : 1;
	(void)emit_instruction(builder, MIR_RETURN, HIR_ID_NONE, HIR_ID_NONE,
		HIR_ID_NONE, 0, 0, count ? &value : NULL, count, NULL, 0, false,
		location);
	return !builder->failed;
}

static bool
terminate_unreachable(struct mir_builder *builder, struct location location)
{
	(void)emit_instruction(builder, MIR_UNREACHABLE, HIR_ID_NONE, HIR_ID_NONE,
		HIR_ID_NONE, 0, 0, NULL, 0, NULL, 0, false, location);
	return !builder->failed;
}

static const struct hir_expression *
hir_child(const struct hir_unit *hir, const struct hir_expression *expression,
	size_t index)
{
	if (!expression || index >= expression->child_count) return NULL;
	const struct hir_expression_edge *edge =
		&hir->expression_edges[expression->first_child + index];
	return edge->child < hir->expression_count
		? &hir->expressions[edge->child] : NULL;
}

static mir_value_id lower_expression(struct mir_builder *, hir_id);

static bool
scope_add_incoming(struct mir_builder *builder, struct mir_scope_frame *frame,
	mir_value_id value, mir_id predecessor)
{
	if (frame->incoming_count >= frame->incoming_capacity) {
		size_t next = frame->incoming_capacity ? frame->incoming_capacity * 2 : 4;
		if (next < frame->incoming_capacity
				|| next > SIZE_MAX / sizeof(*frame->values))
			return mir_error(builder, "MIR scope incoming list is too large");
		mir_value_id *values = xrealloc(frame->values,
			next * sizeof(*values));
		if (!values)
			return mir_error(builder, "out of memory while recording MIR yields");
		frame->values = values;
		mir_id *predecessors = xrealloc(frame->predecessors,
			next * sizeof(*predecessors));
		if (!predecessors)
			return mir_error(builder, "out of memory while recording MIR yield blocks");
		frame->predecessors = predecessors;
		frame->incoming_capacity = next;
	}
	frame->values[frame->incoming_count] = value;
	frame->predecessors[frame->incoming_count++] = predecessor;
	return true;
}

static void
emit_scope_lifetimes(struct mir_builder *builder, hir_id scope_id,
	enum mir_opcode opcode, struct location location)
{
	if (scope_id == HIR_ID_NONE) return;
	for (size_t index = 0; index < builder->mir->hir->symbol_count
			&& !builder->failed; ++index) {
		const struct hir_symbol *symbol = &builder->mir->hir->symbols[index];
		if (symbol->scope_id != scope_id || !symbol->binding
				|| symbol->binding->otype != O_BIND) continue;
		(void)emit_instruction(builder, opcode, symbol->type_id, symbol->id,
			HIR_ID_NONE, 0, 0, NULL, 0, NULL, 0, false, location);
	}
}

static mir_value_id
lower_compound(struct mir_builder *builder,
	const struct hir_expression *expression)
{
	const struct scope *scope = expression->checked->compound.scope;
	mir_id end_block = new_block(builder, false);
	if (builder->failed) return MIR_VALUE_NONE;
	struct mir_scope_frame frame = {
		.scope = scope,
		.end_block = end_block,
		.previous = builder->scopes,
	};
	builder->scopes = &frame;
	emit_scope_lifetimes(builder, expression->scope_id, MIR_LIFETIME_START,
		expression->location);
	mir_value_id last = MIR_VALUE_NONE;
	for (size_t index = 0; index < expression->child_count; ++index) {
		const struct hir_expression *child = hir_child(builder->mir->hir,
			expression, index);
		if (child) last = lower_expression(builder, child->id);
		if (builder->failed || current_block(builder)->terminated) break;
	}
	if (!builder->failed && !current_block(builder)->terminated)
		(void)terminate_branch(builder, end_block, expression->location);
	builder->scopes = frame.previous;
	builder->current_block = end_block;
	if (builder->failed) goto cleanup;
	emit_scope_lifetimes(builder, expression->scope_id, MIR_LIFETIME_END,
		expression->location);
	if (builder->failed) goto cleanup;
	bool produces_value = expression->type_id != HIR_ID_NONE
		&& builder->mir->hir->types[expression->type_id].canonical->size != 0;
	if (!produces_value) {
		free(frame.values);
		free(frame.predecessors);
		return MIR_VALUE_NONE;
	}
	if (!frame.incoming_count) {
		(void)terminate_unreachable(builder, expression->location);
		goto cleanup;
	}
	last = emit_instruction(builder, MIR_PHI, expression->type_id,
		HIR_ID_NONE, expression->id, 0, 0, frame.values,
		frame.incoming_count, frame.predecessors, frame.incoming_count, true,
		expression->location);
cleanup:
	free(frame.values);
	free(frame.predecessors);
	return builder->failed ? MIR_VALUE_NONE : last;
}

static mir_value_id
lower_yield(struct mir_builder *builder,
	const struct hir_expression *expression)
{
	const struct expression_control *control = &expression->checked->control;
	struct mir_scope_frame *frame = builder->scopes;
	while (frame && frame->scope != control->scope) frame = frame->previous;
	if (!frame) {
		mir_error(builder, "MIR yield has no matching compound scope");
		return MIR_VALUE_NONE;
	}
	const struct hir_expression *value_expression =
		hir_child(builder->mir->hir, expression, 0);
	mir_value_id value = value_expression
		? lower_expression(builder, value_expression->id) : MIR_VALUE_NONE;
	if (builder->failed) return MIR_VALUE_NONE;
	if (current_block(builder)->terminated) return MIR_VALUE_NONE;
	if (!scope_add_incoming(builder, frame, value, builder->current_block))
		return MIR_VALUE_NONE;
	(void)terminate_branch(builder, frame->end_block, expression->location);
	return MIR_VALUE_NONE;
}

static mir_value_id
lower_binding(struct mir_builder *builder,
	const struct hir_expression *expression)
{
	const struct expression_binding *binding = &expression->checked->binding;
	for (; binding && !builder->failed; binding = binding->next) {
		const struct scope_object *object = binding->object;
		if (object) {
			hir_id symbol = hir_symbol_id_for_object(builder->mir->hir, object);
			hir_id type_id = symbol == HIR_ID_NONE ? HIR_ID_NONE
				: builder->mir->hir->symbols[symbol].type_id;
			(void)emit_instruction(builder, MIR_ALLOC, type_id, symbol,
				expression->id, 0, 0, NULL, 0, NULL, 0, false,
				object->loc);
			if (binding->initializer) {
				hir_id initializer_id = hir_expression_id_for_expression(
					builder->mir->hir, binding->initializer);
				if (initializer_id == HIR_ID_NONE) {
					mir_error(builder,
						"MIR binding initializer is absent from HIR");
					break;
				}
				mir_value_id initializer = lower_expression(builder,
					initializer_id);
				if (builder->failed || current_block(builder)->terminated)
					break;
				if (initializer != MIR_VALUE_NONE)
					(void)emit_instruction(builder, MIR_STORE, type_id, symbol,
						expression->id, 0, 0, &initializer, 1, NULL, 0, false,
						object->loc);
			}
		}
		for (const struct binding_unpack *item = binding->unpack;
				item && !builder->failed; item = item->next) {
			if (!item->object) continue;
			hir_id symbol = hir_symbol_id_for_object(builder->mir->hir,
				item->object);
			hir_id type_id = symbol == HIR_ID_NONE ? HIR_ID_NONE
				: builder->mir->hir->symbols[symbol].type_id;
			(void)emit_instruction(builder, MIR_ALLOC, type_id, symbol,
				expression->id, 0, (int64_t)item->offset, NULL, 0, NULL, 0,
				false, item->object->loc);
		}
	}
	return MIR_VALUE_NONE;
}

static mir_value_id
lower_assignment(struct mir_builder *builder,
	const struct hir_expression *expression)
{
	const struct expression *checked = expression->checked;
	const struct expression *target = checked->assign.object;
	const struct expression *source = checked->assign.value;
	if (!target || !source) {
		mir_error(builder, "MIR assignment is missing an operand");
		return MIR_VALUE_NONE;
	}
	hir_id target_id = hir_expression_id_for_expression(builder->mir->hir,
		target);
	hir_id source_id = hir_expression_id_for_expression(builder->mir->hir,
		source);
	const struct hir_expression *target_hir = target_id == HIR_ID_NONE ? NULL
		: &builder->mir->hir->expressions[target_id];
	if (!target_hir) {
		mir_error(builder, "MIR assignment target is absent from HIR");
		return MIR_VALUE_NONE;
	}
	if (source_id == HIR_ID_NONE) {
		mir_error(builder, "MIR assignment value is absent from HIR");
		return MIR_VALUE_NONE;
	}
	mir_value_id destination = MIR_VALUE_NONE;
	if (target->type != EXPR_ACCESS
			|| target->access.type != ACCESS_IDENTIFIER)
		destination = lower_expression(builder, target_id);
	mir_value_id value = lower_expression(builder, source_id);
	if (builder->failed || current_block(builder)->terminated)
		return MIR_VALUE_NONE;
	mir_value_id operands[2];
	size_t operand_count = 0;
	if (destination != MIR_VALUE_NONE) operands[operand_count++] = destination;
	if (value != MIR_VALUE_NONE) operands[operand_count++] = value;
	hir_id symbol = target_hir->symbol_id;
	(void)emit_instruction(builder, MIR_STORE, expression->type_id, symbol,
		expression->id, checked->assign.op, 0, operands, operand_count,
		NULL, 0, false, expression->location);
	return MIR_VALUE_NONE;
}

static mir_value_id
lower_if(struct mir_builder *builder, const struct hir_expression *expression)
{
	const struct hir_expression *condition_expression =
		hir_child(builder->mir->hir, expression, 0);
	if (!condition_expression) {
		mir_error(builder, "MIR conditional has no condition expression");
		return MIR_VALUE_NONE;
	}
	mir_value_id condition = lower_expression(builder,
		condition_expression->id);
	if (builder->failed || condition == MIR_VALUE_NONE) return MIR_VALUE_NONE;
	mir_id true_block = new_block(builder, false);
	mir_id false_block = new_block(builder, false);
	mir_id merge_block = new_block(builder, false);
	if (builder->failed) return MIR_VALUE_NONE;
	if (!terminate_conditional(builder, condition, true_block, false_block,
			expression->location)) return MIR_VALUE_NONE;
	mir_value_id incoming_values[2];
	mir_id incoming_blocks[2];
	size_t incoming_count = 0;
	builder->current_block = true_block;
	const struct hir_expression *true_expression =
		hir_child(builder->mir->hir, expression, 1);
	mir_value_id true_value = true_expression
		? lower_expression(builder, true_expression->id) : MIR_VALUE_NONE;
	if (builder->failed) return MIR_VALUE_NONE;
	if (!current_block(builder)->terminated) {
		incoming_blocks[incoming_count] = builder->current_block;
		incoming_values[incoming_count++] = true_value;
		if (!terminate_branch(builder, merge_block, expression->location))
			return MIR_VALUE_NONE;
	}
	builder->current_block = false_block;
	const struct hir_expression *false_expression =
		hir_child(builder->mir->hir, expression, 2);
	mir_value_id false_value = false_expression
		? lower_expression(builder, false_expression->id) : MIR_VALUE_NONE;
	if (builder->failed) return MIR_VALUE_NONE;
	if (!current_block(builder)->terminated) {
		incoming_blocks[incoming_count] = builder->current_block;
		incoming_values[incoming_count++] = false_value;
		if (!terminate_branch(builder, merge_block, expression->location))
			return MIR_VALUE_NONE;
	}
	builder->current_block = merge_block;
	if (!incoming_count) {
		(void)terminate_unreachable(builder, expression->location);
		return MIR_VALUE_NONE;
	}
	bool produces_value = expression->type_id != HIR_ID_NONE
		&& builder->mir->hir->types[expression->type_id].canonical->size != 0
		&& builder->mir->hir->types[expression->type_id].canonical->storage
			!= STORAGE_NEVER;
	if (!produces_value) return MIR_VALUE_NONE;
	for (size_t index = 0; index < incoming_count; ++index)
		if (incoming_values[index] == MIR_VALUE_NONE) {
			mir_error(builder,
				"value-producing MIR branch reaches its merge without a value");
			return MIR_VALUE_NONE;
		}
	return emit_instruction(builder, MIR_PHI, expression->type_id,
		HIR_ID_NONE, expression->id, 0, 0, incoming_values, incoming_count,
		incoming_blocks, incoming_count, true, expression->location);
}

static mir_value_id
lower_short_circuit(struct mir_builder *builder,
	const struct hir_expression *expression)
{
	const struct hir_expression *left_expression =
		hir_child(builder->mir->hir, expression, 0);
	const struct hir_expression *right_expression =
		hir_child(builder->mir->hir, expression, 1);
	if (!left_expression || !right_expression) {
		mir_error(builder, "MIR short-circuit operation has missing operands");
		return MIR_VALUE_NONE;
	}
	mir_value_id left = lower_expression(builder, left_expression->id);
	if (builder->failed || left == MIR_VALUE_NONE) return MIR_VALUE_NONE;
	mir_id origin = builder->current_block;
	mir_id right_block = new_block(builder, false);
	mir_id merge_block = new_block(builder, false);
	bool is_and = expression->checked->binarithm.op == BIN_LAND;
	mir_id true_target = is_and ? right_block : merge_block;
	mir_id false_target = is_and ? merge_block : right_block;
	mir_value_id shortcut = emit_instruction(builder, MIR_CONSTANT,
		expression->type_id, HIR_ID_NONE, HIR_ID_NONE, 0,
		is_and ? 0 : 1, NULL, 0, NULL, 0, true, expression->location);
	if (builder->failed || !terminate_conditional(builder, left, true_target,
			false_target, expression->location)) return MIR_VALUE_NONE;
	builder->current_block = right_block;
	mir_value_id right = lower_expression(builder, right_expression->id);
	if (builder->failed) return MIR_VALUE_NONE;
	mir_id right_end = builder->current_block;
	bool right_reaches_merge = !current_block(builder)->terminated;
	if (right_reaches_merge
			&& !terminate_branch(builder, merge_block, expression->location))
		return MIR_VALUE_NONE;
	builder->current_block = merge_block;
	mir_value_id incoming[] = {shortcut, right};
	mir_id predecessors[] = {origin, right_end};
	return emit_instruction(builder, MIR_PHI, expression->type_id, HIR_ID_NONE,
		expression->id, 0, 0, incoming, right_reaches_merge ? 2 : 1,
		predecessors, right_reaches_merge ? 2 : 1, true,
		expression->location);
}

static mir_value_id
lower_for(struct mir_builder *builder, const struct hir_expression *expression)
{
	const struct expression_for *loop = &expression->checked->_for;
	if (loop->kind != FOR_ACCUMULATOR) {
		return emit_instruction(builder, MIR_HIR_VALUE, expression->type_id,
			expression->symbol_id, expression->id,
			expression->checked->type, 0,
			NULL, 0, NULL, 0, expression->type_id != HIR_ID_NONE
				&& builder->mir->hir->types[expression->type_id].canonical->size != 0,
			expression->location);
	}
	if (!loop->cond || !loop->body) {
		mir_error(builder, "MIR accumulator loop lacks a condition or body");
		return MIR_VALUE_NONE;
	}
	emit_scope_lifetimes(builder, expression->scope_id,
		MIR_LIFETIME_START, expression->location);
	if (loop->bindings) {
		hir_id bindings = hir_expression_id_for_expression(builder->mir->hir,
			loop->bindings);
		if (bindings != HIR_ID_NONE) (void)lower_expression(builder, bindings);
		if (builder->failed) return MIR_VALUE_NONE;
	}
	mir_id condition_block = new_block(builder, true);
	mir_id body_block = new_block(builder, false);
	mir_id continue_block = new_block(builder, false);
	mir_id normal_exit = new_block(builder, false);
	mir_id merge_block = new_block(builder, false);
	if (builder->failed
			|| !terminate_branch(builder, condition_block, expression->location))
		return MIR_VALUE_NONE;
	struct mir_loop_frame frame = {
		.scope = loop->scope,
		.break_block = merge_block,
		.continue_block = continue_block,
		.previous = builder->loops,
	};
	builder->loops = &frame;
	builder->current_block = condition_block;
	mir_value_id condition;
	if (loop->cond) {
		condition = lower_expression(builder,
			hir_expression_id_for_expression(builder->mir->hir, loop->cond));
	} else {
		condition = emit_instruction(builder, MIR_CONSTANT, expression->type_id,
			HIR_ID_NONE, HIR_ID_NONE, 0, 1, NULL, 0, NULL, 0, true,
			expression->location);
	}
	if (builder->failed || condition == MIR_VALUE_NONE) return MIR_VALUE_NONE;
	if (!terminate_conditional(builder, condition, body_block, normal_exit,
			expression->location)) return MIR_VALUE_NONE;
	builder->current_block = body_block;
	if (loop->body) {
		mir_value_id ignored = lower_expression(builder,
			hir_expression_id_for_expression(builder->mir->hir, loop->body));
		(void)ignored;
	}
	if (builder->failed) return MIR_VALUE_NONE;
	if (!current_block(builder)->terminated
			&& !terminate_branch(builder, continue_block, expression->location))
		return MIR_VALUE_NONE;
	builder->current_block = continue_block;
	if (loop->afterthought) {
		mir_value_id ignored = lower_expression(builder,
			hir_expression_id_for_expression(builder->mir->hir,
				loop->afterthought));
		(void)ignored;
	}
	if (builder->failed) return MIR_VALUE_NONE;
	if (!current_block(builder)->terminated
			&& !terminate_branch(builder, condition_block, expression->location))
		return MIR_VALUE_NONE;
	builder->current_block = normal_exit;
	bool normal_reaches_merge = false;
	if (loop->else_branch) {
		mir_value_id ignored = lower_expression(builder,
			hir_expression_id_for_expression(builder->mir->hir,
				loop->else_branch));
		(void)ignored;
	} else {
		(void)terminate_unreachable(builder, expression->location);
	}
	if (builder->failed) return MIR_VALUE_NONE;
	if (!current_block(builder)->terminated) {
		if (!terminate_branch(builder, merge_block, expression->location))
			return MIR_VALUE_NONE;
		normal_reaches_merge = true;
	}
	builder->loops = frame.previous;
	builder->current_block = merge_block;
	emit_scope_lifetimes(builder, expression->scope_id, MIR_LIFETIME_END,
		expression->location);
	if (builder->mir->hir->types[expression->type_id].canonical->storage
			== STORAGE_NEVER || (!frame.has_break && !normal_reaches_merge))
		(void)terminate_unreachable(builder, expression->location);
	return MIR_VALUE_NONE;
}

static mir_value_id
lower_expression(struct mir_builder *builder, hir_id expression_id)
{
	if (builder->failed || expression_id >= builder->mir->hir->expression_count)
		return MIR_VALUE_NONE;
	const struct hir_expression *expression =
		&builder->mir->hir->expressions[expression_id];
	const struct expression *checked = expression->checked;
	if (current_block(builder)->terminated) return MIR_VALUE_NONE;
	if (checked->type == EXPR_COMPOUND)
		return lower_compound(builder, expression);
	if (checked->type == EXPR_IF) return lower_if(builder, expression);
	if (checked->type == EXPR_FOR) return lower_for(builder, expression);
	if (checked->type == EXPR_RETURN) {
		const struct hir_expression *value = hir_child(builder->mir->hir,
			expression, 0);
		mir_value_id result = value ? lower_expression(builder, value->id)
			: MIR_VALUE_NONE;
		if (!builder->failed && !current_block(builder)->terminated)
			(void)terminate_return(builder, result, expression->location);
		return MIR_VALUE_NONE;
	}
	if (checked->type == EXPR_BREAK || checked->type == EXPR_CONTINUE) {
		struct mir_loop_frame *frame = builder->loops;
		while (frame && frame->scope != checked->control.scope)
			frame = frame->previous;
		if (!frame) {
			mir_error(builder, "MIR loop control has no enclosing loop");
			return MIR_VALUE_NONE;
		}
		mir_id target = checked->type == EXPR_BREAK
			? frame->break_block : frame->continue_block;
		if (checked->type == EXPR_BREAK) frame->has_break = true;
		(void)terminate_branch(builder, target, expression->location);
		return MIR_VALUE_NONE;
	}
	if (checked->type == EXPR_YIELD) return lower_yield(builder, expression);
	if (checked->type == EXPR_BINARITHM
			&& (checked->binarithm.op == BIN_LAND
				|| checked->binarithm.op == BIN_LOR))
		return lower_short_circuit(builder, expression);
	if (checked->type == EXPR_BINDING || checked->type == EXPR_DEFINE)
		return lower_binding(builder, expression);
	if (checked->type == EXPR_ASSIGN)
		return lower_assignment(builder, expression);

	mir_value_id *operands = NULL;
	if (expression->child_count) {
		if (expression->child_count > SIZE_MAX / sizeof(*operands)
				|| !(operands = xcalloc(expression->child_count,
					sizeof(*operands)))) {
			mir_error(builder, "out of memory while lowering MIR operands");
			return MIR_VALUE_NONE;
		}
	}
	for (size_t index = 0; index < expression->child_count; ++index) {
		const struct hir_expression *child = hir_child(builder->mir->hir,
			expression, index);
		operands[index] = child ? lower_expression(builder, child->id)
			: MIR_VALUE_NONE;
		if (builder->failed || current_block(builder)->terminated) break;
	}
	if (builder->failed || current_block(builder)->terminated) {
		free(operands);
		return MIR_VALUE_NONE;
	}
	size_t compacted_count = 0;
	for (size_t index = 0; index < expression->child_count; ++index)
		if (operands[index] != MIR_VALUE_NONE)
			operands[compacted_count++] = operands[index];
	enum mir_opcode opcode = MIR_HIR_VALUE;
	int32_t operation = checked->type;
	bool produces_value = expression->type_id != HIR_ID_NONE
		&& builder->mir->hir->types[expression->type_id].canonical->size != 0;
	switch (checked->type) {
	case EXPR_ACCESS:
		if (checked->access.type == ACCESS_IDENTIFIER) {
			const struct scope_object *object = checked->access.object;
			if (object && (object->otype == O_BIND
					|| (object->otype == O_DECL && object->idecl
						&& object->idecl->type == IDECL_DECL
						&& object->idecl->decl.decl_type == ADECL_GLOBAL)))
				opcode = MIR_LOAD;
			else if (object && object->otype == O_CONST)
				opcode = MIR_CONSTANT;
			else opcode = MIR_SYMBOL;
		} else opcode = MIR_MEMORY;
		break;
	case EXPR_ASSIGN:
		opcode = MIR_STORE;
		produces_value = false;
		break;
	case EXPR_BINARITHM: opcode = MIR_BINARY; operation = checked->binarithm.op; break;
	case EXPR_BINDING:
	case EXPR_DEFINE:
		break;
	case EXPR_CALL: opcode = MIR_CALL; break;
	case EXPR_CAST: opcode = MIR_CONVERT; operation = checked->cast.kind; break;
	case EXPR_LITERAL: opcode = MIR_CONSTANT; break;
	case EXPR_STRUCT:
	case EXPR_TUPLE: opcode = MIR_AGGREGATE; break;
	case EXPR_UNARITHM: opcode = MIR_UNARY; operation = checked->unarithm.op; break;
	case EXPR_OUTPUT: opcode = MIR_OUTPUT; produces_value = false; break;
	case EXPR_VAARG:
	case EXPR_VAEND:
	case EXPR_VASTART: opcode = MIR_MEMORY; break;
	case EXPR_YIELD:
	case EXPR_UNDEFINED: opcode = MIR_HIR_VALUE; break;
	case EXPR_COMPOUND:
	case EXPR_BREAK:
	case EXPR_CONTINUE:
	case EXPR_FOR:
	case EXPR_IF:
	case EXPR_RETURN:
		break;
	}
	hir_id symbol_id = expression->symbol_id;
	if (checked->type == EXPR_CALL && symbol_id == HIR_ID_NONE) {
		const struct hir_expression *callee = hir_child(builder->mir->hir,
			expression, 0);
		if (callee) symbol_id = callee->symbol_id;
	}
	mir_value_id result = emit_instruction(builder, opcode, expression->type_id,
		symbol_id, expression->id, operation, 0, operands, compacted_count,
		NULL, 0, produces_value, expression->location);
	free(operands);
	return result;
}

static bool
append_function(struct mir_builder *builder, const struct hir_declaration *decl)
{
	struct mir_unit *mir = builder->mir;
	if (mir->function_count >= MIR_ID_NONE
			|| !reserve((void **)&mir->functions, &mir->function_capacity,
				mir->function_count + 1, sizeof(*mir->functions)))
		return mir_error(builder, "out of memory while creating MIR functions");
	mir_id function_id = (mir_id)mir->function_count++;
	mir->functions[function_id] = (struct mir_function){
		.id = function_id,
		.declaration_id = decl->id,
		.type_id = decl->type_id,
		.first_block = mir->block_count,
	};
	builder->function = &mir->functions[function_id];
	builder->current_block = new_block(builder, false);
	if (builder->failed) return false;
	builder->function->entry_block = builder->current_block;
	const struct declaration *checked = decl->checked;
	if (checked->decl_type == DECL_FUNC && checked->func.scope) {
		int32_t parameter_index = 0;
		for (const struct scope_object *object = checked->func.scope->objects;
				object && !builder->failed; object = object->lnext) {
			if (object->otype != O_BIND) continue;
			hir_id symbol = hir_symbol_id_for_object(mir->hir, object);
			hir_id type_id = symbol == HIR_ID_NONE ? HIR_ID_NONE
				: mir->hir->symbols[symbol].type_id;
			mir_value_id parameter = emit_instruction(builder, MIR_PARAMETER,
				type_id, symbol,
				HIR_ID_NONE, parameter_index++, 0, NULL, 0, NULL, 0, true,
				object->loc);
			if (!(object->flags & SO_IMMUTABLE)) {
				(void)emit_instruction(builder, MIR_ALLOC, type_id, symbol,
					HIR_ID_NONE, 0, 0, NULL, 0, NULL, 0, false, object->loc);
				(void)emit_instruction(builder, MIR_STORE, type_id, symbol,
					HIR_ID_NONE, 0, 0, &parameter, 1, NULL, 0, false,
					object->loc);
			}
		}
	}
	if (!builder->failed && decl->body_expression_id != HIR_ID_NONE) {
		mir_value_id result = lower_expression(builder, decl->body_expression_id);
		if (!builder->failed && !current_block(builder)->terminated)
			(void)terminate_return(builder, result, decl->location);
	}
	if (!builder->failed && !current_block(builder)->terminated)
		(void)terminate_return(builder, MIR_VALUE_NONE, decl->location);
	return !builder->failed;
}

static bool
build_predecessors_and_reachability(struct mir_builder *builder)
{
	struct mir_unit *mir = builder->mir;
	size_t total = 0;
	for (size_t index = 0; index < mir->block_count; ++index) {
		struct mir_block *block = &mir->blocks[index];
		if (!block->instruction_count || !block->terminated)
			return mir_error(builder, "MIR block is missing its terminator");
		const struct mir_instruction *terminator =
			&mir->instructions[block->first_instruction
				+ block->instruction_count - 1];
		if (terminator->target_count != block->successor_count)
			return mir_error(builder,
				"MIR terminator disagrees with its successor count");
		if (terminator->target_count > SIZE_MAX - total)
			return mir_error(builder, "MIR control-flow graph is too large");
		total += terminator->target_count;
	}
	size_t *counts = xcalloc(mir->block_count ? mir->block_count : 1,
		sizeof(*counts));
	if (!counts) return mir_error(builder,
		"out of memory while indexing MIR predecessors");
	for (size_t index = 0; index < mir->instruction_count; ++index) {
		const struct mir_instruction *instruction = &mir->instructions[index];
		if (instruction->opcode != MIR_BRANCH
				&& instruction->opcode != MIR_COND_BRANCH) continue;
		for (size_t target_index = 0; target_index < instruction->target_count;
				++target_index) {
			mir_id target = mir->targets[instruction->first_target + target_index];
			if (target >= mir->block_count) {
				free(counts);
				return mir_error(builder, "MIR branch targets a missing block");
			}
			++counts[target];
		}
	}
	if (total > SIZE_MAX / sizeof(*mir->predecessors)) {
		free(counts);
		return mir_error(builder, "MIR predecessor index is too large");
	}
	mir->predecessors = total
		? xcalloc(total, sizeof(*mir->predecessors)) : NULL;
	if (total && !mir->predecessors) {
		free(counts);
		return mir_error(builder, "out of memory while storing MIR predecessors");
	}
	mir->predecessor_count = total;
	size_t offset = 0;
	for (size_t index = 0; index < mir->block_count; ++index) {
		mir->blocks[index].first_predecessor = offset;
		mir->blocks[index].predecessor_count = counts[index];
		offset += counts[index];
		counts[index] = 0;
	}
	for (size_t index = 0; index < mir->instruction_count; ++index) {
		const struct mir_instruction *instruction = &mir->instructions[index];
		if (instruction->opcode != MIR_BRANCH
				&& instruction->opcode != MIR_COND_BRANCH) continue;
		for (size_t target_index = 0; target_index < instruction->target_count;
				++target_index) {
			mir_id target = mir->targets[instruction->first_target + target_index];
			struct mir_block *destination = &mir->blocks[target];
			mir->predecessors[destination->first_predecessor + counts[target]++] =
				instruction->block_id;
		}
	}
	free(counts);
	for (size_t function_index = 0; function_index < mir->function_count;
			++function_index) {
		const struct mir_function *function = &mir->functions[function_index];
		if (!function->block_count || function->first_block > mir->block_count
				|| function->block_count > mir->block_count - function->first_block
				|| function->entry_block < function->first_block
				|| function->entry_block >= function->first_block
					+ function->block_count)
			return mir_error(builder,
				"MIR function has no valid entry block");
		mir_id *queue = function->block_count
			? xcalloc(function->block_count, sizeof(*queue)) : NULL;
		if (function->block_count && !queue)
			return mir_error(builder,
				"out of memory while computing MIR reachability");
		size_t head = 0, tail = 0;
		queue[tail++] = function->entry_block;
		mir->blocks[function->entry_block].reachable = true;
		while (head < tail) {
			mir_id block_id = queue[head++];
			const struct mir_block *block = &mir->blocks[block_id];
			if (!block->instruction_count) continue;
			const struct mir_instruction *terminator =
				&mir->instructions[block->first_instruction
					+ block->instruction_count - 1];
			if (terminator->opcode != MIR_BRANCH
					&& terminator->opcode != MIR_COND_BRANCH) continue;
			for (size_t index = 0; index < terminator->target_count; ++index) {
				mir_id target = mir->targets[terminator->first_target + index];
				if (target < function->first_block
						|| target >= function->first_block + function->block_count) {
					free(queue);
					return mir_error(builder,
						"MIR branch crosses a function boundary");
				}
				if (!mir->blocks[target].reachable) {
					mir->blocks[target].reachable = true;
					queue[tail++] = target;
				}
			}
		}
		free(queue);
	}
	return true;
}

static bool
block_has_predecessor(const struct mir_unit *mir, const struct mir_block *block,
	mir_id predecessor)
{
	for (size_t index = 0; index < block->predecessor_count; ++index)
		if (mir->predecessors[block->first_predecessor + index] == predecessor)
			return true;
	return false;
}

static bool
block_has_successor(const struct mir_unit *mir, mir_id block_id, mir_id target)
{
	const struct mir_block *block = &mir->blocks[block_id];
	if (!block->instruction_count) return false;
	const struct mir_instruction *terminator =
		&mir->instructions[block->first_instruction + block->instruction_count - 1];
	if (terminator->opcode != MIR_BRANCH && terminator->opcode != MIR_COND_BRANCH)
		return false;
	for (size_t index = 0; index < terminator->target_count; ++index)
		if (mir->targets[terminator->first_target + index] == target) return true;
	return false;
}

bool
mir_validate(const struct mir_unit *mir, char *error, size_t error_size)
{
	const char *problem = NULL;
	if (!mir || !mir->hir) problem = "MIR has no source HIR snapshot";
	else if ((mir->function_count && !mir->functions)
			|| (mir->block_count && !mir->blocks)
			|| (mir->instruction_count && !mir->instructions)
			|| (mir->value_count && !mir->values)
			|| (mir->operand_count && !mir->operands)
			|| (mir->target_count && !mir->targets)
			|| (mir->predecessor_count && !mir->predecessors)
			|| (mir->use_count && !mir->uses))
		problem = "MIR storage is missing for a non-empty index";
	for (size_t index = 0; mir && !problem && index < mir->function_count;
			++index) {
		const struct mir_function *function = &mir->functions[index];
		if (function->id != index || function->declaration_id
				>= mir->hir->declaration_count
				|| function->entry_block >= mir->block_count
				|| function->first_block > mir->block_count
				|| function->block_count > mir->block_count - function->first_block)
			problem = "MIR function range or declaration reference is invalid";
		else if (function->entry_block < function->first_block
				|| function->entry_block >= function->first_block
					+ function->block_count)
			problem = "MIR entry block is outside its function";
		else {
			for (size_t block_index = function->first_block;
					block_index < function->first_block + function->block_count;
					++block_index)
				if (mir->blocks[block_index].function_id != function->id) {
					problem = "MIR function range contains a foreign block";
					break;
				}
		}
	}
	for (size_t index = 0; mir && !problem && index < mir->block_count; ++index) {
		const struct mir_block *block = &mir->blocks[index];
		if (block->id != index || block->function_id >= mir->function_count
				|| block->first_instruction > mir->instruction_count
				|| block->instruction_count > mir->instruction_count
					- block->first_instruction
				|| block->first_predecessor > mir->predecessor_count
				|| block->predecessor_count > mir->predecessor_count
					- block->first_predecessor)
			problem = "MIR block range or CFG index is invalid";
		else if (!block->instruction_count || !block->terminated)
			problem = "MIR basic block has no terminator";
		else {
			for (size_t instruction_index = 0;
					instruction_index < block->instruction_count;
					++instruction_index) {
				const struct mir_instruction *instruction =
					&mir->instructions[block->first_instruction
						+ instruction_index];
				if (instruction->block_id != block->id) {
					problem = "MIR block range contains a foreign instruction";
					break;
				}
				bool is_final = instruction_index + 1 == block->instruction_count;
				bool is_terminator = instruction->opcode == MIR_BRANCH
					|| instruction->opcode == MIR_COND_BRANCH
					|| instruction->opcode == MIR_RETURN
					|| instruction->opcode == MIR_UNREACHABLE;
				if (is_terminator != is_final) {
					problem = "MIR block has an early or missing terminator";
					break;
				}
			}
			const struct mir_instruction *last =
				&mir->instructions[block->first_instruction
					+ block->instruction_count - 1];
			if (last->block_id != block->id
					|| (last->opcode != MIR_BRANCH
						&& last->opcode != MIR_COND_BRANCH
						&& last->opcode != MIR_RETURN
						&& last->opcode != MIR_UNREACHABLE))
				problem = "MIR terminator is missing or is not the final instruction";
		}
	}
	for (size_t index = 0; mir && !problem && index < mir->instruction_count;
			++index) {
		const struct mir_instruction *instruction = &mir->instructions[index];
		if (instruction->id != index || instruction->block_id >= mir->block_count
				|| instruction->first_operand > mir->operand_count
				|| instruction->operand_count > mir->operand_count
					- instruction->first_operand
				|| instruction->first_target > mir->target_count
				|| instruction->target_count > mir->target_count
					- instruction->first_target
				|| (instruction->type_id != HIR_ID_NONE
					&& instruction->type_id >= mir->hir->type_count)
				|| (instruction->symbol_id != HIR_ID_NONE
					&& instruction->symbol_id >= mir->hir->symbol_count)
				|| (instruction->source_expression_id != HIR_ID_NONE
					&& instruction->source_expression_id
						>= mir->hir->expression_count)) {
			problem = "MIR instruction has an invalid source or operand range";
			continue;
		}
		for (size_t operand = 0; operand < instruction->operand_count; ++operand)
			if (mir->operands[instruction->first_operand + operand]
					>= mir->value_count) {
				problem = "MIR instruction uses a missing temporary";
				break;
			}
		if (instruction->result != MIR_VALUE_NONE
				&& (instruction->result >= mir->value_count
					|| mir->values[instruction->result].definition != instruction->id
					|| mir->values[instruction->result].type_id != instruction->type_id))
			problem = "MIR instruction definition does not match its temporary";
		if ((instruction->opcode == MIR_BRANCH && instruction->target_count != 1)
				|| (instruction->opcode == MIR_COND_BRANCH
					&& (instruction->target_count != 2
						|| instruction->operand_count != 1)))
			problem = "MIR branch has an invalid target or condition count";
		if (instruction->opcode == MIR_PHI
				&& instruction->target_count != instruction->operand_count)
			problem = "MIR PHI incoming values and predecessor blocks disagree";
		for (size_t target_index = 0; !problem
				&& target_index < instruction->target_count; ++target_index) {
			mir_id target = mir->targets[instruction->first_target + target_index];
			if (target >= mir->block_count) {
				problem = "MIR instruction targets a missing basic block";
				break;
			}
			if (instruction->opcode == MIR_BRANCH
					|| instruction->opcode == MIR_COND_BRANCH) {
				if (mir->blocks[target].function_id
						!= mir->blocks[instruction->block_id].function_id)
					problem = "MIR branch crosses function boundaries";
				else if (!block_has_predecessor(mir, &mir->blocks[target],
						instruction->block_id))
					problem = "MIR branch is missing from its successor predecessors";
			} else if (instruction->opcode == MIR_PHI) {
				const struct mir_block *block =
					&mir->blocks[instruction->block_id];
				bool is_predecessor = false;
				for (size_t pred = 0; pred < block->predecessor_count; ++pred)
					if (mir->predecessors[block->first_predecessor + pred] == target)
						is_predecessor = true;
				if (!is_predecessor)
					problem = "MIR PHI input is not a predecessor of its block";
			}
		}
	}
	size_t indexed_uses = 0;
	for (size_t index = 0; mir && !problem && index < mir->value_count; ++index) {
		const struct mir_value *value = &mir->values[index];
		if (value->id != index || value->definition >= mir->instruction_count
				|| (value->type_id != HIR_ID_NONE
					&& value->type_id >= mir->hir->type_count))
			problem = "MIR temporary definition or type is invalid";
		else if (mir->instructions[value->definition].result != value->id)
			problem = "MIR temporary is not named by its definition";
		else {
			size_t use_id = value->first_use;
			size_t traversed = 0;
			while (use_id != MIR_USE_NONE) {
				if (use_id >= mir->use_count || traversed >= mir->use_count
						|| mir->uses[use_id].value != value->id) {
					problem = "MIR temporary has a malformed def-use chain";
					break;
				}
				++traversed;
				use_id = mir->uses[use_id].next_for_value;
			}
			if (!problem && traversed != value->use_count)
				problem = "MIR temporary use count disagrees with its def-use chain";
			if (!problem && value->use_count > SIZE_MAX - indexed_uses)
				problem = "MIR def-use index is too large";
			if (!problem) indexed_uses += value->use_count;
		}
	}
	if (mir && !problem && indexed_uses != mir->use_count)
		problem = "MIR def-use chains do not cover every use";
	for (size_t index = 0; mir && !problem && index < mir->use_count; ++index) {
		if (mir->uses[index].value >= mir->value_count
				|| mir->uses[index].instruction >= mir->instruction_count) {
			problem = "MIR def-use edge references a missing node";
			continue;
		}
		const struct mir_instruction *user =
			&mir->instructions[mir->uses[index].instruction];
		if (mir->values[mir->uses[index].value].definition >= user->id) {
			problem = "MIR temporary is used before its definition";
			continue;
		}
		bool present = false;
		for (size_t operand = 0; operand < user->operand_count; ++operand)
			if (mir->operands[user->first_operand + operand]
					== mir->uses[index].value) present = true;
		if (!present) problem = "MIR def-use edge is absent from its instruction";
	}
	for (size_t index = 0; mir && !problem && index < mir->block_count; ++index) {
		const struct mir_block *block = &mir->blocks[index];
		for (size_t predecessor = 0; predecessor < block->predecessor_count;
				++predecessor) {
			mir_id from = mir->predecessors[block->first_predecessor + predecessor];
			if (from >= mir->block_count
					|| mir->blocks[from].function_id != block->function_id
					|| !block_has_successor(mir, from, block->id)) {
				problem = "MIR predecessor index is not reciprocal";
				break;
			}
		}
	}
	if (problem) {
		if (error && error_size) (void)snprintf(error, error_size, "%s", problem);
		return false;
	}
	return true;
}

bool
mir_build(struct mir_unit *mir, const struct hir_unit *hir,
	char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!mir) {
		if (error && error_size)
			(void)snprintf(error, error_size, "MIR output is null");
		return false;
	}
	memset(mir, 0, sizeof(*mir));
	if (!hir) {
		if (error && error_size)
			(void)snprintf(error, error_size, "MIR source HIR snapshot is null");
		return false;
	}
	if (!hir_validate(hir, error, error_size)) return false;
	mir->hir = hir;
	struct mir_builder builder = {
		.mir = mir, .current_block = MIR_ID_NONE,
		.error = error, .error_size = error_size,
	};
	for (size_t index = 0; index < hir->declaration_count && !builder.failed;
			++index) {
		const struct hir_declaration *declaration = &hir->declarations[index];
		if (declaration->checked->decl_type != DECL_FUNC
				|| declaration->body_expression_id == HIR_ID_NONE) continue;
		(void)append_function(&builder, declaration);
	}
	if (!builder.failed && !build_predecessors_and_reachability(&builder))
		builder.failed = true;
	if (!builder.failed && !mir_validate(mir, error, error_size))
		builder.failed = true;
	if (builder.failed) {
		if (error && error_size && !error[0])
			(void)snprintf(error, error_size, "MIR construction failed");
		mir_destroy(mir);
		return false;
	}
	return true;
}

void
mir_destroy(struct mir_unit *mir)
{
	if (!mir) return;
	free(mir->functions);
	free(mir->blocks);
	free(mir->instructions);
	free(mir->values);
	free(mir->operands);
	free(mir->targets);
	free(mir->predecessors);
	free(mir->uses);
	memset(mir, 0, sizeof(*mir));
}
