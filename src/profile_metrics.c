// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "profile_metrics.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

enum phase_index {
	PHASE_PARSE_AND_LEX,
	PHASE_SEMANTIC,
	PHASE_HIR,
	PHASE_MIR,
	PHASE_LLVM_IR,
	PHASE_LLVM_OPTIMIZATION,
	PHASE_LLVM_SANITIZER,
	PHASE_LLVM_VERIFICATION,
	PHASE_LLVM_NATIVE_CODEGEN,
	PHASE_LINK,
	PHASE_COUNT,
};

struct profile_state {
	uint64_t counters[VITTE_PROFILE_COUNTER_COUNT];
	bool counter_recorded[VITTE_PROFILE_COUNTER_COUNT];
	uint64_t gauges[VITTE_PROFILE_GAUGE_COUNT];
	bool gauge_recorded[VITTE_PROFILE_GAUGE_COUNT];
	double phases[PHASE_COUNT];
	bool phase_recorded[PHASE_COUNT];
	char metadata[VITTE_PROFILE_META_COUNT][128];
	char *output_path;
	clock_t process_cpu_start;
	double process_cpu_seconds;
	bool process_cpu_available;
	uint64_t peak_rss_bytes;
	int exit_code;
	bool llvm_counts_available;
	bool hir_counts_available;
	bool process_started;
	bool process_finished;
	bool output_written;
};

static struct profile_state state;
static atomic_flag state_lock = ATOMIC_FLAG_INIT;

static const char *const phase_names[PHASE_COUNT] = {
	[PHASE_PARSE_AND_LEX] = "parse-and-lex",
	[PHASE_SEMANTIC] = "semantic-check",
	[PHASE_HIR] = "hir-build",
	[PHASE_MIR] = "mir-build",
	[PHASE_LLVM_IR] = "llvm-ir-generation",
	[PHASE_LLVM_OPTIMIZATION] = "llvm-optimization-pipeline",
	[PHASE_LLVM_SANITIZER] = "llvm-sanitizer-instrumentation",
	[PHASE_LLVM_VERIFICATION] = "llvm-verification",
	[PHASE_LLVM_NATIVE_CODEGEN] = "llvm-native-code-generation",
	[PHASE_LINK] = "target-link-driver",
};

static void
lock_state(void)
{
	while (atomic_flag_test_and_set_explicit(&state_lock,
			memory_order_acquire)) {}
}

static void
unlock_state(void)
{
	atomic_flag_clear_explicit(&state_lock, memory_order_release);
}

static bool
profile_environment_enabled(void)
{
	const char *value = getenv("VITTE_PROFILE_METRICS");
	return value && strcmp(value, "1") == 0;
}

bool
vitte_profile_metrics_enabled(void)
{
	if (profile_environment_enabled()) return true;
	lock_state();
	bool enabled = state.output_path != NULL;
	unlock_state();
	return enabled;
}

double
vitte_profile_now_seconds(void)
{
#if defined(_WIN32)
	LARGE_INTEGER counter, frequency;
	if (!QueryPerformanceCounter(&counter)
			|| !QueryPerformanceFrequency(&frequency)
			|| frequency.QuadPart <= 0) return 0.0;
	return (double)counter.QuadPart / (double)frequency.QuadPart;
#else
	struct timespec value;
	if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) return 0.0;
	return (double)value.tv_sec + (double)value.tv_nsec / 1000000000.0;
#endif
}

static int
phase_for_name(const char *phase)
{
	if (!phase) return -1;
	for (int i = 0; i < PHASE_COUNT; ++i)
		if (strcmp(phase_names[i], phase) == 0) return i;
	return -1;
}

void
vitte_profile_emit_seconds(const char *phase, double seconds)
{
	if (!profile_environment_enabled() || !phase || seconds < 0.0) return;
	fprintf(stderr, "vittec-profile: %s-seconds=%.9f\n", phase, seconds);
}

double
vitte_profile_phase_start(void)
{
	return vitte_profile_metrics_enabled() ? vitte_profile_now_seconds() : 0.0;
}

