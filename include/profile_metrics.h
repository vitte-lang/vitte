// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_PROFILE_METRICS_H
#define VITTE_PROFILE_METRICS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum vitte_profile_counter {
	VITTE_PROFILE_INPUT_FILES,
	VITTE_PROFILE_TOKENS,
	VITTE_PROFILE_AST_NODES,
	VITTE_PROFILE_SYMBOLS,
	VITTE_PROFILE_TYPES,
	VITTE_PROFILE_MODULES,
	VITTE_PROFILE_GENERIC_INSTANTIATIONS,
	VITTE_PROFILE_LLVM_BLOCKS,
	VITTE_PROFILE_LLVM_INSTRUCTIONS,
	VITTE_PROFILE_MODULE_CACHE_HITS,
	VITTE_PROFILE_MODULE_CACHE_MISSES,
	VITTE_PROFILE_ARTIFACT_CACHE_HITS,
	VITTE_PROFILE_ARTIFACT_CACHE_MISSES,
	VITTE_PROFILE_INTERFACE_RECOMPUTATIONS,
	VITTE_PROFILE_DIAGNOSTICS,
	VITTE_PROFILE_COUNTER_COUNT,
} vitte_profile_counter;

typedef enum vitte_profile_gauge {
	VITTE_PROFILE_MEMORY_BUDGET_BYTES,
	VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES,
	VITTE_PROFILE_LLVM_ADDITIONAL_PEAK_RSS_BYTES,
	VITTE_PROFILE_GAUGE_COUNT,
} vitte_profile_gauge;

typedef enum vitte_profile_metadata {
	VITTE_PROFILE_META_TARGET,
	VITTE_PROFILE_META_OPTIMIZATION,
	VITTE_PROFILE_META_PIPELINE,
	VITTE_PROFILE_META_COUNT,
} vitte_profile_metadata;

bool vitte_profile_metrics_enabled(void);
double vitte_profile_now_seconds(void);
void vitte_profile_emit_seconds(const char *phase, double seconds);
double vitte_profile_phase_start(void);
void vitte_profile_phase_end(const char *phase, double started);
void vitte_profile_counter_add(vitte_profile_counter counter, uint64_t amount);
void vitte_profile_counter_set(vitte_profile_counter counter, uint64_t value);
void vitte_profile_gauge_set(vitte_profile_gauge gauge, uint64_t value);
void vitte_profile_metadata_set(vitte_profile_metadata metadata,
	const char *value);
bool vitte_profile_set_output_path(const char *path);
void vitte_profile_set_llvm_counts_available(bool available);
void vitte_profile_set_hir_counts_available(bool available);
void vitte_profile_process_begin(void);
void vitte_profile_process_finish(int exit_code, uint64_t peak_rss_bytes);

#endif
