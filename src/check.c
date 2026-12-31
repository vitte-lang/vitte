// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "compat/windows.h"
#include <assert.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdnoreturn.h>
#include <string.h>
#include "ast.h"
#include "check.h"
#include "diagnostic.h"
#include "eval.h"
#include "expr.h"
#include "identifier.h"
#include "mod.h"
#include "scope.h"
#include "type_store.h"
#include "types.h"
#include "util.h"

struct ident *
mkident(struct context *ctx, struct ident *in, const char *symbol)
{
	if (symbol) {
		return intern_name(ctx->itbl, symbol);
	} else if (ctx->ns && in->ns == NULL) {
		return intern_ident(ctx->itbl, in->name, ctx->ns);
	} else {
		return in;
	}
}

static struct ident *
intern_generated(struct context *ctx, const char *template)
{
	const char *s = intern_owned(ctx->itbl, gen_name(&ctx->id, template));
	return intern_name(ctx->itbl, s);
}

void
mkstrliteral(struct expression *expr, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	size_t n = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	char *s = xcalloc(n + 1, n);
	va_start(ap, fmt);
	vsnprintf(s, n + 1, fmt, ap);
	va_end(ap);

	*expr = (struct expression) {
		.type = EXPR_LITERAL,
		.result = &builtin_type_str,
	};
	expr->literal.string.value = s;
	expr->literal.string.len = n;
}

char *
gen_typename(const struct type *type)
{
	if (!type) return xstrdup("<invalid type>");
	size_t sz = 0;
	char *ptr = NULL;
	#ifdef _WIN32
    FILE *f = tmpfile();
#else
    FILE *f = open_memstream(&ptr, &sz);
#endif
	if (f == NULL) {
		xfprintf(stderr, "Unable to open memstream: %s\n",
			strerror(errno));
		exit(EXIT_ABNORMAL);
	}
	if (type->storage == STORAGE_ALIAS && type->alias.ident) {
		char name[IDENT_BUFSIZ];
		ident_unparse_static(type->alias.ident, name);
		if (type->alias.generic_argument) {
			char *argument = gen_typename(type->alias.generic_argument);
			xfprintf(f, "%s<%s>", name, argument);
			free(argument);
		} else {
			xfprintf(f, "%s", name);
		}
	} else if (type->storage == STORAGE_ARRAY) {
		if (type->array.length == SIZE_UNDEFINED) {
			xfprintf(f, "array of %s",
				type_storage_unparse(type->array.members->storage));
		} else {
			xfprintf(f, "%" PRIuMAX "-element array of %s",
				(uintmax_t)type->array.length,
				type_storage_unparse(type->array.members->storage));
		}
	} else if (type->storage == STORAGE_POINTER) {
		xfprintf(f, "pointer to %s",
			type_storage_unparse(type->pointer.referent->storage));
	} else {
		xfprintf(f, "%s", type_storage_unparse(type->storage));
	}
	#ifdef _WIN32
    if (vitte_memstream_close(f, &ptr, &sz) != 0) {
        xfprintf(stderr, "Unable to finalize memstream\n");
        exit(EXIT_ABNORMAL);
    }
#else
    fclose(f);
#endif
	return ptr;
}

static void
handle_errors(struct errors *errors)
{
	struct errors *error = errors;
	while (error) {
		diagnostic_emit_coded_message(DIAGNOSTIC_SEMANTIC, error->loc,
			error->code, error->msg);
		free(error->msg);
		struct errors *next = error->next;
		free(error);
		error = next;
	}
	if (errors) {
		diagnostic_flush();
		exit(EXIT_CHECK);
	}
}

static void
mkerror(struct expression *expr)
{
	expr->type = EXPR_LITERAL;
	expr->result = &builtin_type_invalid;
	expr->literal.uval = 0;
	expr->loc = (struct location){0};
}

static void
verror(struct context *ctx, const struct location loc,
		const char *fmt, va_list ap)
{
	va_list copy;
	va_copy(copy, ap);
	size_t sz = vsnprintf(NULL, 0, fmt, copy);
	va_end(copy);

	char *msg = xcalloc(sz + 1, 1);
	vsnprintf(msg, sz + 1, fmt, ap);

	struct errors *next = *ctx->next = xcalloc(1, sizeof(struct errors));
	next->loc = loc;
	next->code = diagnostic_code_for(DIAGNOSTIC_SEMANTIC, fmt);
	next->msg = msg;
	ctx->next = &next->next;
}

void
error(struct context *ctx, struct location loc, struct expression *expr,
		const char *fmt, ...)
{
	if (expr) {
		mkerror(expr);
		expr->loc = loc;
	}
	va_list ap;
	va_start(ap, fmt);
	verror(ctx, loc, fmt, ap);
	va_end(ap);
}

FORMAT(3, 4) static noreturn void
error_norec(struct context *ctx, struct location loc, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	verror(ctx, loc, fmt, ap);
	va_end(ap);

	handle_errors(ctx->errors);
	abort();
}

struct expression *
lower_implicit_cast(struct context *ctx,
		const struct type *to, struct expression *expr)
{
	if (to == expr->result || expr->result->storage == STORAGE_NEVER) {
		return expr;
	}

	if (type_dealias(ctx, to)->storage == STORAGE_TAGGED) {
		const struct type *interim =
			tagged_select_subtype(ctx, to, expr->result, true);
		if (interim) {
			expr = lower_implicit_cast(ctx, interim, expr);
		}
	}

	struct expression *cast = xcalloc(1, sizeof(struct expression));
	cast->type = EXPR_CAST;
	cast->loc = expr->loc;
	cast->result = cast->cast.secondary = to;
	cast->cast.kind = C_CAST;
	cast->cast.value = expr;
	cast->cast.lowered = true;
	return cast;
}

static void resolve_decl(struct context *ctx, struct scope_object *obj);

static const struct type *
check_autodereference(struct context *ctx, struct location loc,
		const struct type *type)
{
	const struct type *dtype = type_dereference(ctx, type, false);
	if (dtype == NULL) {
		error(ctx, loc, NULL, "Cannot autodereference a nullable pointer");
	}
	return type_dereference(ctx, type, true);
}

static void
find_ast_field_location(struct context *ctx, const struct ast_type *type,
	const char *name, size_t depth, struct location *result);

static struct location find_field_declaration_location(struct context *ctx,
	const struct type *type, const char *name, size_t depth);

static void
find_ast_field_location(struct context *ctx, const struct ast_type *type,
	const char *name, size_t depth, struct location *result)
{
	if (!type || depth >= 64 || result->file > 0) return;
	if (type->storage != STORAGE_STRUCT && type->storage != STORAGE_UNION) {
		return;
	}
	for (const struct ast_struct_union_field *field =
			&type->struct_union.fields; field; field = field->next) {
		if (field->name && strcmp(field->name, "_") != 0
				&& strcmp(field->name, name) == 0) {
			*result = field->name_loc;
			return;
		}
		if (!field->name || strcmp(field->name, "_") == 0) {
			const struct type *embedded = type_store_lookup_atype(ctx,
				field->type);
			*result = find_field_declaration_location(ctx, embedded,
				name, depth + 1);
			if (result->file > 0) return;
		}
	}
}

static struct location
find_field_declaration_location(struct context *ctx, const struct type *type,
	const char *name, size_t depth)
{
	if (!type || depth >= 64) return (struct location){0};
	if (type->storage == STORAGE_POINTER) {
		return find_field_declaration_location(ctx, type->pointer.referent,
			name, depth + 1);
	}
	if (type->storage == STORAGE_ARRAY || type->storage == STORAGE_SLICE) {
		return find_field_declaration_location(ctx, type->array.members,
			name, depth + 1);
	}
	if (type->storage == STORAGE_ALIAS) {
		struct scope_object *object = type->alias.name
			? scope_lookup(ctx->scope, type->alias.name) : NULL;
		if (object && object->idecl && object->idecl->type == IDECL_DECL
				&& object->idecl->decl.decl_type == ADECL_TYPE) {
			struct location location = {0};
			find_ast_field_location(ctx, object->idecl->decl.type.type,
				name, depth + 1, &location);
			if (location.file > 0) return location;
		}
		return find_field_declaration_location(ctx, type->alias.type,
			name, depth + 1);
	}
	if (type->storage == STORAGE_STRUCT || type->storage == STORAGE_UNION) {
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			if (field->name && strcmp(field->name, name) == 0) {
				return (struct location){field->name_file,
					field->name_lineno, field->name_colno};
			}
		}
	}
	return (struct location){0};
}

static void
check_expr_access(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_ACCESS;
	expr->access.type = aexpr->access.type;

	struct scope_object *obj = NULL;
	switch (expr->access.type) {
	case ACCESS_IDENTIFIER:
		obj = scope_lookup(ctx->scope, aexpr->access.ident);
		if (!obj) {
			char buf[IDENT_BUFSIZ];
			ident_unparse_static(aexpr->access.ident, buf);
			error(ctx, aexpr->loc, expr,
				"Unknown object '%s'", buf);
			return;
		}
		if (obj->import_source) obj->import_source->used = true;
		expr->symbol = obj;
		wrap_resolver(ctx, obj, resolve_decl);

		switch (obj->otype) {
		case O_CONST:
			// Constant literals are values. Copy aggregates here so the
			// typed expression owns its storage independently of the
			// declaration's cached constant value.
			if (!eval_expr(ctx, obj->value, expr)) {
				error(ctx, aexpr->loc, expr,
					"Unable to materialize constant value");
				return;
			}
			flexible_reset_refs(expr->result);
			break;
		case O_BIND:
		case O_DECL:
			expr->result = obj->type;
			expr->access.object = obj;
			break;
		case O_TYPE:
			if (type_dealias(ctx, obj->type)->storage != STORAGE_VOID &&
					type_dealias(ctx, obj->type)->storage != STORAGE_DONE) {
				char *ident = ident_unparse(obj->type->alias.ident);
				error(ctx, aexpr->loc, expr,
					"Cannot use non void or done type alias '%s' as literal",
					ident);
				free(ident);
				return;
			}
			expr->type = EXPR_LITERAL;
			expr->result = obj->type;
			break;
		case O_SCAN:
			assert(0); // handled above
		}
		break;
	case ACCESS_INDEX:
		expr->access.array = xcalloc(1, sizeof(struct expression));
		expr->access.index = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, aexpr->access.array, expr->access.array, NULL);
		check_expression(ctx, aexpr->access.index, expr->access.index, &builtin_type_size);
		const struct type *base_type =
			type_dealias(ctx, expr->access.array->result);
		bool pointer_index = base_type->storage == STORAGE_POINTER;
		const struct type *atype = check_autodereference(ctx,
				aexpr->access.array->loc, expr->access.array->result);
		atype = type_dealias(ctx, atype);
		if (atype->storage == STORAGE_INVALID) {
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			mkerror(expr);
			return;
		}
		const struct type *itype =
			type_dealias(ctx, expr->access.index->result);
		if (atype->storage != STORAGE_ARRAY
				&& atype->storage != STORAGE_SLICE
				&& !pointer_index) {
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			error(ctx, aexpr->access.array->loc, expr,
				"Can only index into array or slice object, but got %s",
				type_storage_unparse(atype->storage));
			return;
		}
		if (pointer_index && (atype->size == SIZE_UNDEFINED
				|| atype->size == 0)) {
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			error(ctx, aexpr->access.array->loc, expr,
				"Cannot index a pointer to a type with undefined or zero size");
			return;
		}
		if (atype->storage == STORAGE_SLICE
				&& atype->array.members->size == SIZE_UNDEFINED) {
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			error(ctx, aexpr->access.array->loc, expr,
				"Cannot use index into slice whose member type has undefined size");
			return;
		}
		if (!type_is_integer(ctx, itype)) {
			expr_destroy(expr->access.array);
			expr_destroy(expr->access.index);
			error(ctx, aexpr->access.index->loc, expr,
				"Cannot use non-integer %s type as slice/array index",
				type_storage_unparse(itype->storage));
			return;
		}
		expr->access.pointer_index = pointer_index;
		expr->access.signed_index = type_is_signed(ctx, itype);
		expr->access.index = lower_implicit_cast(ctx, 
			&builtin_type_size, expr->access.index);
		expr->result = pointer_index ? atype : atype->array.members;

		// Compile-time bounds check
		if (atype->storage == STORAGE_ARRAY
				&& atype->array.length != SIZE_UNDEFINED) {
			struct expression *evaled = xcalloc(1, sizeof(struct expression));
			if (eval_expr(ctx, expr->access.index, evaled)) {
				if (evaled->literal.uval >= atype->array.length) {
					expr_destroy(expr->access.array);
					expr_destroy(expr->access.index);
					error(ctx, aexpr->loc, expr,
						"Index must be less than array length");
					free(evaled);
					return;
				}
				expr->access.bounds_checked = true;
			}
			free(evaled);
		}

		break;
	case ACCESS_FIELD: {
		expr->access._struct = xcalloc(1, sizeof(struct expression));
		expr->access.field_loc = aexpr->access.field_loc;
		check_expression(ctx, aexpr->access._struct,
			expr->access._struct, NULL);
		const struct type *base = type_dereference(ctx,
			expr->access._struct->result, false);
		if (!base) {
			expr_destroy(expr->access._struct);
			error(ctx, aexpr->loc, expr,
				"Cannot select a field through a nullable pointer");
			return;
		}
		base = type_dealias(ctx, base);
		if (base->storage != STORAGE_STRUCT && base->storage != STORAGE_UNION) {
			expr_destroy(expr->access._struct);
			error(ctx, aexpr->loc, expr,
				"Cannot select a field from %s type",
				type_storage_unparse(base->storage));
			return;
		}
		char *name = ident_unparse(aexpr->access.field);
		const struct struct_field *field = type_get_field(ctx, base, name);
		if (!field) {
			error(ctx, aexpr->loc, expr,
				"Type has no field named '%s'", name);
			free(name);
			return;
		}
		free(name);
		expr->access.field = field;
		struct location declaration = find_field_declaration_location(ctx,
			expr->access._struct->result, field->name, 0);
		if (declaration.file > 0) expr->access.field_decl_loc = declaration;
		else expr->access.field_decl_loc = (struct location){field->name_file,
			field->name_lineno, field->name_colno};
		expr->result = field->type;
		break;
	}
	default:
		abort(); // Not part of the Vitte source AST
	}
}

