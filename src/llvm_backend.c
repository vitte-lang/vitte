// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <llvm-c/Analysis.h>
#include <llvm-c/BitWriter.h>
#include <llvm-c/Core.h>
#include <llvm-c/DebugInfo.h>
#include <llvm-c/Error.h>
#ifdef VITTE_HAS_LLVM_ORC
#include <llvm-c/LLJIT.h>
#include <llvm-c/Orc.h>
#endif
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/Transforms/PassBuilder.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "expr.h"
#include "hir.h"
#include "identifier.h"
#include "llvm_backend.h"
#include "mir.h"
#include "profile_metrics.h"
#include "types.h"
#include "util.h"

struct llvm_function {
	hir_id hir_declaration_id;
	const struct declaration *decl;
	const struct unit *unit;
	LLVMValueRef value;
	LLVMTypeRef type;
	bool c_abi;
	LLVMMetadataRef debug_file;
	LLVMMetadataRef debug_scope;
	struct llvm_function *next;
};

struct llvm_global {
	const struct declaration *decl;
	LLVMValueRef value;
	struct llvm_global *next;
};

struct llvm_local {
	const struct scope_object *object;
	LLVMValueRef value;
	bool address;
	struct llvm_local *next;
};

struct llvm_incoming {
	LLVMValueRef value;
	LLVMBasicBlockRef block;
	struct llvm_incoming *next;
};

struct llvm_scope_frame {
	const struct scope *scope;
	LLVMBasicBlockRef end;
	LLVMMetadataRef debug_scope;
	struct llvm_incoming *incoming;
	struct llvm_scope_frame *previous;
};

struct llvm_loop_frame {
	const struct scope *scope;
	LLVMBasicBlockRef break_target;
	LLVMBasicBlockRef continue_target;
	size_t exits;
	struct llvm_loop_frame *previous;
};

struct llvm_context {
	const struct hir_unit *hir;
	LLVMContextRef context;
	LLVMModuleRef module;
	LLVMBuilderRef builder;
	LLVMDIBuilderRef debug_builder;
	LLVMTargetMachineRef machine;
	struct intern_table *itbl;
	struct llvm_function *functions;
	struct llvm_global *globals;
	struct llvm_function *current_function;
	LLVMValueRef entry_function;
	const struct unit *selected_unit;
	const char *target_triple;
	const char *entry_symbol;
	bool wrap_entry;
	bool split_modules;
	struct llvm_local *locals;
	struct llvm_scope_frame *scopes;
	struct llvm_loop_frame *loops;
	const char *current_source_path;
	LLVMMetadataRef debug_compile_unit;
	LLVMMetadataRef debug_file;
	LLVMMetadataRef debug_scope;
	enum llvm_backend_debug_info debug_info;
	const vitte_build_security *security;
	bool optimized;
	bool debug_builder_finalized;
	enum llvm_backend_result result;
	char *error;
	size_t error_size;
};

static LLVMValueRef lower_literal(struct llvm_context *, const struct expression *);

static atomic_flag llvm_target_init_lock = ATOMIC_FLAG_INIT;
static bool llvm_target_initialized;
static bool llvm_target_init_result;

static char *
backend_symbol_name(const struct ident *ident)
{
	char *name = ident_unparse(ident);
	if (!name) return NULL;
	for (size_t i = 0; name[i] && name[i + 1];) {
		if (name[i] == ':' && name[i + 1] == ':') {
			name[i] = '.';
			memmove(name + i + 1, name + i + 2, strlen(name + i + 2) + 1);
		} else {
			++i;
		}
	}
	return name;
}

static void
set_error(struct llvm_context *ctx, enum llvm_backend_result result,
	const char *format, ...)
{
	if (ctx->result != LLVM_BACKEND_SUCCESS) return;
	ctx->result = result;
	if (!ctx->error || ctx->error_size == 0) return;
	va_list arguments;
	va_start(arguments, format);
	(void)vsnprintf(ctx->error, ctx->error_size, format, arguments);
	va_end(arguments);
}

static bool
is_integer_storage(enum type_storage storage)
{
	switch (storage) {
	case STORAGE_BOOL:
	case STORAGE_I8:
	case STORAGE_I16:
	case STORAGE_I32:
	case STORAGE_I64:
	case STORAGE_INT:
	case STORAGE_RUNE:
	case STORAGE_SIZE:
	case STORAGE_U8:
	case STORAGE_U16:
	case STORAGE_U32:
	case STORAGE_U64:
	case STORAGE_UINT:
	case STORAGE_UINTPTR:
		return true;
	default:
		return false;
	}
}

static bool
is_float_storage(enum type_storage storage)
{
	return storage == STORAGE_F32 || storage == STORAGE_F64;
}

static const struct type *
resolved_type(const struct type *source)
{
	const struct type *type = type_dealias(NULL, source);
	if (type->storage == STORAGE_FCONST) return &builtin_type_f64;
	if (type->storage == STORAGE_RCONST) return &builtin_type_rune;
	if (type->storage == STORAGE_ICONST) {
		if (type->flexible.min >= INT32_MIN
				&& type->flexible.max <= INT32_MAX)
			return &builtin_type_i32;
		return &builtin_type_i64;
	}
	return type;
}

static LLVMMetadataRef
create_debug_file(struct llvm_context *ctx, const char *path)
{
	if (!ctx->debug_builder) return NULL;
	if (!path || !*path) path = "unknown.vit";
	const char *separator = NULL;
	for (const char *cursor = path; *cursor; ++cursor)
		if (*cursor == '/' || *cursor == '\\') separator = cursor;
	const char *filename = separator ? separator + 1 : path;
	size_t directory_length = separator
		? (size_t)(separator - path) : 1;
	char *directory = xcalloc(directory_length + 1, 1);
	if (!directory) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while creating source debug metadata");
		return NULL;
	}
	if (separator) {
		if (directory_length == 0) {
			directory[0] = path[0];
			directory[1] = '\0';
			directory_length = 1;
		} else {
			memcpy(directory, path, directory_length);
			directory[directory_length] = '\0';
		}
	} else {
		directory[0] = '.';
		directory[1] = '\0';
	}
	LLVMMetadataRef file = LLVMDIBuilderCreateFile(ctx->debug_builder,
		filename, strlen(filename), directory, directory_length);
	free(directory);
	if (!file)
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create source file debug metadata for '%s'", path);
	return file;
}

static const char *
declaration_source_path(const struct unit *unit,
	const struct declaration *decl)
{
	if (decl->file > 0 && full_sources
			&& (size_t)decl->file <= nsources && full_sources[decl->file])
		return full_sources[decl->file];
	return unit ? unit->source_path : NULL;
}

static bool
create_debug_metadata(struct llvm_context *ctx, const struct unit *unit,
	const char *triple, enum llvm_backend_optimization optimization)
{
	if (ctx->debug_info == LLVM_BACKEND_DEBUG_NONE) return true;
	ctx->debug_builder = LLVMCreateDIBuilder(ctx->module);
	if (!ctx->debug_builder) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create a debug information builder");
		return false;
	}
	LLVMSetIsNewDbgInfoFormat(ctx->module, 1);
	const char *primary_source = unit->source_path;
	if ((!primary_source || !*primary_source) && full_sources
			&& nsources > 0) primary_source = full_sources[1];
	ctx->debug_file = create_debug_file(ctx, primary_source);
	if (!ctx->debug_file) return false;
	LLVMDWARFEmissionKind emission = ctx->debug_info == LLVM_BACKEND_DEBUG_LINES
		? LLVMDWARFEmissionLineTablesOnly : LLVMDWARFEmissionFull;
	ctx->debug_compile_unit = LLVMDIBuilderCreateCompileUnit(
		ctx->debug_builder, LLVMDWARFSourceLanguageC,
		ctx->debug_file, "Vitte LLVM compiler", sizeof("Vitte LLVM compiler") - 1,
		optimization != LLVM_BACKEND_O0, "", 0, 0, "", 0, emission,
		0, 0, 0, "", 0, "", 0);
	if (!ctx->debug_compile_unit) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create a debug compile unit");
		return false;
	}
	LLVMTypeRef i32 = LLVMInt32TypeInContext(ctx->context);
	LLVMMetadataRef metadata_version = LLVMValueAsMetadata(LLVMConstInt(i32,
		LLVMDebugMetadataVersion(), 0));
	LLVMAddModuleFlag(ctx->module, LLVMModuleFlagBehaviorWarning,
		"Debug Info Version", sizeof("Debug Info Version") - 1,
		metadata_version);
	LLVMMetadataRef dwarf_version = LLVMValueAsMetadata(LLVMConstInt(i32, 4, 0));
	LLVMAddModuleFlag(ctx->module, LLVMModuleFlagBehaviorWarning,
		"Dwarf Version", sizeof("Dwarf Version") - 1, dwarf_version);
	if (strstr(triple, "windows") || strstr(triple, "win32")
			|| strstr(triple, "mingw")) {
		LLVMMetadataRef codeview = LLVMValueAsMetadata(LLVMConstInt(i32, 1, 0));
		LLVMAddModuleFlag(ctx->module, LLVMModuleFlagBehaviorWarning,
			"CodeView", sizeof("CodeView") - 1, codeview);
	}
	return true;
}

static LLVMMetadataRef
debug_type(struct llvm_context *ctx, const struct type *source)
{
	if (!ctx->debug_builder || !source) return NULL;
	const struct type *type = resolved_type(source);
	const char *name = type_storage_unparse(type->storage);
	LLVMDWARFTypeEncoding encoding = 0;
	switch (type->storage) {
	case STORAGE_BOOL:
		name = "Bool";
		encoding = 0x02; /* DW_ATE_boolean */
		break;
	case STORAGE_F32:
		name = "f32";
		encoding = 0x04; /* DW_ATE_float */
		break;
	case STORAGE_F64:
		name = "f64";
		encoding = 0x04; /* DW_ATE_float */
		break;
	case STORAGE_RUNE:
		name = "rune";
		encoding = 0x10; /* DW_ATE_UTF */
		break;
	default:
		if (is_integer_storage(type->storage))
			encoding = type_is_signed(NULL, type) ? 0x05 : 0x07;
		break;
	}
	if (!name || !*name || !type->size || !encoding)
		return LLVMDIBuilderCreateUnspecifiedType(ctx->debug_builder,
			name && *name ? name : "unsupported",
			strlen(name && *name ? name : "unsupported"));
	return LLVMDIBuilderCreateBasicType(ctx->debug_builder, name,
		strlen(name), (uint64_t)type->size * 8, encoding, LLVMDIFlagZero);
}

static LLVMMetadataRef
debug_location(struct llvm_context *ctx, struct location location)
{
	if (!ctx->debug_builder || !ctx->debug_scope || location.lineno < 1)
		return NULL;
	unsigned int column = location.colno > 0 ? (unsigned int)location.colno : 1;
	return LLVMDIBuilderCreateDebugLocation(ctx->context,
		(unsigned int)location.lineno, column, ctx->debug_scope, NULL);
}

static LLVMTypeRef
lower_type(struct llvm_context *ctx, const struct type *source)
{
	if (!source) {
		set_error(ctx, LLVM_BACKEND_FAILURE, "missing checked Vitte type");
		return NULL;
	}
	const struct type *type = resolved_type(source);
	if (is_integer_storage(type->storage)) {
		if (type->storage == STORAGE_BOOL)
			return LLVMInt1TypeInContext(ctx->context);
		if (type->size == 0 || type->size > UINT_MAX / 8) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"integer type has unsupported size %zu", type->size);
			return NULL;
		}
		return LLVMIntTypeInContext(ctx->context,
			(unsigned int)(type->size * 8));
	}
	if (type->storage == STORAGE_F32)
		return LLVMFloatTypeInContext(ctx->context);
	if (type->storage == STORAGE_F64)
		return LLVMDoubleTypeInContext(ctx->context);
	if (type->storage == STORAGE_STRING) {
		LLVMTypeRef fields[] = {
			LLVMPointerType(LLVMInt8TypeInContext(ctx->context), 0),
			LLVMIntPtrTypeForASInContext(ctx->context,
				LLVMGetModuleDataLayout(ctx->module), 0),
			LLVMIntPtrTypeForASInContext(ctx->context,
				LLVMGetModuleDataLayout(ctx->module), 0),
		};
		return LLVMStructTypeInContext(ctx->context, fields, 3, 0);
	}
	if (type->storage == STORAGE_POINTER)
		return LLVMPointerType(LLVMInt8TypeInContext(ctx->context), 0);
	if (type->storage == STORAGE_ARRAY) {
		if (type->array.length == SIZE_UNDEFINED
				|| type->array.length > UINT_MAX) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"LLVM lowering requires a bounded array with a representable length");
			return NULL;
		}
		LLVMTypeRef member = lower_type(ctx, type->array.members);
		return member ? LLVMArrayType(member,
			(unsigned int)type->array.length) : NULL;
	}
	if (type->storage == STORAGE_SLICE) {
		LLVMTypeRef member = lower_type(ctx, type->array.members);
		if (!member) return NULL;
		LLVMTypeRef pointer = LLVMPointerType(member, 0);
		LLVMTypeRef size = LLVMIntPtrTypeForASInContext(ctx->context,
			LLVMGetModuleDataLayout(ctx->module), 0);
		LLVMTypeRef fields[] = { pointer, size, size };
		LLVMTypeRef slice = LLVMStructTypeInContext(ctx->context,
			fields, 3, 0);
		LLVMTargetDataRef layout = LLVMGetModuleDataLayout(ctx->module);
		if (layout && (LLVMABISizeOfType(layout, slice) != type->size
				|| LLVMABIAlignmentOfType(layout, slice) != type->align)) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"Vitte slice layout disagrees with LLVM target layout");
			return NULL;
		}
		return slice;
	}
	if (type->storage == STORAGE_STRUCT) {
		char name[64];
		(void)snprintf(name, sizeof(name), "vitte.struct.%u", type->id);
		LLVMTypeRef structure = LLVMGetTypeByName2(ctx->context, name);
		if (structure && !LLVMIsOpaqueStruct(structure)) return structure;
		if (!structure) structure = LLVMStructCreateNamed(ctx->context, name);
		if (!structure) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"LLVM could not create Vitte structure '%s'", name);
			return NULL;
		}
		size_t count = 0;
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			if (count == UINT_MAX) {
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"Vitte structure has too many fields for the LLVM C API");
				return NULL;
			}
			++count;
		}
		LLVMTypeRef *fields = count ? xcalloc(count, sizeof(*fields)) : NULL;
		if (count && !fields) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"out of memory while lowering Vitte structure fields");
			return NULL;
		}
		size_t index = 0;
		for (const struct struct_field *field = type->struct_union.fields;
				field; field = field->next) {
			fields[index] = lower_type(ctx, field->type);
			if (!fields[index]) {
				free(fields);
				return NULL;
			}
			++index;
		}
		LLVMStructSetBody(structure, fields, (unsigned int)count,
			type->struct_union.packed);
		free(fields);
		LLVMTargetDataRef layout = LLVMGetModuleDataLayout(ctx->module);
		if (layout) {
			unsigned long long size = LLVMABISizeOfType(layout, structure);
			unsigned int alignment = LLVMABIAlignmentOfType(layout, structure);
			if (size != type->size || alignment != type->align) {
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"Vitte structure layout (%zu bytes, align %zu) disagrees with LLVM target layout (%llu bytes, align %u)",
					type->size, type->align, size, alignment);
				return NULL;
			}
			index = 0;
			for (const struct struct_field *field = type->struct_union.fields;
					field; field = field->next, ++index) {
				if (LLVMOffsetOfElement(layout, structure,
						(unsigned int)index) != field->offset) {
					set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
						"Vitte structure field offset disagrees with LLVM target layout");
					return NULL;
				}
			}
		}
		return structure;
	}
	if (type->storage == STORAGE_VOID || type->storage == STORAGE_NEVER
			|| type->storage == STORAGE_DONE)
		return LLVMVoidTypeInContext(ctx->context);
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"LLVM migration slice does not yet lower Vitte type '%s'",
		type_storage_unparse(type->storage));
	return NULL;
}

static bool
c_abi_integer_aggregate(const struct type *source)
{
	const struct type *type = resolved_type(source);
	if (type->storage != STORAGE_STRUCT
			|| (type->size != 1 && type->size != 2
				&& type->size != 4 && type->size != 8)) return false;
	if (builtin_type_size.size != 8) return false;
	size_t end = 0;
	for (const struct struct_field *field = type->struct_union.fields;
			field; field = field->next) {
		const struct type *field_type = resolved_type(field->type);
		if (!is_integer_storage(field_type->storage)
				|| field->offset != end
				|| field_type->size > type->size - end)
			return false;
		end += field_type->size;
	}
	return end == type->size;
}

static bool
c_abi_indirect_aggregate(const struct type *source)
{
	const struct type *type = resolved_type(source);
	return (type->storage == STORAGE_STRING
			|| type->storage == STORAGE_SLICE)
		&& builtin_type_size.size == 8
		&& type->size == 3 * builtin_type_size.size;
}

static bool
c_abi_indirect_parameter_uses_byval(const struct llvm_context *ctx)
{
	/* Clang's Darwin AArch64 ABI passes large aggregates by an ordinary
	 * pointer to caller-owned storage. Other supported 64-bit host ABIs use
	 * LLVM's byval parameter attribute for the same source-level C type. */
	return ctx->target_triple
		&& strncmp(ctx->target_triple, "x86_64-", sizeof("x86_64-") - 1) == 0;
}

static LLVMTypeRef
lower_function_value_type(struct llvm_context *ctx, const struct type *source,
	bool c_abi)
{
	const struct type *type = resolved_type(source);
	if (c_abi && c_abi_indirect_aggregate(type)) {
		LLVMTypeRef aggregate = lower_type(ctx, type);
		return aggregate ? LLVMPointerType(aggregate, 0) : NULL;
	}
	if (c_abi && type->storage == STORAGE_STRUCT) {
		if (!c_abi_integer_aggregate(type)) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"C ABI lowering for this by-value Vitte structure is not implemented for the current target");
			return NULL;
		}
		return LLVMIntTypeInContext(ctx->context,
			(unsigned int)(type->size * 8));
	}
	return lower_type(ctx, type);
}

static size_t
function_parameter_count(const struct type *type)
{
	size_t count = 0;
	for (const struct type_func_param *param = type->func.params;
			param; param = param->next) {
		if (param->type->size != 0) ++count;
	}
	return count;
}

static LLVMTypeRef
lower_function_type(struct llvm_context *ctx, const struct type *type,
	bool c_abi)
{
	if (type->storage != STORAGE_FUNCTION) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked function declaration has a non-function type");
		return NULL;
	}
	if (type->func.variadism != VARIADISM_NONE) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"variadic Vitte functions are not in the current LLVM migration slice");
		return NULL;
	}
	const struct type *result_source = resolved_type(type->func.result);
	bool indirect_result = c_abi
		&& c_abi_indirect_aggregate(result_source);
	size_t count = function_parameter_count(type);
	if (indirect_result && count == SIZE_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"function has too many parameters for the LLVM C API");
		return NULL;
	}
	if (indirect_result) ++count;
	if (count > UINT_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"function has too many parameters for the LLVM C API");
		return NULL;
	}
	LLVMTypeRef *params = count ? xcalloc(count, sizeof(*params)) : NULL;
	if (count && !params) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while lowering function parameters");
		return NULL;
	}
	size_t index = 0;
	if (indirect_result) {
		LLVMTypeRef aggregate = lower_type(ctx, result_source);
		if (!aggregate) {
			free(params);
			return NULL;
		}
		params[index++] = LLVMPointerType(aggregate, 0);
	}
	for (const struct type_func_param *param = type->func.params;
			param; param = param->next) {
		if (param->type->size == 0) continue;
		if (!params || index >= count) {
			free(params);
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"function parameter count changed during LLVM type lowering");
			return NULL;
		}
		params[index] = lower_function_value_type(ctx, param->type, c_abi);
		if (!params[index]) {
			free(params);
			return NULL;
		}
		++index;
	}
	if (index != count) {
		free(params);
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"function parameter count changed during LLVM type lowering");
		return NULL;
	}
	LLVMTypeRef result = indirect_result
		? LLVMVoidTypeInContext(ctx->context)
		: lower_function_value_type(ctx, type->func.result, c_abi);
	if (!result) {
		free(params);
		return NULL;
	}
	LLVMTypeRef function_type = LLVMFunctionType(result, params,
		(unsigned int)count, 0);
	free(params);
	return function_type;
}

