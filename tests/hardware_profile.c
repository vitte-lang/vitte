// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "hardware_profile.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition, message) do { \
	if (!(condition)) { \
		fprintf(stderr, "hardware-profile-test: %s\n", message); \
		return 1; \
	} \
} while (0)

int
main(void)
{
	static const char *names[] = {
		"minimal", "low-memory", "balanced", "performance", "server"
	};
	CHECK(strstr(vitte_hardware_profile_names(), "low-memory") != NULL,
		"profile names omit low-memory");
	CHECK(!vitte_hardware_profile_is_explicit(),
		"default profile should not be explicit");
	CHECK(strcmp(vitte_hardware_profile_current()->name, "balanced") == 0,
		"default profile should be balanced");
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
		CHECK(vitte_hardware_profile_select(names[i]),
			"known profile could not be selected");
		const vitte_hardware_profile *profile =
			vitte_hardware_profile_current();
		CHECK(vitte_hardware_profile_is_explicit(),
			"selected profile was not marked explicit");
		CHECK(strcmp(profile->name, names[i]) == 0,
			"selected profile name differs");
		CHECK(profile->worker_threads > 0
				&& profile->worker_threads <= vitte_hardware_cpu_count(),
			"worker count is outside detected CPU bounds");
		CHECK(profile->memory_budget_bytes >= 32ull * 1024 * 1024,
			"profile memory budget is below its safe floor");
		CHECK(profile->cache_memory_bytes + profile->parallel_memory_bytes
				+ profile->index_memory_bytes == profile->memory_budget_bytes,
			"profile memory partitions do not sum to total");
		CHECK(profile->optimization_level <= 3,
			"profile optimization level is unsupported");
	}
	CHECK(!vitte_hardware_profile_select("unknown"),
		"unknown profile was accepted");
	puts("hardware-profile-test: five profiles, host clamps, and memory partitions passed");
	return 0;
}