static void
check_binarithm_op(struct context *ctx, struct expression *expr,
		enum binarithm_operator op)
{
	const struct type *dealiased = type_dealias(ctx, expr->result);
	switch (op) {
	// Numeric arithmetic
	case BIN_DIV:
	case BIN_MINUS:
	case BIN_PLUS:
	case BIN_TIMES:
		if (!type_is_numeric(ctx, dealiased)) {
			error(ctx, expr->loc, expr,
				"Cannot perform arithmetic on non-numeric %s type",
				type_storage_unparse(dealiased->storage));
		}
		return;
	// Integer artithmetic
	case BIN_BAND:
	case BIN_BOR:
	case BIN_LSHIFT:
	case BIN_MODULO:
	case BIN_RSHIFT:
	case BIN_BXOR:
		if (!type_is_integer(ctx, dealiased)) {
			error(ctx, expr->loc, expr,
				"Cannot perform operation on non-integer %s type",
				type_storage_unparse(dealiased->storage));
		}
		return;
	// Logical arithmetic
	case BIN_LAND:
	case BIN_LOR:
	case BIN_LXOR:
		expr->result = &builtin_type_bool;
		if (dealiased->storage != STORAGE_BOOL) {
			error(ctx, expr->loc, expr,
				"Cannot perform logical arithmetic on non-bool %s type",
				type_storage_unparse(dealiased->storage));
		}
		return;
	case BIN_GREATER:
	case BIN_GREATEREQ:
	case BIN_LESS:
	case BIN_LESSEQ:
		expr->result = &builtin_type_bool;
		if (!type_is_numeric(ctx, dealiased)) {
			error(ctx, expr->loc, expr,
				"Cannot perform comparison on non-numeric %s type",
				type_storage_unparse(dealiased->storage));
		}
		return;
	case BIN_LEQUAL:
	case BIN_NEQUAL:
		expr->result = &builtin_type_bool;
		if (!type_is_numeric(ctx, dealiased) &&
				dealiased->storage != STORAGE_POINTER
				&& dealiased->storage != STORAGE_STRING
				&& dealiased->storage != STORAGE_BOOL
				&& dealiased->storage != STORAGE_RCONST
				&& dealiased->storage != STORAGE_RUNE) {
			error(ctx, expr->loc, expr,
				"Cannot perform equality test on %s type",
				type_storage_unparse(dealiased->storage));
		}
		return;
	}
}

static const struct scope_object *
assignment_binding(const struct expression *object)
{
	if (object->type != EXPR_ACCESS) {
		return NULL;
	}
	switch (object->access.type) {
	case ACCESS_IDENTIFIER:
		return object->access.object;
	case ACCESS_INDEX:
		return assignment_binding(object->access.array);
	case ACCESS_FIELD:
		return assignment_binding(object->access._struct);
	case ACCESS_TUPLE:
		return assignment_binding(object->access.tuple);
	}
	return NULL;
}

static bool
assignment_base_is_literal(const struct expression *object)
{
	if (object->type == EXPR_LITERAL) {
		return true;
	}
	if (object->type != EXPR_ACCESS) {
		return false;
	}
	switch (object->access.type) {
	case ACCESS_INDEX:
		return assignment_base_is_literal(object->access.array);
	case ACCESS_FIELD:
		return assignment_base_is_literal(object->access._struct);
	case ACCESS_IDENTIFIER:
	case ACCESS_TUPLE:
		return false;
	}
	return false;
}

static void
check_expr_assign(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_ASSIGN;
	expr->result = &builtin_type_void;
	expr->assign.op = aexpr->assign.op;

	struct expression *value = xcalloc(1, sizeof(struct expression));

	if (aexpr->assign.object == NULL) {
		assert(expr->assign.op == BIN_LEQUAL);
		check_expression(ctx, aexpr->assign.value, value, NULL);
		expr->assign.value = value;
		return;
	}

	struct expression *object = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, aexpr->assign.object, object, NULL);
	if (object->type != EXPR_ACCESS
			&& !(object->type == EXPR_UNARITHM
				&& object->unarithm.op == UN_DEREF)) {
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->assign.object->loc, expr,
			"Assignment target is not a mutable place");
		return;
	}
	if (object->type == EXPR_UNARITHM
			&& object->unarithm.op == UN_DEREF
			&& type_dealias(ctx, object->unarithm.operand->result)->storage
				== STORAGE_POINTER
			&& type_dealias(ctx, object->unarithm.operand->result)
				->pointer.readonly) {
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->assign.object->loc, expr,
			"Cannot assign through a read-only pointer");
		return;
	}
	if (object->type == EXPR_ACCESS
			&& object->access.type == ACCESS_INDEX
			&& object->access.pointer_index) {
		const struct type *base =
			type_dealias(ctx, object->access.array->result);
		if (base->storage == STORAGE_POINTER && base->pointer.readonly) {
			expr_destroy(object);
			expr_destroy(value);
			error(ctx, aexpr->assign.object->loc, expr,
				"Cannot assign through a read-only pointer");
			return;
		}
	}
	if (object->type == EXPR_ACCESS
			&& object->access.type == ACCESS_FIELD) {
		const struct type *base = type_dealias(ctx,
			object->access._struct->result);
		if (base->storage == STORAGE_POINTER && base->pointer.readonly) {
			expr_destroy(object);
			expr_destroy(value);
			error(ctx, aexpr->assign.object->loc, expr,
				"Cannot assign through a read-only pointer");
			return;
		}
	}
	check_expression(ctx, aexpr->assign.value, value, object->result);
	const struct scope_object *binding = assignment_binding(object);
	bool mutability_is_carried_by_pointer = object->type == EXPR_ACCESS
		&& object->access.type == ACCESS_INDEX
		&& object->access.pointer_index;
	if ((binding && !mutability_is_carried_by_pointer
			&& (binding->otype == O_CONST
				|| (binding->flags & SO_IMMUTABLE)))
			|| assignment_base_is_literal(object)) {
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->assign.object->loc, expr,
			"Cannot assign to immutable binding");
		return;
	}

	if (object->type == EXPR_LITERAL
			&& object->result != &builtin_type_invalid) {
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->assign.object->loc, expr,
			"Cannot assign to constant");
		return;
	}
	if (object->result->size == SIZE_UNDEFINED) {
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->loc, expr,
			"Cannot assign to object with undefined size");
		return;
	}
	if (!type_is_assignable(ctx, object->result, value->result)) {
		char *valtypename = gen_typename(value->result);
		char *objtypename = gen_typename(object->result);
		expr_destroy(object);
		expr_destroy(value);
		error(ctx, aexpr->loc, expr,
			"rvalue type (%s) is not assignable to lvalue (%s)",
			valtypename, objtypename);
		free(valtypename);
		free(objtypename);
		return;
	}
	if (expr->assign.op != BIN_LEQUAL) {
		check_binarithm_op(ctx, object, expr->assign.op);
	}

	expr->assign.value = lower_implicit_cast(ctx, object->result, value);
	expr->assign.object = object;
}

static const struct type *
type_promote(struct context *ctx, const struct type *a, const struct type *b)
{
	// Note: we must return either a, b, or NULL

	if (a == b) {
		return a;
	}

	if (a->storage == STORAGE_ALIAS && b->storage == STORAGE_ALIAS) {
		return NULL;
	}

	// TODO: There are likely some improperly handled edge cases around type
	// flags, both here and in the spec
	const struct type *da = type_dealias(ctx, a);
	const struct type *db = type_dealias(ctx, b);
	if (da == db) {
		if (a->storage == STORAGE_ALIAS) {
			return a;
		} else if (b->storage == STORAGE_ALIAS) {
			return b;
		} else if (a->storage == STORAGE_ERROR) {
			return a;
		} else {
			return b;
		}
	}

	if (type_is_flexible(da) || type_is_flexible(db)) {
		return promote_flexible(ctx, a, b);
	}

	if (db->storage == STORAGE_ENUM && da->storage == db->alias.type->storage) {
		return b;
	}

	if (db->storage == STORAGE_INVALID) {
		return a;
	}

	switch (da->storage) {
	case STORAGE_ENUM:
		if (da->alias.type->storage == db->storage) {
			return a;
		}
		return NULL;
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
		if (!type_is_integer(ctx, db) || !type_is_signed(ctx, db)
				|| db->size == da->size) {
			return NULL;
		}
		return da->size > db->size ? a : b;
	case STORAGE_U32:
	case STORAGE_U16:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_SIZE:
	case STORAGE_U8:
		if (da->storage == STORAGE_SIZE && db->storage == STORAGE_UINTPTR) {
			return db;
		}
		if (!type_is_integer(ctx, db) || type_is_signed(ctx, db)
				|| db->size == da->size) {
			return NULL;
		}
		return da->size > db->size ? a : b;
	case STORAGE_F32:
	case STORAGE_F64:
		if (!type_is_float(ctx, db) || db->size == da->size) {
			return NULL;
		}
		return da->size > db->size ? a : b;
	case STORAGE_POINTER:
		if (db->storage == STORAGE_NULL) {
			return a;
		}
		if (db->storage == STORAGE_UINTPTR) {
			return a;
		}
		if (db->storage != STORAGE_POINTER) {
			return NULL;
		}
		if (da->pointer.referent->storage == STORAGE_OPAQUE ||
				db->pointer.referent->storage == STORAGE_OPAQUE) {
			return a;
		}
		const struct type *r = type_promote(ctx,
			da->pointer.referent, db->pointer.referent);
		if (r == da->pointer.referent) {
			return a;
		}
		if (r == db->pointer.referent) {
			return b;
		}
		assert(r == NULL);
		return NULL;
	case STORAGE_NULL:
		if (db->storage == STORAGE_POINTER
				|| db->storage == STORAGE_UINTPTR) {
			return b;
		}
		return NULL;
	case STORAGE_INVALID:
	case STORAGE_NEVER:
		return b;
	case STORAGE_UINTPTR:
		if (db->storage == STORAGE_SIZE
				|| db->storage == STORAGE_NULL) {
			return a;
		}
		if (db->storage == STORAGE_POINTER) {
			return b;
		}
		return NULL;
	// Cannot be promoted
	case STORAGE_ARRAY:
	case STORAGE_BOOL:
	case STORAGE_DONE:
	case STORAGE_FUNCTION:
	case STORAGE_NOMEM:
	case STORAGE_OPAQUE:
	case STORAGE_RUNE:
	case STORAGE_SLICE:
	case STORAGE_STRING:
	case STORAGE_STRUCT:
	case STORAGE_TAGGED:
	case STORAGE_TUPLE:
	case STORAGE_UNION:
	case STORAGE_VALIST:
	case STORAGE_VOID:
	case STORAGE_UNDEFINED:
		return NULL;
	// Handled above
	case STORAGE_ALIAS:
	case STORAGE_ERROR:
	case STORAGE_FCONST:
	case STORAGE_ICONST:
	case STORAGE_RCONST:
		assert(0);
	}
	assert(0);
	return NULL;
}

static void resolve_enum_field(struct context *ctx, struct scope_object *obj);

static void
check_expr_binarithm(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_BINARITHM;
	expr->binarithm.op = aexpr->binarithm.op;

	struct expression *lvalue = xcalloc(1, sizeof(struct expression)),
		*rvalue = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, aexpr->binarithm.lvalue, lvalue, NULL);
	check_expression(ctx, aexpr->binarithm.rvalue, rvalue, NULL);
	if (lvalue->result->storage == STORAGE_INVALID
			|| rvalue->result->storage == STORAGE_INVALID) {
		mkerror(expr);
		return;
	}

	expr->result = type_promote(ctx, lvalue->result, rvalue->result);
	if (expr->result == NULL) {
		char *ltypename = gen_typename(lvalue->result);
		char *rtypename = gen_typename(rvalue->result);
		error(ctx, aexpr->loc, expr, "Cannot promote %s and %s",
			ltypename, rtypename);
		free(ltypename);
		free(rtypename);
		return;
	}
	expr->binarithm.lvalue = lower_implicit_cast(ctx, expr->result, lvalue);
	expr->binarithm.rvalue = lower_implicit_cast(ctx, expr->result, rvalue);

	check_binarithm_op(ctx, expr, expr->binarithm.op);
}

static bool
check_local_name_available(struct context *ctx, struct scope *scope,
	struct ident *ident, struct location loc, const char *kind)
{
	if (ident == NULL || !scope_lookup_local(scope, ident)) {
		return true;
	}
	char *name = ident_unparse(ident);
	error(ctx, loc, NULL, "Duplicate %s '%s' in the same scope",
		kind, name);
	free(name);
	return false;
}

static bool
create_unpack_bindings(struct context *ctx,
	const struct type *type,
	const struct location loc,
	const struct ast_binding_names *names,
	bool is_static,
	struct expression_binding *binding)
{
	type = type_dealias(ctx, type);

	if (type->storage != STORAGE_TUPLE) {
		error(ctx, loc, NULL,
			"Cannot unpack non-tuple type");
		return false;
	}

	binding->unpack = xcalloc(1, sizeof(struct binding_unpack));
	struct binding_unpack *unpack = binding->unpack;
	const struct type_tuple *type_tuple = &type->tuple;

	while (names != NULL && type_tuple != NULL) {
		if (type_tuple->type->size == SIZE_UNDEFINED) {
			error(ctx, loc, NULL,
				"Cannot create binding of undefined size");
			return false;
		}
		if (names->name != NULL) {
			if (unpack->object != NULL) {
				unpack->next = xcalloc(1,
					sizeof(struct binding_unpack));
				unpack = unpack->next;
			}
			if (is_static) {
				// Generate a static declaration ident
				unpack->object = scope_insert_at(ctx->scope, O_DECL,
					intern_generated(ctx, "static.%d"),
					names->name, type_tuple->type, NULL, names->loc);
			} else {
				unpack->object = scope_insert_at(ctx->scope,
					O_BIND, names->name, names->name,
					type_tuple->type, NULL, names->loc);
			}
			unpack->offset = type_tuple->offset;
		}

		names = names->next;
		type_tuple = type_tuple->next;
	}