static unsigned int
integer_extension_attribute_kind(const struct type *source)
{
	if (!source) return 0;
	const struct type *type = resolved_type(source);
	if (!is_integer_storage(type->storage)
			|| type->size >= builtin_type_int.size)
		return 0;
	const char *name = type->storage == STORAGE_BOOL
		|| !type_is_signed(NULL, type) ? "zeroext" : "signext";
	return LLVMGetEnumAttributeKindForName(name, strlen(name));
}

static void
add_integer_extension_attribute(struct llvm_context *ctx, LLVMValueRef value,
	LLVMAttributeIndex index, const struct type *source, bool callsite)
{
	unsigned int kind = integer_extension_attribute_kind(source);
	if (kind == 0 || ctx->result != LLVM_BACKEND_SUCCESS) return;
	LLVMAttributeRef attribute = LLVMCreateEnumAttribute(ctx->context, kind, 0);
	if (!attribute) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"could not create integer ABI extension attribute");
		return;
	}
	if (callsite)
		LLVMAddCallSiteAttribute(value, index, attribute);
	else
		LLVMAddAttributeAtIndex(value, index, attribute);
}

static void
add_sret_abi_attributes(struct llvm_context *ctx, LLVMValueRef value,
	const struct type *source, bool callsite)
{
	unsigned int sret_kind = LLVMGetEnumAttributeKindForName("sret",
		sizeof("sret") - 1);
	unsigned int align_kind = LLVMGetEnumAttributeKindForName("align",
		sizeof("align") - 1);
	LLVMTypeRef aggregate = lower_type(ctx, source);
	if (!sret_kind || !align_kind || !aggregate) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM does not provide the required structure return ABI attributes");
		return;
	}
	LLVMAttributeRef sret = LLVMCreateTypeAttribute(ctx->context,
		sret_kind, aggregate);
	LLVMAttributeRef alignment = LLVMCreateEnumAttribute(ctx->context,
		align_kind, (uint64_t)source->align);
	if (!sret || !alignment) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"could not create structure return ABI attributes");
		return;
	}
	if (callsite) {
		LLVMAddCallSiteAttribute(value, 1, sret);
		LLVMAddCallSiteAttribute(value, 1, alignment);
	} else {
		LLVMAddAttributeAtIndex(value, 1, sret);
		LLVMAddAttributeAtIndex(value, 1, alignment);
	}
}

static void
add_byval_abi_attributes(struct llvm_context *ctx, LLVMValueRef value,
	LLVMAttributeIndex index, const struct type *source, bool callsite)
{
	bool uses_byval = c_abi_indirect_parameter_uses_byval(ctx);
	unsigned int byval_kind = uses_byval
		? LLVMGetEnumAttributeKindForName("byval", sizeof("byval") - 1) : 1;
	unsigned int align_kind = LLVMGetEnumAttributeKindForName("align",
		sizeof("align") - 1);
	LLVMTypeRef aggregate = lower_type(ctx, source);
	if (!byval_kind || !align_kind || !aggregate) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM does not provide the required by-value aggregate ABI attributes");
		return;
	}
	LLVMAttributeRef byval = uses_byval
		? LLVMCreateTypeAttribute(ctx->context, byval_kind, aggregate) : NULL;
	LLVMAttributeRef alignment = LLVMCreateEnumAttribute(ctx->context,
		align_kind, (uint64_t)source->align);
	if ((uses_byval && !byval) || !alignment) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"could not create by-value aggregate ABI attributes");
		return;
	}
	if (callsite) {
		if (byval) LLVMAddCallSiteAttribute(value, index, byval);
		LLVMAddCallSiteAttribute(value, index, alignment);
	} else {
		if (byval) LLVMAddAttributeAtIndex(value, index, byval);
		LLVMAddAttributeAtIndex(value, index, alignment);
	}
}

static void
add_function_abi_attributes(struct llvm_context *ctx, LLVMValueRef value,
	const struct type *type, bool c_abi, bool callsite)
{
	if (!type || type->storage != STORAGE_FUNCTION) return;
	bool indirect_result = c_abi
		&& c_abi_indirect_aggregate(type->func.result);
	if (indirect_result) {
		add_sret_abi_attributes(ctx, value, type->func.result, callsite);
	} else {
		add_integer_extension_attribute(ctx, value, LLVMAttributeReturnIndex,
			type->func.result, callsite);
	}
	LLVMAttributeIndex index = indirect_result ? 2 : 1;
	for (const struct type_func_param *param = type->func.params;
			param && ctx->result == LLVM_BACKEND_SUCCESS;
			param = param->next) {
		if (param->type->size == 0) continue;
		if (c_abi && c_abi_indirect_aggregate(param->type)) {
			add_byval_abi_attributes(ctx, value, index, param->type, callsite);
		} else {
			add_integer_extension_attribute(ctx, value, index, param->type,
				callsite);
		}
		++index;
	}
}

static bool
validate_scalar_abi_sizes(struct llvm_context *ctx, LLVMTargetDataRef layout)
{
	struct abi_scalar {
		const char *name;
		const struct type *source;
		LLVMTypeRef lowered;
	} scalars[] = {
		{ "Bool", &builtin_type_bool, LLVMInt1TypeInContext(ctx->context) },
		{ "i8", &builtin_type_i8, LLVMInt8TypeInContext(ctx->context) },
		{ "u8", &builtin_type_u8, LLVMInt8TypeInContext(ctx->context) },
		{ "i16", &builtin_type_i16, LLVMInt16TypeInContext(ctx->context) },
		{ "u16", &builtin_type_u16, LLVMInt16TypeInContext(ctx->context) },
		{ "i32", &builtin_type_i32, LLVMInt32TypeInContext(ctx->context) },
		{ "u32", &builtin_type_u32, LLVMInt32TypeInContext(ctx->context) },
		{ "i64", &builtin_type_i64, LLVMInt64TypeInContext(ctx->context) },
		{ "u64", &builtin_type_u64, LLVMInt64TypeInContext(ctx->context) },
		{ "int", &builtin_type_int, LLVMIntTypeInContext(ctx->context,
			(unsigned int)(builtin_type_int.size * 8)) },
		{ "uint", &builtin_type_uint, LLVMIntTypeInContext(ctx->context,
			(unsigned int)(builtin_type_uint.size * 8)) },
		{ "size", &builtin_type_size, LLVMIntTypeInContext(ctx->context,
			(unsigned int)(builtin_type_size.size * 8)) },
		{ "uintptr", &builtin_type_uintptr, LLVMIntTypeInContext(ctx->context,
			(unsigned int)(builtin_type_uintptr.size * 8)) },
		{ "rune", &builtin_type_rune, LLVMInt32TypeInContext(ctx->context) },
		{ "f32", &builtin_type_f32, LLVMFloatTypeInContext(ctx->context) },
		{ "f64", &builtin_type_f64, LLVMDoubleTypeInContext(ctx->context) },
	};
	for (size_t i = 0; i < sizeof(scalars) / sizeof(scalars[0]); ++i) {
		unsigned long long abi_size = LLVMABISizeOfType(layout,
			scalars[i].lowered);
		unsigned int abi_alignment = LLVMABIAlignmentOfType(layout,
			scalars[i].lowered);
		if (abi_size != scalars[i].source->size) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"Vitte ABI model for '%s' has size %zu, but LLVM target layout requires %llu bytes",
				scalars[i].name, scalars[i].source->size, abi_size);
			return false;
		}
		if (abi_alignment != scalars[i].source->align) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"Vitte ABI model for '%s' has alignment %zu, but LLVM target layout requires %u bytes",
				scalars[i].name, scalars[i].source->align, abi_alignment);
			return false;
		}
	}
	LLVMTypeRef pointer = LLVMPointerType(LLVMInt8TypeInContext(ctx->context), 0);
	LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context, layout, 0);
	LLVMTypeRef string_fields[] = { pointer, size_type, size_type };
	LLVMTypeRef string_type = LLVMStructTypeInContext(ctx->context,
		string_fields, 3, 0);
	unsigned long long string_size = LLVMABISizeOfType(layout, string_type);
	unsigned int string_alignment = LLVMABIAlignmentOfType(layout, string_type);
	if (string_size != builtin_type_str.size
			|| string_alignment != builtin_type_str.align) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"Vitte String layout is %zu bytes aligned to %zu, but LLVM target layout requires %llu bytes aligned to %u",
			builtin_type_str.size, builtin_type_str.align, string_size,
			string_alignment);
		return false;
	}
	return true;
}

static struct llvm_function *
find_function(struct llvm_context *ctx, const struct ident *ident)
{
	for (struct llvm_function *function = ctx->functions;
			function; function = function->next) {
		if (ident_equal(function->decl->ident, ident)) return function;
	}
	return NULL;
}

static struct llvm_global *
find_global(struct llvm_context *ctx, const struct ident *ident)
{
	for (struct llvm_global *global = ctx->globals; global;
			global = global->next) {
		if (ident_equal(global->decl->ident, ident)) return global;
	}
	return NULL;
}

static void
attach_function_debug_info(struct llvm_context *ctx,
	struct llvm_function *function)
{
	if (!ctx->debug_builder || !function->decl->func.body) return;
	const struct declaration *decl = function->decl;
	const struct type *signature = decl->func.type;
	size_t parameter_count = function_parameter_count(signature);
	if (parameter_count >= UINT_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"debug metadata cannot represent this many function parameters");
		return;
	}
	LLVMMetadataRef *types = xcalloc(parameter_count + 1, sizeof(*types));
	if (!types) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while creating function debug metadata");
		return;
	}
	if (signature->func.result->size != 0)
		types[0] = debug_type(ctx, signature->func.result);
	size_t index = 1;
	for (const struct type_func_param *param = signature->func.params;
			param; param = param->next) {
		if (param->type->size == 0) continue;
		types[index++] = debug_type(ctx, param->type);
	}
	LLVMMetadataRef subroutine = LLVMDIBuilderCreateSubroutineType(
		ctx->debug_builder, function->debug_file, types,
		(unsigned int)parameter_count + 1,
		LLVMDIFlagPrototyped);
	free(types);
	struct location source_location = decl->func.body->loc;
	unsigned int line = source_location.lineno > 0
		? (unsigned int)source_location.lineno : 1;
	char *owned_linkage = decl->symbol ? NULL : backend_symbol_name(decl->ident);
	const char *linkage = decl->symbol ? decl->symbol : owned_linkage;
	function->debug_scope = LLVMDIBuilderCreateFunction(ctx->debug_builder,
		function->debug_file, decl->ident->name, strlen(decl->ident->name),
		linkage, strlen(linkage), function->debug_file, line, subroutine,
		!decl->exported, 1, line, LLVMDIFlagPrototyped, ctx->optimized);
	free(owned_linkage);
	if (!function->debug_scope) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create function debug metadata for '%s'",
			decl->ident->name);
		return;
	}
	LLVMSetSubprogram(function->value, function->debug_scope);
}

static void
declare_unit_globals(struct llvm_context *ctx, const struct hir_unit *hir,
	const struct hir_module *module)
{
	for (size_t index = 0; index < module->declaration_count
			&& ctx->result == LLVM_BACKEND_SUCCESS; ++index) {
		const struct hir_declaration *hir_decl =
			&hir->declarations[module->first_declaration + index];
		const struct declaration *decl = hir_decl->checked;
		if (hir_decl->module_id != module->id) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"HIR module declaration range contains a foreign declaration");
			return;
		}
		if (decl->decl_type != DECL_GLOBAL || find_global(ctx, decl->ident))
			continue;
		const struct expression *initializer_expression =
			hir_decl->initializer_expression_id == HIR_ID_NONE ? NULL
			: hir->expressions[hir_decl->initializer_expression_id].checked;
		const struct type *type = resolved_type(decl->global.type);
		bool scalar = is_integer_storage(type->storage)
			|| is_float_storage(type->storage);
		bool initialized = initializer_expression
			&& initializer_expression->type != EXPR_UNDEFINED;
		if (!scalar || (initialized
				&& initializer_expression->type != EXPR_LITERAL)) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"only scalar global variables with literal or zero initialization are in the current LLVM migration slice");
			return;
		}
		LLVMTypeRef llvm_type = lower_type(ctx, type);
		LLVMValueRef initializer = initialized
			? lower_literal(ctx, initializer_expression)
			: llvm_type ? LLVMConstNull(llvm_type) : NULL;
		if (!llvm_type || !initializer
				|| ctx->result != LLVM_BACKEND_SUCCESS) return;
		char *owned_symbol = decl->symbol ? NULL
			: backend_symbol_name(decl->ident);
		const char *symbol = decl->symbol ? decl->symbol : owned_symbol;
		if (!symbol || !*symbol) {
			free(owned_symbol);
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"checked global declaration has no LLVM symbol");
			return;
		}
		LLVMValueRef value = LLVMAddGlobal(ctx->module, llvm_type, symbol);
		free(owned_symbol);
		if (!value) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"LLVM could not declare a checked global value");
			return;
		}
		LLVMSetInitializer(value, initializer);
		LLVMSetGlobalConstant(value, 0);
		LLVMSetLinkage(value, decl->exported
			? LLVMExternalLinkage : LLVMInternalLinkage);
		if (decl->global.threadlocal) LLVMSetThreadLocal(value, 1);
		struct llvm_global *global = xcalloc(1, sizeof(*global));
		if (!global) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"out of memory while recording a global declaration");
			return;
		}
		global->decl = decl;
		global->value = value;
		global->next = ctx->globals;
		ctx->globals = global;
	}
}

static void
declare_unit_functions(struct llvm_context *ctx, const struct hir_unit *hir,
	const struct hir_module *module)
{
	const struct unit *unit = module->checked;
	for (size_t index = 0; index < module->declaration_count
			&& ctx->result == LLVM_BACKEND_SUCCESS; ++index) {
		const struct hir_declaration *hir_decl =
			&hir->declarations[module->first_declaration + index];
		const struct declaration *decl = hir_decl->checked;
		if (hir_decl->module_id != module->id) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"HIR module declaration range contains a foreign declaration");
			return;
		}
		if (decl->decl_type != DECL_FUNC) continue;
		if (find_function(ctx, decl->ident)) continue;
		bool foreign = decl->func.body == NULL;
		bool c_abi = foreign || decl->exported;
		LLVMTypeRef function_type = lower_function_type(ctx, decl->func.type,
			c_abi);
		if (!function_type) return;
		bool entry = ctx->wrap_entry && ctx->entry_symbol
			&& strcmp(decl->ident->name, ctx->entry_symbol) == 0;
		if (entry && ctx->entry_function) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"multiple declarations match the hosted entry symbol '%s'",
				ctx->entry_symbol);
			return;
		}
		char *owned_symbol = !entry && !foreign && !decl->symbol
			? backend_symbol_name(decl->ident) : NULL;
		const char *symbol = entry ? "__vitte_user_entry"
			: foreign ? decl->ident->name
			: decl->symbol ? decl->symbol : owned_symbol;
		LLVMValueRef value = foreign
			? LLVMGetNamedFunction(ctx->module, symbol) : NULL;
		if (value) {
			LLVMTypeRef existing_type = LLVMGlobalGetValueType(value);
			if (existing_type != function_type) {
				free(owned_symbol);
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"external symbol '%s' has incompatible declarations across modules",
					symbol);
				return;
			}
		} else {
			value = LLVMAddFunction(ctx->module, symbol, function_type);
		}
		free(owned_symbol);
		LLVMSetFunctionCallConv(value, LLVMCCallConv);
		LLVMSetLinkage(value, ctx->split_modules
			? LLVMExternalLinkage
			: decl->exported || !decl->func.body
				? LLVMExternalLinkage : LLVMInternalLinkage);
		add_function_abi_attributes(ctx, value, decl->func.type, c_abi,
			false);
		if (ctx->result != LLVM_BACKEND_SUCCESS) return;
		struct llvm_function *function = xcalloc(1, sizeof(*function));
		if (!function) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"out of memory while recording a function declaration");
			return;
		}
		function->hir_declaration_id = hir_decl->id;
		function->decl = decl;
		function->unit = unit;
		function->value = value;
		function->type = function_type;
		function->c_abi = c_abi;
		if (ctx->debug_builder) {
		function->debug_file = create_debug_file(ctx,
			declaration_source_path(unit, decl));
			if (function->debug_file)
				attach_function_debug_info(ctx, function);
		}
		function->next = ctx->functions;
		ctx->functions = function;
		if (entry) ctx->entry_function = value;
	}
}

static void
build_host_main_wrapper(struct llvm_context *ctx)
{
	if (!ctx->wrap_entry || ctx->result != LLVM_BACKEND_SUCCESS) return;
	if (!ctx->entry_function) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"hosted entry procedure '%s' was not found or was not lowered",
			ctx->entry_symbol ? ctx->entry_symbol : "main");
		return;
	}
	LLVMTypeRef entry_type = LLVMGlobalGetValueType(ctx->entry_function);
	LLVMTypeRef source_result = LLVMGetReturnType(entry_type);
	bool returns_void = LLVMGetTypeKind(source_result) == LLVMVoidTypeKind;
	if (LLVMCountParamTypes(entry_type) != 0 || !returns_void) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"hosted entry procedure '%s' must have signature proc()",
			ctx->entry_symbol ? ctx->entry_symbol : "main");
		return;
	}
	LLVMTypeRef result_type = LLVMInt32TypeInContext(ctx->context);
	LLVMTypeRef wrapper_type = LLVMFunctionType(result_type, NULL, 0, 0);
	LLVMValueRef wrapper = LLVMAddFunction(ctx->module, "main", wrapper_type);
	LLVMSetFunctionCallConv(wrapper, LLVMCCallConv);
	LLVMSetLinkage(wrapper, LLVMExternalLinkage);
	LLVMBasicBlockRef block = LLVMAppendBasicBlockInContext(ctx->context,
		wrapper, "entry");
	LLVMPositionBuilderAtEnd(ctx->builder, block);
	(void)LLVMBuildCall2(ctx->builder, entry_type, ctx->entry_function,
		NULL, 0, "");
	(void)LLVMBuildRet(ctx->builder, LLVMConstInt(result_type, 0, 0));
}

#ifdef VITTE_HAS_LLVM_ORC
static void
set_orc_error(struct llvm_context *ctx, LLVMErrorRef error,
	const char *operation)
{
	if (!error) return;
	char *message = LLVMGetErrorMessage(error);
	set_error(ctx, LLVM_BACKEND_FAILURE, "LLVM ORC %s failed: %s", operation,
		message ? message : "unknown ORC error");
	if (message) LLVMDisposeErrorMessage(message);
}

