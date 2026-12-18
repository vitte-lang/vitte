#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gen.h"
#include "qbe.h"
#include "types.h"
#include "util.h"

static struct qbe_value
mkrtfunc(struct gen_context *ctx, char *name)
{
	return (struct qbe_value){
		.kind = QV_GLOBAL,
		.name = name,
		.type = ctx->arch.ptr,
	};
}

void
rtfunc_init(struct gen_context *ctx)
{
	ctx->rt = (struct rt){
		.abort = mkrtfunc(ctx, "vitte_abort"),
		.fixedabort = mkrtfunc(ctx, "vitte_abort_fixed"),
		.memcpy = mkrtfunc(ctx, "vitte_memcpy"),
		.memset = mkrtfunc(ctx, "vitte_memset"),
		.strcmp = mkrtfunc(ctx, "vitte_strcmp"),
		.write = mkrtfunc(ctx, "vitte_write"),
		.output_string = mkrtfunc(ctx, "vitte_io_output_string"),
		.output_i64 = mkrtfunc(ctx, "vitte_io_output_i64"),
		.output_u64 = mkrtfunc(ctx, "vitte_io_output_u64"),
		.output_f64 = mkrtfunc(ctx, "vitte_io_output_f64"),
		.output_bool = mkrtfunc(ctx, "vitte_io_output_bool"),
		.output_rune = mkrtfunc(ctx, "vitte_io_output_rune"),
	};
}

char *
gen_name_owned(struct gen_context *ctx, const char *fmt)
{
	return qbe_own_string(ctx->out, gen_name(&ctx->id, fmt));
}

static struct qbe_value
mkval(const struct gen_value *value, const struct qbe_type *type)
{
	struct qbe_value qval = {0};
	switch (value->kind) {
	case GV_CONST:
		qval.kind = QV_CONST;
		qval.lval = value->lval; // XXX: Kind of hacky
		break;
	case GV_GLOBAL:
		qval.kind = QV_GLOBAL;
		qval.name = value->name;
		qval.threadlocal = value->threadlocal;
		break;
	case GV_TEMP:
		qval.kind = QV_TEMPORARY;
		qval.name = value->name;
		break;
	}
	qval.type = type;
	return qval;
}

struct qbe_value
mkqval(struct gen_context *ctx, const struct gen_value *value)
{
	return mkval(value, qtype_lookup(ctx, value->type, true));
}

struct qbe_value
mklval(struct gen_context *ctx, const struct gen_value *value)
{
	return mkval(value, ctx->arch.ptr);
}

struct qbe_value
mkcopy(struct gen_context *ctx, const struct gen_value *value, const char *fmt)
{
	struct qbe_value qval = mkqval(ctx, value);
	struct qbe_value copy = mkqtmp(ctx, ctx->arch.ptr, fmt);
	pushi(ctx->current, &copy, Q_COPY, &qval, NULL);
	return copy;
}

struct qbe_value
mkqtmp(struct gen_context *ctx, const struct qbe_type *qtype, const char *fmt)
{
	return (struct qbe_value){
		.kind = QV_TEMPORARY,
		.type = qtype,
		.name = gen_name_owned(ctx, fmt),
	};
}

struct gen_value
mkgtemp(struct gen_context *ctx, const struct type *type, const char *fmt)
{
	return (struct gen_value){
		.kind = GV_TEMP,
		.type = type,
		.name = gen_name_owned(ctx, fmt),
	};
}

struct qbe_value
mklabel(struct gen_context *ctx, struct qbe_statement *stmt, const char *fmt)
{
	size_t n = snprintf(NULL, 0, fmt, ctx->id);
	char *l = qbe_own_string(ctx->out, xcalloc(1, n + 1));
	snprintf(l, n + 1, fmt, ctx->id);

	stmt->label = l;
	stmt->type = Q_LABEL;
	ctx->id++;
	return (struct qbe_value){
		.kind = QV_LABEL,
		.name = qbe_own_string(ctx->out, xstrdup(l)),
	};
}

struct qbe_value
compute_tagged_memb_offset(const struct type *subtype)
{
	if (builtin_type_u32.align > subtype->align) {
		return constl(builtin_type_u32.align);
	}
	return constl(subtype->align);
}
