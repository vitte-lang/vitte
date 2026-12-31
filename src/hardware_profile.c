// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif

#include "hardware_profile.h"

#include <limits.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#include <sys/resource.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif
#endif

#define MIB (1024ull * 1024ull)
#define GIB (1024ull * MIB)

struct profile_definition {
	const char *name;
	size_t workers;
	uint64_t memory_budget;
	uint64_t disk_budget;
	unsigned int ram_percent;
	size_t modules;
	size_t records;
	unsigned int optimization;
	bool persistent;
	bool parallel;
};

static const struct profile_definition definitions[] = {
	{ "minimal", 1, 128 * MIB, 128 * MIB, 15, 2000, 50000, 0, false, false },
	{ "low-memory", 1, 384 * MIB, 512 * MIB, 35, 12000, 250000, 0, true, false },
	{ "balanced", 4, 2 * GIB, 4 * GIB, 50, 100000, 5000000, 1, true, true },
	{ "performance", 16, 8 * GIB, 16 * GIB, 60, 250000, 12000000, 3, true, true },
	{ "server", 32, 16 * GIB, 128 * GIB, 70, 1000000, 30000000, 2, true, true },
};

static vitte_hardware_profile selected_profile;
static bool profile_selected;
static bool profile_initialized;

size_t
vitte_hardware_cpu_count(void)
{
#if defined(_WIN32)
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	return info.dwNumberOfProcessors ? (size_t)info.dwNumberOfProcessors : 1;
#else
	long count = sysconf(_SC_NPROCESSORS_ONLN);
	return count > 0 ? (size_t)count : 1;
#endif
}

uint64_t
vitte_hardware_peak_rss_bytes(void)
{
#if defined(_WIN32)
	/* Avoid a mandatory Psapi link dependency in the compiler. */
	return 0;
#else
	struct rusage usage;
	if (getrusage(RUSAGE_SELF, &usage) != 0 || usage.ru_maxrss < 0)
		return 0;
#if defined(__APPLE__)
	return (uint64_t)usage.ru_maxrss;
#else
	if ((uint64_t)usage.ru_maxrss > UINT64_MAX / 1024) return 0;
	return (uint64_t)usage.ru_maxrss * 1024;
#endif
#endif
}

uint64_t
vitte_hardware_physical_memory_bytes(void)
{
#if defined(_WIN32)
	MEMORYSTATUSEX status = { .dwLength = sizeof(status) };
	return GlobalMemoryStatusEx(&status) ? (uint64_t)status.ullTotalPhys : 0;
#elif defined(__APPLE__)
	uint64_t bytes = 0;
	size_t size = sizeof(bytes);
	return sysctlbyname("hw.memsize", &bytes, &size, NULL, 0) == 0 ? bytes : 0;
#else
	long pages = sysconf(_SC_PHYS_PAGES);
	long page_size = sysconf(_SC_PAGESIZE);
	if (pages <= 0 || page_size <= 0) return 0;
	if ((uint64_t)pages > UINT64_MAX / (uint64_t)page_size) return 0;
	return (uint64_t)pages * (uint64_t)page_size;
#endif
}

static uint64_t
min_u64(uint64_t left, uint64_t right)
{
	return left < right ? left : right;
}

static bool
select_definition(const struct profile_definition *definition)
{
	uint64_t memory = definition->memory_budget;
	uint64_t physical = vitte_hardware_physical_memory_bytes();
	if (physical) {
		uint64_t fraction = physical / 100 * definition->ram_percent
			+ (physical % 100) * definition->ram_percent / 100;
		memory = min_u64(memory, fraction);
	}
	if ((uint64_t)SIZE_MAX < memory) memory = (uint64_t)SIZE_MAX;
	if (memory < 32 * MIB) memory = 32 * MIB;
	size_t workers = definition->workers;
	size_t cpus = vitte_hardware_cpu_count();
	if (workers > cpus) workers = cpus;
	if (!workers) workers = 1;
	uint64_t cache = memory / 8;
	uint64_t parallel = memory / 2;
	uint64_t index = memory - cache - parallel;
	selected_profile = (vitte_hardware_profile){
		.name = definition->name,
		.worker_threads = workers,
		.memory_budget_bytes = memory,
		.cache_memory_bytes = cache,
		.cache_disk_bytes = definition->disk_budget,
		.parallel_memory_bytes = parallel,
		.index_memory_bytes = index > SIZE_MAX ? SIZE_MAX : (size_t)index,
		.index_max_modules = definition->modules,
		.index_max_records = definition->records,
		.optimization_level = definition->optimization,
		.persistent_cache = definition->persistent,
		.parallel_compilation = definition->parallel && workers > 1,
	};
	profile_initialized = true;
	profile_selected = true;
	return true;
}

bool
vitte_hardware_profile_select(const char *name)
{
	if (!name || !*name) return false;
	for (size_t i = 0; i < sizeof(definitions) / sizeof(definitions[0]); ++i)
		if (strcmp(name, definitions[i].name) == 0)
			return select_definition(&definitions[i]);
	return false;
}

const vitte_hardware_profile *
vitte_hardware_profile_current(void)
{
	if (!profile_initialized) {
		(void)select_definition(&definitions[2]);
		profile_selected = false;
	}
	return &selected_profile;
}

bool
vitte_hardware_profile_is_explicit(void)
{
	(void)vitte_hardware_profile_current();
	return profile_selected;
}

const char *
vitte_hardware_profile_names(void)
{
	return "minimal, low-memory, balanced, performance, server";
}

void
vitte_hardware_profile_print(FILE *stream,
	const vitte_hardware_profile *profile)
{
	if (!stream || !profile) return;
	fprintf(stream, "profile: %s\n", profile->name);
	fprintf(stream, "cpus: %zu\n", vitte_hardware_cpu_count());
	fprintf(stream, "physical-memory-bytes: %llu\n",
		(unsigned long long)vitte_hardware_physical_memory_bytes());
	fprintf(stream, "worker-threads: %zu\n", profile->worker_threads);
	fprintf(stream, "memory-budget-bytes: %llu (soft)\n",
		(unsigned long long)profile->memory_budget_bytes);
	fprintf(stream, "cache-memory-bytes: %llu\n",
		(unsigned long long)profile->cache_memory_bytes);
	fprintf(stream, "cache-disk-bytes: %llu\n",
		(unsigned long long)profile->cache_disk_bytes);
	fprintf(stream, "parallel-memory-bytes: %llu (scheduler estimate)\n",
		(unsigned long long)profile->parallel_memory_bytes);
	fprintf(stream, "index-memory-bytes: %zu\n", profile->index_memory_bytes);
	fprintf(stream, "index-max-modules: %zu\n", profile->index_max_modules);
	fprintf(stream, "index-max-records: %zu\n", profile->index_max_records);
	fprintf(stream, "llvm-optimization: O%u\n", profile->optimization_level);
	fprintf(stream, "persistent-cache: %s\n",
		profile->persistent_cache ? "enabled" : "disabled");
	fprintf(stream, "parallel-compilation: %s\n",
		profile->parallel_compilation ? "enabled" : "disabled");
}