static void
run_jit_module(struct llvm_context *ctx, int *exit_status)
{
	if (!exit_status) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM JIT requires an exit-status destination");
		return;
	}
	LLVMOrcLLJITRef jit = NULL;
	LLVMOrcThreadSafeContextRef safe_context = NULL;
	LLVMOrcThreadSafeModuleRef safe_module = NULL;
	LLVMErrorRef orc_error = LLVMOrcCreateLLJIT(&jit, NULL);
	if (orc_error) {
		set_orc_error(ctx, orc_error, "session creation");
		goto done;
	}
	const char *jit_triple = LLVMOrcLLJITGetTripleString(jit);
	const char *jit_layout = LLVMOrcLLJITGetDataLayoutStr(jit);
	const char *module_layout = LLVMGetDataLayoutStr(ctx->module);
	if (!jit_triple || strcmp(jit_triple, LLVMGetTarget(ctx->module)) != 0
			|| !jit_layout || !module_layout
			|| strcmp(jit_layout, module_layout) != 0) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"LLVM ORC host triple or data layout does not match the generated module");
		goto done;
	}
	if (ctx->debug_builder) {
		if (!ctx->debug_builder_finalized) {
			LLVMDIBuilderFinalize(ctx->debug_builder);
			ctx->debug_builder_finalized = true;
		}
		LLVMDisposeDIBuilder(ctx->debug_builder);
		ctx->debug_builder = NULL;
	}
	if (ctx->builder) {
		LLVMDisposeBuilder(ctx->builder);
		ctx->builder = NULL;
	}
	safe_context = LLVMOrcCreateNewThreadSafeContextFromLLVMContext(ctx->context);
	if (!safe_context) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM ORC could not create a thread-safe module context");
		goto done;
	}
	safe_module = LLVMOrcCreateNewThreadSafeModule(ctx->module, safe_context);
	if (!safe_module) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM ORC could not create a thread-safe module");
		goto done;
	}
	ctx->module = NULL;
	ctx->context = NULL; /* The ThreadSafeContext now owns this context. */
	LLVMOrcDisposeThreadSafeContext(safe_context);
	safe_context = NULL;
	orc_error = LLVMOrcLLJITAddLLVMIRModule(jit,
		LLVMOrcLLJITGetMainJITDylib(jit), safe_module);
	safe_module = NULL; /* AddLLVMIRModule takes ownership on invocation. */
	if (orc_error) {
		set_orc_error(ctx, orc_error, "module registration");
		goto done;
	}
	LLVMOrcExecutorAddress address = 0;
	orc_error = LLVMOrcLLJITLookup(jit, &address, "main");
	if (orc_error) {
		set_orc_error(ctx, orc_error, "entry lookup");
		goto done;
	}
	int (*entry)(void) = NULL;
	if (sizeof(entry) != sizeof(address)) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"host function pointers cannot be represented by LLVM ORC executor addresses");
		goto done;
	}
	memcpy(&entry, &address, sizeof(entry));
	if (!entry) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM ORC returned an empty entry address");
		goto done;
	}
	*exit_status = entry();

done:
	if (safe_module) LLVMOrcDisposeThreadSafeModule(safe_module);
	if (safe_context) LLVMOrcDisposeThreadSafeContext(safe_context);
	if (jit) {
		LLVMErrorRef dispose_error = LLVMOrcDisposeLLJIT(jit);
		if (dispose_error) set_orc_error(ctx, dispose_error, "session disposal");
	}
}
#else
static void
run_jit_module(struct llvm_context *ctx, int *exit_status)
{
	(void)exit_status;
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"this compiler was built without LLVM ORC LLJIT support; rebuild with LLVM_JIT=on");
}
#endif

static void
declare_all_globals(struct llvm_context *ctx, const struct hir_unit *hir)
{
	for (size_t index = 0; index < hir->module_count
			&& ctx->result == LLVM_BACKEND_SUCCESS; ++index)
		declare_unit_globals(ctx, hir, &hir->modules[index]);
}

static void
declare_all_functions(struct llvm_context *ctx, const struct hir_unit *hir)
{
	for (size_t index = 0; index < hir->module_count
			&& ctx->result == LLVM_BACKEND_SUCCESS; ++index)
		declare_unit_functions(ctx, hir, &hir->modules[index]);
}

static void
push_local(struct llvm_context *ctx, const struct scope_object *object,
	LLVMValueRef value, bool address)
{
	struct llvm_local *local = xcalloc(1, sizeof(*local));
	if (!local) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while recording a function parameter");
		return;
	}
	local->object = object;
	local->value = value;
	local->address = address;
	local->next = ctx->locals;
	ctx->locals = local;
}

static void
emit_parameter_debug_record(struct llvm_context *ctx,
	const struct scope_object *object, LLVMValueRef value,
	LLVMValueRef storage, unsigned int argument_number)
{
	if (ctx->debug_info != LLVM_BACKEND_DEBUG_FULL
			|| !ctx->debug_builder || !ctx->debug_scope || !object
			|| !object->ident || !object->ident->name) return;
	LLVMMetadataRef type = debug_type(ctx, object->type);
	if (!type) return;
	unsigned int line = object->loc.lineno > 0
		? (unsigned int)object->loc.lineno
		: LLVMDISubprogramGetLine(ctx->debug_scope);
	LLVMMetadataRef variable = LLVMDIBuilderCreateParameterVariable(
		ctx->debug_builder, ctx->debug_scope, object->ident->name,
		strlen(object->ident->name), argument_number, ctx->debug_file, line,
		type, 0, LLVMDIFlagZero);
	LLVMMetadataRef expression = LLVMDIBuilderCreateExpression(
		ctx->debug_builder, NULL, 0);
	LLVMMetadataRef location = LLVMDIBuilderCreateDebugLocation(ctx->context,
		line, object->loc.colno > 0 ? (unsigned int)object->loc.colno : 1,
		ctx->debug_scope, NULL);
	if (storage) {
		LLVMDIBuilderInsertDeclareRecordAtEnd(ctx->debug_builder, storage,
			variable, expression, location, LLVMGetInsertBlock(ctx->builder));
	} else {
		LLVMDIBuilderInsertDbgValueRecordAtEnd(ctx->debug_builder, value,
			variable, expression, location, LLVMGetInsertBlock(ctx->builder));
	}
}

static void
emit_local_debug_record(struct llvm_context *ctx,
	const struct scope_object *object, LLVMValueRef value,
	bool address, struct location source_location)
{
	if (ctx->debug_info != LLVM_BACKEND_DEBUG_FULL
			|| !ctx->debug_builder || !ctx->debug_scope || !object
			|| !object->ident || !object->ident->name) return;
	LLVMMetadataRef type = debug_type(ctx, object->type);
	if (!type) return;
	if (source_location.lineno < 1) source_location = object->loc;
	unsigned int line = source_location.lineno > 0
		? (unsigned int)source_location.lineno
		: LLVMDISubprogramGetLine(ctx->debug_scope);
	uint32_t alignment = object->type->align <= UINT32_MAX / 8
		? (uint32_t)(object->type->align * 8) : 0;
	LLVMMetadataRef variable = LLVMDIBuilderCreateAutoVariable(
		ctx->debug_builder, ctx->debug_scope, object->ident->name,
		strlen(object->ident->name), ctx->debug_file, line, type, 0,
		LLVMDIFlagZero, alignment);
	LLVMMetadataRef expression = LLVMDIBuilderCreateExpression(
		ctx->debug_builder, NULL, 0);
	LLVMMetadataRef location = LLVMDIBuilderCreateDebugLocation(ctx->context,
		line, source_location.colno > 0
			? (unsigned int)source_location.colno : 1,
		ctx->debug_scope, NULL);
	if (address) {
		LLVMDIBuilderInsertDeclareRecordAtEnd(ctx->debug_builder, value,
			variable, expression, location, LLVMGetInsertBlock(ctx->builder));
	} else {
		LLVMDIBuilderInsertDbgValueRecordAtEnd(ctx->debug_builder, value,
			variable, expression, location, LLVMGetInsertBlock(ctx->builder));
	}
}

static void
pop_locals(struct llvm_context *ctx, struct llvm_local *until)
{
	while (ctx->locals != until) {
		struct llvm_local *local = ctx->locals;
		ctx->locals = local->next;
		free(local);
	}
}

static LLVMValueRef lower_expression(struct llvm_context *,
	const struct expression *);
static void emit_fixed_runtime_abort(struct llvm_context *,
	struct location, uint64_t);
static void guard_runtime_abort(struct llvm_context *, LLVMValueRef,
	struct location, uint64_t);

static LLVMValueRef
entry_alloca(struct llvm_context *ctx, LLVMTypeRef type, const char *name)
{
	LLVMBasicBlockRef current = LLVMGetInsertBlock(ctx->builder);
	if (!current) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"cannot allocate a local outside a function body");
		return NULL;
	}
	LLVMBasicBlockRef entry = LLVMGetEntryBasicBlock(
		LLVMGetBasicBlockParent(current));
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(ctx->context);
	if (!builder) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not allocate a builder for a local variable");
		return NULL;
	}
	LLVMValueRef first = LLVMGetFirstInstruction(entry);
	if (first) LLVMPositionBuilderBefore(builder, first);
	else LLVMPositionBuilderAtEnd(builder, entry);
	LLVMValueRef address = LLVMBuildAlloca(builder, type, name);
	LLVMDisposeBuilder(builder);
	return address;
}

static LLVMValueRef
pack_c_abi_aggregate(struct llvm_context *ctx, LLVMValueRef value,
	const struct type *source, const char *name)
{
	LLVMTypeRef aggregate_type = lower_type(ctx, source);
	LLVMTypeRef abi_type = lower_function_value_type(ctx, source, true);
	if (!aggregate_type || !abi_type || !value) return NULL;
	LLVMValueRef storage = entry_alloca(ctx, aggregate_type, name);
	if (!storage) return NULL;
	LLVMValueRef store = LLVMBuildStore(ctx->builder, value, storage);
	LLVMSetAlignment(store, (unsigned int)source->align);
	LLVMValueRef packed = LLVMBuildLoad2(ctx->builder, abi_type, storage, name);
	LLVMSetAlignment(packed, (unsigned int)source->align);
	return packed;
}

static LLVMValueRef
unpack_c_abi_aggregate(struct llvm_context *ctx, LLVMValueRef value,
	const struct type *source, const char *name)
{
	LLVMTypeRef aggregate_type = lower_type(ctx, source);
	if (!aggregate_type || !value) return NULL;
	LLVMValueRef storage = entry_alloca(ctx, aggregate_type, name);
	if (!storage) return NULL;
	LLVMValueRef store = LLVMBuildStore(ctx->builder, value, storage);
	LLVMSetAlignment(store, (unsigned int)source->align);
	LLVMValueRef aggregate = LLVMBuildLoad2(ctx->builder, aggregate_type,
		storage, name);
	LLVMSetAlignment(aggregate, (unsigned int)source->align);
	return aggregate;
}

static LLVMValueRef
lower_lvalue_address(struct llvm_context *ctx, const struct expression *expr)
{
	if (!expr || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	if (expr->type == EXPR_ACCESS
			&& expr->access.type == ACCESS_IDENTIFIER) {
		const struct scope_object *object = expr->access.object;
		for (struct llvm_local *local = ctx->locals; local;
				local = local->next) {
			if (local->object != object) continue;
			if (local->address) return local->value;
			LLVMTypeRef type = lower_type(ctx, object->type);
			LLVMValueRef address = type
				? entry_alloca(ctx, type, object->ident->name) : NULL;
			if (!address) return NULL;
			(void)LLVMBuildStore(ctx->builder, local->value, address);
			local->value = address;
			local->address = true;
			return address;
		}
		struct llvm_global *global = find_global(ctx, object->ident);
		if (global) return global->value;
		if (object->otype == O_CONST && object->value) {
			LLVMTypeRef type = lower_type(ctx, object->type);
			LLVMValueRef initial = lower_expression(ctx, object->value);
			LLVMValueRef address = type && initial
				? entry_alloca(ctx, type, object->ident->name) : NULL;
			if (!address) return NULL;
			(void)LLVMBuildStore(ctx->builder, initial, address);
			return address;
		}
	}
	if (expr->type == EXPR_ACCESS && expr->access.type == ACCESS_FIELD) {
		const struct expression *object = expr->access._struct;
		const struct type *container = resolved_type(object->result);
		LLVMValueRef address = NULL;
		if (container->storage == STORAGE_POINTER) {
			LLVMValueRef pointer = lower_expression(ctx, object);
			if (!pointer) return NULL;
			LLVMValueRef is_null = LLVMBuildICmp(ctx->builder, LLVMIntEQ,
				pointer, LLVMConstNull(LLVMTypeOf(pointer)), "field.pointer.null");
			guard_runtime_abort(ctx, is_null, expr->loc,
				ABORT_NULL_POINTER);
			address = pointer;
			container = resolved_type(container->pointer.referent);
		} else if (object->type == EXPR_LITERAL) {
			LLVMTypeRef object_type = lower_type(ctx, container);
			LLVMValueRef value = lower_expression(ctx, object);
			address = object_type && value
				? entry_alloca(ctx, object_type, "struct.literal.address") : NULL;
			if (address) (void)LLVMBuildStore(ctx->builder, value, address);
		} else {
			address = lower_lvalue_address(ctx, object);
		}
		if (container->storage != STORAGE_STRUCT || !address) {
			if (container->storage != STORAGE_STRUCT)
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"LLVM field access currently supports Vitte structures");
			return NULL;
		}
		unsigned int field_index = 0;
		const struct struct_field *field = container->struct_union.fields;
		while (field && field != expr->access.field) {
			field = field->next;
			++field_index;
		}
		if (!field) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"checked structure field is absent from its LLVM type");
			return NULL;
		}
		LLVMTypeRef structure_type = lower_type(ctx, container);
		return structure_type ? LLVMBuildStructGEP2(ctx->builder,
			structure_type, address, field_index, "struct.field.address") : NULL;
	}
	if (expr->type == EXPR_ACCESS && expr->access.type == ACCESS_INDEX) {
		const struct type *base_type =
			resolved_type(expr->access.array->result);
		LLVMValueRef index = lower_expression(ctx, expr->access.index);
		if (!index || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
		if (expr->access.pointer_index) {
			if (base_type->storage != STORAGE_POINTER) {
				set_error(ctx, LLVM_BACKEND_FAILURE,
					"pointer-index expression has a non-pointer base type");
				return NULL;
			}
			LLVMValueRef pointer = lower_expression(ctx, expr->access.array);
			if (!pointer) return NULL;
			LLVMValueRef is_null = LLVMBuildICmp(ctx->builder, LLVMIntEQ,
				pointer, LLVMConstNull(LLVMTypeOf(pointer)), "index.pointer.null");
			guard_runtime_abort(ctx, is_null, expr->loc, ABORT_NULL_POINTER);
			const struct type *member = resolved_type(base_type->pointer.referent);
			if (member->storage == STORAGE_ARRAY) member = member->array.members;
			if (member->size == 0 || member->size == SIZE_UNDEFINED
					|| builtin_type_uintptr.size > sizeof(uint64_t)) {
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"pointer indexing requires a representable nonzero element size");
				return NULL;
			}
			if (expr->access.signed_index
					&& expr->access.index->type == EXPR_CAST
					&& expr->access.index->cast.value) {
				LLVMValueRef source_index = lower_expression(ctx,
					expr->access.index->cast.value);
				const struct type *source_index_type = resolved_type(
					expr->access.index->cast.value->result);
				if (source_index && is_integer_storage(
						source_index_type->storage)
						&& type_is_signed(NULL, source_index_type)) {
					LLVMValueRef negative = LLVMBuildICmp(ctx->builder,
						LLVMIntSLT, source_index,
						LLVMConstNull(LLVMTypeOf(source_index)),
						"index.pointer.negative");
					guard_runtime_abort(ctx, negative, expr->loc, ABORT_OOB);
				}
			}
			LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
				LLVMGetModuleDataLayout(ctx->module), 0);
			unsigned width = LLVMGetIntTypeWidth(size_type);
			uint64_t maximum = width == 64 ? UINT64_MAX
				: (UINT64_C(1) << width) - 1;
			uint64_t maximum_index = maximum / member->size;
			LLVMValueRef too_large = LLVMBuildICmp(ctx->builder, LLVMIntUGT,
				index, LLVMConstInt(size_type, maximum_index, 0),
				"index.pointer.offset.overflow");
			guard_runtime_abort(ctx, too_large, expr->loc,
				ABORT_POINTER_OVERFLOW);
			LLVMValueRef offset = LLVMBuildMul(ctx->builder, index,
				LLVMConstInt(size_type, member->size, 0), "pointer.offset");
			LLVMValueRef base = LLVMBuildPtrToInt(ctx->builder, pointer,
				size_type, "pointer.base.address");
			LLVMValueRef address = LLVMBuildAdd(ctx->builder, base, offset,
				"pointer.element.address");
			LLVMValueRef overflow = LLVMBuildICmp(ctx->builder, LLVMIntULT,
				address, base, "pointer.address.overflow");
			guard_runtime_abort(ctx, overflow, expr->loc,
				ABORT_POINTER_OVERFLOW);
			return LLVMBuildIntToPtr(ctx->builder, address,
				LLVMPointerType(LLVMInt8TypeInContext(ctx->context), 0),
				"pointer.element");
		}
		if (base_type->storage == STORAGE_SLICE) {
			LLVMValueRef slice = lower_expression(ctx, expr->access.array);
			if (!slice) return NULL;
			LLVMTypeRef member_type = lower_type(ctx, base_type->array.members);
			if (!member_type) return NULL;
			LLVMValueRef data = LLVMBuildExtractValue(ctx->builder, slice, 0,
				"slice.data");
			LLVMValueRef length = LLVMBuildExtractValue(ctx->builder, slice, 1,
				"slice.length");
			LLVMValueRef out_of_bounds = LLVMBuildICmp(ctx->builder,
				LLVMIntUGE, index, length, "slice.index.out.of.bounds");
			guard_runtime_abort(ctx, out_of_bounds, expr->loc, ABORT_OOB);
			return LLVMBuildGEP2(ctx->builder, member_type, data, &index, 1,
				"slice.element");
		}
		if (base_type->storage != STORAGE_ARRAY) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"indexed access requires an array, slice, or pointer value");
			return NULL;
		}
		LLVMTypeRef array_type = lower_type(ctx, base_type);
		if (!array_type) return NULL;
		if (!expr->access.bounds_checked) {
			LLVMValueRef out_of_bounds = LLVMBuildICmp(ctx->builder,
				LLVMIntUGE, index, LLVMConstInt(
					LLVMTypeOf(index), base_type->array.length, 0),
				"array.index.out.of.bounds");
			guard_runtime_abort(ctx, out_of_bounds, expr->loc, ABORT_OOB);
		}
		LLVMValueRef address = NULL;
		if (expr->access.array->type == EXPR_LITERAL) {
			LLVMValueRef value = lower_expression(ctx, expr->access.array);
			address = value ? entry_alloca(ctx, array_type,
				"array.literal.address") : NULL;
			if (address) (void)LLVMBuildStore(ctx->builder, value, address);
		} else {
			address = lower_lvalue_address(ctx, expr->access.array);
		}
		if (!address) return NULL;
		LLVMValueRef indices[] = {
			LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0), index,
		};
		return LLVMBuildGEP2(ctx->builder, array_type, address, indices, 2,
			"array.element");
	}
	if (expr->type == EXPR_UNARITHM
			&& expr->unarithm.op == UN_DEREF)
		return lower_expression(ctx, expr->unarithm.operand);
	const char *source_path = expr->loc.file > 0 && full_sources
		&& (size_t)expr->loc.file <= nsources
		&& full_sources[expr->loc.file] ? full_sources[expr->loc.file] : "<source>";
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"LLVM address-taking or assignment requires an addressable local, global, or dereferenced pointer at %s:%d:%d (expression kind %d)",
		source_path, expr->loc.lineno, expr->loc.colno, (int)expr->type);
	return NULL;
}