	if (binding->unpack->object == NULL) {
		error(ctx, loc, NULL,
			"Must have at least one non-underscore value when unpacking tuples");
		return false;
	}
	if (type_tuple != NULL) {
		error(ctx, loc, NULL,
			"Fewer bindings than tuple elements were provided when unpacking");
		return false;
	}
	if (names != NULL) {
		error(ctx, loc, NULL,
			"More bindings than tuple elements were provided when unpacking");
		return false;
	}

	return true;
}

static void
check_expr_binding(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	assert(aexpr->type == EXPR_BINDING || aexpr->type == EXPR_DEFINE);
	expr->type = aexpr->type;
	expr->result = &builtin_type_void;

	struct expression_binding *binding = &expr->binding;
	const struct ast_expression_binding *abinding = &aexpr->binding;
	while (abinding) {
		for (const struct ast_binding_names *name = &abinding->names;
				name; name = name->next) {
			if (!name->name) {
				continue;
			}
			if (!check_local_name_available(ctx, ctx->scope, name->name,
					aexpr->loc, "binding")) {
				return;
			}
			for (const struct ast_binding_names *previous =
					&abinding->names; previous != name;
					previous = previous->next) {
				if (previous->name && ident_equal(previous->name,
						name->name)) {
					char *duplicate = ident_unparse(name->name);
					error(ctx, aexpr->loc, expr,
						"Duplicate binding '%s' in the same declaration",
						duplicate);
					free(duplicate);
					return;
				}
			}
		}
		const struct type *type = NULL;
		if (abinding->type) {
			type = type_store_lookup_atype(ctx, abinding->type);
		}
		if (!abinding->initializer) {
			if (expr->type != EXPR_BINDING || !abinding->is_mutable || !type) {
				error(ctx, aexpr->loc, expr,
					"Uninitialized bindings must be mutable and have an explicit type");
				return;
			}
			if (type->storage == STORAGE_NULL) {
				error(ctx, aexpr->loc, expr,
					"Null is not a valid type for a binding");
				return;
			}
			type = lower_flexible(ctx, type, NULL);
			if (type->size == SIZE_UNDEFINED) {
				error(ctx, aexpr->loc, expr,
					"Cannot create binding for type of undefined size");
				return;
			}
			binding->object = scope_insert_at(ctx->scope, O_BIND,
				abinding->names.name, abinding->names.name, type, NULL,
				abinding->names.loc);
			goto done;
		}

		struct expression *initializer =
			xcalloc(1, sizeof(struct expression));
		check_expression(ctx, abinding->initializer, initializer, type);

		if (abinding->type
				&& abinding->type->storage == STORAGE_ARRAY
				&& abinding->type->array.contextual) {
			if (initializer->result->storage == STORAGE_INVALID) {
				// no-op
			} else if (initializer->result->storage != STORAGE_ARRAY) {
				error(ctx, aexpr->loc, expr,
					"Cannot infer array length from non-array type");
				return;
			} else if (initializer->result->array.members
					!= type->array.members) {
				char *inittype = gen_typename(initializer->result);
				char *bindingtype= gen_typename(type);
				error(ctx, aexpr->loc, expr,
					"Initializer of type %s is not assignable to binding type %s",
					inittype, bindingtype);
				free(inittype);
				free(bindingtype);
				return;
			}
			type = initializer->result;
		}

		if (expr->type == EXPR_DEFINE) {
			// An unannotated const has the ordinary inferred type of its
			// initializer. Keep flexible number types only while an
			// expression provides context; stored bindings must be concrete.
			if (type == NULL) {
				type = lower_flexible(ctx, initializer->result, NULL);
			}
			initializer = lower_implicit_cast(ctx, type, initializer);
			if (type) {
				assert(initializer->result == type
					|| type->storage == STORAGE_NEVER);
			}
			struct expression *value =
				xcalloc(1, sizeof(struct expression));
			if (!eval_expr(ctx, initializer, value)) {
				error(ctx, initializer->loc, value,
					"Unable to evaluate constant initializer at compile time");
			}
			binding->initializer = value;
			assert(abinding->names.name != NULL);
			assert(abinding->names.next == NULL);
			binding->object = scope_insert_at(ctx->scope, O_CONST,
				abinding->names.name, abinding->names.name,
				NULL, value, abinding->names.loc);
			goto done;
		}
		if (!type) {
			type = initializer->result;
		}
		if (abinding->names.next != NULL) {
			if (!create_unpack_bindings(ctx, type,
					abinding->initializer->loc, &abinding->names,
					abinding->is_static, binding)) {
				mkerror(expr);
			}
		} else if (abinding->names.name != NULL) {
			if (abinding->is_static) {
				// Generate a static declaration ident
				binding->object = scope_insert_at(ctx->scope, O_DECL,
					intern_generated(ctx, "static.%d"),
					abinding->names.name, type, NULL, abinding->names.loc);
			} else {
				struct scope_object *object = scope_insert_at(ctx->scope, O_BIND,
					abinding->names.name, abinding->names.name,
					type, NULL, abinding->names.loc);
				if (!abinding->is_mutable) {
					object->flags |= SO_IMMUTABLE;
				}
				binding->object = object;
			}
		}

		if (type->storage == STORAGE_NULL) {
			error(ctx, aexpr->loc, expr,
				"Null is not a valid type for a binding");
			return;
		}
		if (!type_is_assignable(ctx, type, initializer->result)) {
			char *inittype = gen_typename(initializer->result);
			char *bindingtype = gen_typename(type);
			error(ctx, aexpr->loc, expr,
				"Initializer of type %s is not assignable to binding type %s",
				inittype, bindingtype);
			free(inittype);
			free(bindingtype);
			return;
		}
		type = lower_flexible(ctx, type, NULL);
		if (type->size == SIZE_UNDEFINED) {
			error(ctx, aexpr->loc, expr,
				"Cannot create binding for type of undefined size");
			return;
		}
		binding->initializer = lower_implicit_cast(ctx, type, initializer);

		if (abinding->is_static) {
			struct expression *value =
				xcalloc(1, sizeof(struct expression));
			if (!eval_expr(ctx, binding->initializer, value)) {
				error(ctx, abinding->initializer->loc, expr,
					"Unable to evaluate static initializer at compile time");
				return;
			}
			// TODO: Free initializer
			binding->initializer = value;
		}

done:
		if (abinding->next) {
			binding->next = xcalloc(1,
				sizeof(struct expression_binding));
			binding = binding->next;
		}

		abinding = abinding->next;
	}
}

static void
check_expr_call(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_CALL;
	if (aexpr->call.lvalue->type == EXPR_ACCESS
			&& aexpr->call.lvalue->access.type == ACCESS_IDENTIFIER
			&& !aexpr->call.lvalue->access.ident->ns
			&& strcmp(aexpr->call.lvalue->access.ident->name,
				"core_slice_length") == 0) {
		struct ast_expression_list *arg = aexpr->call.args;
		if (aexpr->call.variadic || !arg || arg->next) {
			error(ctx, aexpr->loc, expr,
				"core_slice_length expects exactly one array or slice");
			return;
		}
		struct call_argument *checked = xcalloc(1, sizeof(*checked));
		checked->value = xcalloc(1, sizeof(*checked->value));
		check_expression(ctx, arg->expr, checked->value, NULL);
		if (checked->value->result->storage == STORAGE_INVALID) {
			mkerror(expr);
			expr_destroy(checked->value);
			free(checked);
			return;
		}
		const struct type *source = type_dealias(ctx, checked->value->result);
		if (source->storage != STORAGE_ARRAY
				&& source->storage != STORAGE_SLICE) {
			error(ctx, aexpr->loc, expr,
				"core_slice_length accepts only an array or slice");
			expr_destroy(checked->value);
			free(checked);
			return;
		}
		expr->result = &builtin_type_size;
		expr->call.intrinsic_slice_length = true;
		expr->call.args = checked;
		return;
	}

	struct expression *lvalue = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, aexpr->call.lvalue, lvalue, NULL);
	expr->call.lvalue = lvalue;

	const struct type *fntype = check_autodereference(ctx,
		aexpr->loc, lvalue->result);
	fntype = type_dealias(ctx, fntype);
	if (fntype->storage == STORAGE_INVALID) {
		mkerror(expr);
		return;
	}
	if (fntype->storage != STORAGE_FUNCTION) {
		error(ctx, aexpr->loc, expr, "Cannot call non-function type");
		return;
	}
	if (fntype->func.variadism != VARIADISM_SLICE && aexpr->call.variadic) {
		error(ctx, aexpr->loc, expr,
			"Function type does not permit variadic argument list");
	}
	expr->result = fntype->func.result;

	struct call_argument *arg, **next = &expr->call.args;
	struct ast_expression_list *aarg = aexpr->call.args;
	struct type_func_param *param = fntype->func.params;
	while (param && aarg) {
		arg = *next = xcalloc(1, sizeof(struct call_argument));
		arg->value = xcalloc(1, sizeof(struct expression));

		struct ast_expression val;
		if (!param->next && fntype->func.variadism == VARIADISM_SLICE
				&& !aexpr->call.variadic) {
			// lower the rest to an array
			val = (struct ast_expression){
				.loc = aarg->expr->loc,
				.type = EXPR_LITERAL,
				.literal = {
					.storage = STORAGE_ARRAY,
					.array.exprs = aarg,
				},
			};
		} else {
			val = *aarg->expr;
		}

		check_expression(ctx, &val, arg->value, param->type);
		if (!type_is_assignable(ctx, param->type, arg->value->result)) {
			char *argtypename = gen_typename(arg->value->result);
			char *paramtypename = gen_typename(param->type);
			error(ctx, val.loc, expr,
				"Argument type %s is not assignable to parameter type %s",
				argtypename, paramtypename);
			free(argtypename);
			free(paramtypename);
			return;
		}
		arg->value = lower_implicit_cast(ctx, param->type, arg->value);
		if (!param->next && fntype->func.variadism == VARIADISM_SLICE) {
			return;
		}

		aarg = aarg->next;
		next = &arg->next;
		param = param->next;
	}
	while (param && param->default_value) {
		arg = *next = xcalloc(1, sizeof(struct call_argument));
		arg->value = param->default_value;
		next = &arg->next;
		param = param->next;
	}
	if (param) {
		if (fntype->func.variadism == VARIADISM_SLICE && !param->next) {
			// No variadic arguments, lower to empty slice
			arg = *next = xcalloc(1, sizeof(struct call_argument));
			arg->value = xcalloc(1, sizeof(struct expression));
			*arg->value = (struct expression){
				.type = EXPR_LITERAL,
				.result = param->type,
				.literal = {
					.object = NULL,
					.slice.array = NULL,
					.slice.len = 0,
				},
			};
			return;
		} else if (param->default_value == NULL) {
			error(ctx, aexpr->loc, expr,
				"Not enough arguments for function call");
			return;
		}
	} else if (aarg) {
		if (fntype->func.variadism != VARIADISM_C) {
			error(ctx, aexpr->loc, expr,
				"Too many arguments for function call");
			return;
		}
		while (aarg) {
			arg = *next = xcalloc(1, sizeof(struct call_argument));
			arg->value = xcalloc(1, sizeof(struct expression));
			check_expression(ctx, aarg->expr, arg->value, NULL);
			aarg = aarg->next;
			next = &arg->next;
		}
	}
}

static void
check_expr_output(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_OUTPUT;
	expr->result = &builtin_type_void;
	expr->output.newline = aexpr->output.newline;
	expr->output.value = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, aexpr->output.value, expr->output.value, NULL);
	const struct type *type = expr->output.value->result;
	if (type_is_flexible(type)) {
		type = lower_flexible(ctx, type, NULL);
		expr->output.value->result = type;
	}
	type = type_dealias(ctx, type);
	if (type->storage == STORAGE_ENUM)
		type = type_dealias(ctx, type->alias.type);
	switch (type->storage) {
	case STORAGE_BOOL:
	case STORAGE_F32:
	case STORAGE_F64:
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
	case STORAGE_RUNE:
	case STORAGE_SIZE:
	case STORAGE_STRING:
	case STORAGE_U8:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_UINTPTR:
		break;
	default:
		if (type->storage != STORAGE_INVALID)
			error(ctx, aexpr->output.value->loc, expr,
				"Output does not support values of type %s",
				type_storage_unparse(type->storage));
		break;
	}
}

static void
check_expr_array_literal(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	size_t len = 0;
	struct ast_expression_list *item = aexpr->literal.array.exprs;
	struct array_literal *cur, **next = &expr->literal.array;
	const struct type *type = NULL;
	if (hint) {
		hint = type_dealias(ctx, hint);

		size_t narray = 0;
		switch (hint->storage) {
		case STORAGE_ARRAY:
		case STORAGE_SLICE:
			type = hint->array.members;
			break;
		case STORAGE_TAGGED:;
			const struct type_tagged_union *htagged = &hint->tagged;
			for (size_t i = 0; i < htagged->len; i++) {
				const struct type *t =
					type_dealias(ctx, htagged->types[i]);
				if (t->storage == STORAGE_ARRAY
						|| t->storage == STORAGE_SLICE) {
					hint = t;
					type = hint->array.members;
					++narray;
				}
			}
			if (narray != 1) {
				type = hint = NULL;
			}
			break;
		default:
			hint = NULL;
			break;
		}
	}

	while (item) {
		struct expression *value = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, item->expr, value, type);
		cur = *next = xcalloc(1, sizeof(struct array_literal));
		cur->value = value;

		if (!type) {
			type = value->result;
		} else {
			if (!type_is_assignable(ctx, type, value->result)) {
				char *typename1 = gen_typename(type);
				char *typename2 = gen_typename(value->result);
				error(ctx, item->expr->loc, expr,
					"Array members must be of a uniform type, previously seen %s, but now see %s",
					typename1, typename2);
				free(typename1);
				free(typename2);
				return;
			}
			if (!hint) {
				// The promote_flexible in
				// type_is_assignable might've caused the
				// type to change out from under our feet
				type = expr->literal.array->value->result;
			}
			cur->value = lower_implicit_cast(ctx, type, cur->value);
		}

		item = item->next;
		next = &cur->next;
		++len;
	}

	if (type == NULL) {
		error(ctx, aexpr->loc, expr, "Cannot infer array type from context, try casting it to the desired type");
		return;
	}
	expr->result = type_store_lookup_array(ctx, aexpr->loc,
			type, len, aexpr->literal.array.expand);
}