void
vitte_profile_phase_end(const char *phase, double started)
{
	if (!vitte_profile_metrics_enabled() || started <= 0.0) return;
	double elapsed = vitte_profile_now_seconds() - started;
	int index = phase_for_name(phase);
	if (index >= 0 && elapsed >= 0.0) {
		lock_state();
		state.phases[index] += elapsed;
		state.phase_recorded[index] = true;
		unlock_state();
	}
	vitte_profile_emit_seconds(phase, elapsed);
}

void
vitte_profile_counter_add(vitte_profile_counter counter, uint64_t amount)
{
	if ((unsigned int)counter >= VITTE_PROFILE_COUNTER_COUNT
			|| !vitte_profile_metrics_enabled()) return;
	lock_state();
	state.counter_recorded[counter] = true;
	if (UINT64_MAX - state.counters[counter] < amount)
		state.counters[counter] = UINT64_MAX;
	else
		state.counters[counter] += amount;
	unlock_state();
}

void
vitte_profile_counter_set(vitte_profile_counter counter, uint64_t value)
{
	if ((unsigned int)counter >= VITTE_PROFILE_COUNTER_COUNT
			|| !vitte_profile_metrics_enabled()) return;
	lock_state();
	state.counters[counter] = value;
	state.counter_recorded[counter] = true;
	unlock_state();
}

void
vitte_profile_gauge_set(vitte_profile_gauge gauge, uint64_t value)
{
	if ((unsigned int)gauge >= VITTE_PROFILE_GAUGE_COUNT
			|| !vitte_profile_metrics_enabled()) return;
	lock_state();
	state.gauges[gauge] = value;
	state.gauge_recorded[gauge] = true;
	unlock_state();
}

void
vitte_profile_metadata_set(vitte_profile_metadata metadata, const char *value)
{
	if ((unsigned int)metadata >= VITTE_PROFILE_META_COUNT
			|| !vitte_profile_metrics_enabled()) return;
	lock_state();
	(void)snprintf(state.metadata[metadata], sizeof(state.metadata[metadata]),
		"%s", value ? value : "");
	unlock_state();
}

bool
vitte_profile_set_output_path(const char *path)
{
	if (!path || !*path) return false;
	size_t length = strlen(path);
	if (length > SIZE_MAX - 1) return false;
	char *copy = malloc(length + 1);
	if (!copy) return false;
	memcpy(copy, path, length + 1);
	lock_state();
	free(state.output_path);
	state.output_path = copy;
	unlock_state();
	return true;
}

void
vitte_profile_set_llvm_counts_available(bool available)
{
	lock_state();
	state.llvm_counts_available = available;
	unlock_state();
}

void
vitte_profile_set_hir_counts_available(bool available)
{
	lock_state();
	state.hir_counts_available = available;
	unlock_state();
}

static void
json_string(FILE *stream, const char *value)
{
	fputc('"', stream);
	for (const unsigned char *cursor = (const unsigned char *)(value ? value : "");
			*cursor; ++cursor) {
		switch (*cursor) {
		case '"': fputs("\\\"", stream); break;
		case '\\': fputs("\\\\", stream); break;
		case '\b': fputs("\\b", stream); break;
		case '\f': fputs("\\f", stream); break;
		case '\n': fputs("\\n", stream); break;
		case '\r': fputs("\\r", stream); break;
		case '\t': fputs("\\t", stream); break;
		default:
			if (*cursor < 0x20) fprintf(stream, "\\u%04x", *cursor);
			else fputc(*cursor, stream);
		}
	}
	fputc('"', stream);
}

static void
json_count(FILE *stream, uint64_t value, bool available)
{
	if (available) fprintf(stream, "%llu", (unsigned long long)value);
	else fputs("null", stream);
}