static bool
expression_has_addressable_storage(const struct expression *expr)
{
	if (!expr) return false;
	if (expr->type == EXPR_UNARITHM
			&& expr->unarithm.op == UN_DEREF) return true;
	if (expr->type != EXPR_ACCESS) return false;
	switch (expr->access.type) {
	case ACCESS_IDENTIFIER:
	case ACCESS_INDEX:
		return true;
	case ACCESS_FIELD: {
		const struct expression *object = expr->access._struct;
		const struct type *type = object && object->result
			? resolved_type(object->result) : NULL;
		return type && (type->storage == STORAGE_POINTER
			|| expression_has_addressable_storage(object));
	}
	case ACCESS_TUPLE:
		return false;
	}
	return false;
}

static void
lower_binding(struct llvm_context *ctx, const struct expression *expr)
{
	for (const struct expression_binding *binding = &expr->binding;
			binding && ctx->result == LLVM_BACKEND_SUCCESS;
			binding = binding->next) {
		if (binding->unpack) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"tuple-unpacking bindings are not in the current LLVM migration slice");
			return;
		}
		if (!binding->object) {
			if (binding->initializer) (void)lower_expression(ctx, binding->initializer);
			continue;
		}
		if (binding->object->otype == O_CONST) {
			if (binding->initializer && binding->object->type->size != 0) {
				LLVMValueRef value = lower_expression(ctx,
					binding->initializer);
				if (value) emit_local_debug_record(ctx, binding->object,
					value, false, expr->loc);
			}
			continue;
		}
		if (binding->object->otype != O_BIND) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"LLVM local binding has an unsupported checked object kind");
			return;
		}
		LLVMTypeRef type = lower_type(ctx, binding->object->type);
		if (!binding->initializer) {
			LLVMValueRef address = type
				? entry_alloca(ctx, type, binding->object->ident->name) : NULL;
			if (!address) return;
			push_local(ctx, binding->object, address, true);
			emit_local_debug_record(ctx, binding->object, address, true,
				expr->loc);
			continue;
		}
		LLVMValueRef initial = lower_expression(ctx, binding->initializer);
		if (!type || !initial || ctx->result != LLVM_BACKEND_SUCCESS) return;
		bool mutable = (binding->object->flags & SO_IMMUTABLE) == 0;
		if (mutable) {
			LLVMValueRef address = entry_alloca(ctx, type,
				binding->object->ident->name);
			if (!address) return;
			(void)LLVMBuildStore(ctx->builder, initial, address);
			push_local(ctx, binding->object, address, true);
			emit_local_debug_record(ctx, binding->object, address, true,
				expr->loc);
		} else {
			push_local(ctx, binding->object, initial, false);
			emit_local_debug_record(ctx, binding->object, initial, false,
				expr->loc);
		}
	}
}

static LLVMValueRef lower_binary(struct llvm_context *, const struct expression *);
static LLVMValueRef declare_runtime_function(struct llvm_context *,
	const char *, LLVMTypeRef, LLVMTypeRef *, unsigned int);

static LLVMValueRef
lower_assignment(struct llvm_context *ctx, const struct expression *expr)
{
	if (!expr->assign.object) {
		(void)lower_expression(ctx, expr->assign.value);
		return NULL;
	}
	LLVMValueRef address = lower_lvalue_address(ctx, expr->assign.object);
	if (!address) {
		return NULL;
	}
	LLVMValueRef value = lower_expression(ctx, expr->assign.value);
	if (value && expr->assign.op != BIN_LEQUAL) {
		struct expression operation = {0};
		operation.type = EXPR_BINARITHM;
		operation.result = expr->assign.object->result;
		operation.binarithm.op = expr->assign.op;
		operation.binarithm.lvalue = expr->assign.object;
		operation.binarithm.rvalue = expr->assign.value;
		value = lower_binary(ctx, &operation);
	}
	if (value && ctx->result == LLVM_BACKEND_SUCCESS)
		(void)LLVMBuildStore(ctx->builder, value, address);
	return NULL;
}

static LLVMValueRef
lower_compound(struct llvm_context *ctx, const struct expression *expr)
{
	struct llvm_local *old_locals = ctx->locals;
	LLVMValueRef function = LLVMGetBasicBlockParent(
		LLVMGetInsertBlock(ctx->builder));
	struct llvm_scope_frame frame = {
		.scope = expr->compound.scope,
		.end = LLVMAppendBasicBlockInContext(ctx->context, function,
			"compound.end"),
		.debug_scope = ctx->debug_scope,
		.previous = ctx->scopes,
	};
	if (ctx->debug_builder && ctx->debug_scope && expr->loc.lineno > 0)
		ctx->debug_scope = LLVMDIBuilderCreateLexicalBlock(
			ctx->debug_builder, ctx->debug_scope, ctx->debug_file,
			(unsigned int)expr->loc.lineno,
			expr->loc.colno > 0 ? (unsigned int)expr->loc.colno : 1);
	ctx->scopes = &frame;
	for (const struct expressions *item = &expr->compound.exprs;
			item && item->expr && ctx->result == LLVM_BACKEND_SUCCESS;
			item = item->next) {
		LLVMBasicBlockRef block = LLVMGetInsertBlock(ctx->builder);
		if (block && LLVMGetBasicBlockTerminator(block)) break;
		(void)lower_expression(ctx, item->expr);
	}
	LLVMBasicBlockRef current = LLVMGetInsertBlock(ctx->builder);
	if (ctx->result == LLVM_BACKEND_SUCCESS && current
			&& !LLVMGetBasicBlockTerminator(current))
		(void)LLVMBuildBr(ctx->builder, frame.end);
	ctx->scopes = frame.previous;
	ctx->debug_scope = frame.debug_scope;
	if (ctx->result != LLVM_BACKEND_SUCCESS) {
		while (frame.incoming) {
			struct llvm_incoming *next = frame.incoming->next;
			free(frame.incoming);
			frame.incoming = next;
		}
		pop_locals(ctx, old_locals);
		return NULL;
	}
	LLVMPositionBuilderAtEnd(ctx->builder, frame.end);
	const struct type *result_type = type_dealias(NULL, expr->result);
	LLVMValueRef result = NULL;
	if (result_type->storage == STORAGE_NEVER) {
		(void)LLVMBuildUnreachable(ctx->builder);
	} else if (result_type->size != 0) {
		size_t count = 0;
		for (struct llvm_incoming *item = frame.incoming; item; item = item->next)
			++count;
		if (count == 0) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"non-never compound has no reachable yield");
		} else {
			LLVMTypeRef llvm_result_type = lower_type(ctx, result_type);
			LLVMValueRef phi = llvm_result_type
				? LLVMBuildPhi(ctx->builder, llvm_result_type, "compound.value")
				: NULL;
			LLVMValueRef *values = xcalloc(count, sizeof(*values));
			LLVMBasicBlockRef *blocks = xcalloc(count, sizeof(*blocks));
			if (!phi || !values || !blocks) {
				free(values);
				free(blocks);
				set_error(ctx, LLVM_BACKEND_FAILURE,
					"out of memory while lowering compound yields");
			} else {
				size_t index = 0;
				for (struct llvm_incoming *item = frame.incoming;
						item; item = item->next) {
					values[index] = item->value;
					blocks[index++] = item->block;
				}
				LLVMAddIncoming(phi, values, blocks, (unsigned int)count);
				result = phi;
				free(values);
				free(blocks);
			}
		}
	}
	while (frame.incoming) {
		struct llvm_incoming *next = frame.incoming->next;
		free(frame.incoming);
		frame.incoming = next;
	}
	pop_locals(ctx, old_locals);
	return result;
}

static LLVMValueRef
lower_yield(struct llvm_context *ctx, const struct expression *expr)
{
	struct llvm_scope_frame *frame = ctx->scopes;
	while (frame && frame->scope != expr->control.scope)
		frame = frame->previous;
	if (!frame) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked yield does not match an active LLVM compound");
		return NULL;
	}
	LLVMValueRef value = NULL;
	const struct type *yield_type = expr->control.value
		? type_dealias(NULL, expr->control.value->result) : NULL;
	if (yield_type && yield_type->storage == STORAGE_NEVER) {
		(void)lower_expression(ctx, expr->control.value);
		return NULL;
	}
	if (yield_type && yield_type->size != 0)
		value = lower_expression(ctx, expr->control.value);
	if (ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	if (yield_type && yield_type->size != 0 && !value) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"non-void yield did not produce its checked value");
		return NULL;
	}
	LLVMBasicBlockRef block = LLVMGetInsertBlock(ctx->builder);
	struct llvm_incoming *incoming = xcalloc(1, sizeof(*incoming));
	if (!incoming) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while recording a compound yield");
		return NULL;
	}
	incoming->value = value;
	incoming->block = block;
	incoming->next = frame->incoming;
	frame->incoming = incoming;
	(void)LLVMBuildBr(ctx->builder, frame->end);
	return NULL;
}

static LLVMValueRef
lower_if(struct llvm_context *ctx, const struct expression *expr)
{
	LLVMValueRef condition = lower_expression(ctx, expr->_if.cond);
	if (!condition || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	LLVMBasicBlockRef source = LLVMGetInsertBlock(ctx->builder);
	LLVMValueRef function = LLVMGetBasicBlockParent(source);
	LLVMBasicBlockRef true_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "if.true");
	LLVMBasicBlockRef false_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "if.false");
	LLVMBasicBlockRef merge_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "if.end");
	(void)LLVMBuildCondBr(ctx->builder, condition, true_block, false_block);

	LLVMPositionBuilderAtEnd(ctx->builder, true_block);
	LLVMValueRef true_value = lower_expression(ctx, expr->_if.true_branch);
	LLVMBasicBlockRef true_end = LLVMGetInsertBlock(ctx->builder);
	bool true_reaches_merge = ctx->result == LLVM_BACKEND_SUCCESS
		&& !LLVMGetBasicBlockTerminator(true_end);
	if (true_reaches_merge) (void)LLVMBuildBr(ctx->builder, merge_block);

	LLVMPositionBuilderAtEnd(ctx->builder, false_block);
	LLVMValueRef false_value = lower_expression(ctx, expr->_if.false_branch);
	LLVMBasicBlockRef false_end = LLVMGetInsertBlock(ctx->builder);
	bool false_reaches_merge = ctx->result == LLVM_BACKEND_SUCCESS
		&& !LLVMGetBasicBlockTerminator(false_end);
	if (false_reaches_merge) (void)LLVMBuildBr(ctx->builder, merge_block);

	LLVMPositionBuilderAtEnd(ctx->builder, merge_block);
	const struct type *result_type = type_dealias(NULL, expr->result);
	if (result_type->storage == STORAGE_NEVER) {
		(void)LLVMBuildUnreachable(ctx->builder);
		return NULL;
	}
	if (!true_reaches_merge && !false_reaches_merge) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"non-never LLVM if expression has no reachable branch");
		return NULL;
	}
	if (result_type->size == 0) return NULL;
	LLVMTypeRef llvm_result_type = lower_type(ctx, result_type);
	if (!llvm_result_type) return NULL;
	LLVMValueRef phi = LLVMBuildPhi(ctx->builder, llvm_result_type, "if.value");
	LLVMValueRef values[2];
	LLVMBasicBlockRef blocks[2];
	unsigned int count = 0;
	if (true_reaches_merge) {
		values[count] = true_value;
		blocks[count++] = true_end;
	}
	if (false_reaches_merge) {
		values[count] = false_value;
		blocks[count++] = false_end;
	}
	if ((true_reaches_merge && !true_value)
			|| (false_reaches_merge && !false_value)) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"reachable LLVM if branch did not produce its checked value");
		return NULL;
	}
	LLVMAddIncoming(phi, values, blocks, count);
	return phi;
}

static LLVMValueRef
lower_for(struct llvm_context *ctx, const struct expression *expr)
{
	if (expr->_for.kind != FOR_ACCUMULATOR) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"array and iterator for-each loops are not in the current LLVM migration slice");
		return NULL;
	}
	const struct type *result_type = type_dealias(NULL, expr->result);
	if (result_type->storage != STORAGE_VOID
			&& result_type->storage != STORAGE_NEVER) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"value-producing loop exits are not in the current LLVM migration slice");
		return NULL;
	}
	if (!expr->_for.cond || !expr->_for.body) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked accumulator loop is missing its condition or body");
		return NULL;
	}
	struct llvm_local *old_locals = ctx->locals;
	if (expr->_for.bindings) lower_expression(ctx, expr->_for.bindings);
	if (ctx->result != LLVM_BACKEND_SUCCESS) {
		pop_locals(ctx, old_locals);
		return NULL;
	}
	LLVMBasicBlockRef source = LLVMGetInsertBlock(ctx->builder);
	if (!source || LLVMGetBasicBlockTerminator(source)) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"cannot lower a loop after a terminated LLVM block");
		pop_locals(ctx, old_locals);
		return NULL;
	}
	LLVMValueRef function = LLVMGetBasicBlockParent(source);
	LLVMBasicBlockRef condition_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "loop.condition");
	LLVMBasicBlockRef body_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "loop.body");
	LLVMBasicBlockRef continue_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "loop.continue");
	LLVMBasicBlockRef normal_exit_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "loop.normal_exit");
	LLVMBasicBlockRef merge_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "loop.end");
	(void)LLVMBuildBr(ctx->builder, condition_block);
	struct llvm_loop_frame frame = {
		.scope = expr->_for.scope,
		.break_target = merge_block,
		.continue_target = continue_block,
		.previous = ctx->loops,
	};
	ctx->loops = &frame;

	LLVMPositionBuilderAtEnd(ctx->builder, condition_block);
	LLVMValueRef condition = lower_expression(ctx, expr->_for.cond);
	if (ctx->result != LLVM_BACKEND_SUCCESS || !condition) goto cleanup;
	(void)LLVMBuildCondBr(ctx->builder, condition, body_block,
		normal_exit_block);

	LLVMPositionBuilderAtEnd(ctx->builder, body_block);
	(void)lower_expression(ctx, expr->_for.body);
	if (ctx->result != LLVM_BACKEND_SUCCESS) goto cleanup;
	LLVMBasicBlockRef body_end = LLVMGetInsertBlock(ctx->builder);
	if (!LLVMGetBasicBlockTerminator(body_end))
		(void)LLVMBuildBr(ctx->builder, continue_block);

	LLVMPositionBuilderAtEnd(ctx->builder, continue_block);
	if (expr->_for.afterthought)
		(void)lower_expression(ctx, expr->_for.afterthought);
	if (ctx->result != LLVM_BACKEND_SUCCESS) goto cleanup;
	LLVMBasicBlockRef continue_end = LLVMGetInsertBlock(ctx->builder);
	if (!LLVMGetBasicBlockTerminator(continue_end))
		(void)LLVMBuildBr(ctx->builder, condition_block);

	/* The loop's else arm is outside its break/continue scope. */
	ctx->loops = frame.previous;
	LLVMPositionBuilderAtEnd(ctx->builder, normal_exit_block);
	bool normal_reaches_merge = false;
	if (expr->_for.else_branch) {
		(void)lower_expression(ctx, expr->_for.else_branch);
		if (ctx->result != LLVM_BACKEND_SUCCESS) goto cleanup;
		LLVMBasicBlockRef else_end = LLVMGetInsertBlock(ctx->builder);
		if (!LLVMGetBasicBlockTerminator(else_end)) {
			(void)LLVMBuildBr(ctx->builder, merge_block);
			normal_reaches_merge = true;
		}
	} else {
		(void)LLVMBuildUnreachable(ctx->builder);
	}

	LLVMPositionBuilderAtEnd(ctx->builder, merge_block);
	if (result_type->storage == STORAGE_NEVER) {
		(void)LLVMBuildUnreachable(ctx->builder);
	} else if (!frame.exits && !normal_reaches_merge) {
		(void)LLVMBuildUnreachable(ctx->builder);
	} else if (result_type->storage != STORAGE_VOID) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"value-producing loop exits are not in the current LLVM migration slice");
	}

cleanup:
	ctx->loops = frame.previous;
	pop_locals(ctx, old_locals);
	return NULL;
}

static LLVMValueRef
lower_cast(struct llvm_context *ctx, const struct expression *expr)
{
	if (expr->cast.kind != C_CAST) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"pointer and tagged type assertions are not in the LLVM migration slice");
		return NULL;
	}
	const struct type *source = resolved_type(expr->cast.value->result);
	const struct type *target = resolved_type(expr->result);
	LLVMTypeRef target_type = lower_type(ctx, target);
	if (!target_type) return NULL;
	if (source->storage == STORAGE_NULL
			&& target->storage == STORAGE_POINTER)
		return LLVMConstNull(target_type);
	if (source->storage == STORAGE_ARRAY
			&& target->storage == STORAGE_SLICE) {
		LLVMTypeRef source_type = lower_type(ctx, source);
		if (!source_type) return NULL;
		LLVMValueRef address = NULL;
		if (expr->cast.value->type == EXPR_LITERAL) {
			LLVMValueRef array = lower_expression(ctx, expr->cast.value);
			address = array ? entry_alloca(ctx, source_type,
				"array.to.slice") : NULL;
			if (address) (void)LLVMBuildStore(ctx->builder, array, address);
		} else {
			address = lower_lvalue_address(ctx, expr->cast.value);
		}
		if (!address) return NULL;
		LLVMValueRef indices[] = {
			LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
			LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
		};
		LLVMValueRef data = LLVMBuildGEP2(ctx->builder, source_type,
			address, indices, 2, "array.to.slice.data");
		LLVMValueRef slice = LLVMConstNull(target_type);
		LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
			LLVMGetModuleDataLayout(ctx->module), 0);
		slice = LLVMBuildInsertValue(ctx->builder, slice, data, 0,
			"array.to.slice.pointer");
		slice = LLVMBuildInsertValue(ctx->builder, slice,
			LLVMConstInt(size_type, source->array.length, 0), 1,
			"array.to.slice.length");
		return LLVMBuildInsertValue(ctx->builder, slice,
			LLVMConstInt(size_type, source->array.length, 0), 2,
			"array.to.slice.capacity");
	}
	if (type_equal(source, target))
		return lower_expression(ctx, expr->cast.value);
	LLVMValueRef value = lower_expression(ctx, expr->cast.value);
	if (!value || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	if (source->storage == STORAGE_POINTER
			&& target->storage == STORAGE_POINTER)
		return value;
	if (source->storage == STORAGE_POINTER
			&& target->storage == STORAGE_UINTPTR)
		return LLVMBuildPtrToInt(ctx->builder, value, target_type,
			"pointer.to.integer");
	if (source->storage == STORAGE_UINTPTR
			&& target->storage == STORAGE_POINTER)
		return LLVMBuildIntToPtr(ctx->builder, value, target_type,
			"integer.to.pointer");
	if (is_integer_storage(source->storage)
			&& is_integer_storage(target->storage))
		return LLVMBuildIntCast2(ctx->builder, value, target_type,
			type_is_signed(NULL, source), "int.cast");
	if (is_integer_storage(source->storage)
			&& is_float_storage(target->storage))
		return type_is_signed(NULL, source)
			? LLVMBuildSIToFP(ctx->builder, value, target_type, "sitofp")
			: LLVMBuildUIToFP(ctx->builder, value, target_type, "uitofp");
	if (is_float_storage(source->storage)
			&& is_integer_storage(target->storage)) {
		LLVMTypeRef wide_integer = LLVMInt64TypeInContext(ctx->context);
		LLVMValueRef truncated = LLVMBuildFPToSI(ctx->builder, value,
			wide_integer, "float.to.integer.truncate");
		if (target_type == wide_integer) return truncated;
		return LLVMBuildIntCast2(ctx->builder, truncated, target_type, 1,
			"float.to.integer.cast");
	}
	if (is_float_storage(source->storage)
			&& is_float_storage(target->storage)) {
		if (source->size == target->size) return value;
		return source->size < target->size
			? LLVMBuildFPExt(ctx->builder, value, target_type, "fpext")
			: LLVMBuildFPTrunc(ctx->builder, value, target_type, "fptrunc");
	}
	const char *source_path = expr->loc.file > 0 && full_sources
		&& (size_t)expr->loc.file <= nsources
		&& full_sources[expr->loc.file] ? full_sources[expr->loc.file] : "<source>";
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"Vitte conversion from '%s' to '%s' is not in the LLVM migration slice at %s:%d:%d",
		type_storage_unparse(source->storage),
		type_storage_unparse(target->storage), source_path,
		expr->loc.lineno, expr->loc.colno);
	return NULL;
}