static void
check_expr_compound(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	expr->type = EXPR_COMPOUND;

	struct scope *scope = scope_push(&ctx->scope, SCOPE_COMPOUND,
		ctx->scopes);
	scope->hint = hint;
	expr->compound.scope = scope;

	struct expressions *list = &expr->compound.exprs;
	struct expressions **next = &list->next;

	const struct ast_expression_list *alist = &aexpr->compound.list;
	struct expression *lexpr = NULL;
	while (alist) {
		lexpr = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, alist->expr, lexpr, NULL);
		if (type_has_error(ctx, lexpr->result)) {
			error(ctx, alist->expr->loc, lexpr,
				"Cannot ignore error here");
		}
		list->expr = lexpr;

		alist = alist->next;
		if (alist) {
			*next = xcalloc(1, sizeof(struct expressions));
			list = *next;
			next = &list->next;
		}
		if (alist && lexpr->result->storage == STORAGE_NEVER) {
			error(ctx, alist->expr->loc, expr,
				"Expression with result 'never' may not be followed by additional expressions");
		}
	}

	if (lexpr->result->storage != STORAGE_NEVER) {
		// Add implicit `yield void` if control reaches end of compound
		// expression.
		tagged_append(&scope->results, &builtin_type_void);

		list->next = xcalloc(1, sizeof(struct expressions));
		struct ast_expression yexpr = { .type = EXPR_YIELD };
		lexpr = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, &yexpr, lexpr, NULL);
		list->next->expr = lexpr;
	}
	expr->result = type_store_reduce_result(ctx, aexpr->loc,
			&scope->results);

	for (struct yield *yield = scope->yields; yield;) {
		*yield->expression = lower_implicit_cast(ctx, expr->result,
			*yield->expression);

		struct yield *next = yield->next;
		free(yield);
		yield = next;
	}

	assert(expr->result);
	scope_pop(&ctx->scope);
}

static void
check_expr_literal(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	expr->type = EXPR_LITERAL;
	enum type_storage storage = aexpr->literal.storage;
	expr->result = builtin_type_for_storage(storage);

	switch (aexpr->literal.storage) {
	case STORAGE_ICONST:
		expr->result = type_create_flexible(storage,
			aexpr->literal.ival, aexpr->literal.ival);
		/* fallthrough */
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
		expr->literal.ival = aexpr->literal.ival;
		break;
	case STORAGE_U8:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_SIZE:
		expr->literal.uval = aexpr->literal.uval;
		break;
	case STORAGE_RCONST:
		expr->result = type_create_flexible(storage,
			aexpr->literal.rune, aexpr->literal.rune);
		expr->literal.rune = aexpr->literal.rune;
		break;
	case STORAGE_BOOL:
		expr->literal.bval = aexpr->literal.bval;
		break;
	case STORAGE_DONE:
	case STORAGE_NOMEM:
	case STORAGE_NULL:
	case STORAGE_VOID:
		// No storage
		if (storage == STORAGE_NULL && hint) {
			const struct type *hinted = type_dealias(ctx, hint);
			if (hinted->storage == STORAGE_POINTER ||
					hinted->storage == STORAGE_UINTPTR) {
				expr->result = hint;
			}
		}
		break;
	case STORAGE_ARRAY:
		check_expr_array_literal(ctx, aexpr, expr, hint);
		break;
	case STORAGE_STRING:
		expr->literal.string.len = aexpr->literal.string.len;
		expr->literal.string.value = xcalloc(1, aexpr->literal.string.len);
		memcpy(expr->literal.string.value, aexpr->literal.string.value,
			aexpr->literal.string.len);
		break;
	case STORAGE_FCONST:
		/* Floating bounds live in the expression value, not type_flexible. */
		expr->result = type_create_flexible(storage, 0, 0);
		// fallthrough
	case STORAGE_F32:
	case STORAGE_F64:
		expr->literal.fval = aexpr->literal.fval;
		break;
	case STORAGE_ENUM:
	case STORAGE_INVALID:
	case STORAGE_UINTPTR:
	case STORAGE_ALIAS:
	case STORAGE_ERROR:
	case STORAGE_FUNCTION:
	case STORAGE_NEVER:
	case STORAGE_OPAQUE:
	case STORAGE_POINTER:
	case STORAGE_RUNE:
	case STORAGE_SLICE:
	case STORAGE_TAGGED:
	case STORAGE_TUPLE:
	case STORAGE_STRUCT:
	case STORAGE_UNION:
	case STORAGE_UNDEFINED:
	case STORAGE_VALIST:
		assert(0); // Invariant
	}
}

static void
check_expr_control(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = aexpr->type;
	expr->result = &builtin_type_never;
	enum scope_class want;
	switch (expr->type) {
	case EXPR_BREAK:
	case EXPR_CONTINUE:
		want = SCOPE_LOOP;
		break;
	case EXPR_YIELD:
		want = SCOPE_COMPOUND;
		break;
	default:
		abort(); // Invariant
	}

	struct scope *scope = NULL;
	scope = scope_lookup_class(ctx->scope, want);
	if (!scope) {
		const char *msg;
		switch (expr->type) {
		case EXPR_BREAK:
			msg = "No eligible loop to break from";
			break;
		case EXPR_CONTINUE:
			msg = "No eligible loop to continue to";
			break;
		case EXPR_YIELD:
			msg = "No eligible expression to yield from";
			break;
		default:
			abort(); // Invariant
		}
		error(ctx, aexpr->loc, NULL, "%s", msg);
		// No need to continue checking, because we won't have the right
		// hint for the value without a scope.
		return;
	}
	expr->control.scope = scope;

	if (expr->type == EXPR_CONTINUE) {
		return;
	}

	expr->control.value = xcalloc(1, sizeof(struct expression));
	if (aexpr->control.value) {
		check_expression(ctx, aexpr->control.value,
			expr->control.value, scope->hint);
	} else {
		expr->control.value->type = EXPR_LITERAL;
		expr->control.value->result = &builtin_type_void;
	}

	tagged_append(&scope->results, expr->control.value->result);

	struct yield *yield = xcalloc(1, sizeof(struct yield));
	yield->expression = &expr->control.value;
	yield->next = scope->yields;
	scope->yields = yield;
}

static void
check_expr_for_accumulator(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	struct expression *bindings = NULL, *cond = NULL, *afterthought = NULL;

	if (aexpr->_for.bindings) {
		bindings = xcalloc(1, sizeof(struct expression));
		expr->_for.bindings = bindings;
		check_expression(ctx, aexpr->_for.bindings, bindings, NULL);
		if (bindings->result->storage == STORAGE_INVALID) {
			// It won't be fruitful to continue checking if the
			// bindings fail.
			return;
		}
		assert(bindings->type == EXPR_BINDING);
		expr->_for.bindings = bindings;
	}

	cond = xcalloc(1, sizeof(struct expression));
	expr->_for.cond = cond;
	check_expression(ctx, aexpr->_for.cond, cond, &builtin_type_bool);
	if (type_dealias(ctx, cond->result)->storage != STORAGE_BOOL
			&& cond->result->storage != STORAGE_INVALID) {
		error(ctx, aexpr->_for.cond->loc, expr,
			"Expected for condition to be boolean");
	}

	if (aexpr->_for.afterthought) {
		afterthought = xcalloc(1, sizeof(struct expression));
		expr->_for.afterthought = afterthought;
		check_expression(ctx, aexpr->_for.afterthought, afterthought,
			NULL);
		if (type_has_error(ctx, afterthought->result)) {
			error(ctx, aexpr->_for.afterthought->loc, afterthought,
				"Cannot ignore error here");
		}
	}

	struct expression *body = xcalloc(1, sizeof(struct expression));
	expr->_for.body = body;
	check_expression(ctx, aexpr->_for.body, body, NULL);
	if (type_has_error(ctx, body->result)) {
		error(ctx, aexpr->_for.body->loc, body,
			"Cannot ignore error here");
	}

	struct expression evaled;
	if (eval_expr(ctx, expr->_for.cond, &evaled) && evaled.literal.bval) {
		expr->result = &builtin_type_never;
	}
}

static void
check_expr_for_each(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	struct expression *binding = xcalloc(1, sizeof(struct expression));
	struct expression *initializer = xcalloc(1, sizeof(struct expression));

	expr->_for.bindings = binding;
	binding->type = EXPR_BINDING;
	binding->result = &builtin_type_void;
	binding->binding.initializer = initializer;

	struct ast_expression_binding *abinding = &aexpr->_for.bindings->binding;

	const struct type *binding_type = NULL, *init_type_hint = NULL;

	if (abinding->type != NULL) {
		binding_type = type_store_lookup_atype(ctx, abinding->type);

		// Construct a type hint for the init expression. For example,
		// if the type hint is *int and we are in a &.., we would have
		// to do: *int -> int -> [_]int
		init_type_hint = binding_type;

		switch (expr->_for.kind) {
		case FOR_EACH_POINTER:
			init_type_hint = type_dealias(ctx, init_type_hint);
			if (init_type_hint->storage != STORAGE_POINTER) {
				error(ctx, aexpr->loc, expr,
					"Expected pointer type");
				return;
			}
			init_type_hint = init_type_hint->pointer.referent;
			// fallthrough
		case FOR_EACH_VALUE:
			init_type_hint = type_store_lookup_array(ctx, aexpr->loc,
				init_type_hint, SIZE_UNDEFINED, false);
			break;
		case FOR_EACH_ITERATOR: {
			struct type_tagged_union tags = { .types = NULL };
			if (init_type_hint->storage == STORAGE_TAGGED) {
				tags = tagged_dup_tags(&init_type_hint->tagged);
			} else {
				tagged_append(&tags, binding_type);
			}
			tagged_append(&tags, &builtin_type_done);
			init_type_hint = type_store_lookup_tagged(ctx,
				aexpr->loc, &tags);
			break;
		}
		default:
			abort(); // unreachable
		}
	}
	check_expression(ctx, abinding->initializer, initializer, init_type_hint);

	const struct type *initializer_type = type_dealias(ctx,
		initializer->result);
	const struct type *var_type = binding_type;
	const struct type *initializer_result;

	switch (expr->_for.kind) {
	case FOR_EACH_POINTER:
		if (abinding->names.next != NULL) {
			error(ctx, abinding->initializer->loc, expr,
				"Cannot unpack tuple by pointer in for-each loop");
			return;
		}
		// fallthrough
	case FOR_EACH_VALUE:
		initializer_type = type_dealias(ctx, check_autodereference(ctx,
			abinding->initializer->loc, initializer_type));

		if (initializer_type->storage != STORAGE_ARRAY
				&& initializer_type->storage != STORAGE_SLICE) {
			error(ctx, abinding->initializer->loc, initializer,
				"Expected array or slice");
			return;
		}
		if (initializer_type->storage == STORAGE_ARRAY
				&& initializer_type->size == SIZE_UNDEFINED) {
			error(ctx, abinding->initializer->loc, initializer,
				"Cannot iterate over array of undefined size");
			return;
		}
		if (expr->_for.kind == FOR_EACH_VALUE) {
			initializer_result = initializer_type->array.members;
		} else {
			initializer_result = type_store_lookup_pointer(ctx,
				aexpr->loc, initializer_type->array.members, false, false);
		}
		break;
	case FOR_EACH_ITERATOR:
		if (initializer_type->storage != STORAGE_TAGGED) {
			error(ctx, abinding->initializer->loc, initializer,
				"Expected tagged union");
			return;
		}

		// Remove all done tags and aliases of it from the tagged union
		struct type_tagged_union tags =
			tagged_dup_tags(&initializer_type->tagged);
		int done_tags_found = 0;
		size_t new_len = 0;
		for (size_t i = 0; i < tags.len; i++) {
			if (type_dealias(ctx, tags.types[i])->storage == STORAGE_DONE) {
				done_tags_found++;
				continue;
			}
			tags.types[new_len++] = tags.types[i];
		}
		tags.len = new_len;
		if (done_tags_found != 1) {
			error(ctx, abinding->initializer->loc, initializer,
				"Tagged union must contain exactly one done type");
			return;
		}
		initializer_result = type_store_reduce_result(ctx,
			abinding->initializer->loc, &tags);
		break;
	default:
		abort();
	}

	if (var_type == NULL) {
		var_type = initializer_result;
	}
	if (var_type->size == SIZE_UNDEFINED) {
		error(ctx, abinding->initializer->loc, binding,
			"Cannot create binding of undefined size");
		// error is recoverable
	}
	if (abinding->names.next != NULL) {
		if (!create_unpack_bindings(ctx, var_type, initializer->loc,
				&abinding->names, abinding->is_static, &binding->binding)) {
			mkerror(binding);
		
		};
	} else if (abinding->names.name != NULL) {
		binding->binding.object = scope_insert_at(ctx->scope, O_BIND,
			abinding->names.name, abinding->names.name, var_type, NULL,
			abinding->names.loc);
	}

	if (binding_type != NULL && !type_is_assignable(ctx, var_type, initializer_result)) {
		char *init = gen_typename(initializer_result);
		char *bind = gen_typename(var_type);
		error(ctx, aexpr->loc, expr,
			"Initializer of type %s is not assignable to binding of type %s",
			init, bind);
		free(init);
		free(bind);
		return;
	}

	struct expression *body = xcalloc(1, sizeof(struct expression));
	expr->_for.body = body;

	if (expr->_for.kind != FOR_EACH_ITERATOR
			&& initializer->type == EXPR_ACCESS
			&& initializer->access.type == ACCESS_IDENTIFIER) {
		initializer->access.object->flags
			|= SO_FOR_EACH_SUBJECT;

		check_expression(ctx, aexpr->_for.body, body, NULL);

		initializer->access.object->flags
			&= ~(SO_FOR_EACH_SUBJECT);
	} else {
		check_expression(ctx, aexpr->_for.body, body, NULL);
	}

	if (type_has_error(ctx, body->result)) {
		error(ctx, aexpr->_for.body->loc, body,
			"Cannot ignore error here");
	}
}