static bool
write_json(void)
{
	lock_state();
	if (!state.output_path || state.output_written) {
		unlock_state();
		return true;
	}
	char *path = malloc(strlen(state.output_path) + 1);
	if (!path) {
		unlock_state();
		return false;
	}
	strcpy(path, state.output_path);
	struct profile_state snapshot = state;
	snapshot.output_path = NULL;
	unlock_state();
	bool complete_llvm_counts = snapshot.llvm_counts_available
		&& snapshot.counter_recorded[VITTE_PROFILE_LLVM_BLOCKS]
		&& snapshot.counter_recorded[VITTE_PROFILE_LLVM_INSTRUCTIONS]
		&& snapshot.counters[VITTE_PROFILE_MODULE_CACHE_HITS] == 0
		&& snapshot.counters[VITTE_PROFILE_ARTIFACT_CACHE_HITS] == 0;

	FILE *stream = fopen(path, "wb");
	if (!stream) {
		fprintf(stderr, "vittec: cannot write statistics file '%s'\n", path);
		free(path);
		return false;
	}
	fputs("{\"schema\":\"vitte.compilation-statistics\",\"schemaVersion\":1,", stream);
	fprintf(stream, "\"exitCode\":%d,\"metadata\":{\"target\":", snapshot.exit_code);
	json_string(stream, snapshot.metadata[VITTE_PROFILE_META_TARGET]);
	fputs(",\"optimization\":", stream);
	json_string(stream, snapshot.metadata[VITTE_PROFILE_META_OPTIMIZATION]);
	fputs(",\"llvmPipeline\":", stream);
	json_string(stream, snapshot.metadata[VITTE_PROFILE_META_PIPELINE]);
	fputs("},\"phaseSeconds\":{", stream);
	for (int i = 0; i < PHASE_COUNT; ++i) {
		if (i) fputc(',', stream);
		json_string(stream, phase_names[i]);
		if (snapshot.phase_recorded[i])
			fprintf(stream, ":%.9f", snapshot.phases[i]);
		else
			fputs(":null", stream);
	}
	fputs("},\"counts\":{\"inputFiles\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_INPUT_FILES],
		snapshot.counter_recorded[VITTE_PROFILE_INPUT_FILES]);
	fputs(",\"tokens\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_TOKENS],
		snapshot.phase_recorded[PHASE_PARSE_AND_LEX]);
	fputs(",\"astNodes\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_AST_NODES],
		snapshot.phase_recorded[PHASE_PARSE_AND_LEX]);
	fputs(",\"symbols\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_SYMBOLS],
		snapshot.hir_counts_available);
	fputs(",\"types\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_TYPES],
		snapshot.hir_counts_available);
	fputs(",\"modules\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_MODULES],
		snapshot.hir_counts_available);
	fputs(",\"genericInstantiations\":", stream);
	json_count(stream,
		snapshot.counters[VITTE_PROFILE_GENERIC_INSTANTIATIONS],
		snapshot.hir_counts_available);
	fputs(",\"llvmBasicBlocks\":", stream);
	if (complete_llvm_counts)
		fprintf(stream, "%llu,\"llvmInstructions\":%llu",
			(unsigned long long)snapshot.counters[VITTE_PROFILE_LLVM_BLOCKS],
			(unsigned long long)snapshot.counters[VITTE_PROFILE_LLVM_INSTRUCTIONS]);
	else
		fputs("null,\"llvmInstructions\":null", stream);
	fputs("},\"resources\":{\"processCpuSeconds\":", stream);
	if (snapshot.process_cpu_available)
		fprintf(stream, "%.9f", snapshot.process_cpu_seconds);
	else
		fputs("null", stream);
	fputs(",\"peakRssBytes\":", stream);
	if (snapshot.peak_rss_bytes)
		fprintf(stream, "%llu", (unsigned long long)snapshot.peak_rss_bytes);
	else
		fputs("null", stream);
	fputs(",\"memoryBudgetBytes\":", stream);
	json_count(stream, snapshot.gauges[VITTE_PROFILE_MEMORY_BUDGET_BYTES],
		snapshot.gauge_recorded[VITTE_PROFILE_MEMORY_BUDGET_BYTES]);
	fputs(",\"frontendThroughHirPeakRssBytes\":", stream);
	json_count(stream, snapshot.gauges[VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES],
		snapshot.gauge_recorded[VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES]);
	fputs(",\"llvmAdditionalPeakRssBytes\":", stream);
	json_count(stream,
		snapshot.gauges[VITTE_PROFILE_LLVM_ADDITIONAL_PEAK_RSS_BYTES],
		snapshot.gauge_recorded[VITTE_PROFILE_LLVM_ADDITIONAL_PEAK_RSS_BYTES]);
	fputs("},\"cache\":{\"moduleHits\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_MODULE_CACHE_HITS],
		snapshot.counter_recorded[VITTE_PROFILE_MODULE_CACHE_HITS]);
	fputs(",\"moduleMisses\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_MODULE_CACHE_MISSES],
		snapshot.counter_recorded[VITTE_PROFILE_MODULE_CACHE_MISSES]);
	fputs(",\"artifactHits\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_ARTIFACT_CACHE_HITS],
		snapshot.counter_recorded[VITTE_PROFILE_ARTIFACT_CACHE_HITS]);
	fputs(",\"artifactMisses\":", stream);
	json_count(stream, snapshot.counters[VITTE_PROFILE_ARTIFACT_CACHE_MISSES],
		snapshot.counter_recorded[VITTE_PROFILE_ARTIFACT_CACHE_MISSES]);
	fputs(",\"interfaceRecomputations\":", stream);
	json_count(stream,
		snapshot.counters[VITTE_PROFILE_INTERFACE_RECOMPUTATIONS],
		snapshot.counter_recorded[VITTE_PROFILE_INTERFACE_RECOMPUTATIONS]);
	fprintf(stream,
		",\"invalidations\":null},"
		"\"semantic\":{\"requests\":null,\"cancellations\":null},"
		"\"errors\":{\"diagnostics\":%llu},"
		"\"availability\":{\"llvmCounts\":%s,"
		"\"frontendCounts\":%s,\"hirCounts\":%s,"
		"\"processCpu\":%s,\"peakRss\":%s,\"memoryBudget\":%s,"
		"\"frontendPeakRss\":%s,\"llvmAdditionalPeakRss\":%s,"
		"\"cacheInvalidations\":false,\"semanticRequests\":false,"
		"\"semanticCancellations\":false}}\n",
		(unsigned long long)snapshot.counters[VITTE_PROFILE_DIAGNOSTICS],
		complete_llvm_counts ? "true" : "false",
		snapshot.phase_recorded[PHASE_PARSE_AND_LEX] ? "true" : "false",
		snapshot.hir_counts_available ? "true" : "false",
		snapshot.process_cpu_available ? "true" : "false",
		snapshot.peak_rss_bytes ? "true" : "false",
		snapshot.gauge_recorded[VITTE_PROFILE_MEMORY_BUDGET_BYTES] ? "true" : "false",
		snapshot.gauge_recorded[VITTE_PROFILE_FRONTEND_PEAK_RSS_BYTES] ? "true" : "false",
		snapshot.gauge_recorded[VITTE_PROFILE_LLVM_ADDITIONAL_PEAK_RSS_BYTES] ? "true" : "false");
	bool ok = fflush(stream) == 0;
	if (fclose(stream) != 0) ok = false;
	if (ok) {
		lock_state();
		state.output_written = true;
		unlock_state();
	} else {
		fprintf(stderr, "vittec: failed while writing statistics file '%s'\n", path);
	}
	free(path);
	return ok;
}

static void
write_on_exit(void)
{
	(void)write_json();
}

void
vitte_profile_process_begin(void)
{
	lock_state();
	if (!state.process_started) {
		state.process_cpu_start = clock();
		state.exit_code = -1;
		state.process_started = true;
	}
	unlock_state();
	static bool registered;
	if (!registered) {
		registered = true;
		(void)atexit(write_on_exit);
	}
}

void
vitte_profile_process_finish(int exit_code, uint64_t peak_rss_bytes)
{
	lock_state();
	state.exit_code = exit_code;
	state.peak_rss_bytes = peak_rss_bytes;
	if (state.process_cpu_start != (clock_t)-1) {
		clock_t elapsed = clock() - state.process_cpu_start;
		if (elapsed >= 0 && CLOCKS_PER_SEC > 0) {
			state.process_cpu_seconds = (double)elapsed / (double)CLOCKS_PER_SEC;
			state.process_cpu_available = true;
		}
	}
	state.process_finished = true;
	unlock_state();
	(void)write_json();
}