static LLVMValueRef
lower_short_circuit(struct llvm_context *ctx, const struct expression *expr)
{
	bool is_and = expr->binarithm.op == BIN_LAND;
	LLVMValueRef left = lower_expression(ctx, expr->binarithm.lvalue);
	if (!left || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	LLVMBasicBlockRef left_block = LLVMGetInsertBlock(ctx->builder);
	LLVMValueRef function = LLVMGetBasicBlockParent(left_block);
	LLVMBasicBlockRef right_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "logic.rhs");
	LLVMBasicBlockRef merge_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "logic.end");
	if (is_and) {
		LLVMBuildCondBr(ctx->builder, left, right_block, merge_block);
	} else {
		LLVMBuildCondBr(ctx->builder, left, merge_block, right_block);
	}

	LLVMPositionBuilderAtEnd(ctx->builder, right_block);
	LLVMValueRef right = lower_expression(ctx, expr->binarithm.rvalue);
	if (ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	LLVMBasicBlockRef right_end = LLVMGetInsertBlock(ctx->builder);
	bool right_reaches_merge = right
		&& !LLVMGetBasicBlockTerminator(right_end);
	if (right_reaches_merge) LLVMBuildBr(ctx->builder, merge_block);

	LLVMPositionBuilderAtEnd(ctx->builder, merge_block);
	LLVMTypeRef result_type = LLVMInt1TypeInContext(ctx->context);
	LLVMValueRef result = LLVMBuildPhi(ctx->builder, result_type, "logic");
	LLVMValueRef incoming_values[2] = {
		LLVMConstInt(result_type, is_and ? 0 : 1, 0), right,
	};
	LLVMBasicBlockRef incoming_blocks[2] = { left_block, right_end };
	LLVMAddIncoming(result, incoming_values, incoming_blocks,
		right_reaches_merge ? 2 : 1);
	return result;
}

static LLVMValueRef
lower_string_literal(struct llvm_context *ctx, const struct expression *expr)
{
	const char *bytes = expr->literal.string.value
		? expr->literal.string.value : "";
	if (expr->literal.string.len > UINT_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"string literal is too large for LLVM's string constant API");
		return NULL;
	}
	LLVMValueRef initializer = LLVMConstStringInContext(ctx->context, bytes,
		(unsigned int)expr->literal.string.len, 1);
	LLVMTypeRef array_type = LLVMTypeOf(initializer);
	LLVMValueRef global = LLVMAddGlobal(ctx->module, array_type,
		"vitte.string.literal");
	LLVMSetInitializer(global, initializer);
	LLVMSetGlobalConstant(global, 1);
	LLVMSetLinkage(global, LLVMPrivateLinkage);
	LLVMSetUnnamedAddress(global, LLVMGlobalUnnamedAddr);
	LLVMSetAlignment(global, 1);
	LLVMValueRef indices[] = {
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
	};
	LLVMValueRef data = LLVMConstGEP2(array_type, global, indices, 2);
	LLVMTypeRef string_type = lower_type(ctx, expr->result);
	LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
		LLVMGetModuleDataLayout(ctx->module), 0);
	LLVMValueRef fields[] = {
		data,
		LLVMConstInt(size_type, expr->literal.string.len, 0),
		LLVMConstInt(size_type, expr->literal.string.len, 0),
	};
	return string_type
		? LLVMConstStructInContext(ctx->context, fields, 3, 0)
		: NULL;
}

static LLVMValueRef
lower_array_literal(struct llvm_context *ctx, const struct expression *expr,
	const struct type *type)
{
	size_t count = 0;
	for (const struct array_literal *item = expr->literal.array;
			item; item = item->next) {
		if (count == UINT_MAX) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"array literal has too many elements for the LLVM C API");
			return NULL;
		}
		++count;
	}
	bool is_slice = type->storage == STORAGE_SLICE;
	size_t length = is_slice ? count : type->array.length;
	if (length > UINT_MAX || (!is_slice && count != length)) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked array literal length disagrees with its Vitte type");
		return NULL;
	}
	LLVMTypeRef member_type = lower_type(ctx, type->array.members);
	LLVMTypeRef array_type = member_type
		? LLVMArrayType(member_type, (unsigned int)length) : NULL;
	if (!array_type) return NULL;
	LLVMValueRef array = LLVMConstNull(array_type);
	unsigned int index = 0;
	for (const struct array_literal *item = expr->literal.array;
			item && ctx->result == LLVM_BACKEND_SUCCESS;
			item = item->next, ++index) {
		LLVMValueRef value = lower_expression(ctx, item->value);
		if (!value) return NULL;
		array = LLVMBuildInsertValue(ctx->builder, array, value, index,
			"array.literal.element");
	}
	if (!is_slice) return array;
	LLVMTypeRef slice_type = lower_type(ctx, type);
	LLVMValueRef storage = slice_type
		? entry_alloca(ctx, array_type, "slice.literal.storage") : NULL;
	if (!storage) return NULL;
	LLVMValueRef store = LLVMBuildStore(ctx->builder, array, storage);
	LLVMSetAlignment(store, (unsigned int)type->array.members->align);
	LLVMValueRef indices[] = {
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
	};
	LLVMValueRef data = LLVMBuildGEP2(ctx->builder, array_type, storage,
		indices, 2, "slice.literal.data");
	LLVMValueRef slice = LLVMConstNull(slice_type);
	LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
		LLVMGetModuleDataLayout(ctx->module), 0);
	slice = LLVMBuildInsertValue(ctx->builder, slice, data, 0,
		"slice.literal.pointer");
	slice = LLVMBuildInsertValue(ctx->builder, slice,
		LLVMConstInt(size_type, length, 0), 1, "slice.literal.length");
	return LLVMBuildInsertValue(ctx->builder, slice,
		LLVMConstInt(size_type, length, 0), 2, "slice.literal.capacity");
}

static LLVMValueRef
lower_literal(struct llvm_context *ctx, const struct expression *expr)
{
	const struct type *type = resolved_type(expr->result);
	if (type->size == 0 && type->storage != STORAGE_ARRAY) return NULL;
	if (type->storage == STORAGE_POINTER && expr->literal.object) {
		struct expression base = {0};
		base.type = EXPR_ACCESS;
		base.result = expr->literal.object->type;
		base.access.type = ACCESS_IDENTIFIER;
		base.access.object = (struct scope_object *)expr->literal.object;
		LLVMValueRef address = lower_lvalue_address(ctx, &base);
		if (!address || expr->literal.ival == 0) return address;
		LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
			LLVMGetModuleDataLayout(ctx->module), 0);
		LLVMValueRef offset = LLVMConstInt(size_type,
			(uint64_t)expr->literal.ival, 1);
		return LLVMBuildGEP2(ctx->builder,
			LLVMInt8TypeInContext(ctx->context), address, &offset, 1,
			"pointer.constant.offset");
	}
	if (type->storage == STORAGE_POINTER && expr->literal.uval == 0) {
		LLVMTypeRef pointer_type = lower_type(ctx, type);
		return pointer_type ? LLVMConstNull(pointer_type) : NULL;
	}
	if (type->storage == STORAGE_STRING)
		return lower_string_literal(ctx, expr);
	if (type->storage == STORAGE_ARRAY || type->storage == STORAGE_SLICE)
		return lower_array_literal(ctx, expr, type);
	LLVMTypeRef llvm_type = lower_type(ctx, type);
	if (!llvm_type) return NULL;
	if (is_integer_storage(type->storage)) {
		uint64_t value;
		if (type->storage == STORAGE_BOOL) {
			value = expr->literal.bval ? 1U : 0U;
		} else if (type->storage == STORAGE_RUNE) {
			value = expr->literal.rune;
		} else if (type_is_signed(NULL, type)) {
			value = (uint64_t)expr->literal.ival;
		} else {
			value = expr->literal.uval;
		}
		return LLVMConstInt(llvm_type, value, 0);
	}
	if (is_float_storage(type->storage))
		return LLVMConstReal(llvm_type, expr->literal.fval);
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"literal of Vitte type '%s' is not in the current LLVM migration slice",
		type_storage_unparse(type->storage));
	return NULL;
}

static LLVMValueRef
lower_binary(struct llvm_context *ctx, const struct expression *expr)
{
	if (expr->binarithm.op == BIN_LAND
			|| expr->binarithm.op == BIN_LOR)
		return lower_short_circuit(ctx, expr);
	LLVMValueRef left = lower_expression(ctx, expr->binarithm.lvalue);
	LLVMValueRef right = lower_expression(ctx, expr->binarithm.rvalue);
	if (!left || !right) return NULL;
	const struct type *type = resolved_type(
		expr->binarithm.lvalue->result);
	if (type->storage == STORAGE_STRING
			&& (expr->binarithm.op == BIN_LEQUAL
				|| expr->binarithm.op == BIN_NEQUAL)) {
		LLVMTypeRef string_type = lower_type(ctx, type);
		LLVMTypeRef pointer_type = string_type
			? LLVMPointerType(string_type, 0) : NULL;
		LLVMTypeRef bool_type = LLVMInt1TypeInContext(ctx->context);
		if (!string_type || !pointer_type) return NULL;
		LLVMValueRef left_storage = entry_alloca(ctx, string_type,
			"string.compare.left");
		LLVMValueRef right_storage = entry_alloca(ctx, string_type,
			"string.compare.right");
		if (!left_storage || !right_storage) return NULL;
		LLVMValueRef left_store = LLVMBuildStore(ctx->builder, left,
			left_storage);
		LLVMValueRef right_store = LLVMBuildStore(ctx->builder, right,
			right_storage);
		LLVMSetAlignment(left_store, (unsigned int)type->align);
		LLVMSetAlignment(right_store, (unsigned int)type->align);
		LLVMTypeRef parameters[] = { pointer_type, pointer_type };
		LLVMValueRef function = declare_runtime_function(ctx, "vitte_strcmp",
			bool_type, parameters, 2);
		LLVMValueRef arguments[] = { left_storage, right_storage };
		LLVMValueRef equal = LLVMBuildCall2(ctx->builder,
			LLVMGlobalGetValueType(function), function, arguments, 2,
			"string.equal");
		return expr->binarithm.op == BIN_LEQUAL ? equal
			: LLVMBuildNot(ctx->builder, equal, "string.not.equal");
	}
	bool floating = is_float_storage(type->storage);
	bool signed_integer = type_is_signed(NULL, type);
	/* LLVM integer division is poison for a zero divisor and for the
	 * signed minimum divided by -1. Vitte rejects those cases when they are
	 * known at compile time. Keep dynamic executions defined by trapping
	 * before emitting the division instruction. */
	if ((expr->binarithm.op == BIN_DIV
			|| expr->binarithm.op == BIN_MODULO) && !floating) {
		LLVMTypeRef integer_type = LLVMTypeOf(right);
		unsigned width = LLVMGetIntTypeWidth(integer_type);
		if (width == 0 || width > 64) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"integer division with this LLVM integer width is unsupported");
			return NULL;
		}
		LLVMValueRef zero = LLVMConstNull(integer_type);
		LLVMValueRef invalid = LLVMBuildICmp(ctx->builder, LLVMIntEQ,
			right, zero, "div.zero");
		if (signed_integer) {
			uint64_t minimum_bits = UINT64_C(1) << (width - 1);
			LLVMValueRef minimum = LLVMConstInt(integer_type,
				minimum_bits, 0);
			LLVMValueRef minus_one = LLVMConstInt(integer_type,
				UINT64_MAX, 0);
			LLVMValueRef is_minimum = LLVMBuildICmp(ctx->builder,
				LLVMIntEQ, left, minimum, "div.minimum");
			LLVMValueRef is_minus_one = LLVMBuildICmp(ctx->builder,
				LLVMIntEQ, right, minus_one, "div.minusone");
			LLVMValueRef signed_overflow = LLVMBuildAnd(ctx->builder,
				is_minimum, is_minus_one, "div.signed_overflow");
			invalid = LLVMBuildOr(ctx->builder, invalid, signed_overflow,
				"div.invalid");
		}
		LLVMBasicBlockRef invalid_block = LLVMAppendBasicBlockInContext(
			ctx->context, LLVMGetBasicBlockParent(LLVMGetInsertBlock(
				ctx->builder)), "div.trap");
		LLVMBasicBlockRef valid_block = LLVMAppendBasicBlockInContext(
			ctx->context, LLVMGetBasicBlockParent(LLVMGetInsertBlock(
				ctx->builder)), "div.valid");
		(void)LLVMBuildCondBr(ctx->builder, invalid, invalid_block,
			valid_block);
		LLVMPositionBuilderAtEnd(ctx->builder, invalid_block);
		LLVMTypeRef trap_type = LLVMFunctionType(
			LLVMVoidTypeInContext(ctx->context), NULL, 0, 0);
		LLVMValueRef trap = LLVMGetNamedFunction(ctx->module, "llvm.trap");
		if (!trap) {
			trap = LLVMAddFunction(ctx->module, "llvm.trap", trap_type);
		} else if (LLVMGlobalGetValueType(trap) != trap_type) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"source declaration conflicts with the LLVM trap intrinsic");
			return NULL;
		}
		(void)LLVMBuildCall2(ctx->builder, trap_type, trap, NULL, 0, "");
		(void)LLVMBuildUnreachable(ctx->builder);
		LLVMPositionBuilderAtEnd(ctx->builder, valid_block);
	}
	switch (expr->binarithm.op) {
	case BIN_PLUS:
		return floating ? LLVMBuildFAdd(ctx->builder, left, right, "add")
			: LLVMBuildAdd(ctx->builder, left, right, "add");
	case BIN_MINUS:
		return floating ? LLVMBuildFSub(ctx->builder, left, right, "sub")
			: LLVMBuildSub(ctx->builder, left, right, "sub");
	case BIN_TIMES:
		return floating ? LLVMBuildFMul(ctx->builder, left, right, "mul")
			: LLVMBuildMul(ctx->builder, left, right, "mul");
	case BIN_DIV:
		return floating ? LLVMBuildFDiv(ctx->builder, left, right, "div")
			: signed_integer
				? LLVMBuildSDiv(ctx->builder, left, right, "div")
				: LLVMBuildUDiv(ctx->builder, left, right, "div");
	case BIN_MODULO:
		return floating ? LLVMBuildFRem(ctx->builder, left, right, "rem")
			: signed_integer
				? LLVMBuildSRem(ctx->builder, left, right, "rem")
				: LLVMBuildURem(ctx->builder, left, right, "rem");
	case BIN_BAND:
		return LLVMBuildAnd(ctx->builder, left, right, "and");
	case BIN_BOR:
		return LLVMBuildOr(ctx->builder, left, right, "or");
	case BIN_BXOR:
	case BIN_LXOR:
		return LLVMBuildXor(ctx->builder, left, right, "xor");
	case BIN_LSHIFT:
	case BIN_RSHIFT:
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"shift operators are not part of the current Vitte source grammar");
		return NULL;
	case BIN_LEQUAL:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealOEQ,
			left, right, "eq") : LLVMBuildICmp(ctx->builder, LLVMIntEQ,
			left, right, "eq");
	case BIN_NEQUAL:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealUNE,
			left, right, "ne") : LLVMBuildICmp(ctx->builder, LLVMIntNE,
			left, right, "ne");
	case BIN_LESS:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealOLT,
			left, right, "lt") : LLVMBuildICmp(ctx->builder,
			signed_integer ? LLVMIntSLT : LLVMIntULT, left, right, "lt");
	case BIN_LESSEQ:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealOLE,
			left, right, "le") : LLVMBuildICmp(ctx->builder,
			signed_integer ? LLVMIntSLE : LLVMIntULE, left, right, "le");
	case BIN_GREATER:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealOGT,
			left, right, "gt") : LLVMBuildICmp(ctx->builder,
			signed_integer ? LLVMIntSGT : LLVMIntUGT, left, right, "gt");
	case BIN_GREATEREQ:
		return floating ? LLVMBuildFCmp(ctx->builder, LLVMRealOGE,
			left, right, "ge") : LLVMBuildICmp(ctx->builder,
			signed_integer ? LLVMIntSGE : LLVMIntUGE, left, right, "ge");
	case BIN_LAND:
	case BIN_LOR:
		break; /* handled before either operand is lowered */
	}
	set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
		"binary operator is not in the current LLVM migration slice");
	return NULL;
}

