// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "llvm_target.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <llvm/ADT/StringRef.h>
#include <llvm/MC/MCSubtargetInfo.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/TargetParser/Triple.h>

static void
set_error(char *buffer, size_t size, const char *format, ...)
{
	if (!buffer || size == 0) return;
	va_list arguments;
	va_start(arguments, format);
	(void)vsnprintf(buffer, size, format, arguments);
	va_end(arguments);
}

static bool
has_feature(const llvm::MCSubtargetInfo &subtarget, llvm::StringRef name)
{
	const auto features = subtarget.getAllProcessorFeatures();
	return std::find_if(features.begin(), features.end(),
		[name](const llvm::SubtargetFeatureKV &feature) {
			return llvm::StringRef(feature.key()) == name;
		}) != features.end();
}

static bool
cpu_has_feature(const llvm::MCSubtargetInfo &subtarget, llvm::StringRef name)
{
	const auto enabled = subtarget.getEnabledProcessorFeatures();
	return std::find_if(enabled.begin(), enabled.end(),
		[name](const llvm::SubtargetFeatureKV *feature) {
			return feature && llvm::StringRef(feature->key()) == name;
		}) != enabled.end();
}

extern "C" int
llvm_target_validate_options(const char *triple, const char *cpu,
	const char *features, int require_cpu_features,
	char *error, size_t error_size)
{
	if (!triple || !*triple) {
		set_error(error, error_size, "target triple is empty");
		return 1;
	}
	bool targets_initialized = false;
#ifdef VITTE_LLVM_SHARED_TARGETS
	llvm::InitializeAllTargetInfos();
	llvm::InitializeAllTargetMCs();
	targets_initialized = true;
#else
	targets_initialized = !llvm::InitializeNativeTarget();
#endif
	if (!targets_initialized) {
		set_error(error, error_size,
			"LLVM could not initialize the linked target registry");
		return 1;
	}
	const llvm::Triple parsed_triple(triple);
	std::string lookup_error;
	const llvm::Target *target =
		llvm::TargetRegistry::lookupTarget(parsed_triple, lookup_error);
	if (!target) {
#ifdef VITTE_LLVM_SHARED_TARGETS
		set_error(error, error_size, "LLVM cannot resolve target '%s': %s",
			triple, lookup_error.c_str());
#else
		set_error(error, error_size,
			"target '%s' has no backend linked into this static compiler build: %s",
			triple, lookup_error.c_str());
#endif
		return 1;
	}
	const char *selected_cpu = cpu && *cpu ? cpu : "";
	std::unique_ptr<llvm::MCSubtargetInfo> subtarget(
		target->createMCSubtargetInfo(parsed_triple, "", ""));
	if (!subtarget) {
		set_error(error, error_size,
			"LLVM target '%s' has no CPU/feature registry for this triple",
			triple);
		return 1;
	}
	if (*selected_cpu && !subtarget->isCPUStringValid(selected_cpu)) {
		set_error(error, error_size,
			"CPU '%s' is not available for LLVM target '%s'; use --cpu=generic or a CPU listed by that target",
			selected_cpu, triple);
		return 1;
	}
	if (*selected_cpu) {
		subtarget.reset(target->createMCSubtargetInfo(parsed_triple,
			selected_cpu, ""));
		if (!subtarget) {
			set_error(error, error_size,
				"LLVM cannot create subtarget data for CPU '%s' on '%s'",
				selected_cpu, triple);
			return 1;
		}
	}
	if (!features || !*features) return 0;

	const char *cursor = features;
	while (*cursor) {
		const char *end = strchr(cursor, ',');
		const size_t length = end ? (size_t)(end - cursor) : strlen(cursor);
		if (length < 2 || (cursor[0] != '+' && cursor[0] != '-')) {
			set_error(error, error_size,
				"invalid target feature '%.*s'; each feature must be prefixed with '+' or '-'",
				(int)length, cursor);
			return 1;
		}
		const llvm::StringRef name(cursor + 1, length - 1);
		if (!has_feature(*subtarget, name)) {
			set_error(error, error_size,
				"feature '%.*s' is not available for LLVM target '%s'",
				(int)length, cursor, triple);
			return 1;
		}
		if (require_cpu_features && cursor[0] == '+'
				&& !cpu_has_feature(*subtarget, name)) {
			set_error(error, error_size,
				"feature '%.*s' is not part of CPU '%s'; choose a CPU that provides it or explicitly target a generic CPU with that feature",
				(int)length, cursor, selected_cpu);
			return 1;
		}
		if (!end) break;
		cursor = end + 1;
		if (!*cursor) {
			set_error(error, error_size,
				"target feature list has an empty final entry");
			return 1;
		}
	}
	return 0;
}