static void
check_expr_for(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	expr->type = EXPR_FOR;
	expr->result = &builtin_type_void;
	expr->_for.kind = aexpr->_for.kind;

	struct scope *scope = scope_push(&ctx->scope, SCOPE_LOOP,
		ctx->scopes);
	scope->hint = hint;
	expr->_for.scope = scope;

	switch (expr->_for.kind) {
	case FOR_ACCUMULATOR:
		check_expr_for_accumulator(ctx, aexpr, expr);
		break;
	case FOR_EACH_VALUE:
	case FOR_EACH_POINTER:
	case FOR_EACH_ITERATOR:
		check_expr_for_each(ctx, aexpr, expr);
		break;
	}

	scope_pop(&ctx->scope);

	// The else branch is not evaluated in the loop scope.
	expr->_for.else_branch = xcalloc(1, sizeof(struct expression));
	if (aexpr->_for.else_branch) {
		check_expression(ctx, aexpr->_for.else_branch,
			expr->_for.else_branch, hint);
	} else {
		expr->_for.else_branch->type = EXPR_LITERAL;
		expr->_for.else_branch->result = &builtin_type_void;
	}
	// Check this later, because we should unconditionally typecheck the
	// else branch
	if (expr->result != &builtin_type_never) {
		expr->result = expr->_for.else_branch->result;
	} else {
		expr_destroy(expr->_for.else_branch);
		expr->_for.else_branch = NULL;
	};

	// If every possible result type is assignable to the hint, just set the
	// hint as the result type.
	bool assignable_to_hint = true;
	if (hint && type_is_assignable(ctx, hint, expr->result)) {
		for (size_t i = 0; i < scope->results.len; i++) {
			if (!type_is_assignable(ctx, hint, scope->results.types[i])) {
				assignable_to_hint = false;
				break;
			}
		}
	} else {
		assignable_to_hint = false;
	}
	if (assignable_to_hint) {
		// If we were going to end up with `never` as our result, keep
		// it regardless of the hint
		if (scope->results.len != 0 || expr->_for.else_branch) {
			expr->result = hint;
		}
	} else {
		tagged_append(&scope->results, expr->result);
		expr->result = type_store_reduce_result(ctx,
			aexpr->loc, &scope->results);
	}

	// Lower the break values to the result type.
	for (struct yield *yield = scope->yields; yield;) {
		*yield->expression = lower_implicit_cast(ctx, expr->result,
			*yield->expression);

		struct yield *next = yield->next;
		free(yield);
		yield = next;
	}
	if (expr->_for.else_branch) {
		expr->_for.else_branch =
			lower_implicit_cast(ctx, expr->result, expr->_for.else_branch);
	}
}

static void
check_expr_if(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	expr->type = EXPR_IF;

	struct expression *cond, *true_branch, *false_branch;

	cond = xcalloc(1, sizeof(struct expression));
	expr->_if.cond = cond;
	check_expression(ctx, aexpr->_if.cond, cond, &builtin_type_bool);

	true_branch = xcalloc(1, sizeof(struct expression));
	expr->_if.true_branch = true_branch;
	check_expression(ctx, aexpr->_if.true_branch, true_branch, hint);
	false_branch = xcalloc(1, sizeof(struct expression));
	expr->_if.false_branch = false_branch;
	if (aexpr->_if.false_branch) {
		check_expression(ctx, aexpr->_if.false_branch, false_branch, hint);
	} else {
		false_branch->type = EXPR_LITERAL;
		false_branch->result = &builtin_type_void;
	}
	const struct type *fresult = false_branch->result;
	if (hint && type_is_assignable(ctx, hint, true_branch->result)
			&& type_is_assignable(ctx, hint, fresult)) {
		expr->result = hint;
	} else {
		const struct type *tags[] = { fresult, true_branch->result };
		struct type_tagged_union tagged = { .types = tags, .len = 2 };
		expr->result = type_store_reduce_result(ctx, aexpr->loc, &tagged);
	}
	true_branch = lower_implicit_cast(ctx, expr->result, true_branch);
	false_branch = lower_implicit_cast(ctx, expr->result, false_branch);
	expr->_if.true_branch = true_branch;
	expr->_if.false_branch = false_branch;

	if (cond->result->storage == STORAGE_INVALID) {
		mkerror(expr);
		return;
	}
	if (type_dealias(ctx, cond->result)->storage != STORAGE_BOOL) {
		error(ctx, aexpr->_if.cond->loc, expr,
			"Expected if condition to be boolean");
		return;
	}

}

static void
check_expr_return(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr)
{
	expr->type = EXPR_RETURN;
	expr->result = &builtin_type_never;

	struct expression *rval = expr->_return.value =
		xcalloc(1, sizeof(struct expression));
	if (aexpr->control.value) {
		const struct type *hint = NULL;
		if (ctx->fntype) {
			hint = ctx->fntype->func.result;
		}
		check_expression(ctx, aexpr->control.value, rval, hint);
	} else {
		rval->type = EXPR_LITERAL;
		rval->result = &builtin_type_void;
	}
	if (ctx->fntype == NULL) {
		error(ctx, aexpr->loc, NULL, "Cannot return outside a function body");
		return;
	}

	if (!type_is_assignable(ctx, ctx->fntype->func.result, rval->result)) {
		char *rettypename = gen_typename(rval->result);
		char *fntypename = gen_typename(ctx->fntype->func.result);
		error(ctx, aexpr->loc, NULL,
			"Return type %s is not assignable to function result type %s",
			rettypename, fntypename);
		free(rettypename);
		free(fntypename);
		return;
	}
	expr->_return.value = lower_implicit_cast(ctx, ctx->fntype->func.result, rval);
}

static void
check_expr_unarithm(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	struct expression *operand = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, aexpr->unarithm.operand, operand, NULL);
	if (operand->result->storage == STORAGE_INVALID) {
		mkerror(expr);
		return;
	}
	/* The positive magnitude of INT64_MIN cannot be represented by int64_t.
	 * Recognize its direct negative spelling before it is treated as u64. */
	if (aexpr->unarithm.op == AST_UN_MINUS
			&& aexpr->unarithm.operand->type == EXPR_LITERAL
			&& aexpr->unarithm.operand->literal.storage == STORAGE_U64
			&& aexpr->unarithm.operand->literal.uval
				== (uint64_t)INT64_MAX + 1) {
		*expr = (struct expression){
			.type = EXPR_LITERAL,
			.result = type_create_flexible(STORAGE_ICONST,
				INT64_MIN, INT64_MIN),
			.loc = aexpr->loc,
		};
		expr->literal.ival = INT64_MIN;
		return;
	}
	if (aexpr->unarithm.op == AST_UN_PLUS) {
		if (!type_is_numeric(ctx, operand->result)) {
			error(ctx, aexpr->loc, expr,
				"Cannot perform unary plus on non-numeric type");
			return;
		}
		*expr = *operand;
		expr->loc = aexpr->loc;
		return;
	}

	expr->type = EXPR_UNARITHM;
	expr->unarithm.operand = operand;
	expr->unarithm.readonly = aexpr->unarithm.readonly;
	switch (aexpr->unarithm.op) {
	case AST_UN_ADDRESS:
		expr->unarithm.op = UN_ADDRESS;
		break;
	case AST_UN_DEREF:
		expr->unarithm.op = UN_DEREF;
		break;
	case AST_UN_MINUS:
		expr->unarithm.op = UN_MINUS;
		break;
	case AST_UN_NOT:
		expr->unarithm.op = UN_LNOT;
		break;
	case AST_UN_PLUS:
		abort(); // Handled above
	}

	switch (expr->unarithm.op) {
	case UN_LNOT:
		if (type_dealias(ctx, operand->result)->storage != STORAGE_BOOL) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot perform logical NOT (!) on non-boolean type");
			return;
		}
		expr->result = &builtin_type_bool;
		break;
	case UN_BNOT:
		if (!type_is_integer(ctx, operand->result)) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot perform binary NOT (~) on non-integer type");
			return;
		}
		expr->result = operand->result;
		break;
	case UN_MINUS:
		if (!type_is_numeric(ctx, operand->result)) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot perform operation on non-numeric type");
			return;
		}
		if (operand->result->storage == STORAGE_ICONST) {
			// Not technically quite right, but we need
			// operand->result to be lowered with expr->result, and
			// this is correct enough
			const struct type *old = operand->result;
			const struct type *new = type_create_flexible(
				STORAGE_ICONST, -old->flexible.min,
				-old->flexible.max);
			lower_flexible(ctx, old, new);
		}
		expr->result = operand->result;
		break;
	case UN_ADDRESS:;
		const struct type *ptrhint = NULL;
		if (hint && type_dealias(ctx, hint)->storage == STORAGE_POINTER) {
			ptrhint = type_dealias(ctx, hint)->pointer.referent;
			if (type_dealias(ctx, ptrhint)->storage == STORAGE_OPAQUE) {
				ptrhint = NULL;
			}
		}
		if (type_is_flexible(operand->result) && ptrhint) {
			const struct type *promoted =
				promote_flexible(ctx, operand->result, ptrhint);
			if (promoted) {
				operand->result = promoted;
			}
		} else if (ptrhint) {
			uint32_t result_id = type_dealias(ctx, operand->result)->id;
			uint32_t ptrhint_id = type_dealias(ctx, ptrhint)->id;
			if (result_id == ptrhint_id) {
				operand->result = ptrhint;
			}
		}
		expr->result = type_store_lookup_pointer(
			ctx, aexpr->loc, operand->result, false,
			aexpr->unarithm.readonly);
		break;
	case UN_DEREF:
		if (type_dealias(ctx, operand->result)->storage != STORAGE_POINTER) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot de-reference non-pointer type");
			return;
		}
		if (type_dealias(ctx, operand->result)->pointer.nullable) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot dereference nullable pointer type");
			return;
		}
		if (type_dealias(ctx, operand->result)->pointer.referent->size
				== SIZE_UNDEFINED) {
			error(ctx, aexpr->unarithm.operand->loc, expr,
				"Cannot dereference pointer to type of undefined size");
			return;
		}
		expr->result = type_dealias(ctx, operand->result)->pointer.referent;
		break;
	}
}

void
check_expression(struct context *ctx,
	const struct ast_expression *aexpr,
	struct expression *expr,
	const struct type *hint)
{
	expr->loc = aexpr->loc;

	switch (aexpr->type) {
	case EXPR_ACCESS:
		check_expr_access(ctx, aexpr, expr);
		break;
	case EXPR_ASSIGN:
		check_expr_assign(ctx, aexpr, expr);
		break;
	case EXPR_BINARITHM:
		check_expr_binarithm(ctx, aexpr, expr);
		break;
	case EXPR_BINDING:
	case EXPR_DEFINE:
		check_expr_binding(ctx, aexpr, expr);
		break;
	case EXPR_BREAK:
	case EXPR_CONTINUE:
	case EXPR_YIELD:
		check_expr_control(ctx, aexpr, expr);
		break;
	case EXPR_CALL:
		check_expr_call(ctx, aexpr, expr);
		break;
	case EXPR_CAST:
		expr->type = EXPR_CAST;
		expr->cast.kind = C_CAST;
		expr->cast.secondary = type_store_lookup_atype(ctx, aexpr->cast.target);
		expr->cast.value = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, aexpr->cast.value, expr->cast.value, NULL);
		if (expr->cast.value->result->storage == STORAGE_INVALID) {
			mkerror(expr);
			return;
		}
		const struct type *source = type_dealias(ctx, expr->cast.value->result);
		const struct type *target = type_dealias(ctx, expr->cast.secondary);
		if ((!type_is_numeric(ctx, source) || !type_is_numeric(ctx, target))
				&& !(source->storage == STORAGE_NULL &&
					target->storage == STORAGE_POINTER)) {
			char *source_name = gen_typename(source);
			char *target_name = gen_typename(target);
			error(ctx, aexpr->loc, expr,
				"Cannot cast %s to %s", source_name, target_name);
			free(source_name);
			free(target_name);
			return;
		}
		expr->result = expr->cast.secondary;
		expr->cast.lowered = false;
		break;
	case EXPR_COMPOUND:
		check_expr_compound(ctx, aexpr, expr, hint);
		break;
	case EXPR_LITERAL:
		check_expr_literal(ctx, aexpr, expr, hint);
		break;
	case EXPR_FOR:
		check_expr_for(ctx, aexpr, expr, hint);
		break;
	case EXPR_IF:
		check_expr_if(ctx, aexpr, expr, hint);
		break;
	case EXPR_OUTPUT:
		check_expr_output(ctx, aexpr, expr);
		break;
	case EXPR_RETURN:
		check_expr_return(ctx, aexpr, expr);
		break;
	case EXPR_STRUCT:
		abort(); // Source struct literals are not part of Vitte.
	case EXPR_TUPLE:
		abort(); // Tuple expressions are not part of the Vitte source grammar
	case EXPR_UNARITHM:
		check_expr_unarithm(ctx, aexpr, expr, hint);
		break;
	case EXPR_UNDEFINED:
		expr->type = EXPR_UNDEFINED;
		expr->result = &builtin_type_undefined;
		break;
	case EXPR_VAARG:
	case EXPR_VAEND:
	case EXPR_VASTART:
		abort(); // Variadic expressions are not part of the Vitte source grammar
	}
	assert(expr->result);
	flexible_refer(expr->result, &expr->result);
}

void
append_decl(struct context *ctx, struct declaration *decl)
{
	struct declarations *decls = xcalloc(1, sizeof(struct declarations));
	decls->decl = *decl;
	decls->next = ctx->decls;
	ctx->decls = decls;
}

static void
destroy_typed_declarations(struct declarations *decls)
{
	while (decls) {
		struct declarations *next = decls->next;
		switch (decls->decl.decl_type) {
		case DECL_FUNC:
			expr_destroy(decls->decl.func.body);
			break;
		case DECL_CONST:
			expr_destroy((struct expression *)decls->decl.constant.value);
			break;
		case DECL_GLOBAL:
			expr_destroy(decls->decl.global.value);
			break;
		case DECL_TYPE:
			break;
		}
		free(decls);
		decls = next;
	}
}

static void
destroy_identifiers(struct identifiers *identifiers)
{
	while (identifiers) {
		struct identifiers *next = identifiers->next;
		free(identifiers);
		identifiers = next;
	}
}

