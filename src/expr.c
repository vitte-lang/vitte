// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "expr.h"
#include "types.h"
#include "util.h"

static void
destroy_expressions(struct expressions *expressions, bool embedded)
{
	while (expressions) {
		struct expressions *next = expressions->next;
		expr_destroy(expressions->expr);
		if (!embedded) {
			free(expressions);
		}
		embedded = false;
		expressions = next;
	}
}

static void
destroy_binding_unpack(struct binding_unpack *unpack)
{
	while (unpack) {
		struct binding_unpack *next = unpack->next;
		free(unpack);
		unpack = next;
	}
}

void
expr_destroy(struct expression *expr)
{
	if (!expr) {
		return;
	}
	switch (expr->type) {
	case EXPR_ACCESS:
		switch (expr->access.type) {
		case ACCESS_INDEX:
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			break;
		case ACCESS_FIELD:
			expr_destroy(expr->access._struct);
			break;
		case ACCESS_TUPLE:
			expr_destroy(expr->access.tuple);
			break;
		case ACCESS_IDENTIFIER:
			break;
		}
		break;
	case EXPR_ASSIGN:
		expr_destroy(expr->assign.object);
		expr_destroy(expr->assign.value);
		break;
	case EXPR_BINARITHM:
		expr_destroy(expr->binarithm.lvalue);
		expr_destroy(expr->binarithm.rvalue);
		break;
	case EXPR_BINDING: {
		struct expression_binding *binding = &expr->binding;
		bool embedded = true;
		while (binding) {
			struct expression_binding *next = binding->next;
			destroy_binding_unpack(binding->unpack);
			expr_destroy(binding->initializer);
			if (!embedded) {
				free(binding);
			}
			embedded = false;
			binding = next;
		}
		break;
	}
	case EXPR_BREAK:
	case EXPR_YIELD:
		expr_destroy(expr->control.value);
		break;
	case EXPR_CALL: {
		expr_destroy(expr->call.lvalue);
		struct call_argument *arg = expr->call.args;
		while (arg) {
			struct call_argument *next = arg->next;
			expr_destroy(arg->value);
			free(arg);
			arg = next;
		}
		break;
	}
	case EXPR_CAST:
		expr_destroy(expr->cast.value);
		break;
	case EXPR_COMPOUND:
		destroy_expressions(&expr->compound.exprs, true);
		break;
	case EXPR_CONTINUE:
		break;
	case EXPR_FOR:
		expr_destroy(expr->_for.bindings);
		expr_destroy(expr->_for.cond);
		expr_destroy(expr->_for.afterthought);
		expr_destroy(expr->_for.body);
		expr_destroy(expr->_for.else_branch);
		break;
	case EXPR_IF:
		expr_destroy(expr->_if.cond);
		expr_destroy(expr->_if.true_branch);
		expr_destroy(expr->_if.false_branch);
		break;
	case EXPR_LITERAL:
		if (!expr->literal.object && expr->result) {
			enum type_storage storage =
				type_dealias(NULL, expr->result)->storage;
			switch (storage) {
			case STORAGE_STRING:
				free(expr->literal.string.value);
				break;
			case STORAGE_ARRAY:
			case STORAGE_SLICE: {
				struct array_literal *item = expr->literal.array;
				while (item) {
					struct array_literal *next = item->next;
					expr_destroy(item->value);
					free(item);
					item = next;
				}
				break;
			}
			case STORAGE_STRUCT:
			case STORAGE_UNION: {
				struct struct_literal *item = expr->literal._struct;
				while (item) {
					struct struct_literal *next = item->next;
					expr_destroy(item->value);
					free(item);
					item = next;
				}
				break;
			}
			case STORAGE_TUPLE: {
				struct tuple_literal *item = expr->literal.tuple;
				while (item) {
					struct tuple_literal *next = item->next;
					expr_destroy(item->value);
					free(item);
					item = next;
				}
				break;
			}
			case STORAGE_TAGGED:
				expr_destroy(expr->literal.tagged.value);
				break;
			default:
				break;
			}
		}
		break;
	case EXPR_RETURN:
		expr_destroy(expr->_return.value);
		break;
	case EXPR_STRUCT: {
		struct expr_struct_field *field = expr->_struct.fields;
		while (field) {
			struct expr_struct_field *next = field->next;
			expr_destroy(field->value);
			free(field);
			field = next;
		}
		break;
	}
	case EXPR_TUPLE: {
		struct expression_tuple *item = &expr->tuple;
		bool embedded = true;
		while (item) {
			struct expression_tuple *next = item->next;
			expr_destroy(item->value);
			if (!embedded) {
				free(item);
			}
			embedded = false;
			item = next;
		}
		break;
	}
	case EXPR_UNARITHM:
		expr_destroy(expr->unarithm.operand);
		break;
	case EXPR_UNDEFINED:
		break;
	case EXPR_OUTPUT:
		expr_destroy(expr->output.value);
		break;
	case EXPR_VAARG:
		expr_destroy(expr->vaarg.ap);
		break;
	case EXPR_VAEND:
	case EXPR_VASTART:
	case EXPR_DEFINE:
		break;
	}
	free(expr);
}