static LLVMValueRef
lower_call(struct llvm_context *ctx, const struct expression *expr)
{
	if (expr->call.intrinsic_slice_length) {
		const struct call_argument *argument = expr->call.args;
		if (!argument || argument->next) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"checked slice-length intrinsic has an invalid argument list");
			return NULL;
		}
		const struct type *source = resolved_type(argument->value->result);
		LLVMTypeRef size_type = lower_type(ctx, &builtin_type_size);
		if (!size_type) return NULL;
		if (source->storage == STORAGE_ARRAY) {
			return LLVMConstInt(size_type, source->array.length, 0);
		}
		if (source->storage == STORAGE_SLICE) {
			LLVMValueRef slice = lower_expression(ctx, argument->value);
			return slice ? LLVMBuildExtractValue(ctx->builder, slice, 1,
				"slice.length") : NULL;
		}
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked slice-length intrinsic received a non-array value");
		return NULL;
	}
	const struct expression *callee = expr->call.lvalue;
	if (!callee || callee->type != EXPR_ACCESS
			|| callee->access.type != ACCESS_IDENTIFIER) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"indirect calls are not in the current LLVM migration slice");
		return NULL;
	}
	struct llvm_function *function =
		find_function(ctx, callee->access.object->ident);
	if (!function) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"call target is not a lowered function declaration");
		return NULL;
	}
	size_t count = 0;
	for (const struct call_argument *arg = expr->call.args;
			arg; arg = arg->next) {
		if (arg->value->result->size != 0) ++count;
	}
	const struct type *result_type = function->decl->func.type->func.result;
	bool indirect_result = function->c_abi
		&& c_abi_indirect_aggregate(result_type);
	if (indirect_result && count == SIZE_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"call has too many arguments for the LLVM C API");
		return NULL;
	}
	size_t total_count = count + (indirect_result ? 1 : 0);
	if (total_count > UINT_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"call has too many arguments for the LLVM C API");
		return NULL;
	}
	LLVMValueRef *args = total_count
		? xcalloc(total_count, sizeof(*args)) : NULL;
	if (total_count && !args) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"out of memory while lowering call arguments");
		return NULL;
	}
	LLVMValueRef indirect_result_storage = NULL;
	size_t index = 0;
	if (indirect_result) {
		LLVMTypeRef result_aggregate_type = lower_type(ctx, result_type);
		indirect_result_storage = result_aggregate_type
			? entry_alloca(ctx, result_aggregate_type, "abi.sret") : NULL;
		if (!indirect_result_storage) {
			free(args);
			return NULL;
		}
		args[index++] = indirect_result_storage;
	}
	const struct type_func_param *parameter =
		function->decl->func.type->func.params;
	for (const struct call_argument *arg = expr->call.args;
			arg; arg = arg->next) {
		if (arg->value->result->size == 0) {
			if (parameter && parameter->type->size == 0)
				parameter = parameter->next;
			continue;
		}
		while (parameter && parameter->type->size == 0)
			parameter = parameter->next;
		if (!parameter || index >= total_count) {
			free(args);
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"call arguments do not match the checked parameter list");
			return NULL;
		}
		args[index] = lower_expression(ctx, arg->value);
		if (!args[index]) {
			free(args);
			return NULL;
		}
		if (function->c_abi
				&& c_abi_integer_aggregate(parameter->type)) {
			args[index] = pack_c_abi_aggregate(ctx, args[index],
				parameter->type, "abi.argument");
			if (!args[index]) {
				free(args);
				return NULL;
			}
		} else if (function->c_abi
				&& c_abi_indirect_aggregate(parameter->type)) {
			LLVMTypeRef aggregate_type = lower_type(ctx, parameter->type);
			LLVMValueRef storage = aggregate_type
				? entry_alloca(ctx, aggregate_type, "abi.byval") : NULL;
			if (!storage) {
				free(args);
				return NULL;
			}
			LLVMValueRef store = LLVMBuildStore(ctx->builder, args[index],
				storage);
			LLVMSetAlignment(store,
				(unsigned int)parameter->type->align);
			args[index] = storage;
		}
		++index;
		parameter = parameter->next;
	}
	bool returns_never = type_dealias(NULL, result_type)->storage
		== STORAGE_NEVER;
	bool returns_void = result_type->size == 0 || returns_never;
	LLVMValueRef result = LLVMBuildCall2(ctx->builder, function->type,
		function->value, args, (unsigned int)total_count,
		returns_void || indirect_result ? "" : "call");
	free(args);
	LLVMSetInstructionCallConv(result, LLVMCCallConv);
	add_function_abi_attributes(ctx, result, function->decl->func.type,
		function->c_abi, true);
	if (indirect_result) {
		LLVMTypeRef aggregate_type = lower_type(ctx, result_type);
		if (!aggregate_type) return NULL;
		result = LLVMBuildLoad2(ctx->builder, aggregate_type,
			indirect_result_storage, "abi.sret.value");
		LLVMSetAlignment(result, (unsigned int)result_type->align);
	} else if (function->c_abi
			&& resolved_type(result_type)->storage == STORAGE_STRUCT) {
		result = unpack_c_abi_aggregate(ctx, result, result_type,
			"abi.return");
		if (!result) return NULL;
	}
	if (returns_never) (void)LLVMBuildUnreachable(ctx->builder);
	return returns_void ? NULL : result;
}

static LLVMValueRef
declare_runtime_function(struct llvm_context *ctx, const char *name,
	LLVMTypeRef result, LLVMTypeRef *parameters, unsigned int count)
{
	LLVMValueRef function = LLVMGetNamedFunction(ctx->module, name);
	if (function) return function;
	LLVMTypeRef type = LLVMFunctionType(result, parameters, count, 0);
	return LLVMAddFunction(ctx->module, name, type);
}

static void
emit_fixed_runtime_abort(struct llvm_context *ctx, struct location location,
	uint64_t reason)
{
	const char *source_path = ctx->current_source_path;
	if (location.file > 0 && full_sources
			&& (size_t)location.file <= nsources && full_sources[location.file])
		source_path = full_sources[location.file];
	if (!source_path) source_path = "unknown.vit";
	size_t source_length = strlen(source_path);
	if (source_length > UINT_MAX) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"source path is too long for runtime diagnostics");
		return;
	}
	LLVMValueRef text = LLVMConstStringInContext(ctx->context, source_path,
		(unsigned int)source_length, 1);
	LLVMTypeRef text_type = LLVMTypeOf(text);
	LLVMValueRef text_global = LLVMAddGlobal(ctx->module, text_type,
		"vitte.runtime.abort.path.bytes");
	if (!text_global) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not allocate runtime diagnostic source bytes");
		return;
	}
	LLVMSetInitializer(text_global, text);
	LLVMSetGlobalConstant(text_global, 1);
	LLVMSetLinkage(text_global, LLVMPrivateLinkage);
	LLVMSetUnnamedAddress(text_global, LLVMGlobalUnnamedAddr);
	LLVMSetAlignment(text_global, 1);
	LLVMValueRef indices[] = {
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
		LLVMConstInt(LLVMInt32TypeInContext(ctx->context), 0, 0),
	};
	LLVMValueRef data = LLVMConstGEP2(text_type, text_global, indices, 2);
	LLVMTypeRef string_type = lower_type(ctx, &builtin_type_str);
	LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
		LLVMGetModuleDataLayout(ctx->module), 0);
	LLVMValueRef fields[] = {
		data,
		LLVMConstInt(size_type, source_length, 0),
		LLVMConstInt(size_type, source_length, 0),
	};
	LLVMValueRef string = string_type
		? LLVMConstStructInContext(ctx->context, fields, 3, 0) : NULL;
	if (!string) return;
	LLVMValueRef source_global = LLVMAddGlobal(ctx->module, string_type,
		"vitte.runtime.abort.path");
	if (!source_global) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not allocate runtime diagnostic source metadata");
		return;
	}
	LLVMSetInitializer(source_global, string);
	LLVMSetGlobalConstant(source_global, 1);
	LLVMSetLinkage(source_global, LLVMPrivateLinkage);
	LLVMTypeRef result_type = LLVMVoidTypeInContext(ctx->context);
	LLVMTypeRef reason_type = LLVMInt64TypeInContext(ctx->context);
	LLVMTypeRef parameters[] = {
		LLVMPointerType(string_type, 0), size_type, size_type, reason_type,
	};
	LLVMValueRef function = declare_runtime_function(ctx, "vitte_abort_fixed",
		result_type, parameters, 4);
	if (!function || LLVMGlobalGetValueType(function)
			!= LLVMFunctionType(result_type, parameters, 4, 0)) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"source declaration conflicts with the runtime fixed-abort ABI");
		return;
	}
	LLVMValueRef arguments[] = {
		source_global,
		LLVMConstInt(size_type, location.lineno > 0
			? (uint64_t)location.lineno : 0, 0),
		LLVMConstInt(size_type, location.colno > 0
			? (uint64_t)location.colno : 0, 0),
		LLVMConstInt(reason_type, reason, 0),
	};
	(void)LLVMBuildCall2(ctx->builder, LLVMGlobalGetValueType(function),
		function, arguments, 4, "");
	(void)LLVMBuildUnreachable(ctx->builder);
}

static void
guard_runtime_abort(struct llvm_context *ctx, LLVMValueRef invalid,
	struct location location, uint64_t reason)
{
	if (!invalid || ctx->result != LLVM_BACKEND_SUCCESS) return;
	LLVMValueRef function = LLVMGetBasicBlockParent(
		LLVMGetInsertBlock(ctx->builder));
	LLVMBasicBlockRef abort_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "runtime.abort");
	LLVMBasicBlockRef continue_block = LLVMAppendBasicBlockInContext(
		ctx->context, function, "runtime.continue");
	(void)LLVMBuildCondBr(ctx->builder, invalid, abort_block, continue_block);
	LLVMPositionBuilderAtEnd(ctx->builder, abort_block);
	emit_fixed_runtime_abort(ctx, location, reason);
	LLVMPositionBuilderAtEnd(ctx->builder, continue_block);
}

static LLVMValueRef
lower_output_string(struct llvm_context *ctx, const struct expression *value,
	bool newline)
{
	LLVMValueRef string = lower_expression(ctx, value);
	if (!string) return NULL;
	LLVMTypeRef byte_type = LLVMInt8TypeInContext(ctx->context);
	LLVMValueRef data = LLVMBuildExtractValue(ctx->builder, string, 0,
		"output.string.data");
	LLVMValueRef length = LLVMBuildExtractValue(ctx->builder, string, 1,
		"output.string.length");
	LLVMTypeRef pointer = LLVMPointerType(byte_type, 0);
	LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(ctx->context,
		LLVMGetModuleDataLayout(ctx->module), 0);
	LLVMTypeRef i32 = LLVMInt32TypeInContext(ctx->context);
	LLVMTypeRef parameters[] = { i32, pointer, size_type, i32 };
	LLVMValueRef function = declare_runtime_function(ctx,
		"vitte_io_output_string", LLVMInt64TypeInContext(ctx->context),
		parameters, 4);
	LLVMValueRef arguments[] = {
		LLVMConstInt(i32, 1, 0), data, length,
		LLVMConstInt(i32, newline, 0),
	};
	return LLVMBuildCall2(ctx->builder, LLVMGlobalGetValueType(function),
		function, arguments, 4, "output");
}

static void
lower_output(struct llvm_context *ctx, const struct expression *expr)
{
	const struct expression *value = expr->output.value;
	const struct type *type = resolved_type(value->result);
	LLVMValueRef lowered = NULL;
	LLVMTypeRef i32 = LLVMInt32TypeInContext(ctx->context);
	LLVMTypeRef i64 = LLVMInt64TypeInContext(ctx->context);
	const char *name = NULL;
	LLVMTypeRef parameter = NULL;
	switch (type->storage) {
	case STORAGE_STRING:
		(void)lower_output_string(ctx, value, expr->output.newline);
		return;
	case STORAGE_BOOL:
		name = "vitte_io_output_bool";
		parameter = i32;
		lowered = lower_expression(ctx, value);
		if (lowered) lowered = LLVMBuildZExt(ctx->builder, lowered, i32, "output.bool");
		break;
	case STORAGE_F32:
	case STORAGE_F64:
		name = "vitte_io_output_f64";
		parameter = LLVMDoubleTypeInContext(ctx->context);
		lowered = lower_expression(ctx, value);
		if (lowered && type->storage == STORAGE_F32)
			lowered = LLVMBuildFPExt(ctx->builder, lowered, parameter, "output.float");
		break;
	case STORAGE_RUNE:
		name = "vitte_io_output_rune";
		parameter = i32;
		lowered = lower_expression(ctx, value);
		break;
	default:
		if (!is_integer_storage(type->storage)) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"output of Vitte type '%s' is not in the LLVM migration slice",
				type_storage_unparse(type->storage));
			return;
		}
		name = type_is_signed(NULL, type)
			? "vitte_io_output_i64" : "vitte_io_output_u64";
		parameter = i64;
		lowered = lower_expression(ctx, value);
		if (lowered)
			lowered = LLVMBuildIntCast2(ctx->builder, lowered, i64,
				type_is_signed(NULL, type), "output.integer");
		break;
	}
	if (!lowered || ctx->result != LLVM_BACKEND_SUCCESS) return;
	LLVMTypeRef parameters[] = { i32, parameter, i32 };
	LLVMValueRef function = declare_runtime_function(ctx, name, i64,
		parameters, 3);
	LLVMValueRef arguments[] = {
		LLVMConstInt(i32, 1, 0), lowered,
		LLVMConstInt(i32, expr->output.newline, 0),
	};
	(void)LLVMBuildCall2(ctx->builder, LLVMGlobalGetValueType(function),
		function, arguments, 3, "output");
}

static LLVMValueRef
lower_loop_control(struct llvm_context *ctx, const struct expression *expr)
{
	struct llvm_loop_frame *frame = ctx->loops;
	while (frame && frame->scope != expr->control.scope)
		frame = frame->previous;
	if (!frame) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"checked loop control does not match an active LLVM loop");
		return NULL;
	}
	LLVMBasicBlockRef block = LLVMGetInsertBlock(ctx->builder);
	if (!block || LLVMGetBasicBlockTerminator(block)) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"loop control is being lowered after an LLVM terminator");
		return NULL;
	}
	if (expr->type == EXPR_CONTINUE) {
		(void)LLVMBuildBr(ctx->builder, frame->continue_target);
		return NULL;
	}
	if (expr->control.value && expr->control.value->result
			&& type_dealias(NULL, expr->control.value->result)->storage
				!= STORAGE_VOID) {
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"value-carrying break is not in the current LLVM migration slice");
		return NULL;
	}
	++frame->exits;
	(void)LLVMBuildBr(ctx->builder, frame->break_target);
	return NULL;
}

static LLVMValueRef
lower_expression_impl(struct llvm_context *ctx, const struct expression *expr)
{
	if (!expr || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	switch (expr->type) {
	case EXPR_LITERAL:
		return lower_literal(ctx, expr);
	case EXPR_ACCESS:
		if (expr->access.type == ACCESS_IDENTIFIER) {
			struct llvm_local *local = NULL;
			for (local = ctx->locals; local; local = local->next)
				if (local->object == expr->access.object) break;
			if (local) {
				if (!local->address) return local->value;
				LLVMTypeRef type = lower_type(ctx, expr->result);
				return type ? LLVMBuildLoad2(ctx->builder, type,
					local->value, "local.load") : NULL;
			}
			if (expr->access.object->otype == O_CONST
					&& expr->access.object->value)
				return lower_expression(ctx, expr->access.object->value);
			struct llvm_global *global = find_global(ctx,
				expr->access.object->ident);
			if (global) {
				LLVMTypeRef type = lower_type(ctx, expr->result);
				return type ? LLVMBuildLoad2(ctx->builder, type,
					global->value, "global.load") : NULL;
			}
			struct llvm_function *function =
				find_function(ctx, expr->access.object->ident);
			if (function) return function->value;
		}
		if (expr->access.type == ACCESS_INDEX) {
			LLVMValueRef address = lower_lvalue_address(ctx, expr);
			LLVMTypeRef type = lower_type(ctx, expr->result);
			return address && type
				? LLVMBuildLoad2(ctx->builder, type, address,
					"indexed.load") : NULL;
		}
		if (expr->access.type == ACCESS_FIELD) {
			const struct expression *object = expr->access._struct;
			const struct type *container = object && object->result
				? resolved_type(object->result) : NULL;
			if (container && container->storage == STORAGE_STRUCT
					&& !expression_has_addressable_storage(object)) {
				LLVMValueRef aggregate = lower_expression(ctx, object);
				if (!aggregate) return NULL;
				unsigned int field_index = 0;
				const struct struct_field *field =
					container->struct_union.fields;
				while (field && field != expr->access.field) {
					field = field->next;
					++field_index;
				}
				if (!field) {
					set_error(ctx, LLVM_BACKEND_FAILURE,
						"checked structure field is absent from its LLVM type");
					return NULL;
				}
				return LLVMBuildExtractValue(ctx->builder, aggregate,
					field_index, "struct.field.value");
			}
			LLVMValueRef address = lower_lvalue_address(ctx, expr);
			LLVMTypeRef type = lower_type(ctx, expr->result);
			return address && type
				? LLVMBuildLoad2(ctx->builder, type, address,
					"field.load") : NULL;
		}
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"this Vitte access is not in the current LLVM migration slice");
		return NULL;
	case EXPR_BINARITHM:
		return lower_binary(ctx, expr);
	case EXPR_ASSIGN:
		return lower_assignment(ctx, expr);
	case EXPR_BINDING:
	case EXPR_DEFINE:
		lower_binding(ctx, expr);
		return NULL;
	case EXPR_CALL:
		return lower_call(ctx, expr);
	case EXPR_CAST:
		return lower_cast(ctx, expr);
	case EXPR_COMPOUND:
		return lower_compound(ctx, expr);
	case EXPR_FOR:
		return lower_for(ctx, expr);
	case EXPR_IF:
		return lower_if(ctx, expr);
	case EXPR_BREAK:
	case EXPR_CONTINUE:
		return lower_loop_control(ctx, expr);
	case EXPR_YIELD:
		return lower_yield(ctx, expr);
	case EXPR_OUTPUT:
		lower_output(ctx, expr);
		return NULL;
	case EXPR_UNARITHM: {
		if (expr->unarithm.op == UN_ADDRESS)
			return lower_lvalue_address(ctx, expr->unarithm.operand);
		if (expr->unarithm.op == UN_DEREF) {
			LLVMValueRef pointer = lower_expression(ctx,
				expr->unarithm.operand);
			if (!pointer || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
			LLVMValueRef is_null = LLVMBuildICmp(ctx->builder, LLVMIntEQ,
				pointer, LLVMConstNull(LLVMTypeOf(pointer)), "pointer.isnull");
			LLVMValueRef function = LLVMGetBasicBlockParent(
				LLVMGetInsertBlock(ctx->builder));
			LLVMBasicBlockRef abort_block = LLVMAppendBasicBlockInContext(
				ctx->context, function, "pointer.null");
			LLVMBasicBlockRef valid_block = LLVMAppendBasicBlockInContext(
				ctx->context, function, "pointer.valid");
			(void)LLVMBuildCondBr(ctx->builder, is_null, abort_block, valid_block);
			LLVMPositionBuilderAtEnd(ctx->builder, abort_block);
			emit_fixed_runtime_abort(ctx, expr->loc, ABORT_NULL_POINTER);
			LLVMPositionBuilderAtEnd(ctx->builder, valid_block);
			LLVMTypeRef type = lower_type(ctx, expr->result);
			return type ? LLVMBuildLoad2(ctx->builder, type, pointer,
				"pointer.load") : NULL;
		}
		LLVMValueRef value = lower_expression(ctx, expr->unarithm.operand);
		if (!value) return NULL;
		const struct type *type = resolved_type(
			expr->unarithm.operand->result);
		switch (expr->unarithm.op) {
		case UN_MINUS:
			return is_float_storage(type->storage)
				? LLVMBuildFNeg(ctx->builder, value, "fneg")
				: LLVMBuildNeg(ctx->builder, value, "neg");
		case UN_BNOT:
			return LLVMBuildNot(ctx->builder, value, "not");
		case UN_LNOT:
			return LLVMBuildNot(ctx->builder, value, "lnot");
		default:
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"this unary operator is not in the current LLVM migration slice");
			return NULL;
		}
	}
	case EXPR_RETURN: {
		if (expr->_return.value && expr->_return.value->result->size != 0) {
			LLVMValueRef value = lower_expression(ctx, expr->_return.value);
			if (!value) return NULL;
			const struct llvm_function *function = ctx->current_function;
			bool indirect_result = function && function->c_abi
				&& c_abi_indirect_aggregate(
					function->decl->func.type->func.result);
			if (indirect_result) {
				LLVMValueRef store = LLVMBuildStore(ctx->builder, value,
					LLVMGetParam(function->value, 0));
				LLVMSetAlignment(store, (unsigned int)
					function->decl->func.type->func.result->align);
				(void)LLVMBuildRetVoid(ctx->builder);
			} else {
				(void)LLVMBuildRet(ctx->builder, value);
			}
		} else {
			(void)LLVMBuildRetVoid(ctx->builder);
		}
		return NULL;
	}
	default:
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"Vitte expression kind %d is not in the current LLVM migration slice",
			(int)expr->type);
		return NULL;
	}
}