static void
destroy_module_edges(struct units *modules)
{
	while (modules) {
		struct units *next = modules->next;
		free(modules);
		modules = next;
	}
}

void
unit_destroy(struct unit *unit)
{
	if (!unit) {
		return;
	}
	destroy_typed_declarations(unit->declarations);
	destroy_identifiers(unit->imports);
	struct units *module = unit->modules;
	while (module) {
		struct units *next = module->next;
		struct unit *modunit = module->unit;
		if (modunit) {
			destroy_typed_declarations(modunit->declarations);
			destroy_identifiers(modunit->imports);
			destroy_module_edges(modunit->modules);
			if (modunit->ast) {
				ast_destroy(&modunit->ast->subunits);
				free(modunit->ast);
			}
			free((char *)modunit->source_path);
			free(modunit);
		}
		free(module);
		module = next;
	}
	unit->declarations = NULL;
	unit->imports = NULL;
	unit->modules = NULL;
}

static void
resolve_unresolved(struct context *ctx)
{
	while (ctx->unresolved) {
		struct ast_types *unresolved = ctx->unresolved;
		ctx->unresolved = unresolved->next;
		type_store_lookup_atype(ctx, unresolved->type);
		free(unresolved);
	}
}

static void
check_function(struct context *ctx,
	const struct scope_object *obj,
	const struct ast_decl *adecl)
{
	const struct ast_function_decl *afndecl = &adecl->function;
	ctx->fntype = obj->type;
	if (ctx->fntype->storage == STORAGE_INVALID) {
		return;
	}

	struct declaration _decl = {0};
	struct declaration *decl = &_decl;
	decl->decl_type = DECL_FUNC;
	decl->func.type = obj->type;
	decl->func.flags = afndecl->flags;
	decl->exported = adecl->exported;
	decl->file = adecl->loc.file;

	decl->symbol = ident_to_sym(ctx->itbl, obj->ident);
	decl->ident = mkident(ctx, afndecl->ident, NULL);

	if (!adecl->function.body) {
		if (decl->func.flags != 0) {
			error(ctx, adecl->loc, NULL,
				"Function attributes cannot be used on prototypes");
			return;
		}
		decl->func.body = NULL;
		goto end; // Prototype
	}
	if (afndecl->symbol != NULL && decl->func.flags != 0) {
		error(ctx, adecl->loc, NULL,
			"@symbol cannot be used alongside other function attributes");
	}

	decl->func.scope = scope_push(&ctx->scope, SCOPE_FUNC, ctx->scopes);
	struct ast_function_parameters *params = afndecl->prototype.params;
	while (params) {
		const struct type *type = type_store_lookup_atype(
				ctx, params->type);
		if (obj->type->func.variadism == VARIADISM_SLICE
				&& !params->next) {
			type = type_store_lookup_slice(ctx, params->loc, type);
		}
		if (check_local_name_available(ctx, decl->func.scope,
				params->name, params->loc, "parameter")) {
			scope_insert_at(decl->func.scope, O_BIND, params->name,
					params->name, type, NULL, params->loc);
		}
		params = params->next;
	}

	// TODO: Add function name to errors
	if (decl->func.flags != 0) {
		const char *flag = NULL;
		switch (decl->func.flags) {
		case FN_INIT:
			flag = "@init";
			break;
		case FN_FINI:
			flag = "@fini";
			break;
		case FN_TEST:
			flag = "@test";
			break;
		default:
			assert(0); // unreachable
		}
		if (obj->type->func.result != &builtin_type_void) {
			error(ctx, adecl->loc, NULL, "%s function must return void", flag);
		}
		if (decl->exported) {
			error(ctx, adecl->loc, NULL, "%s function cannot be exported", flag);
		}
		if (afndecl->prototype.params) {
			error(ctx, adecl->loc, NULL, "%s function cannot have parameters", flag);
		} else if (obj->type->func.variadism != VARIADISM_NONE) {
			error(ctx, adecl->loc, NULL, "%s function cannot be variadic", flag);
		}
	}

	struct expression *body = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, afndecl->body, body, obj->type->func.result);
	resolve_unresolved(ctx);

	if (!type_is_assignable(ctx, obj->type->func.result, body->result)) {
		char *restypename = gen_typename(body->result);
		char *fntypename = gen_typename(obj->type->func.result);
		error(ctx, afndecl->body->loc, body,
			"Expression result type %s is not assignable to function result type %s",
			restypename, fntypename);
		free(restypename);
		free(fntypename);
		return;
	}

	if (obj->type->func.result->storage != STORAGE_NEVER &&
			obj->type->func.result->size == SIZE_UNDEFINED) {
		char *fntypename = gen_typename(obj->type->func.result);
		error(ctx, afndecl->body->loc, body,
			"Types with undefined size such as %s cannot be returned, consider using a pointer instead",
			fntypename);
		free(fntypename);
		return;
	}
	decl->func.body = lower_implicit_cast(ctx, obj->type->func.result, body);

	scope_pop(&ctx->scope);
	ctx->fntype = NULL;
end:
	if ((adecl->function.flags & FN_TEST) && !ctx->is_test) {
		return;
	}
	append_decl(ctx, decl);
}

static struct scope_object *
incomplete_decl_create(struct context *ctx, struct location loc,
		struct scope *scope, struct ident *ident, struct ident *name)
{
	struct scope *subunit = ctx->unit->parent;
	ctx->unit->parent = NULL;
	struct scope_object *obj = scope_lookup(scope, name);
	ctx->unit->parent = subunit;

	if (obj) {
		error_norec(ctx, loc, "Duplicate global ident '%s'",
			ident_unparse(ident));
	}
	obj = scope_insert_at(scope, O_SCAN, ident, name, NULL, NULL, loc);
	obj->idecl = xcalloc(1, sizeof(struct incomplete_decl));
	return obj;
}

void
incomplete_decl_free(struct incomplete_decl *decl)
{
	if (!decl) {
		return;
	}
	if (decl->type == IDECL_ENUM_FLD) {
		free(decl->field);
	}
	free(decl);
}

static void
scan_enum_field(struct context *ctx, struct scope *imports,
		struct scope *enum_scope, const struct type *etype,
		struct ast_enum_field *f)
{
	// We have to process the last field first
	// This way, objects in enum_scope will have lnext pointing to
	// the previous element, which is important for implicit enum values.
	if (f->next) {
		scan_enum_field(ctx, imports, enum_scope, etype, f->next);
	}
	assert(etype->storage == STORAGE_ENUM);
	struct incomplete_enum_field *field =
		xcalloc(1, sizeof(struct incomplete_enum_field));
	*field = (struct incomplete_enum_field){
		.field = f,
		.enum_scope = enum_scope,
	};

	struct ident *name = intern_ident(ctx->itbl, f->name->name, etype->alias.name);
	struct scope_object *obj = incomplete_decl_create(
			ctx, f->loc, enum_scope, name, f->name);
	obj->idecl->type = IDECL_ENUM_FLD;
	obj->idecl->imports = imports;
	obj->type = etype,
	obj->idecl->field = field;
}

static void
check_hosted_main(struct context *ctx,
	struct location loc,
	const struct ast_decl *decl,
	struct ident *ident,
	const char *symbol)
{
	if (*ctx->mainsym == '\0' || ctx->is_test) {
		return;
	}
	if (symbol != ctx->mainsym && (symbol != NULL || ident != ctx->mainident)) {
		return;
	}

	const struct ast_function_decl *func;
	if (decl && decl->decl_type == ADECL_FUNC) {
		func = &decl->function;
		if (func->flags != 0) {
			return;
		}
	} else {
		error(ctx, loc, NULL,
			"main must be a function in hosted environment");
		return;
	}

	if (func->body != NULL && !decl->exported) {
		// A custom -m entry is exported by the compiler driver because the
		// Vitte grammar has no source-level export modifier.
		if (symbol != ctx->mainsym
				&& (symbol != NULL || !ident_equal(ident, ctx->mainident))) {
			error(ctx, loc, NULL,
				"main must be exported in hosted environment");
			return;
		}
	}
	if (func->prototype.params != NULL) {
		error(ctx, loc, NULL,
			"main must not have parameters in hosted environment");
		return;
	}
	if (func->prototype.result->storage != STORAGE_VOID) {
		error(ctx, loc, NULL,
			"main must return void in hosted environment");
		return;
	}
}

static void
scan_types(struct context *ctx, struct scope *imp, const struct ast_decl *decl)
{
	const struct ast_type_decl *t = &decl->type;
	struct ident *with_ns = mkident(ctx,  t->ident, NULL);
	check_hosted_main(ctx, decl->loc, NULL, with_ns, NULL);
	struct scope_object *obj = incomplete_decl_create(ctx,
			decl->name_loc, ctx->scope, with_ns, t->ident);
	obj->idecl->decl = (struct ast_decl){
		.decl_type = ADECL_TYPE,
		.loc = decl->loc,
		.name_loc = decl->name_loc,
		.type = *t,
		.exported = decl->exported,
	};
	obj->idecl->imports = imp;
	if (t->type->storage == STORAGE_ENUM) {
		bool exported = obj->idecl->decl.exported;
		const struct type *type = type_store_lookup_enum(
				ctx, t->type, exported);
		if (type->storage == STORAGE_INVALID) {
			return; // error occured
		}
		scope_push((struct scope **)&type->_enum.values, SCOPE_ENUM,
			ctx->scopes);
		scan_enum_field(ctx, imp,
			type->_enum.values, type, t->type->_enum.values);
		type->_enum.values->parent = ctx->defines;
		obj->otype = O_TYPE;
		obj->type = type;
		append_decl(ctx, &(struct declaration){
			.decl_type = DECL_TYPE,
			.file = decl->loc.file,
			.ident = obj->ident,
			.exported = exported,
			.type = type,
		});
	} else {
		obj->idecl->type = IDECL_DECL;
	}
}

static void
unexported_type_error(struct context *ctx,
	struct location loc, const struct type *type)
{
	char *s = gen_typename(type);
	error(ctx, loc, NULL,
		"Can't use unexported type %s in exported declaration", s);
	free(s);
}

static void
check_exported_type(struct context *ctx,
	struct location loc,
	const struct type *type)
{
	switch (type->storage) {
	case STORAGE_ALIAS:
	case STORAGE_ENUM:
		if (!type->alias.exported) {
			unexported_type_error(ctx, loc, type);
		}
		break;
	case STORAGE_ARRAY:
	case STORAGE_SLICE:
		check_exported_type(ctx, loc, type->array.members);
		break;
	case STORAGE_ERROR:
		check_exported_type(ctx, loc, type->error);
		break;
	case STORAGE_FUNCTION:
		for (const struct type_func_param *param = type->func.params;
				param; param = param->next) {
			check_exported_type(ctx, loc, param->type);
		}
		check_exported_type(ctx, loc, type->func.result);
		break;
	case STORAGE_POINTER:
		check_exported_type(ctx, loc, type->pointer.referent);
		break;
	case STORAGE_STRUCT:
	case STORAGE_UNION:
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			check_exported_type(ctx, loc, field->type);
		}
		break;
	case STORAGE_TAGGED:
		for (size_t i = 0; i < type->tagged.len; i++) {
			check_exported_type(ctx, loc, type->tagged.types[i]);
		}
		break;
	case STORAGE_TUPLE:
		for (const struct type_tuple *t = &type->tuple; t; t = t->next) {
			check_exported_type(ctx, loc, t->type);
		}
		break;
	case STORAGE_BOOL:
	case STORAGE_DONE:
	case STORAGE_INVALID:
	case STORAGE_F32:
	case STORAGE_F64:
	case STORAGE_FCONST:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_I8:
	case STORAGE_ICONST:
	case STORAGE_INT:
	case STORAGE_NEVER:
	case STORAGE_NOMEM:
	case STORAGE_NULL:
	case STORAGE_OPAQUE:
	case STORAGE_RCONST:
	case STORAGE_RUNE:
	case STORAGE_SIZE:
	case STORAGE_STRING:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_U8:
	case STORAGE_UINT:
	case STORAGE_UINTPTR:
	case STORAGE_VALIST:
	case STORAGE_VOID:
	case STORAGE_UNDEFINED:
		break;
	}
}

static void
resolve_const(struct context *ctx, struct scope_object *obj)
{
	const struct ast_global_decl *decl = &obj->idecl->decl.constant;

	assert(!decl->symbol); // Invariant

	const struct type *type = NULL;
	if (decl->type) {
		type = type_store_lookup_atype(ctx, decl->type);
	}
	struct expression *init = xcalloc(1, sizeof(struct expression));
	obj->value = xcalloc(1, sizeof(struct expression));
	check_expression(ctx, decl->init, init, type);
	if (!decl->type) {
		type = init->result;
		if (type->storage == STORAGE_NULL) {
			error(ctx, decl->init->loc, obj->value,
				"Null is not a valid type for a constant");
			type = &builtin_type_invalid;
			goto end;
		}
		type = lower_flexible(ctx, type, NULL);
	}
	if (obj->idecl->decl.exported) {
		struct location loc =
			decl->type ? decl->type->loc : decl->init->loc;
		check_exported_type(ctx, loc, type);
	}
	if (!type_is_assignable(ctx, type, init->result)) {
		char *typename1 = gen_typename(init->result);
		char *typename2 = gen_typename(type);
		error(ctx, decl->init->loc, obj->value,
			"Initializer type %s is not assignable to constant type %s",
			typename1, typename2);
		free(typename1);
		free(typename2);
		type = &builtin_type_invalid;
		goto end;
	}
	if (decl->type) {
		if (decl->type->storage == STORAGE_ARRAY
				&& decl->type->array.contextual) {
			type = lower_flexible(ctx, init->result, NULL);
		} else {
			init = lower_implicit_cast(ctx, type, init);
		}
	} else {
		init = lower_implicit_cast(ctx, type, init);
	}

	if (!eval_expr(ctx, init, obj->value)) {
		error(ctx, decl->init->loc, obj->value,
			"Unable to evaluate initializer at compile time");
		type = &builtin_type_invalid;
		goto end;
	}
end:
	expr_destroy(init);
	obj->otype = O_CONST;

	if (!ctx->defines || ctx->errors) {
		return;
	}
	struct scope_object *shadow_obj = scope_lookup(ctx->defines, obj->ident);
	if (shadow_obj && obj != shadow_obj) {
		// Shadowed by define
		if (type_is_flexible(obj->value->result)
				|| type_is_flexible(shadow_obj->value->result)) {
			const struct type *promoted = promote_flexible(ctx,
				obj->value->result, shadow_obj->value->result);
			if (promoted == NULL) {
				const char *msg;
				char *typename = NULL;
				if (!type_is_flexible(obj->value->result)) {
					msg = "Constant of type %s is shadowed by define of incompatible flexible type";
					typename = gen_typename(obj->value->result);
				} else if (!type_is_flexible(shadow_obj->value->result)) {
					msg = "Constant of flexible type is shadowed by define of incompatible type %s";
					typename = gen_typename(shadow_obj->value->result);
				} else {
					msg = "Constant of flexible type is shadowed by define of incompatible flexible type";
				}
				error(ctx, obj->idecl->decl.loc, NULL, msg, typename);
				free(typename);
			} else {
				shadow_obj->value = lower_implicit_cast(ctx,
					promoted, shadow_obj->value);
			}
		} else if (obj->value->result != shadow_obj->value->result) {
			char *typename = gen_typename(obj->value->result);
			char *shadow_typename = gen_typename(shadow_obj->value->result);
			error(ctx, obj->idecl->decl.loc, NULL,
					"Constant of type %s is shadowed by define of incompatible type %s",
					typename, shadow_typename);
			free(typename);
			free(shadow_typename);
		}
		obj->value = shadow_obj->value;
	}
	append_decl(ctx, &(struct declaration){
		.decl_type = DECL_CONST,
		.file = obj->idecl->decl.loc.file,
		.ident = obj->ident,
		.exported = obj->idecl->decl.exported,
		.constant = {
			.type = type,
			.value = obj->value,
		}
	});
}

