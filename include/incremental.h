// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_INCREMENTAL_H
#define VITTE_INCREMENTAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>

#define INCREMENTAL_FINGERPRINT_SIZE 32

typedef struct incremental_graph incremental_graph;
typedef struct incremental_task_pool incremental_task_pool;
typedef struct incremental_task_context incremental_task_context;
typedef size_t incremental_node_id;
typedef size_t incremental_task_id;

typedef struct incremental_fingerprint {
	unsigned char bytes[INCREMENTAL_FINGERPRINT_SIZE];
} incremental_fingerprint;

typedef struct incremental_cache_stats {
	uint64_t entry_count;
	uint64_t total_bytes;
	uint64_t evicted_count;
	uint64_t disk_limit_bytes;
	uint64_t memory_limit_bytes;
} incremental_cache_stats;

typedef bool (*incremental_parallel_fn)(size_t index, void *userdata);
typedef bool (*incremental_task_fn)(incremental_task_context *context,
	void *userdata);

/* A graph node has a stable identity, ordered input paths, and opaque config.
 * Reusing an identity with different paths/configuration fails. */
incremental_graph *incremental_graph_create(void);
void incremental_graph_destroy(incremental_graph *graph);
bool incremental_graph_add_node(incremental_graph *graph, const char *identity,
	const char *const *paths, size_t path_count, const void *configuration,
	size_t configuration_size, incremental_node_id *out_node);
bool incremental_graph_add_dependency(incremental_graph *graph,
	incremental_node_id node, incremental_node_id dependency);
/* Recomputes current input contents. Fingerprints are available only after a
 * successful evaluation; missing inputs and cycles fail and remain retryable. */
bool incremental_graph_evaluate(incremental_graph *graph);
uint64_t incremental_graph_stable_id(const incremental_graph *graph,
	incremental_node_id node);
const incremental_fingerprint *incremental_graph_fingerprint(
	const incremental_graph *graph, incremental_node_id node);
const char *incremental_graph_identity(const incremental_graph *graph,
	incremental_node_id node);
bool incremental_fingerprint_equal(const incremental_fingerprint *left,
	const incremental_fingerprint *right);
void incremental_fingerprint_hex(const incremental_fingerprint *fingerprint,
	char output[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1]);
bool incremental_project_key(const char *project_identity,
	char output[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1]);
uint64_t incremental_cache_disk_limit(void);
uint64_t incremental_cache_memory_limit(void);
bool incremental_cache_status(const char *directory,
	incremental_cache_stats *stats, char *error, size_t error_size);
void incremental_cache_touch(const char *path);
bool incremental_cache_prune(const char *directory, uint64_t max_disk_bytes,
	incremental_cache_stats *stats, char *error, size_t error_size);
bool incremental_cache_clean(const char *directory, char *error,
	size_t error_size);

/* A bounded, single-use task pool. Higher priority tasks run first; equal
 * priorities use task insertion order. Dependencies must form a DAG. Ready
 * tasks beyond queue_capacity remain pending in the graph until queue space
 * opens. memory_cost_bytes is a scheduling estimate, not an RSS hard limit;
 * one task larger than the budget runs alone. A zero budget is unlimited. */
incremental_task_pool *incremental_task_pool_create(size_t workers,
	size_t queue_capacity, uint64_t memory_budget_bytes);
bool incremental_task_pool_add(incremental_task_pool *pool, int priority,
	uint64_t memory_cost_bytes, incremental_task_fn function, void *userdata,
	incremental_task_id *out_task);
bool incremental_task_pool_add_dependency(incremental_task_pool *pool,
	incremental_task_id task, incremental_task_id prerequisite);
/* Cancellation is cooperative. The run joins every worker before returning.
 * failed_task is SIZE_MAX if cancellation occurred without a task failure. */
bool incremental_task_pool_run(incremental_task_pool *pool,
	incremental_task_id *failed_task, size_t *cancelled_count);
void incremental_task_pool_cancel(incremental_task_pool *pool);
bool incremental_task_cancelled(const incremental_task_context *context);
incremental_task_id incremental_task_current_id(
	const incremental_task_context *context);
/* Destroy only after run has returned. */
void incremental_task_pool_destroy(incremental_task_pool *pool);

/* Convenience runner for independent work items. Callbacks may overlap when
 * workers > 1; userdata must be thread-safe. A callback failure cancels work
 * which has not started yet and joins all running callbacks. */
bool incremental_parallel_run(size_t count, size_t workers,
	incremental_parallel_fn function, void *userdata);

/* Persistent query-result cache for caller-owned, seekable analysis streams.
 * Load expects an empty output stream; publish rewinds its input stream. */
bool incremental_query_cache_load(const char *path,
	const incremental_fingerprint *fingerprint, FILE *result_output);
bool incremental_query_cache_publish(const char *path,
	const incremental_fingerprint *fingerprint, FILE *result_input);

/* Persistent exact-output cache. Fingerprints guard both object and bitcode. */
bool incremental_module_cache_load(const char *path,
	const incremental_fingerprint *fingerprint, FILE *object_output,
	FILE *bitcode_output);
bool incremental_module_cache_publish(const char *path,
	const incremental_fingerprint *fingerprint, FILE *object_input,
	FILE *bitcode_input);

/* Write an exact, content-based snapshot for a compiler input set. */
bool incremental_snapshot_write(FILE *stream, const void *configuration,
	 size_t configuration_size, const char *const *source_paths,
	 size_t source_count, char *error, size_t error_size);

#endif