static LLVMValueRef
lower_expression(struct llvm_context *ctx, const struct expression *expr)
{
	if (!expr || ctx->result != LLVM_BACKEND_SUCCESS) return NULL;
	LLVMMetadataRef previous = LLVMGetCurrentDebugLocation2(ctx->builder);
	LLVMMetadataRef location = debug_location(ctx, expr->loc);
	if (location) LLVMSetCurrentDebugLocation2(ctx->builder, location);
	LLVMValueRef result = lower_expression_impl(ctx, expr);
	LLVMSetCurrentDebugLocation2(ctx->builder, previous);
	return result;
}

static void
lower_function_body(struct llvm_context *ctx, struct llvm_function *function)
{
	const struct declaration *decl = function->decl;
	if (ctx->split_modules && function->unit != ctx->selected_unit) return;
	if (function->hir_declaration_id >= ctx->hir->declaration_count) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM function references a missing HIR declaration");
		return;
	}
	const struct hir_declaration *hir_decl =
		&ctx->hir->declarations[function->hir_declaration_id];
	if (hir_decl->body_expression_id == HIR_ID_NONE) return;
	const struct expression *body =
		ctx->hir->expressions[hir_decl->body_expression_id].checked;
	struct llvm_local *old_locals = ctx->locals;
	struct llvm_function *old_current_function = ctx->current_function;
	const char *old_source_path = ctx->current_source_path;
	ctx->current_source_path = declaration_source_path(function->unit, decl);
	LLVMMetadataRef old_debug_scope = ctx->debug_scope;
	LLVMMetadataRef old_debug_file = ctx->debug_file;
	ctx->debug_scope = function->debug_scope;
	ctx->debug_file = function->debug_file;
	LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(ctx->context,
		function->value, "entry");
	LLVMPositionBuilderAtEnd(ctx->builder, entry);
	bool indirect_result = function->c_abi
		&& c_abi_indirect_aggregate(decl->func.type->func.result);
	unsigned int index = indirect_result ? 1 : 0;
	LLVMValueRef indirect_result_storage = indirect_result
		? LLVMGetParam(function->value, 0) : NULL;
	for (const struct scope_object *object = decl->func.scope->objects;
			object && ctx->result == LLVM_BACKEND_SUCCESS;
			object = object->lnext) {
		if (object->otype != O_BIND || object->type->size == 0) continue;
		if (index >= LLVMCountParams(function->value)) {
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"parameter scope does not match the checked function type");
			break;
		}
		LLVMValueRef value = LLVMGetParam(function->value, index++);
		LLVMSetValueName2(value, object->ident->name,
			strlen(object->ident->name));
		if (function->c_abi
				&& c_abi_integer_aggregate(object->type)) {
			value = unpack_c_abi_aggregate(ctx, value, object->type,
				"abi.argument.value");
			if (!value) break;
		} else if (function->c_abi
				&& c_abi_indirect_aggregate(object->type)) {
			LLVMTypeRef aggregate_type = lower_type(ctx, object->type);
			if (!aggregate_type) break;
			value = LLVMBuildLoad2(ctx->builder, aggregate_type, value,
				"abi.indirect.argument");
			LLVMSetAlignment(value, (unsigned int)object->type->align);
		}
		bool mutable = (object->flags & SO_IMMUTABLE) == 0;
		if (mutable) {
			LLVMTypeRef type = lower_type(ctx, object->type);
			if (!type) break;
			LLVMValueRef address = entry_alloca(ctx, type, object->ident->name);
			if (address) {
				(void)LLVMBuildStore(ctx->builder, value, address);
				push_local(ctx, object, address, true);
				emit_parameter_debug_record(ctx, object, value, address,
					index);
			}
		} else {
			push_local(ctx, object, value, false);
			emit_parameter_debug_record(ctx, object, value, NULL, index);
		}
	}
	if (ctx->result == LLVM_BACKEND_SUCCESS) {
		ctx->current_function = function;
		LLVMValueRef result = lower_expression(ctx, body);
		ctx->current_function = old_current_function;
		if (ctx->result == LLVM_BACKEND_SUCCESS
				&& !LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(ctx->builder))) {
			const struct type *return_type =
				decl->func.type->func.result;
			if (type_dealias(NULL, return_type)->storage == STORAGE_NEVER) {
				(void)LLVMBuildUnreachable(ctx->builder);
			} else if (return_type->size == 0) {
				(void)LLVMBuildRetVoid(ctx->builder);
			} else if (result) {
				if (indirect_result) {
					LLVMValueRef store = LLVMBuildStore(ctx->builder, result,
						indirect_result_storage);
					LLVMSetAlignment(store, (unsigned int)return_type->align);
					(void)LLVMBuildRetVoid(ctx->builder);
				} else {
					if (function->c_abi
							&& resolved_type(return_type)->storage == STORAGE_STRUCT) {
						result = pack_c_abi_aggregate(ctx, result,
							return_type, "abi.return.value");
					}
					if (ctx->result == LLVM_BACKEND_SUCCESS)
						(void)LLVMBuildRet(ctx->builder, result);
				}
			} else {
				set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
					"non-void function does not end in a lowered value");
			}
		}
	}
	ctx->current_function = old_current_function;
	pop_locals(ctx, old_locals);
	ctx->current_source_path = old_source_path;
	ctx->debug_scope = old_debug_scope;
	ctx->debug_file = old_debug_file;
}

static bool
requested_target_is_host(const char *requested, const char *triple)
{
	const char *dash = strchr(triple, '-');
	size_t arch_length = dash ? (size_t)(dash - triple) : strlen(triple);
	bool host_arm64 = (arch_length == 6 && strncmp(triple, "aarch64", 6) == 0)
		|| (arch_length == 5 && strncmp(triple, "arm64", 5) == 0);
	bool host_x64 = (arch_length == 6 && strncmp(triple, "x86_64", 6) == 0);
	if (host_arm64)
		return strcmp(requested, "aarch64") == 0
			|| strcmp(requested, "arm64") == 0
			|| strcmp(requested, "arm64_apple") == 0;
	if (host_x64)
		return strcmp(requested, "x86_64") == 0
			|| strcmp(requested, "amd64") == 0
			|| strcmp(requested, "amd64_apple") == 0
			|| strcmp(requested, "amd64_sysv") == 0;
	return false;
}

static void
dispose_functions(struct llvm_context *ctx)
{
	while (ctx->functions) {
		struct llvm_function *next = ctx->functions->next;
		free(ctx->functions);
		ctx->functions = next;
	}
	while (ctx->globals) {
		struct llvm_global *next = ctx->globals->next;
		free(ctx->globals);
		ctx->globals = next;
	}
}

static void
set_size_optimization_attribute(struct llvm_context *ctx,
	const char *attribute_name)
{
	unsigned int kind = LLVMGetEnumAttributeKindForName(attribute_name,
		strlen(attribute_name));
	if (kind == 0) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM does not provide the '%s' function attribute",
			attribute_name);
		return;
	}
	LLVMAttributeRef attribute = LLVMCreateEnumAttribute(ctx->context, kind, 0);
	for (LLVMValueRef function = LLVMGetFirstFunction(ctx->module);
			function && ctx->result == LLVM_BACKEND_SUCCESS;
			function = LLVMGetNextFunction(function)) {
		if (LLVMCountBasicBlocks(function) != 0)
			LLVMAddAttributeAtIndex(function, LLVMAttributeFunctionIndex,
				attribute);
	}
}

static void
add_function_attribute(struct llvm_context *ctx, LLVMValueRef function,
	const char *attribute_name)
{
	unsigned int kind = LLVMGetEnumAttributeKindForName(attribute_name,
		strlen(attribute_name));
	if (kind == 0) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM does not provide the '%s' function attribute",
			attribute_name);
		return;
	}
	LLVMAttributeRef attribute = LLVMCreateEnumAttribute(ctx->context, kind, 0);
	if (!attribute) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"could not create the '%s' LLVM function attribute",
			attribute_name);
		return;
	}
	LLVMAddAttributeAtIndex(function, LLVMAttributeFunctionIndex, attribute);
}

static void
apply_security_function_attributes(struct llvm_context *ctx)
{
	const char *stack_attribute = NULL;
	const char *sanitizer_attribute = NULL;
	if (ctx->security) {
		switch (ctx->security->stack_protector) {
		case VITTE_STACK_PROTECTOR_NONE: break;
		case VITTE_STACK_PROTECTOR_STRONG: stack_attribute = "sspstrong"; break;
		case VITTE_STACK_PROTECTOR_ALL: stack_attribute = "sspreq"; break;
		default:
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"invalid stack protector mode");
			return;
		}
		switch (ctx->security->sanitizer) {
		case VITTE_SANITIZER_NONE:
		case VITTE_SANITIZER_LEAK: break;
		case VITTE_SANITIZER_THREAD:
			sanitizer_attribute = "sanitize_thread";
			break;
		case VITTE_SANITIZER_MEMORY:
			sanitizer_attribute = "sanitize_memory";
			break;
		default:
			set_error(ctx, LLVM_BACKEND_FAILURE,
				"invalid sanitizer mode");
			return;
		}
	}
	for (LLVMValueRef function = LLVMGetFirstFunction(ctx->module);
			function && ctx->result == LLVM_BACKEND_SUCCESS;
			function = LLVMGetNextFunction(function)) {
		if (LLVMCountBasicBlocks(function) == 0) continue;
		if (stack_attribute) add_function_attribute(ctx, function,
			stack_attribute);
		if (sanitizer_attribute) add_function_attribute(ctx, function,
			sanitizer_attribute);
	}
}

static bool
msan_linux_target_supported(const char *triple)
{
	static const char *const architectures[] = {
		"x86_64", "i386", "i486", "i586", "i686",
		"mips64", "mips64el", "ppc64", "ppc64le",
		"powerpc64", "powerpc64le", "s390x", "systemz",
		"aarch64", "aarch64_be", "loongarch64", "hexagon",
	};
	if (!triple || !strstr(triple, "linux")) return false;
	for (size_t i = 0; i < sizeof(architectures) / sizeof(architectures[0]); ++i) {
		size_t length = strlen(architectures[i]);
		if (strncmp(triple, architectures[i], length) == 0
				&& (triple[length] == '-' || triple[length] == '\0'))
			return true;
	}
	return false;
}

static void
run_sanitizer_passes(struct llvm_context *ctx)
{
	if (!ctx->security || ctx->security->sanitizer == VITTE_SANITIZER_NONE
			|| ctx->security->sanitizer == VITTE_SANITIZER_LEAK)
		return;
	const char *pipeline = NULL;
	if (ctx->security->sanitizer == VITTE_SANITIZER_THREAD) {
		pipeline = "tsan-module,function(tsan)";
	} else if (ctx->security->sanitizer == VITTE_SANITIZER_MEMORY) {
		const char *triple = LLVMGetTarget(ctx->module);
		if (!msan_linux_target_supported(triple)) {
			set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
				"MemorySanitizer supports Linux on x86/x86_64, MIPS64, PPC64, SystemZ, AArch64, LoongArch64, or Hexagon with a matching runtime; target '%s' is unsupported",
				triple ? triple : "<missing>");
			return;
		}
		pipeline = "msan";
	} else {
		set_error(ctx, LLVM_BACKEND_FAILURE, "invalid sanitizer mode");
		return;
	}
	LLVMPassBuilderOptionsRef options = LLVMCreatePassBuilderOptions();
	if (!options) {
		set_error(ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not allocate sanitizer PassBuilder options");
		return;
	}
	LLVMPassBuilderOptionsSetVerifyEach(options, 1);
	LLVMErrorRef pass_error = LLVMRunPasses(ctx->module, pipeline,
		ctx->machine, options);
	LLVMDisposePassBuilderOptions(options);
	if (pass_error) {
		char *message = LLVMGetErrorMessage(pass_error);
		set_error(ctx, LLVM_BACKEND_UNSUPPORTED,
			"LLVM sanitizer pipeline %s is unavailable for this target/toolchain: %s",
			pipeline, message ? message : "unknown pass error");
		if (message) LLVMDisposeErrorMessage(message);
	}
}

static bool
initialize_llvm_targets(void)
{
	while (atomic_flag_test_and_set_explicit(&llvm_target_init_lock,
			memory_order_acquire)) { }
	if (llvm_target_initialized) {
		bool result = llvm_target_init_result;
		atomic_flag_clear_explicit(&llvm_target_init_lock, memory_order_release);
		return result;
	}
#ifdef VITTE_LLVM_SHARED_TARGETS
	LLVMInitializeAllTargetInfos();
	LLVMInitializeAllTargets();
	LLVMInitializeAllTargetMCs();
	LLVMInitializeAllAsmPrinters();
	llvm_target_init_result = true;
#else
	llvm_target_init_result = LLVMInitializeNativeTarget() == 0
		&& LLVMInitializeNativeAsmPrinter() == 0;
#endif
	llvm_target_initialized = true;
	bool result = llvm_target_init_result;
	atomic_flag_clear_explicit(&llvm_target_init_lock, memory_order_release);
	return result;
}

void
llvm_backend_list_targets(FILE *stream)
{
	if (!stream) return;
	if (!initialize_llvm_targets()) {
		fprintf(stream, "LLVM could not initialize the host target.\n");
		return;
	}
	fputs("LLVM target backends (local installation):\n", stream);
	for (LLVMTargetRef target = LLVMGetFirstTarget(); target;
			target = LLVMGetNextTarget(target)) {
		fprintf(stream, "  %s — %s; target-machine=%s; object-emission=%s\n",
			LLVMGetTargetName(target), LLVMGetTargetDescription(target),
			LLVMTargetHasTargetMachine(target) ? "available" : "unavailable",
			LLVMTargetHasAsmBackend(target) ? "available" : "unavailable");
	}
	fputs("Linker, Vitte runtime, and execution are separate checks; this list does not certify them.\n",
		stream);
}

enum llvm_backend_result
llvm_backend_target_info(const char *requested_triple, FILE *stream,
	char *error, size_t error_size)
{
	if (!requested_triple || !*requested_triple || !stream) {
		if (error && error_size)
			(void)snprintf(error, error_size, "target info needs a non-empty triple");
		return LLVM_BACKEND_FAILURE;
	}
	if (!initialize_llvm_targets()) {
		if (error && error_size)
			(void)snprintf(error, error_size,
				"LLVM could not initialize the host target registry");
		return LLVM_BACKEND_FAILURE;
	}
	char *normalized = LLVMNormalizeTargetTriple(requested_triple);
	if (!normalized) {
		if (error && error_size)
			(void)snprintf(error, error_size,
				"LLVM could not normalize target triple '%s'", requested_triple);
		return LLVM_BACKEND_FAILURE;
	}
	char *llvm_error = NULL;
	LLVMTargetRef target = NULL;
	if (LLVMGetTargetFromTriple(normalized, &target, &llvm_error) != 0
			|| !target) {
		if (error && error_size)
			(void)snprintf(error, error_size, "LLVM has no backend for '%s': %s",
				normalized, llvm_error ? llvm_error : "target lookup failed");
		if (llvm_error) LLVMDisposeMessage(llvm_error);
		LLVMDisposeMessage(normalized);
		return LLVM_BACKEND_UNSUPPORTED;
	}
	if (llvm_error) LLVMDisposeMessage(llvm_error);
	bool machine_available = LLVMTargetHasTargetMachine(target) != 0;
	bool object_available = machine_available
		&& LLVMTargetHasAsmBackend(target) != 0;
	unsigned int pointer_size = 0;
	LLVMTargetMachineRef machine = NULL;
	LLVMTargetDataRef layout = NULL;
	LLVMContextRef context = NULL;
	if (machine_available) {
		LLVMTargetMachineOptionsRef options = LLVMCreateTargetMachineOptions();
		if (options) {
			LLVMTargetMachineOptionsSetCPU(options, "");
			LLVMTargetMachineOptionsSetFeatures(options, "");
			LLVMTargetMachineOptionsSetCodeGenOptLevel(options,
				LLVMCodeGenLevelNone);
			LLVMTargetMachineOptionsSetRelocMode(options, LLVMRelocDefault);
			LLVMTargetMachineOptionsSetCodeModel(options, LLVMCodeModelDefault);
			machine = LLVMCreateTargetMachineWithOptions(target,
				normalized, options);
			LLVMDisposeTargetMachineOptions(options);
		}
		if (machine) {
			layout = LLVMCreateTargetDataLayout(machine);
			context = LLVMContextCreate();
			pointer_size = LLVMPointerSize(layout);
		} else {
			machine_available = false;
			object_available = false;
		}
	}
	fprintf(stream, "triple: %s\nbackend: %s (%s)\ntarget-machine: %s\nobject-emission: %s\npointer-width: %u bits\ncalling-convention: target C ABI (default LLVM C calling convention)\nlinker: not configured by LLVM target discovery\nruntime: no target runtime selected\nexecution: not verified\n",
		normalized, LLVMGetTargetName(target), LLVMGetTargetDescription(target),
		machine_available ? "available" : "unavailable",
		object_available ? "available" : "unavailable", pointer_size * 8);
	if (layout && context) {
		LLVMTypeRef i8 = LLVMInt8TypeInContext(context);
		LLVMTypeRef i16 = LLVMInt16TypeInContext(context);
		LLVMTypeRef i32 = LLVMInt32TypeInContext(context);
		LLVMTypeRef i64 = LLVMInt64TypeInContext(context);
		LLVMTypeRef i1 = LLVMInt1TypeInContext(context);
		LLVMTypeRef f32 = LLVMFloatTypeInContext(context);
		LLVMTypeRef f64 = LLVMDoubleTypeInContext(context);
		LLVMTypeRef pointer = LLVMPointerType(i8, 0);
		LLVMTypeRef size_type = LLVMIntPtrTypeForASInContext(context, layout, 0);
		LLVMTypeRef string_fields[] = { pointer, size_type, size_type };
		LLVMTypeRef string_type = LLVMStructTypeInContext(context,
			string_fields, 3, 0);
		char *data_layout = LLVMCopyStringRepOfTargetData(layout);
		fprintf(stream, "endianness: %s\ndata-layout: %s\npointer-size: %u bytes\npointer-align: %u bytes\n",
			LLVMByteOrder(layout) == LLVMLittleEndian ? "little" : "big",
			data_layout ? data_layout : "unavailable", pointer_size,
			LLVMABIAlignmentOfType(layout, pointer));
#define PRINT_ABI_TYPE(name, type) \
		fprintf(stream, "abi-type %s: size=%llu align=%u\n", (name), \
			(unsigned long long)LLVMABISizeOfType(layout, (type)), \
			LLVMABIAlignmentOfType(layout, (type)))
		PRINT_ABI_TYPE("Bool", i1);
		PRINT_ABI_TYPE("i8/u8", i8);
		PRINT_ABI_TYPE("i16/u16", i16);
		PRINT_ABI_TYPE("i32/u32/int/uint/rune", i32);
		PRINT_ABI_TYPE("i64/u64", i64);
		PRINT_ABI_TYPE("f32", f32);
		PRINT_ABI_TYPE("f64", f64);
		PRINT_ABI_TYPE("size/uintptr", size_type);
#undef PRINT_ABI_TYPE
		fprintf(stream, "vitte-string: size=%llu align=%u offsets=%llu,%llu,%llu\n",
			(unsigned long long)LLVMABISizeOfType(layout, string_type),
			LLVMABIAlignmentOfType(layout, string_type),
			(unsigned long long)LLVMOffsetOfElement(layout, string_type, 0),
			(unsigned long long)LLVMOffsetOfElement(layout, string_type, 1),
			(unsigned long long)LLVMOffsetOfElement(layout, string_type, 2));
		if (data_layout) LLVMDisposeMessage(data_layout);
	}
	if (context) LLVMContextDispose(context);
	if (layout) LLVMDisposeTargetData(layout);
	if (machine) LLVMDisposeTargetMachine(machine);
	LLVMDisposeMessage(normalized);
	return machine_available ? LLVM_BACKEND_SUCCESS : LLVM_BACKEND_UNSUPPORTED;
}

