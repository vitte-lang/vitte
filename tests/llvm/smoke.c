// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <llvm-c/Analysis.h>
#include <llvm-c/Core.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm/Config/llvm-config.h>

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static int
fail(const char *message, char *llvm_message)
{
	fprintf(stderr, "llvm-check: %s", message);
	if (llvm_message != NULL) {
		fprintf(stderr, ": %s", llvm_message);
		LLVMDisposeMessage(llvm_message);
	}
	fputc('\n', stderr);
	return 1;
}

int
main(void)
{
	LLVMTargetRef target;
	LLVMTargetMachineRef machine;
	LLVMContextRef context;
	LLVMModuleRef module;
	LLVMBuilderRef builder;
	LLVMTypeRef function_type;
	LLVMValueRef function;
	LLVMBasicBlockRef entry;
	LLVMTargetDataRef layout;
	LLVMTargetMachineOptionsRef machine_options;
	char *triple;
	char *cpu;
	char *features;
	char *error = NULL;
	char output_path[] = "/tmp/vitte-llvm-check-XXXXXX";
	int output_fd;
	struct stat output_stat;

	if (LLVMInitializeNativeTarget())
		return fail("could not initialize the native LLVM target", NULL);
	if (LLVMInitializeNativeAsmPrinter())
		return fail("could not initialize the native LLVM assembly printer", NULL);

	triple = LLVMGetDefaultTargetTriple();
	if (triple == NULL)
		return fail("LLVM did not provide a host target triple", NULL);
	if (LLVMGetTargetFromTriple(triple, &target, &error) != 0) {
		LLVMDisposeMessage(triple);
		return fail("could not resolve the host target", error);
	}

	cpu = LLVMGetHostCPUName();
	features = LLVMGetHostCPUFeatures();
	machine_options = LLVMCreateTargetMachineOptions();
	if (machine_options == NULL) {
		if (cpu != NULL)
			LLVMDisposeMessage(cpu);
		if (features != NULL)
			LLVMDisposeMessage(features);
		LLVMDisposeMessage(triple);
		return fail("could not create target machine options", NULL);
	}
	LLVMTargetMachineOptionsSetCPU(machine_options,
		cpu != NULL ? cpu : "generic");
	LLVMTargetMachineOptionsSetFeatures(machine_options,
		features != NULL ? features : "");
	LLVMTargetMachineOptionsSetCodeGenOptLevel(machine_options,
		LLVMCodeGenLevelDefault);
	LLVMTargetMachineOptionsSetRelocMode(machine_options, LLVMRelocDefault);
	LLVMTargetMachineOptionsSetCodeModel(machine_options, LLVMCodeModelDefault);
	machine = LLVMCreateTargetMachineWithOptions(target, triple,
		machine_options);
	LLVMDisposeTargetMachineOptions(machine_options);
	if (cpu != NULL)
		LLVMDisposeMessage(cpu);
	if (features != NULL)
		LLVMDisposeMessage(features);
	if (machine == NULL) {
		LLVMDisposeMessage(triple);
		return fail("could not create a target machine", NULL);
	}

	context = LLVMContextCreate();
	module = LLVMModuleCreateWithNameInContext("vitte.llvm.check", context);
	LLVMSetTarget(module, triple);
	layout = LLVMCreateTargetDataLayout(machine);
	LLVMSetModuleDataLayout(module, layout);
	LLVMDisposeTargetData(layout);

	function_type = LLVMFunctionType(LLVMInt32TypeInContext(context), NULL, 0, 0);
	function = LLVMAddFunction(module, "vitte_llvm_check", function_type);
	entry = LLVMAppendBasicBlockInContext(context, function, "entry");
	builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, entry);
	LLVMBuildRet(builder, LLVMConstInt(LLVMInt32TypeInContext(context), 42, 0));

	if (LLVMVerifyModule(module, LLVMReturnStatusAction, &error) != 0) {
		LLVMDisposeBuilder(builder);
		LLVMDisposeModule(module);
		LLVMContextDispose(context);
		LLVMDisposeTargetMachine(machine);
		LLVMDisposeMessage(triple);
		return fail("LLVM rejected the generated module", error);
	}

	output_fd = mkstemp(output_path);
	if (output_fd < 0) {
		LLVMDisposeBuilder(builder);
		LLVMDisposeModule(module);
		LLVMContextDispose(context);
		LLVMDisposeTargetMachine(machine);
		LLVMDisposeMessage(triple);
		perror("llvm-check: could not create temporary object file");
		return 1;
	}
	(void)close(output_fd);
	(void)unlink(output_path);
	if (LLVMTargetMachineEmitToFile(machine, module, output_path,
		LLVMObjectFile, &error) != 0) {
		LLVMDisposeBuilder(builder);
		LLVMDisposeModule(module);
		LLVMContextDispose(context);
		LLVMDisposeTargetMachine(machine);
		LLVMDisposeMessage(triple);
		(void)unlink(output_path);
		return fail("could not emit a native object file", error);
	}
	if (stat(output_path, &output_stat) != 0 || output_stat.st_size <= 0) {
		LLVMDisposeBuilder(builder);
		LLVMDisposeModule(module);
		LLVMContextDispose(context);
		LLVMDisposeTargetMachine(machine);
		LLVMDisposeMessage(triple);
		(void)unlink(output_path);
		return fail("LLVM emitted an empty or missing object file", NULL);
	}

	(void)unlink(output_path);
	LLVMDisposeBuilder(builder);
	LLVMDisposeModule(module);
	LLVMContextDispose(context);
	LLVMDisposeTargetMachine(machine);
	fprintf(stdout, "LLVM %d.%d.%d C API verified module and emitted object for %s\n",
		LLVM_VERSION_MAJOR, LLVM_VERSION_MINOR, LLVM_VERSION_PATCH, triple);
	LLVMDisposeMessage(triple);
	return 0;
}