static void
resolve_function(struct context *ctx, struct scope_object *obj)
{
	const struct ast_function_decl *decl = &obj->idecl->decl.function;

	const struct ast_type fn_atype = {
		.loc = obj->idecl->decl.loc,
		.storage = STORAGE_FUNCTION,
		.func = decl->prototype,
	};
	const struct type *fntype = type_store_lookup_atype(ctx, &fn_atype);
	if (obj->idecl->decl.exported) {
		check_exported_type(ctx, obj->idecl->decl.loc, fntype);
	}

	obj->otype = O_DECL;
	obj->type = fntype;
}

static void
resolve_global(struct context *ctx, struct scope_object *obj)
{
	const struct ast_global_decl *decl = &obj->idecl->decl.global;
	const struct type *type = NULL;
	bool context = false;
	struct expression *init = NULL, *value = NULL;
	if (decl->type) {
		type = type_store_lookup_atype(ctx, decl->type);
		context = decl->type->storage == STORAGE_ARRAY
			&& decl->type->array.contextual;
		if (context && !decl->init) {
			error(ctx, decl->type->loc, NULL,
				"Cannot infer array length without an initializer");
			type = &builtin_type_invalid;
			goto end;
		}
	}

	if (decl->init) {
		init = xcalloc(1, sizeof(struct expression));
		value = xcalloc(1, sizeof(struct expression));
		check_expression(ctx, decl->init, init, type);
		if (type) {
			if (!type_is_assignable(ctx, type, init->result)) {
				char *typename1 = gen_typename(init->result);
				char *typename2 = gen_typename(type);
				error(ctx, decl->init->loc, value,
					"Initializer type %s is not assignable to global type %s",
					typename1, typename2);
				free(typename1);
				free(typename2);
				type = &builtin_type_invalid;
				goto end;
			}
		} else {
			type = lower_flexible(ctx, init->result, NULL);
		}
		if (context) {
			type = init->result;
		} else {
			init = lower_implicit_cast(ctx, type, init);
		}
		if (type->size == SIZE_UNDEFINED) {
			error(ctx, decl->init->loc, NULL,
				"Cannot initialize object with undefined size");
			type = &builtin_type_invalid;
			goto end;
		}
		assert(type->size != SIZE_UNDEFINED);
		if (type->storage == STORAGE_NULL) {
			error(ctx, decl->init->loc, NULL,
				"Can't initialize global as null without explicit type hint");
			type = &builtin_type_invalid;
			goto end;
		}
		if (!eval_expr(ctx, init, value)) {
			error(ctx, decl->init->loc, value,
				"Unable to evaluate initializer at compile time");
			type = &builtin_type_invalid;
			goto end;
		}
	} else if (type) {
		type = lower_flexible(ctx, type, NULL);
		if (type->size == SIZE_UNDEFINED) {
			error(ctx, decl->type->loc, NULL,
				"Cannot create global with type of undefined size");
			type = &builtin_type_invalid;
			goto end;
		}
		value = xcalloc(1, sizeof(struct expression));
		value->type = EXPR_UNDEFINED;
		value->result = type;
		value->loc = obj->idecl->decl.loc;
	} else {
		error(ctx, obj->idecl->decl.loc, NULL,
			"Global mutable declaration requires a type or initializer");
		type = &builtin_type_invalid;
		goto end;
	}

	if (obj->idecl->decl.exported) {
		struct location loc =
			decl->type ? decl->type->loc : decl->init->loc;
		check_exported_type(ctx, loc, type);
	}

end:;
	expr_destroy(init);
	struct ident *name = mkident(ctx, obj->name, NULL);
	obj->otype = O_DECL;
	obj->type = type;
	if (decl->threadlocal) {
		obj->flags |= SO_THREADLOCAL;
	}

	append_decl(ctx, &(struct declaration){
		.decl_type = DECL_GLOBAL,
		.file = obj->idecl->decl.loc.file,
		.ident = name,
		.symbol = ident_to_sym(ctx->itbl, obj->ident),

		.exported = obj->idecl->decl.exported,
		.global = {
			.type = type,
			.value = value,
			.threadlocal = obj->idecl->decl.global.threadlocal,
		}
	});
}

static void
resolve_enum_field(struct context *ctx, struct scope_object *obj)
{
	assert(obj->idecl->type == IDECL_ENUM_FLD);

	const struct type *type = obj->type;

	struct ident *localname = intern_name(ctx->itbl, obj->ident->name);
	struct scope_object *new =
		scope_lookup(obj->idecl->field->enum_scope, localname);
	if (new != obj) {
		wrap_resolver(ctx, new, resolve_enum_field);
		assert(new->otype == O_CONST);
		obj->otype = O_CONST;
		obj->value = new->value;
		return;
	}

	ctx->scope = obj->idecl->field->enum_scope;
	obj->value = xcalloc(1, sizeof(struct expression));
	obj->value->result = type;
	if (obj->idecl->field->field->value) { // explicit value
		struct expression *initializer =
			xcalloc(1, sizeof(struct expression));
		check_expression(ctx, obj->idecl->field->field->value,
				initializer, type->alias.type);

		if (!type_is_assignable(ctx, type->alias.type, initializer->result)) {
			char *inittypename = gen_typename(initializer->result);
			char *builtintypename = gen_typename(type->alias.type);
			error_norec(ctx, obj->idecl->field->field->value->loc,
				"Enum value type (%s) is not assignable from initializer type (%s) for value %s",
				builtintypename, inittypename, obj->ident->name);
		}

		initializer = lower_implicit_cast(ctx, type, initializer);
		if (!eval_expr(ctx, initializer, obj->value)) {
			error_norec(ctx, obj->idecl->field->field->value->loc,
				"Unable to evaluate constant initializer at compile time");
		}
	} else { // implicit value
		struct scope_object *next = obj->lnext;
		// find previous enum value
		wrap_resolver(ctx, next, resolve_enum_field);
		obj->value->type = EXPR_LITERAL;
		if (type_is_signed(ctx, type_dealias(ctx, type))) {
			if (next == NULL) {
				obj->value->literal.ival = 0;
			} else {
				obj->value->literal.ival = next->value->literal.ival + 1;
			}
		} else {
			if (next == NULL) {
				obj->value->literal.uval = 0;
			} else {
				obj->value->literal.uval = next->value->literal.uval + 1;
			}
		}
	}
	obj->otype = O_CONST;
}

static const struct type *
lookup_enum_type(struct context *ctx, const struct scope_object *obj)
{
	const struct type *enum_type = NULL;

	switch (obj->otype) {
	case O_SCAN: {
		if (obj->idecl->in_progress) {
			// Type alias cycle will be handled in check
			return NULL;
		}

		if (obj->idecl->type != IDECL_DECL ||
				obj->idecl->decl.decl_type != ADECL_TYPE) {
			return NULL;
		}

		if (obj->idecl->decl.type.type->storage == STORAGE_ENUM) {
			assert(false);
		} else if (obj->idecl->decl.type.type->storage == STORAGE_ALIAS) {
			ctx->scope->parent = obj->idecl->imports;
			const struct scope_object *new = scope_lookup(ctx->scope,
					obj->idecl->decl.type.type->alias);
			if (new) {
				obj->idecl->in_progress = true;
				enum_type = lookup_enum_type(ctx, new);
				obj->idecl->in_progress = false;
			}
		}
		break;
	}
	case O_TYPE:
		enum_type = obj->type;
		break;
	default:
		return NULL;
	}

	if (!enum_type) {
		return NULL;
	}

	enum_type = type_dealias(ctx, enum_type);
	if (enum_type->storage != STORAGE_ENUM) {
		return NULL;
	}
	return enum_type;
}

static void
scan_enum_field_aliases(struct context *ctx, struct scope_object *obj)
{
	const struct type *enum_type = lookup_enum_type(ctx, obj);

	if (!enum_type) {
		return;
	}

	// orig->type is (perhaps transitively) an alias of a resolved enum
	// type, which means its dependency graph is a linear chain of
	// resolved types ending with that enum, so we can immediately resolve it
	wrap_resolver(ctx, obj, resolve_type);

	for (const struct scope_object *val = enum_type->_enum.values->objects;
			val; val = val->lnext) {
		struct ast_enum_field *afield =
			xcalloc(1, sizeof(struct ast_enum_field));
		*afield = (struct ast_enum_field){
			.loc = (struct location){0}, // XXX: what to put here?
			.name = (struct ident *)val->name,
		};

		struct incomplete_enum_field *field =
			xcalloc(1, sizeof(struct incomplete_enum_field));
		*field = (struct incomplete_enum_field){
			.field = afield,
			.enum_scope = val->idecl->field->enum_scope,
		};

		struct ident *name =
			intern_ident(ctx->itbl, val->name->name, obj->name);
		struct scope_object *new = incomplete_decl_create(ctx,
				(struct location){0}, ctx->scope, name, name);
		new->idecl->type = IDECL_ENUM_FLD;
		new->type = obj->type;
		new->idecl->field = field;
	}
}

void
resolve_dimensions(struct context *ctx, struct scope_object *obj)
{
	if (obj->idecl->type != IDECL_DECL || obj->idecl->decl.decl_type != ADECL_TYPE) {
		struct location loc;
		if (obj->idecl->type == IDECL_ENUM_FLD) {
			loc = obj->idecl->field->field->loc;
		} else {
			loc = obj->idecl->decl.loc;
		}
		char *ident = ident_unparse(obj->name);
		error(ctx, loc, NULL, "'%s' is not a type", ident);
		free(ident);
		obj->type = &builtin_type_invalid;
		return;
	}
	struct dimensions dim = type_store_lookup_dimensions(ctx,
			obj->idecl->decl.type.type);
	obj->type = xcalloc(1, sizeof(struct type));
	*(struct type *)obj->type = (struct type){
		.size = dim.size,
		.align = dim.align,
	};
}

void
resolve_type(struct context *ctx, struct scope_object *obj)
{
	struct location loc;
	if (obj->idecl->type == IDECL_ENUM_FLD) {
		loc = obj->idecl->field->field->loc;
	} else {
		loc = obj->idecl->decl.loc;
	}

	if (obj->idecl->type != IDECL_DECL || obj->idecl->decl.decl_type != ADECL_TYPE) {
		error_norec(ctx, loc, "'%s' is not a type",
				ident_unparse(obj->name));
	}
	if (obj->idecl->decl.type.parameter) {
		struct type *alias = (struct type *)type_store_lookup_alias(ctx,
			obj->ident, obj->name, &builtin_type_invalid,
			obj->idecl->decl.exported);
		alias->alias.generic_type = obj->idecl->decl.type.type;
		alias->alias.generic_parameter = obj->idecl->decl.type.parameter;
		alias->alias.generic_imports = obj->idecl->imports;
		obj->otype = O_TYPE;
		obj->type = alias;
		obj->idecl->in_progress = false;
		// Check the template even when no concrete specialization is used.
		// A primitive placeholder gives the type parameter a concrete layout
		// while resolving names, nested generic arguments, and field layout.
		type_store_validate_generic(ctx, obj);
		return;
	}

	// compute type dimensions
	struct errors **cur_err = ctx->next;
	struct dimensions dim = type_store_lookup_dimensions(
			ctx, obj->idecl->decl.type.type);
	obj->idecl->in_progress = false;

	// compute type representation and store it
	struct type *alias = (struct type *)type_store_lookup_alias(ctx, obj->ident,
			obj->name, NULL, obj->idecl->decl.exported);
	obj->otype = O_TYPE;
	obj->type = alias;
	if (ctx->next == cur_err) {
		alias->size = dim.size;
		alias->align = dim.align;
		alias->alias.type = type_store_lookup_atype(
			ctx, obj->idecl->decl.type.type);
	} else {
		alias->alias.type = &builtin_type_invalid;
	}
	assert(alias->alias.type != NULL);
	if (obj->idecl->decl.exported) {
		check_exported_type(ctx, obj->idecl->decl.type.type->loc,
			alias->alias.type);
	}
	if (alias->alias.type->storage == STORAGE_NEVER) {
		error(ctx, loc, NULL, "Can't declare type alias of never");
		alias->alias.type = &builtin_type_invalid;
	}

	append_decl(ctx, &(struct declaration){
		.decl_type = DECL_TYPE,
		.file = obj->idecl->decl.loc.file,
		.ident = obj->ident,
		.exported = obj->idecl->decl.exported,
		.type = alias,
	});
}

