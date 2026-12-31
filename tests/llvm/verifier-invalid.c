// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/IRReader.h>

#include <stdio.h>
#include <stdlib.h>

static int
expect_rejected(const char *label, LLVMModuleRef module, LLVMValueRef function)
{
	char *message = NULL;
	LLVMBool function_invalid = LLVMVerifyFunction(function,
		LLVMReturnStatusAction);
	LLVMBool module_invalid = LLVMVerifyModule(module,
		LLVMReturnStatusAction, &message);
	if (!function_invalid || !module_invalid) {
		fprintf(stderr,
			"llvm-verifier-test: LLVM accepted malformed %s IR "
			"(function=%d module=%d)\n",
			label, function_invalid, module_invalid);
		if (message) LLVMDisposeMessage(message);
		LLVMDisposeModule(module);
		return 1;
	}
	printf("LLVM verifier rejected %s IR: %s\n", label,
		message ? message : "diagnostic unavailable");
	if (message) LLVMDisposeMessage(message);
	LLVMDisposeModule(module);
	return 0;
}

static LLVMModuleRef
new_module(LLVMContextRef context, const char *name)
{
	return LLVMModuleCreateWithNameInContext(name, context);
}

static int
test_wrong_return_type(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.return.type");
	LLVMTypeRef function_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef function = LLVMAddFunction(module, "bad_return", function_type);
	LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(context, function,
		"entry");
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, entry);
	LLVMBuildRet(builder, LLVMConstInt(LLVMInt32TypeInContext(context), 7, 0));
	LLVMDisposeBuilder(builder);
	return expect_rejected("incompatible return type", module, function);
}

static int
test_missing_terminator(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.missing.terminator");
	LLVMTypeRef function_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef function = LLVMAddFunction(module, "missing_terminator",
		function_type);
	(void)LLVMAppendBasicBlockInContext(context, function, "entry");
	return expect_rejected("missing terminator", module, function);
}

static int
test_bad_phi_predecessors(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.phi.predecessors");
	LLVMTypeRef parameter_types[] = { LLVMInt1TypeInContext(context) };
	LLVMTypeRef function_type = LLVMFunctionType(
		LLVMInt32TypeInContext(context), parameter_types, 1, 0);
	LLVMValueRef function = LLVMAddFunction(module, "bad_phi", function_type);
	LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(context, function,
		"entry");
	LLVMBasicBlockRef left = LLVMAppendBasicBlockInContext(context, function,
		"left");
	LLVMBasicBlockRef right = LLVMAppendBasicBlockInContext(context, function,
		"right");
	LLVMBasicBlockRef merge = LLVMAppendBasicBlockInContext(context, function,
		"merge");
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, entry);
	LLVMBuildCondBr(builder, LLVMGetParam(function, 0), left, right);
	LLVMPositionBuilderAtEnd(builder, left);
	LLVMBuildBr(builder, merge);
	LLVMPositionBuilderAtEnd(builder, right);
	LLVMBuildBr(builder, merge);
	LLVMPositionBuilderAtEnd(builder, merge);
	LLVMValueRef phi = LLVMBuildPhi(builder,
		LLVMInt32TypeInContext(context), "incomplete_phi");
	LLVMValueRef incoming_value = LLVMConstInt(
		LLVMInt32TypeInContext(context), 1, 0);
	LLVMAddIncoming(phi, &incoming_value, &left, 1);
	LLVMBuildRet(builder, phi);
	LLVMDisposeBuilder(builder);
	return expect_rejected("PHI predecessor mismatch", module, function);
}

static int
test_incompatible_call_type(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.call.type");
	LLVMTypeRef callee_parameters[] = { LLVMInt32TypeInContext(context) };
	LLVMTypeRef callee_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), callee_parameters, 1, 0);
	LLVMValueRef callee = LLVMAddFunction(module, "integer_callee", callee_type);
	LLVMTypeRef caller_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef caller = LLVMAddFunction(module, "bad_call", caller_type);
	LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(context, caller,
		"entry");
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, entry);
	LLVMValueRef incompatible_argument = LLVMConstInt(
		LLVMInt64TypeInContext(context), 7, 0);
	(void)LLVMBuildCall2(builder, callee_type, callee,
		&incompatible_argument, 1, "");
	LLVMBuildRetVoid(builder);
	LLVMDisposeBuilder(builder);
	return expect_rejected("incompatible call signature", module, caller);
}

static int
test_bad_alignment(LLVMContextRef context)
{
	static const char invalid_ir[] =
		"%Pair = type { i8, i32 }\n"
		"define void @misaligned_struct_storage() {\n"
		"entry:\n"
		"  %pair = alloca %Pair, align 3\n"
		"  ret void\n"
		"}\n";
	LLVMMemoryBufferRef buffer = LLVMCreateMemoryBufferWithMemoryRangeCopy(
		invalid_ir, sizeof(invalid_ir) - 1, "misaligned-struct.ll");
	LLVMModuleRef module = NULL;
	char *message = NULL;
	LLVMBool parse_failed = LLVMParseIRInContext(context, buffer, &module,
		&message);
	if (!parse_failed) {
		fprintf(stderr,
			"llvm-verifier-test: LLVM accepted a non-power-of-two struct "
			"storage alignment\n");
		if (module) LLVMDisposeModule(module);
		if (message) LLVMDisposeMessage(message);
		return 1;
	}
	printf("LLVM IR reader rejected misaligned struct storage: %s\n",
		message ? message : "diagnostic unavailable");
	if (message) LLVMDisposeMessage(message);
	return 0;
}