uint32_t
expr_hash(const struct expression *expr)
{
	assert(expr && expr->type == EXPR_LITERAL);

	uint32_t hash = FNV1A_INIT;
	hash = fnv1a_u32(hash, type_hash(expr->result));
	// Add the storage a second time so that void and null expressions have
	// different hashes than their types.
	hash = fnv1a_u32(hash, expr->result->storage);

	enum type_storage storage = type_dealias(NULL, expr->result)->storage;

	switch (storage) {
	case STORAGE_DONE:
	case STORAGE_INVALID:
	case STORAGE_NOMEM:
	case STORAGE_NULL:
	case STORAGE_VOID:
	case STORAGE_UNDEFINED:
		break;
	case STORAGE_BOOL:
		hash = fnv1a(hash, expr->literal.bval);
		break;
	case STORAGE_F32:
	case STORAGE_F64:
	case STORAGE_FCONST:
		// TODO Consider how to hash different NaNs.
		assert(!isnan(expr->literal.fval));
		hash = fnv1a_u64(hash, expr->literal.uval);
		break;
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
	case STORAGE_U8:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_UINTPTR:
	case STORAGE_SIZE:
	case STORAGE_ENUM:
	case STORAGE_ICONST:
	case STORAGE_POINTER:
		// All of these have been cast up to 8 bytes, so the reinterpret
		// cast to uval is correct.
		hash = fnv1a_u64(hash, expr->literal.uval);
		break;
	case STORAGE_RCONST:
	case STORAGE_RUNE:
		hash = fnv1a_u32(hash, expr->literal.rune);
		break;
	case STORAGE_STRING:
		for (size_t i = 0; i < expr->literal.string.len; i++) {
			hash = fnv1a(hash, expr->literal.string.value[i]);
		}
		break;
	case STORAGE_SLICE: // Slice literals are stored as arrays.
	case STORAGE_ARRAY:
		for (struct array_literal *al = expr->literal.array;
				al; al = al->next) {
			hash = fnv1a_u32(hash, expr_hash(al->value));
		}
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		for (struct struct_literal *sl = expr->literal._struct;
				sl; sl = sl->next) {
			hash = fnv1a_u32(hash, expr_hash(sl->value));
		}
		break;
	case STORAGE_TUPLE:
		for (struct tuple_literal *tl = expr->literal.tuple;
				tl; tl = tl->next) {
			hash = fnv1a_u64(hash, expr_hash(tl->value));
		}
		break;
	case STORAGE_TAGGED:
		hash = fnv1a_u32(hash, type_hash(expr->literal.tagged.tag));
		hash = fnv1a_u32(hash, expr_hash(expr->literal.tagged.value));
		break;
	case STORAGE_ERROR:
	case STORAGE_NEVER:
	case STORAGE_OPAQUE:
	case STORAGE_FUNCTION:
	case STORAGE_VALIST:
	case STORAGE_ALIAS: // handled above
		assert(0);
	}
	return hash;
}

bool
expr_equal(const struct expression *a, const struct expression *b)
{
	assert(a && a->type == EXPR_LITERAL);
	assert(b && b->type == EXPR_LITERAL);

	enum type_storage astor = type_dealias(NULL, a->result)->storage;
	enum type_storage bstor = type_dealias(NULL, b->result)->storage;
	if (astor != bstor) {
		return false;
	}

	switch (astor) {
	case STORAGE_DONE:
	case STORAGE_INVALID:
	case STORAGE_NOMEM:
	case STORAGE_NULL:
	case STORAGE_VOID:
	case STORAGE_UNDEFINED:
		return true;
	case STORAGE_BOOL:
		return a->literal.bval == b->literal.bval;
	case STORAGE_F32:
	case STORAGE_F64:
	case STORAGE_FCONST:
		// TODO Consider how to compare different NaNs.
		assert(!isnan(a->literal.fval));
		assert(!isnan(b->literal.fval));
		return a->literal.fval == b->literal.fval;
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
	case STORAGE_U8:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_UINTPTR:
	case STORAGE_SIZE:
	case STORAGE_ENUM:
	case STORAGE_ICONST:
	case STORAGE_POINTER:
		// All of these have been cast up to 8 bytes, so the reinterpret
		// cast to uval is correct.
		return a->literal.uval == b->literal.uval;
	case STORAGE_RCONST:
	case STORAGE_RUNE:
		return a->literal.rune == b->literal.rune;
	case STORAGE_STRING:
		if (a->literal.string.len != b->literal.string.len) {
			return false;
		}
		return memcmp(a->literal.string.value, b->literal.string.value,
				a->literal.string.len) == 0;
	case STORAGE_SLICE: // Slice literals are stored as arrays.
	case STORAGE_ARRAY:;
		struct array_literal *aa = a->literal.array;
		struct array_literal *ba = b->literal.array;
		while (aa && ba) {
			if (!expr_equal(aa->value, ba->value)) {
				return false;
			}
			aa = aa->next;
			ba = ba->next;
		}
		return true;
	case STORAGE_STRUCT:
	case STORAGE_UNION:;
		struct struct_literal *as = a->literal._struct;
		struct struct_literal *bs = b->literal._struct;
		while (as && bs) {
			if (!expr_equal(as->value, bs->value)) {
				return false;
			}
			as = as->next;
			bs = bs->next;
		}
		return true;
	case STORAGE_TUPLE:;
		struct tuple_literal *at = a->literal.tuple;
		struct tuple_literal *bt = b->literal.tuple;
		while (at && bt) {
			if (!expr_equal(at->value, bt->value)) {
				return false;
			}
			at = at->next;
			bt = bt->next;
		}
		return true;
	case STORAGE_TAGGED:
		return a->literal.tagged.tag == b->literal.tagged.tag
			&& expr_equal(a->literal.tagged.value, b->literal.tagged.value);
	case STORAGE_ERROR:
	case STORAGE_NEVER:
	case STORAGE_OPAQUE:
	case STORAGE_FUNCTION:
	case STORAGE_VALIST:
	case STORAGE_ALIAS: // handled above
		assert(0);
	}
	assert(0); // Unreachable
	return false;
}