static void
record_module_statistics(LLVMModuleRef module)
{
	if (!vitte_profile_metrics_enabled() || !module) return;
	uint64_t blocks = 0;
	uint64_t instructions = 0;
	for (LLVMValueRef function = LLVMGetFirstFunction(module); function;
			function = LLVMGetNextFunction(function)) {
		for (LLVMBasicBlockRef block = LLVMGetFirstBasicBlock(function); block;
				block = LLVMGetNextBasicBlock(block)) {
			if (blocks != UINT64_MAX) ++blocks;
			for (LLVMValueRef instruction = LLVMGetFirstInstruction(block);
					instruction; instruction = LLVMGetNextInstruction(instruction)) {
				if (instructions != UINT64_MAX) ++instructions;
			}
		}
	}
	vitte_profile_counter_add(VITTE_PROFILE_LLVM_BLOCKS, blocks);
	vitte_profile_counter_add(VITTE_PROFILE_LLVM_INSTRUCTIONS, instructions);
}

static enum llvm_backend_result
llvm_backend_emit_impl(const struct hir_unit *hir,
	const struct unit *selected_unit, bool split_modules,
	struct intern_table *itbl,
	const char *requested_target, const char *requested_triple,
	const char *requested_cpu, const char *requested_features,
	const char *requested_abi, const char *entry_symbol, bool wrap_entry,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation_model,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info,
	const vitte_build_security *security,
	enum llvm_backend_output output,
	FILE *stream, FILE *bitcode_stream, int *jit_exit_status,
	char *error, size_t error_size)
{
	struct mir_unit mir = {0};
	struct llvm_context ctx = {
		.hir = hir,
		.itbl = itbl,
		.selected_unit = selected_unit,
		.entry_symbol = entry_symbol,
		.wrap_entry = wrap_entry,
		.split_modules = split_modules,
		.debug_info = debug_info,
		.security = security,
		.optimized = optimization != LLVM_BACKEND_O0,
		.result = LLVM_BACKEND_SUCCESS,
		.error = error,
		.error_size = error_size,
	};
	const struct unit *unit = hir ? hir->root : NULL;
	if (!unit || !itbl || (output != LLVM_BACKEND_JIT && !stream)
			|| (split_modules && (!selected_unit || output != LLVM_BACKEND_OBJECT))
			|| !requested_target) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"invalid input passed to LLVM backend");
		return ctx.result;
	}
	char hir_error[256] = {0};
	if (!hir_validate(hir, hir_error, sizeof(hir_error))) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"invalid semantic HIR: %s", hir_error[0]
				? hir_error : "HIR validation failed");
		return ctx.result;
	}
	if (split_modules && hir_module_id_for_unit(hir, selected_unit)
			== HIR_ID_NONE) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"selected LLVM module is absent from semantic HIR");
		return ctx.result;
	}
	if ((unsigned int)optimization > LLVM_BACKEND_OZ) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"invalid LLVM optimization level");
		return ctx.result;
	}
	if ((unsigned int)relocation_model > LLVM_BACKEND_RELOC_ROPI_RWPI
			|| (unsigned int)code_model > LLVM_BACKEND_CODE_LARGE
			|| (unsigned int)debug_info > LLVM_BACKEND_DEBUG_FULL
			|| (unsigned int)output > LLVM_BACKEND_JIT
			|| (security && (unsigned int)security->sanitizer
				> VITTE_SANITIZER_MEMORY)) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"invalid LLVM relocation, code model, debug-info, or sanitizer mode");
		return ctx.result;
	}
	if (output == LLVM_BACKEND_JIT && security
			&& security->sanitizer != VITTE_SANITIZER_NONE) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"LLVM JIT output does not load sanitizer runtimes; emit an object or executable instead");
		return ctx.result;
	}
	if (!initialize_llvm_targets()) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not initialize the host target and assembly printer");
		return ctx.result;
	}
	char mir_error[256] = {0};
	double mir_started = vitte_profile_phase_start();
	if (!mir_build(&mir, hir, mir_error, sizeof(mir_error))) {
		vitte_profile_phase_end("mir-build", mir_started);
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"invalid semantic MIR: %s", mir_error[0]
				? mir_error : "MIR construction failed");
		return ctx.result;
	}
	vitte_profile_phase_end("mir-build", mir_started);
	char *llvm_error = NULL;
	char *default_triple = LLVMGetDefaultTargetTriple();
	char *host_cpu = LLVMGetHostCPUName();
	char *host_features = LLVMGetHostCPUFeatures();
	char *normalized_triple = requested_triple
		? LLVMNormalizeTargetTriple(requested_triple) : NULL;
	if (requested_triple && !normalized_triple) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not normalize target triple '%s'", requested_triple);
		goto done;
	}
	const char *triple = requested_triple ? normalized_triple : default_triple;
	const char *cpu = requested_cpu ? requested_cpu
		: requested_triple ? "" : host_cpu;
	const char *features = requested_features ? requested_features
		: requested_triple || requested_cpu ? "" : host_features;
	LLVMTargetRef target;
	if (!triple || !cpu || !features) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not identify the target triple, CPU, or CPU features");
		goto done;
	}
	if (security && security->sanitizer == VITTE_SANITIZER_MEMORY
			&& !msan_linux_target_supported(triple)) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"MemorySanitizer supports Linux on x86/x86_64, MIPS64, PPC64, SystemZ, AArch64, LoongArch64, or Hexagon with a matching runtime; target '%s' is unsupported",
			triple);
		goto done;
	}
	if (!requested_triple && !requested_target_is_host(requested_target, triple)) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"the current LLVM migration slice only supports host target '%s' (requested '%s')",
			triple, requested_target);
		goto done;
	}
	if (output == LLVM_BACKEND_JIT && requested_triple
			&& (!default_triple || strcmp(triple, default_triple) != 0)) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"LLVM ORC JIT only executes code for the compiler host target '%s'",
			default_triple ? default_triple : "unknown");
		goto done;
	}
	if (LLVMGetTargetFromTriple(triple, &target, &llvm_error) != 0) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not resolve target triple: %s",
			llvm_error ? llvm_error : "unknown target error");
		goto done;
	}
	if ((output == LLVM_BACKEND_ASSEMBLY || output == LLVM_BACKEND_OBJECT)
			&& !LLVMTargetHasAsmBackend(target)) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"LLVM target '%s' has no assembly backend in this installation", triple);
		goto done;
	}
	LLVMCodeGenOptLevel codegen_level = LLVMCodeGenLevelDefault;
	switch (optimization) {
	case LLVM_BACKEND_O0:
		codegen_level = LLVMCodeGenLevelNone;
		break;
	case LLVM_BACKEND_O1:
	case LLVM_BACKEND_OS:
	case LLVM_BACKEND_OZ:
		codegen_level = LLVMCodeGenLevelLess;
		break;
	case LLVM_BACKEND_O2:
		codegen_level = LLVMCodeGenLevelDefault;
		break;
	case LLVM_BACKEND_O3:
		codegen_level = LLVMCodeGenLevelAggressive;
		break;
	}
	LLVMRelocMode llvm_relocation = (LLVMRelocMode)relocation_model;
	LLVMCodeModel llvm_code_model = (LLVMCodeModel)code_model;
	LLVMTargetMachineOptionsRef machine_options =
		LLVMCreateTargetMachineOptions();
	if (!machine_options) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create target machine options");
		goto done;
	}
	LLVMTargetMachineOptionsSetCPU(machine_options, cpu);
	LLVMTargetMachineOptionsSetFeatures(machine_options, features);
	if (requested_abi)
		LLVMTargetMachineOptionsSetABI(machine_options, requested_abi);
	LLVMTargetMachineOptionsSetCodeGenOptLevel(machine_options, codegen_level);
	LLVMTargetMachineOptionsSetRelocMode(machine_options, llvm_relocation);
	LLVMTargetMachineOptionsSetCodeModel(machine_options, llvm_code_model);
	ctx.machine = LLVMCreateTargetMachineWithOptions(target, triple,
		machine_options);
	LLVMDisposeTargetMachineOptions(machine_options);
	if (!ctx.machine) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM could not create a target machine for '%s'", triple);
		goto done;
	}
	double llvm_ir_started = vitte_profile_phase_start();
	ctx.context = LLVMContextCreate();
	ctx.module = LLVMModuleCreateWithNameInContext("vitte.module", ctx.context);
	ctx.builder = LLVMCreateBuilderInContext(ctx.context);
	ctx.target_triple = triple;
	LLVMSetTarget(ctx.module, triple);
	if (!create_debug_metadata(&ctx, unit, triple, optimization)) goto done;
	LLVMTargetDataRef layout = LLVMCreateTargetDataLayout(ctx.machine);
	unsigned int pointer_size = LLVMPointerSize(layout);
	if (pointer_size != builtin_type_size.size) {
		set_error(&ctx, LLVM_BACKEND_UNSUPPORTED,
			"target '%s' has %u-byte pointers but this compiler frontend was built for %zu-byte size/uintptr types",
			triple, pointer_size, builtin_type_size.size);
	}
	if (ctx.result == LLVM_BACKEND_SUCCESS)
		(void)validate_scalar_abi_sizes(&ctx, layout);
	LLVMSetModuleDataLayout(ctx.module, layout);
	LLVMDisposeTargetData(layout);
	declare_all_globals(&ctx, hir);
	declare_all_functions(&ctx, hir);
	build_host_main_wrapper(&ctx);
	for (struct llvm_function *function = ctx.functions;
			function && ctx.result == LLVM_BACKEND_SUCCESS;
			function = function->next) {
		lower_function_body(&ctx, function);
	}
	if (ctx.result == LLVM_BACKEND_SUCCESS)
		apply_security_function_attributes(&ctx);
	if (ctx.debug_builder && !ctx.debug_builder_finalized) {
		LLVMDIBuilderFinalize(ctx.debug_builder);
		ctx.debug_builder_finalized = true;
	}
	vitte_profile_phase_end("llvm-ir-generation", llvm_ir_started);
	double verification_started = vitte_profile_phase_start();
	if (ctx.result == LLVM_BACKEND_SUCCESS
			&& LLVMVerifyModule(ctx.module, LLVMReturnStatusAction,
				&llvm_error) != 0) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM verifier rejected generated IR: %s",
			llvm_error ? llvm_error : "unknown verifier error");
	}
	vitte_profile_phase_end("llvm-verification", verification_started);
	if (ctx.result == LLVM_BACKEND_SUCCESS) {
		static const char *const pipelines[] = {
			[LLVM_BACKEND_O0] = "default<O0>",
			[LLVM_BACKEND_O1] = "default<O1>",
			[LLVM_BACKEND_O2] = "default<O2>",
			[LLVM_BACKEND_O3] = "default<O3>",
			/* LLVM 23 removed Os/Oz pipeline strings in favor of O2 plus attrs. */
			[LLVM_BACKEND_OS] = "default<O2>",
			[LLVM_BACKEND_OZ] = "default<O2>",
		};
		if ((unsigned int)optimization >= sizeof(pipelines) / sizeof(pipelines[0])) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"invalid LLVM optimization level");
		} else {
			if (optimization == LLVM_BACKEND_OS)
				set_size_optimization_attribute(&ctx, "optsize");
			else if (optimization == LLVM_BACKEND_OZ)
				set_size_optimization_attribute(&ctx, "minsize");
			if (ctx.result == LLVM_BACKEND_SUCCESS) {
				LLVMPassBuilderOptionsRef options = LLVMCreatePassBuilderOptions();
				if (!options) {
					set_error(&ctx, LLVM_BACKEND_FAILURE,
						"LLVM could not allocate PassBuilder options");
				} else {
					LLVMPassBuilderOptionsSetVerifyEach(options, 1);
					double pipeline_started = vitte_profile_phase_start();
					LLVMErrorRef pass_error = LLVMRunPasses(ctx.module,
						pipelines[optimization], ctx.machine, options);
					vitte_profile_phase_end("llvm-optimization-pipeline",
						pipeline_started);
					LLVMDisposePassBuilderOptions(options);
					if (pass_error) {
						char *message = LLVMGetErrorMessage(pass_error);
						set_error(&ctx, LLVM_BACKEND_FAILURE,
							"LLVM PassBuilder pipeline %s failed: %s",
							pipelines[optimization],
							message ? message : "unknown pass error");
						if (message) LLVMDisposeErrorMessage(message);
					}
				}
			}
		}
	}
	if (ctx.result == LLVM_BACKEND_SUCCESS) {
		double sanitizer_started = vitte_profile_phase_start();
		run_sanitizer_passes(&ctx);
		vitte_profile_phase_end("llvm-sanitizer-instrumentation",
			sanitizer_started);
	}
	verification_started = vitte_profile_phase_start();
	if (ctx.result == LLVM_BACKEND_SUCCESS
			&& LLVMVerifyModule(ctx.module, LLVMReturnStatusAction,
				&llvm_error) != 0) {
		set_error(&ctx, LLVM_BACKEND_FAILURE,
			"LLVM verifier rejected optimized IR: %s",
			llvm_error ? llvm_error : "unknown verifier error");
	}
	vitte_profile_phase_end("llvm-verification", verification_started);
	if (ctx.result == LLVM_BACKEND_SUCCESS)
		record_module_statistics(ctx.module);
	if (ctx.result == LLVM_BACKEND_SUCCESS && bitcode_stream) {
		LLVMMemoryBufferRef buffer = LLVMWriteBitcodeToMemoryBuffer(ctx.module);
		if (!buffer) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"LLVM could not serialize per-module bitcode");
		} else if (fwrite(LLVMGetBufferStart(buffer), 1,
				LLVMGetBufferSize(buffer), bitcode_stream)
				!= LLVMGetBufferSize(buffer)) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"could not write per-module LLVM bitcode");
		}
		if (buffer) LLVMDisposeMemoryBuffer(buffer);
	}
	if (ctx.result == LLVM_BACKEND_SUCCESS && output == LLVM_BACKEND_JIT) {
		run_jit_module(&ctx, jit_exit_status);
	} else if (ctx.result == LLVM_BACKEND_SUCCESS && output == LLVM_BACKEND_IR) {
		char *text = LLVMPrintModuleToString(ctx.module);
		if (!text || fwrite(text, 1, strlen(text), stream) != strlen(text)) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"could not write LLVM IR output");
		}
		if (text) LLVMDisposeMessage(text);
	} else if (ctx.result == LLVM_BACKEND_SUCCESS
			&& output == LLVM_BACKEND_BITCODE) {
		LLVMMemoryBufferRef buffer = LLVMWriteBitcodeToMemoryBuffer(ctx.module);
		if (!buffer) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"LLVM could not serialize bitcode output");
		} else if (fwrite(LLVMGetBufferStart(buffer), 1,
				LLVMGetBufferSize(buffer), stream)
				!= LLVMGetBufferSize(buffer)) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"could not write LLVM bitcode output");
		}
		if (buffer) LLVMDisposeMemoryBuffer(buffer);
	} else if (ctx.result == LLVM_BACKEND_SUCCESS
			&& (output == LLVM_BACKEND_ASSEMBLY
				|| output == LLVM_BACKEND_OBJECT)) {
		double native_codegen_started = vitte_profile_phase_start();
		LLVMMemoryBufferRef buffer = NULL;
		if (LLVMTargetMachineEmitToMemoryBuffer(ctx.machine, ctx.module,
				output == LLVM_BACKEND_ASSEMBLY
					? LLVMAssemblyFile : LLVMObjectFile,
				&llvm_error, &buffer) != 0) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"LLVM %s emission failed: %s",
				output == LLVM_BACKEND_ASSEMBLY ? "assembly" : "object",
				llvm_error ? llvm_error : "unknown target error");
		} else if (fwrite(LLVMGetBufferStart(buffer), 1,
				LLVMGetBufferSize(buffer), stream)
				!= LLVMGetBufferSize(buffer)) {
			set_error(&ctx, LLVM_BACKEND_FAILURE,
				"could not write LLVM target output");
		}
		if (buffer) LLVMDisposeMemoryBuffer(buffer);
		vitte_profile_phase_end("llvm-native-code-generation",
			native_codegen_started);
	}

done:
	mir_destroy(&mir);
	if (llvm_error) LLVMDisposeMessage(llvm_error);
	if (ctx.debug_builder) {
		if (!ctx.debug_builder_finalized) LLVMDIBuilderFinalize(ctx.debug_builder);
		LLVMDisposeDIBuilder(ctx.debug_builder);
	}
	while (ctx.locals) pop_locals(&ctx, NULL);
	dispose_functions(&ctx);
	if (ctx.builder) LLVMDisposeBuilder(ctx.builder);
	if (ctx.module) LLVMDisposeModule(ctx.module);
	if (ctx.context) LLVMContextDispose(ctx.context);
	if (ctx.machine) LLVMDisposeTargetMachine(ctx.machine);
	if (default_triple) LLVMDisposeMessage(default_triple);
	if (host_cpu) LLVMDisposeMessage(host_cpu);
	if (host_features) LLVMDisposeMessage(host_features);
	if (normalized_triple) LLVMDisposeMessage(normalized_triple);
	return ctx.result;
}

enum llvm_backend_result
llvm_backend_emit(const struct hir_unit *hir, struct intern_table *itbl,
	const char *requested_target, const char *requested_triple,
	const char *requested_cpu, const char *requested_features,
	const char *requested_abi, const char *entry_symbol, bool wrap_entry,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation_model,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info,
	const vitte_build_security *security,
	enum llvm_backend_output output, FILE *stream,
	int *jit_exit_status, char *error, size_t error_size)
{
	return llvm_backend_emit_impl(hir, NULL, false, itbl, requested_target,
		requested_triple, requested_cpu, requested_features, requested_abi,
		entry_symbol, wrap_entry, optimization, relocation_model, code_model,
		debug_info, security, output, stream, NULL, jit_exit_status,
		error, error_size);
}

enum llvm_backend_result
llvm_backend_emit_module(const struct hir_unit *hir, const struct unit *selected,
	struct intern_table *itbl, const char *requested_target,
	const char *requested_triple, const char *requested_cpu,
	const char *requested_features, const char *requested_abi,
	const char *entry_symbol, bool wrap_entry,
	enum llvm_backend_optimization optimization,
	enum llvm_backend_relocation_model relocation_model,
	enum llvm_backend_code_model code_model,
	enum llvm_backend_debug_info debug_info,
	const vitte_build_security *security, FILE *object_stream,
	FILE *bitcode_stream, char *error, size_t error_size)
{
	return llvm_backend_emit_impl(hir, selected, true, itbl,
		requested_target, requested_triple, requested_cpu, requested_features,
		requested_abi, entry_symbol, wrap_entry, optimization, relocation_model,
		code_model, debug_info, security, LLVM_BACKEND_OBJECT, object_stream,
		bitcode_stream, NULL, error, error_size);
}
