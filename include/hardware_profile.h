// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_HARDWARE_PROFILE_H
#define VITTE_HARDWARE_PROFILE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct vitte_hardware_profile {
	const char *name;
	size_t worker_threads;
	uint64_t memory_budget_bytes;
	uint64_t cache_memory_bytes;
	uint64_t cache_disk_bytes;
	uint64_t parallel_memory_bytes;
	size_t index_memory_bytes;
	size_t index_max_modules;
	size_t index_max_records;
	unsigned int optimization_level;
	bool persistent_cache;
	bool parallel_compilation;
} vitte_hardware_profile;

/* Selecting a profile clamps its budgets to detected host RAM and its worker
 * count to detected CPUs. The memory budget is a soft compiler-work budget,
 * not an OS-enforced address-space limit. */
bool vitte_hardware_profile_select(const char *name);
const vitte_hardware_profile *vitte_hardware_profile_current(void);
bool vitte_hardware_profile_is_explicit(void);
const char *vitte_hardware_profile_names(void);
uint64_t vitte_hardware_physical_memory_bytes(void);
size_t vitte_hardware_cpu_count(void);
/* Process peak resident set size, or zero when the host API is unavailable. */
uint64_t vitte_hardware_peak_rss_bytes(void);
void vitte_hardware_profile_print(FILE *stream,
	const vitte_hardware_profile *profile);

#endif