static int
test_foreign_block(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.foreign.block");
	LLVMTypeRef function_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef caller = LLVMAddFunction(module, "foreign_block_caller",
		function_type);
	LLVMValueRef owner = LLVMAddFunction(module, "foreign_block_owner",
		function_type);
	LLVMBasicBlockRef caller_entry = LLVMAppendBasicBlockInContext(context,
		caller, "caller.entry");
	LLVMBasicBlockRef foreign_entry = LLVMAppendBasicBlockInContext(context,
		owner, "foreign.entry");
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, caller_entry);
	LLVMBuildBr(builder, foreign_entry);
	LLVMPositionBuilderAtEnd(builder, foreign_entry);
	LLVMBuildRetVoid(builder);
	LLVMDisposeBuilder(builder);
	return expect_rejected("cross-function basic block", module, caller);
}

static int
test_calling_convention(LLVMContextRef context)
{
	LLVMModuleRef module = new_module(context, "invalid.calling.convention");
	LLVMTypeRef callee_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef callee = LLVMAddFunction(module, "fast_callee", callee_type);
	LLVMSetFunctionCallConv(callee, LLVMFastCallConv);
	LLVMBasicBlockRef callee_entry = LLVMAppendBasicBlockInContext(context,
		callee, "entry");
	LLVMBuilderRef builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, callee_entry);
	LLVMBuildRetVoid(builder);
	LLVMTypeRef caller_type = LLVMFunctionType(
		LLVMVoidTypeInContext(context), NULL, 0, 0);
	LLVMValueRef caller = LLVMAddFunction(module, "default_caller", caller_type);
	LLVMBasicBlockRef caller_entry = LLVMAppendBasicBlockInContext(context,
		caller, "entry");
	LLVMPositionBuilderAtEnd(builder, caller_entry);
	LLVMValueRef call = LLVMBuildCall2(builder, callee_type, callee, NULL, 0,
		"");
	LLVMSetInstructionCallConv(call, LLVMCCallConv);
	LLVMBuildRetVoid(builder);
	LLVMDisposeBuilder(builder);
	char *message = NULL;
	LLVMBool module_invalid = LLVMVerifyModule(module,
		LLVMReturnStatusAction, &message);
	if (module_invalid || LLVMGetInstructionCallConv(call)
			== LLVMGetFunctionCallConv(callee)) {
		fprintf(stderr,
			"llvm-verifier-test: calling-convention invariant probe failed "
			"(module_invalid=%d, caller_cc=%u, callee_cc=%u)\n",
			module_invalid, LLVMGetInstructionCallConv(call),
			LLVMGetFunctionCallConv(callee));
		if (message) LLVMDisposeMessage(message);
		LLVMDisposeModule(module);
		return 1;
	}
	puts("Calling-convention mismatch detected by ABI invariant; LLVM permits this IR");
	if (message) LLVMDisposeMessage(message);
	LLVMDisposeModule(module);
	return 0;
}

static int
test_malformed_ir(LLVMContextRef context)
{
	static const char invalid_ir[] =
		"define void @invalid() {\n"
		"entry:\n"
		"  %sum = add i32 1, i64 2\n"
		"  ret void\n"
		"}\n";
	LLVMMemoryBufferRef buffer = LLVMCreateMemoryBufferWithMemoryRangeCopy(
		invalid_ir, sizeof(invalid_ir) - 1, "incompatible-types.ll");
	LLVMModuleRef module = NULL;
	char *message = NULL;
	LLVMBool parse_failed = LLVMParseIRInContext(context, buffer, &module,
		&message);
	if (!parse_failed) {
		fprintf(stderr, "llvm-verifier-test: LLVM accepted IR with incompatible operand types\n");
		if (module) LLVMDisposeModule(module);
		if (message) LLVMDisposeMessage(message);
		return 1;
	}
	printf("LLVM IR reader rejected incompatible operand types: %s\n",
		message ? message : "diagnostic unavailable");
	if (message) LLVMDisposeMessage(message);
	return 0;
}

int
main(void)
{
	LLVMContextRef context = LLVMContextCreate();
	int failures = 0;
	failures += test_wrong_return_type(context);
	failures += test_malformed_ir(context);
	failures += test_missing_terminator(context);
	failures += test_bad_phi_predecessors(context);
	failures += test_incompatible_call_type(context);
	failures += test_bad_alignment(context);
	failures += test_foreign_block(context);
	failures += test_calling_convention(context);
	LLVMContextDispose(context);
	if (failures) return 1;
	puts("LLVM verifier rejected all malformed IR fixtures");
	return 0;
}