static struct scope_object *
scan_const(struct context *ctx, struct scope *imports, bool exported,
		struct location loc, const struct ast_global_decl *decl)
{
	struct ident *with_ns = mkident(ctx, decl->ident, NULL);
	check_hosted_main(ctx, loc, NULL, with_ns, NULL);
	struct scope_object *obj = incomplete_decl_create(ctx, loc,
				ctx->scope, with_ns, decl->ident);
	obj->idecl->type = IDECL_DECL;
	obj->idecl->decl = (struct ast_decl){
		.decl_type = ADECL_CONST,
		.loc = loc,
		.name_loc = loc,
		.constant = *decl,
		.exported = exported,
	};
	obj->idecl->imports = imports;
	return obj;
}

static void
scan_decl(struct context *ctx, struct scope *imports, const struct ast_decl *decl)
{
	struct scope_object *obj;
	struct ident *ident;
	switch (decl->decl_type) {
	case ADECL_CONST:
		scan_const(ctx, imports, decl->exported, decl->name_loc, &decl->constant);
		break;
	case ADECL_GLOBAL:
		ident = mkident(ctx, decl->global.ident, decl->global.symbol);
		check_hosted_main(ctx, decl->loc, NULL, ident, decl->global.symbol);
		obj = incomplete_decl_create(ctx, decl->name_loc,
			ctx->scope, ident, decl->global.ident);
		obj->idecl->type = IDECL_DECL;
		obj->idecl->decl = (struct ast_decl){
			.decl_type = ADECL_GLOBAL,
			.loc = decl->loc,
			.name_loc = decl->name_loc,
			.global = decl->global,
			.exported = decl->exported,
		};
		obj->idecl->imports = imports;
		break;
	case ADECL_FUNC:;
		const struct ast_function_decl *func = &decl->function;
		struct ident *name;
		if (func->flags) {
			const char *template = NULL;
			if (func->flags & FN_TEST) {
				template = "testfunc.%d";
			} else if (func->flags & FN_INIT) {
				template = "initfunc.%d";
			} else if (func->flags & FN_FINI) {
				template = "finifunc.%d";
			}
			assert(template);
			ident = name = intern_generated(ctx, template);
		} else {
			ident = mkident(ctx, func->ident, func->symbol);
			name = func->ident;
		}
		obj = incomplete_decl_create(ctx, decl->name_loc,
			ctx->scope, ident, name);
		check_hosted_main(ctx, decl->loc, decl, ident, func->symbol);
		bool exported = decl->exported || (func->symbol == ctx->mainsym
			|| (!func->symbol && ident_equal(ident, ctx->mainident)));
		obj->idecl->type = IDECL_DECL;
		obj->idecl->decl = (struct ast_decl){
			.decl_type = ADECL_FUNC,
			.loc = decl->loc,
			.name_loc = decl->name_loc,
			.function = *func,
			.exported = exported,
		};
		obj->idecl->imports = imports;
		if (func->body == NULL) {
			obj->flags |= SO_EXTERN;
		}
		break;
	case ADECL_TYPE:
		scan_types(ctx, imports, decl);
		break;
	}
}

static void
resolve_decl(struct context *ctx, struct scope_object *obj)
{
	switch (obj->idecl->type) {
	case IDECL_ENUM_FLD:
		resolve_enum_field(ctx, obj);
		return;
	case IDECL_DECL:
		break;
	}

	switch (obj->idecl->decl.decl_type) {
	case ADECL_CONST:
		resolve_const(ctx, obj);
		return;
	case ADECL_GLOBAL:
		resolve_global(ctx, obj);
		return;
	case ADECL_FUNC:
		resolve_function(ctx, obj);
		return;
	case ADECL_TYPE:
		resolve_type(ctx, obj);
		return;
	}
	abort();
}

void
wrap_resolver(struct context *ctx, struct scope_object *obj, resolvefn resolver)
{
	// ensure this declaration wasn't already scanned
	if (!obj || obj->otype != O_SCAN) {
		return;
	}

	// save current subunit and enum context
	struct scope *scope = ctx->scope;
	struct scope *subunit = ctx->unit->parent;
	ctx->unit->parent = NULL;
	const struct type *fntype = ctx->fntype;
	ctx->fntype = NULL;
	struct ast_types *unresolved = ctx->unresolved;
	ctx->unresolved = NULL;

	// load this declaration's subunit context
	ctx->scope = ctx->defines;
	ctx->unit->parent = obj->idecl->imports;

	// resolving a declaration that is already in progress -> cycle
	if (obj->idecl->in_progress) {
		struct location loc;
		if (obj->idecl->type == IDECL_ENUM_FLD) {
			loc = obj->idecl->field->field->loc;
		} else {
			loc = obj->idecl->decl.loc;
		}
		error_norec(ctx, loc, "Circular dependency for '%s'",
			ident_unparse(obj->name));
	}
	obj->idecl->in_progress = true;

	resolver(ctx, obj);

	obj->idecl->in_progress = false;
	resolve_unresolved(ctx);
	// load stored context
	ctx->unresolved = unresolved;
	ctx->fntype = fntype;
	ctx->unit->parent = subunit;
	ctx->scope = scope;
}

static bool
module_already_attached(const struct unit *unit, const struct unit *module)
{
	for (const struct units *entry = unit->modules; entry; entry = entry->next) {
		if (entry->unit == module) {
			return true;
		}
	}
	return false;
}

static void
attach_module(struct unit *unit, struct unit *module)
{
	for (struct units *dependency = module->modules;
			dependency; dependency = dependency->next) {
		attach_module(unit, dependency->unit);
	}
	if (module_already_attached(unit, module)) {
		return;
	}
	struct units **next = &unit->modules;
	while (*next) {
		next = &(*next)->next;
	}
	*next = xcalloc(1, sizeof(struct units));
	(*next)->unit = module;
}

static void
load_import(struct context *ctx, const struct ast_decls *defines,
	struct ast_imports *import, struct scope *scope)
{
	struct unit *module;
	bool cyclic;
	struct scope *mod = module_resolve(ctx, defines, import->ident,
		import->source_path, &module, &cyclic);
	import->resolved = mod != NULL;
	import->resolved_path = module ? module->source_path : NULL;
	if (!mod) {
		char name[IDENT_BUFSIZ];
		ident_unparse_static(import->ident, name);
		error_norec(ctx, import->loc,
			cyclic ? "Circular import involving Vitte module '%s'"
				: "Cannot find Vitte module '%s'",
			name);
	}
	if (ctx->module_unit) {
		attach_module(ctx->module_unit, module);
	}

	for (const struct scope_object *obj = mod->objects;
			obj; obj = obj->lnext) {
		assert(obj->otype != O_SCAN);
		// obj->type and obj->value are a union, so it doesn't matter
		// which is passed into scope_insert
		struct ident *name = intern_name(ctx->itbl, obj->name->name);
		struct scope_object *prior = scope_lookup_local(scope, name);
		if (prior) {
			import->ambiguous = true;
			if (prior->import_source) prior->import_source->ambiguous = true;
		}
		struct scope_object *new = scope_insert_at(scope, obj->otype,
			obj->ident, name, obj->type, NULL, obj->loc);
		new->import_source = import;
		new->flags = obj->flags;
	}
}

static const struct location defineloc = {
	.file = 0,
	.lineno = 1,
	.colno = 1,
};

struct scope *
check_internal(type_store *ts,
	struct modcache **cache,
	struct scope **scopes,
	bool is_test,
	const char *mainsym,
	struct ident *mainident,
	const struct ast_decls *defines,
	const struct ast_unit *aunit,
	struct unit *unit,
	struct intern_table *itbl,
	bool scan_only)
{
	struct context ctx = {0};
	ctx.ns = unit->ns;
	ctx.is_test = is_test;
	ctx.mainsym = mainsym;
	ctx.mainident = mainident;
	ctx.store = ts;
	ctx.next = &ctx.errors;
	ctx.modcache = cache;
	ctx.scopes = scopes;
	ctx.itbl = itbl;
	ctx.module_unit = unit;

	// Top-level scope management involves:
	//
	// - Creating a top-level scope for the whole unit, to which
	//   declarations are added.
	// - Creating a scope for each sub-unit, and populating it with imports.
	//
	// Further down the call frame, subsequent functions will create
	// sub-scopes for each declaration, expression-list, etc.

	// Put defines into a temporary scope (-D on the command line)
	sources[0] = "-D";
	ctx.scope = NULL;
	ctx.unit = scope_push(&ctx.scope, SCOPE_DEFINES, ctx.scopes);
	for (const struct ast_decls *def = defines; def; def = def->next) {
		const struct ast_decl *decl = &def->decl;
		assert(decl->decl_type == ADECL_CONST);
		struct scope_object *obj =
			scan_const(&ctx, NULL, false, defineloc, &decl->constant);
		resolve_const(&ctx, obj);
	}
	ctx.defines = ctx.scope;
	ctx.scope = NULL;
	ctx.defines->parent = ctx.unit = scope_push(&ctx.scope, SCOPE_UNIT,
		ctx.scopes);
	sources[0] = unit->source_path ? unit->source_path : "<unknown>";

	// Populate the imports and put declarations into a scope.
	// Each declaration holds a reference to its subunit's imports
	// A scope gets us:
	//  a) duplicate detection for free
	//  b) a way to find declaration's definition when it's refered to
	struct scope *su_scope = NULL;
	struct identifiers **inext = &unit->imports;
	for (const struct ast_subunit *su = &aunit->subunits;
			su; su = su->next) {
		su_scope = NULL;
		scope_push(&su_scope, SCOPE_SUBUNIT, ctx.scopes);
		for (struct ast_imports *imports = su->imports;
				imports; imports = imports->next) {
			load_import(&ctx, defines, imports, su_scope);

			bool found = false;
			for (struct identifiers *uimports = unit->imports;
					uimports; uimports = uimports->next) {
				if (uimports->ident == imports->ident) {
					found = true;
					break;
				}
			}
			if (!found) {
				struct identifiers *uimport = *inext =
					xcalloc(1, sizeof(struct identifiers));
				uimport->ident = imports->ident;
				inext = &uimport->next;
			}
		}

		for (struct ast_decls *d = su->decls; d; d = d->next) {
			scan_decl(&ctx, su_scope, &d->decl);
		}

	}

	// Find enum aliases and store them in incomplete enum value declarations
	for (struct scope_object *obj = ctx.scope->objects;
			obj; obj = obj->lnext) {
		scan_enum_field_aliases(&ctx, obj);
	}

	// XXX: shadowed declarations are not checked for consistency
	ctx.scope = ctx.defines;

	for (const struct scope_object *obj = ctx.scope->objects;
			obj; obj = obj->lnext) {
		const struct scope_object *shadowed_obj =
			scope_lookup(ctx.unit, obj->name);
		if (!shadowed_obj) {
			continue;
		}
		if (shadowed_obj->otype == O_CONST) {
			continue;
		}
		if (shadowed_obj->otype == O_SCAN) {
			if (shadowed_obj->idecl->type == IDECL_DECL &&
					shadowed_obj->idecl->decl.decl_type == ADECL_CONST) {
				continue;
			}
		}
		error(&ctx, defineloc, NULL, "Define shadows a non-define object");
	}

	// Perform actual declaration resolution
	for (struct scope_object *obj = ctx.unit->objects;
			obj; obj = obj->lnext) {
		wrap_resolver(&ctx, obj, resolve_decl);
		// populate the expression graph
		if (obj->idecl->type == IDECL_DECL && obj->idecl->decl.decl_type == ADECL_FUNC) {
			ctx.unit->parent = obj->idecl->imports;
			check_function(&ctx, obj, &obj->idecl->decl);
		}
	}

	assert(ctx.unresolved == NULL);
	handle_errors(ctx.errors);
	unit->declarations = ctx.decls;
	if (unit->package_module && su_scope) {
		/* A directory import exposes the public declarations of its immediate
		 * .vitl modules as one package scope. */
		for (const struct scope_object *obj = su_scope->objects;
				obj; obj = obj->lnext) {
			struct ident *name = intern_name(ctx.itbl, obj->name->name);
			struct scope_object *copy = scope_insert_at(ctx.unit, obj->otype,
				obj->ident, name, obj->type, NULL, obj->loc);
			copy->flags = obj->flags;
		}
	}

	if (!(scan_only || unit->declarations)) {
		diagnostic_emitf(DIAGNOSTIC_DRIVER, (struct location){0},
			"module contains no declarations");
		diagnostic_flush();
		exit(EXIT_CHECK);
	}

	ctx.unit->parent = NULL;
	ctx.unit->arena_head = *ctx.scopes;
	return ctx.unit;
}

static struct scope *
check_with_mode(type_store *ts,
	bool is_test,
	const char *mainsym,
	struct ident *mainident,
	const struct ast_decls *defines,
	const struct ast_unit *aunit,
	struct unit *unit,
	struct intern_table *itbl,
	bool scan_only)
{
	struct modcache *modcache[MODCACHE_BUCKETS] = {0};
	struct scope *scopes = NULL;
	struct scope *scope = check_internal(ts, modcache, &scopes, is_test, mainsym,
		mainident, defines, aunit, unit, itbl, scan_only);
	for (size_t i = 0; i < MODCACHE_BUCKETS; ++i) {
		struct modcache *item = modcache[i];
		while (item) {
			struct modcache *next = item->next;
			free(item);
			item = next;
		}
	}
	return scope;
}

struct scope *
check(type_store *ts,
	bool is_test,
	const char *mainsym,
	struct ident *mainident,
	const struct ast_decls *defines,
	const struct ast_unit *aunit,
	struct unit *unit,
	struct intern_table *itbl)
{
	return check_with_mode(ts, is_test, mainsym, mainident, defines, aunit,
		unit, itbl, false);
}

struct scope *
check_editor(type_store *ts,
	bool is_test,
	const char *mainsym,
	struct ident *mainident,
	const struct ast_decls *defines,
	const struct ast_unit *aunit,
	struct unit *unit,
	struct intern_table *itbl)
{
	return check_with_mode(ts, is_test, mainsym, mainident, defines, aunit,
		unit, itbl, true);
}
