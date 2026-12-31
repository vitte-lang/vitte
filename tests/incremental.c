// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "incremental.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#if defined(_WIN32)
#include <direct.h>
#include <sys/utime.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <time.h>
#include <utime.h>
#endif

void *
xcalloc(size_t count, size_t size)
{
	if (size && count > SIZE_MAX / size) return NULL;
	return calloc(count, size);
}

void *
xrealloc(void *pointer, size_t size)
{
	return realloc(pointer, size);
}

char *
xstrdup(const char *string)
{
	size_t length = strlen(string);
	char *copy = malloc(length + 1);
	if (copy) memcpy(copy, string, length + 1);
	return copy;
}

static bool
write_text(const char *path, const char *text)
{
	FILE *file = fopen(path, "wb");
	if (!file) return false;
	size_t length = strlen(text);
	bool ok = fwrite(text, 1, length, file) == length;
	if (fclose(file) != 0) ok = false;
	return ok;
}

static bool
expect(bool condition, const char *message)
{
	if (condition) return true;
	fprintf(stderr, "incremental-test: %s\n", message);
	return false;
}

static bool
join_path(char *output, size_t capacity, const char *directory,
	const char *name)
{
	int count = snprintf(output, capacity, "%s/%s", directory, name);
	return count >= 0 && (size_t)count < capacity;
}

static bool
make_directory(const char *path)
{
#if defined(_WIN32)
	if (_mkdir(path) == 0) return true;
#else
	if (mkdir(path, 0700) == 0) return true;
#endif
	return errno == EEXIST;
}

static bool
set_old_timestamp(const char *path)
{
#if defined(_WIN32)
	struct _utimbuf times = { 1000000000, 1000000000 };
	return _utime(path, &times) == 0;
#else
	struct utimbuf times = { 1000000000, 1000000000 };
	return utime(path, &times) == 0;
#endif
}

static bool
file_exists(const char *path)
{
	struct stat status;
	return stat(path, &status) == 0;
}

struct parallel_counter {
	atomic_size_t count;
};

static bool
count_work(size_t index, void *userdata)
{
	struct parallel_counter *counter = userdata;
	(void)index;
	atomic_fetch_add_explicit(&counter->count, 1, memory_order_relaxed);
	return true;
}

struct task_order {
	size_t values[8];
	size_t count;
};

static bool
record_task_order(incremental_task_context *context, void *userdata)
{
	struct task_order *order = userdata;
	if (order->count >= sizeof(order->values) / sizeof(order->values[0]))
		return false;
	order->values[order->count++] = incremental_task_current_id(context);
	return true;
}

struct task_memory_probe {
	const uint64_t *weights;
	atomic_uint_fast64_t current;
	atomic_uint_fast64_t maximum;
	atomic_size_t completed;
};

static bool
probe_task_memory(incremental_task_context *context, void *userdata)
{
	struct task_memory_probe *probe = userdata;
	uint64_t weight = probe->weights[incremental_task_current_id(context)];
	uint64_t current = atomic_fetch_add_explicit(&probe->current, weight,
		memory_order_relaxed) + weight;
	uint64_t maximum = atomic_load_explicit(&probe->maximum,
		memory_order_relaxed);
	while (current > maximum
			&& !atomic_compare_exchange_weak_explicit(&probe->maximum, &maximum,
				current, memory_order_relaxed, memory_order_relaxed)) {}
#if defined(_WIN32)
	Sleep(20);
#else
	struct timespec delay = { .tv_sec = 0, .tv_nsec = 20000000 };
	(void)nanosleep(&delay, NULL);
#endif
	atomic_fetch_sub_explicit(&probe->current, weight, memory_order_relaxed);
	atomic_fetch_add_explicit(&probe->completed, 1, memory_order_relaxed);
	return !incremental_task_cancelled(context);
}

struct task_cancel_probe {
	incremental_task_pool *pool;
	atomic_size_t started;
};

static bool
cancel_from_task(incremental_task_context *context, void *userdata)
{
	struct task_cancel_probe *probe = userdata;
	atomic_fetch_add_explicit(&probe->started, 1, memory_order_relaxed);
	if (incremental_task_current_id(context) == 0)
		incremental_task_pool_cancel(probe->pool);
	return true;
}

static bool
fail_task(incremental_task_context *context, void *userdata)
{
	(void)context;
	(void)userdata;
	return false;
}

struct cache_publish_context {
	const char *path;
	const incremental_fingerprint *fingerprint;
	const char *payload;
	size_t payload_size;
};

static bool
publish_same_query(size_t index, void *userdata)
{
	struct cache_publish_context *context = userdata;
	(void)index;
	FILE *stream = tmpfile();
	if (!stream) return false;
	bool ok = fwrite(context->payload, 1, context->payload_size, stream)
		== context->payload_size
		&& incremental_query_cache_publish(context->path,
			context->fingerprint, stream);
	(void)fclose(stream);
	return ok;
}

int
main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: %s TEMP_DIRECTORY\n", argv[0]);
		return 2;
	}
	char a_path[4096], b_path[4096], c_path[4096], missing_path[4096];
	char snapshot_missing_path[4096];
	char cache_path[4096], managed_cache_path[4096];
	if (!join_path(a_path, sizeof(a_path), argv[1], "a.vit")
			|| !join_path(b_path, sizeof(b_path), argv[1], "b.vit")
			|| !join_path(c_path, sizeof(c_path), argv[1], "c.vit")
			|| !join_path(missing_path, sizeof(missing_path), argv[1], "late.vit")
			|| !join_path(snapshot_missing_path, sizeof(snapshot_missing_path),
				argv[1], "missing-snapshot.vit")
			|| !join_path(cache_path, sizeof(cache_path), argv[1], "query.cache"))
		return 2;
	if (!join_path(managed_cache_path, sizeof(managed_cache_path), argv[1],
			"managed-cache")) return 2;
	if (!write_text(a_path, "alpha\n") || !write_text(b_path, "beta\n")
			|| !write_text(c_path, "gamma\n")) return 2;
	bool ok = true;
	const char *a_files[] = { a_path };
	const char *b_files[] = { b_path };
	const char *c_files[] = { c_path };
	incremental_graph *graph = incremental_graph_create();
	incremental_node_id a, b, root, c;
	ok &= expect(graph != NULL, "could not create graph");
	if (!graph) return 1;
	ok &= expect(incremental_graph_add_node(graph, "module.a", a_files, 1,
		"schema=1", 8, &a), "could not add source node");
	ok &= expect(incremental_graph_add_node(graph, "module.b", b_files, 1,
		"schema=1", 8, &b), "could not add second source node");
	ok &= expect(incremental_graph_add_node(graph, "module.root", NULL, 0,
		"schema=1", 8, &root), "could not add root node");
	ok &= expect(incremental_graph_add_node(graph, "module.c", c_files, 1,
		"schema=1", 8, &c), "could not add third source node");
	ok &= expect(incremental_graph_add_dependency(graph, b, a)
		&& incremental_graph_add_dependency(graph, root, b),
		"could not add dependencies");
	ok &= expect(incremental_graph_evaluate(graph), "initial graph evaluation failed");
	const incremental_fingerprint *root_before =
		incremental_graph_fingerprint(graph, root);
	incremental_fingerprint saved_root = {0};
	if (root_before) saved_root = *root_before;
	ok &= expect(root_before != NULL, "evaluated node has no fingerprint");
	ok &= expect(write_text(a_path, "ALPHA\n"), "could not edit source");
	ok &= expect(incremental_graph_evaluate(graph),
		"re-evaluation after a source edit failed");
	const incremental_fingerprint *root_after =
		incremental_graph_fingerprint(graph, root);
	ok &= expect(root_after && !incremental_fingerprint_equal(&saved_root, root_after),
		"source edit did not invalidate transitive dependents");
	incremental_fingerprint before_new_dependency = root_after
		? *root_after : (incremental_fingerprint){0};
	ok &= expect(incremental_graph_add_dependency(graph, root, c),
		"could not add dependency after evaluation");
	ok &= expect(incremental_graph_fingerprint(graph, root) == NULL,
		"graph mutation left a stale fingerprint available");
	ok &= expect(incremental_graph_evaluate(graph),
		"evaluation after adding a dependency failed");
	root_after = incremental_graph_fingerprint(graph, root);
	ok &= expect(root_after && !incremental_fingerprint_equal(
		&before_new_dependency, root_after),
		"new dependency was not included in the fingerprint");
	const char *wrong_files[] = { b_path };
	ok &= expect(!incremental_graph_add_node(graph, "module.a", wrong_files, 1,
		"schema=1", 8, NULL), "conflicting duplicate identity was accepted");
	incremental_graph_destroy(graph);

	/* Dependency insertion order must not affect a query key. */
	incremental_graph *left = incremental_graph_create();
	incremental_graph *right = incremental_graph_create();
	incremental_node_id lx = 0, ly = 0, lr = 0;
	incremental_node_id rx = 0, ry = 0, rr = 0;
	const char *ordered[] = { a_path };
	if (left && right) {
		ok &= expect(incremental_graph_add_node(left, "dep.x", ordered, 1,
			"v", 1, &lx) && incremental_graph_add_node(left, "dep.y", b_files, 1,
			"v", 1, &ly) && incremental_graph_add_node(left, "dep.root", NULL, 0,
			"v", 1, &lr), "could not build first order graph");
		ok &= expect(incremental_graph_add_node(right, "dep.x", ordered, 1,
			"v", 1, &rx) && incremental_graph_add_node(right, "dep.y", b_files, 1,
			"v", 1, &ry) && incremental_graph_add_node(right, "dep.root", NULL, 0,
			"v", 1, &rr), "could not build second order graph");
		ok &= expect(incremental_graph_add_dependency(left, lr, lx)
			&& incremental_graph_add_dependency(left, lr, ly)
			&& incremental_graph_add_dependency(right, rr, ry)
			&& incremental_graph_add_dependency(right, rr, rx)
			&& incremental_graph_evaluate(left)
			&& incremental_graph_evaluate(right), "could not evaluate order graphs");
		ok &= expect(incremental_fingerprint_equal(
			incremental_graph_fingerprint(left, lr),
			incremental_graph_fingerprint(right, rr)),
			"dependency order changed the query fingerprint");
	}
	incremental_graph_destroy(left);
	incremental_graph_destroy(right);

	incremental_graph *version_one = incremental_graph_create();
	incremental_graph *version_two = incremental_graph_create();
	incremental_node_id v1 = 0, v2 = 0;
	if (version_one && version_two) {
		ok &= expect(incremental_graph_add_node(version_one, "versioned-query",
			ordered, 1, "compiler=1", 10, &v1)
			&& incremental_graph_add_node(version_two, "versioned-query",
			ordered, 1, "compiler=2", 10, &v2)
			&& incremental_graph_evaluate(version_one)
			&& incremental_graph_evaluate(version_two),
			"could not evaluate compiler-version keys");
		ok &= expect(!incremental_fingerprint_equal(
			incremental_graph_fingerprint(version_one, v1),
			incremental_graph_fingerprint(version_two, v2)),
			"compiler version did not invalidate the query");
	}
	incremental_graph_destroy(version_one);
	incremental_graph_destroy(version_two);
	char project_one[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	char project_two[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1];
	ok &= expect(incremental_project_key("/projects/one/main.vit", project_one)
		&& incremental_project_key("/projects/two/main.vit", project_two)
		&& strcmp(project_one, project_two) != 0,
		"distinct project identities shared a cache namespace");

	incremental_graph *cycle = incremental_graph_create();
	incremental_node_id cycle_a = 0, cycle_b = 0;
	if (cycle) {
		ok &= expect(incremental_graph_add_node(cycle, "cycle.a", NULL, 0,
			NULL, 0, &cycle_a)
			&& incremental_graph_add_node(cycle, "cycle.b", NULL, 0,
			NULL, 0, &cycle_b)
			&& incremental_graph_add_dependency(cycle, cycle_a, cycle_b)
			&& incremental_graph_add_dependency(cycle, cycle_b, cycle_a)
			&& !incremental_graph_evaluate(cycle),
			"dependency cycle was accepted");
		ok &= expect(incremental_graph_fingerprint(cycle, cycle_a) == NULL
			&& incremental_graph_fingerprint(cycle, cycle_b) == NULL,
			"failed cycle left partial fingerprints available");
	}
	incremental_graph_destroy(cycle);

	/* A failed read must not poison the graph for a later retry. */
	incremental_graph *late = incremental_graph_create();
	incremental_node_id late_node;
	const char *late_files[] = { missing_path };
	ok &= expect(late && incremental_graph_add_node(late, "late", late_files, 1,
		NULL, 0, &late_node), "could not build missing-file graph");
	ok &= expect(!incremental_graph_evaluate(late),
		"missing input unexpectedly evaluated");
	ok &= expect(write_text(missing_path, "now present\n")
		&& incremental_graph_evaluate(late)
		&& incremental_graph_fingerprint(late, late_node),
		"graph retry stayed poisoned after the input appeared");
	incremental_graph_destroy(late);

	/* The generic cache stores versioned analysis payloads without LLVM. */
	incremental_fingerprint query_key = {{0}};
	memcpy(query_key.bytes, "query-key-v1", 12);
	FILE *payload = tmpfile();
	FILE *loaded = tmpfile();
	const char payload_text[] = "serialized analysis result";
	ok &= expect(payload && loaded, "could not create cache streams");
	if (payload && loaded) {
		ok &= expect(fwrite(payload_text, 1, sizeof(payload_text), payload)
			== sizeof(payload_text), "could not write analysis payload");
		struct cache_publish_context publish_context = {
			.path = cache_path, .fingerprint = &query_key,
			.payload = payload_text, .payload_size = sizeof(payload_text),
		};
		ok &= expect(incremental_parallel_run(8, 4, publish_same_query,
			&publish_context), "concurrent query publication failed");
		ok &= expect(incremental_query_cache_load(cache_path, &query_key, loaded),
			"could not load query cache");
		char actual[sizeof(payload_text)] = {0};
		ok &= expect(fread(actual, 1, sizeof(actual), loaded) == sizeof(actual)
			&& memcmp(actual, payload_text, sizeof(actual)) == 0,
			"query cache changed its payload");
		query_key.bytes[0] ^= 0xff;
		FILE *miss = tmpfile();
		ok &= expect(miss && !incremental_query_cache_load(cache_path,
			&query_key, miss), "query cache ignored its fingerprint");
		if (miss) fclose(miss);
		query_key.bytes[0] ^= 0xff;
		fclose(payload);
		fclose(loaded);
	}
	FILE *corrupt = fopen(cache_path, "ab");
	if (corrupt) {
		(void)fputc('x', corrupt);
		(void)fclose(corrupt);
	}
	FILE *corrupt_output = tmpfile();
	ok &= expect(corrupt && corrupt_output
		&& !incremental_query_cache_load(cache_path, &query_key, corrupt_output),
		"query cache accepted a trailing byte");
	if (corrupt_output) fclose(corrupt_output);

	FILE *snapshot = tmpfile();
	const char *snapshot_paths[] = { b_path, a_path, a_path };
	char snapshot_error[160] = "stale error";
	ok &= expect(snapshot && incremental_snapshot_write(snapshot, NULL, 0,
		snapshot_paths, 3, snapshot_error, sizeof(snapshot_error))
		&& snapshot_error[0] == '\0',
		"could not write a deduplicated content snapshot");
	if (snapshot) fclose(snapshot);
	FILE *invalid_snapshot = tmpfile();
	const char *missing_paths[] = { snapshot_missing_path };
	ok &= expect(invalid_snapshot && !incremental_snapshot_write(invalid_snapshot,
		NULL, 0, missing_paths, 1, snapshot_error, sizeof(snapshot_error))
		&& strstr(snapshot_error, "cannot read incremental input file") != NULL,
		"snapshot input failure was not reported");
	if (invalid_snapshot) fclose(invalid_snapshot);

	struct parallel_counter counter;
	atomic_init(&counter.count, 0);
	ok &= expect(incremental_parallel_run(64, 4, count_work, &counter)
		&& atomic_load_explicit(&counter.count, memory_order_relaxed) == 64,
		"parallel query work lost an item");

	/* The bounded ready queue honors priority without violating prerequisites. */
	incremental_task_pool *priority_pool = incremental_task_pool_create(1, 1, 0);
	struct task_order task_order = {0};
	incremental_task_id task_zero, task_one, task_two;
	bool priority_added = priority_pool
		&& incremental_task_pool_add(priority_pool, 0, 0, record_task_order,
			&task_order, &task_zero)
		&& incremental_task_pool_add(priority_pool, 4, 0, record_task_order,
			&task_order, &task_one)
		&& incremental_task_pool_add(priority_pool, 10, 0, record_task_order,
			&task_order, &task_two)
		&& incremental_task_pool_add_dependency(priority_pool, task_two, task_zero);
	ok &= expect(priority_added && incremental_task_pool_run(priority_pool,
		NULL, NULL) && task_order.count == 3 && task_order.values[0] == task_one
		&& task_order.values[1] == task_zero && task_order.values[2] == task_two,
		"priority queue ignored task priority or dependency order");
	incremental_task_pool_destroy(priority_pool);

	/* Memory reservations keep two workers below the configured estimate. */
	incremental_task_pool *memory_pool = incremental_task_pool_create(2, 2, 10);
	const uint64_t task_weights[] = { 6, 6 };
	struct task_memory_probe memory_probe = { .weights = task_weights };
	atomic_init(&memory_probe.current, 0);
	atomic_init(&memory_probe.maximum, 0);
	atomic_init(&memory_probe.completed, 0);
	bool memory_added = memory_pool
		&& incremental_task_pool_add(memory_pool, 0, task_weights[0],
			probe_task_memory, &memory_probe, NULL)
		&& incremental_task_pool_add(memory_pool, 0, task_weights[1],
			probe_task_memory, &memory_probe, NULL);
	ok &= expect(memory_added && incremental_task_pool_run(memory_pool, NULL, NULL)
		&& atomic_load_explicit(&memory_probe.completed, memory_order_relaxed) == 2
		&& atomic_load_explicit(&memory_probe.maximum, memory_order_relaxed) <= 10,
		"task workers exceeded the memory reservation budget");
	incremental_task_pool_destroy(memory_pool);

	/* Cancellation prevents pending tasks from starting and joins workers. */
	incremental_task_pool *cancel_pool = incremental_task_pool_create(1, 1, 0);
	struct task_cancel_probe cancel_probe = { .pool = cancel_pool };
	atomic_init(&cancel_probe.started, 0);
	bool cancel_added = cancel_pool != NULL;
	for (size_t i = 0; i < 4 && cancel_added; ++i)
		cancel_added = incremental_task_pool_add(cancel_pool,
			i == 0 ? 10 : 0, 0, cancel_from_task, &cancel_probe, NULL);
	incremental_task_id failed_task = SIZE_MAX;
	size_t cancelled_tasks = 0;
	bool cancel_result = cancel_added && incremental_task_pool_run(cancel_pool,
		&failed_task, &cancelled_tasks);
	ok &= expect(cancel_added && !cancel_result && failed_task == SIZE_MAX
		&& cancelled_tasks == 3
		&& atomic_load_explicit(&cancel_probe.started, memory_order_relaxed) == 1,
		"cooperative cancellation did not stop pending tasks cleanly");
	incremental_task_pool_destroy(cancel_pool);

	/* A task failure returns a stable task id; cycles are rejected pre-run. */
	incremental_task_pool *failure_pool = incremental_task_pool_create(1, 1, 0);
	bool failure_added = failure_pool
		&& incremental_task_pool_add(failure_pool, 0, 0, record_task_order,
			&task_order, NULL)
		&& incremental_task_pool_add(failure_pool, 10, 0, fail_task, NULL, NULL)
		&& incremental_task_pool_add(failure_pool, 0, 0, record_task_order,
			&task_order, NULL);
	failed_task = SIZE_MAX;
	cancelled_tasks = 0;
	bool failure_result = failure_added && incremental_task_pool_run(failure_pool,
		&failed_task, &cancelled_tasks);
	ok &= expect(failure_added && !failure_result && failed_task == 1
		&& cancelled_tasks == 2,
		"task failure did not cancel pending work or report its task id");
	incremental_task_pool_destroy(failure_pool);
	incremental_task_pool *cycle_pool = incremental_task_pool_create(2, 2, 0);
	bool cycle_added = cycle_pool
		&& incremental_task_pool_add(cycle_pool, 0, 0, record_task_order,
			&task_order, &task_zero)
		&& incremental_task_pool_add(cycle_pool, 0, 0, record_task_order,
			&task_order, &task_one)
		&& incremental_task_pool_add_dependency(cycle_pool, task_zero, task_one)
		&& incremental_task_pool_add_dependency(cycle_pool, task_one, task_zero);
	ok &= expect(cycle_added && !incremental_task_pool_run(cycle_pool, NULL, NULL),
		"cyclic task dependencies were accepted");
	incremental_task_pool_destroy(cycle_pool);

	char entry_a[4096], entry_b[4096], stale_temp[4096];
	if (!join_path(entry_a, sizeof(entry_a), managed_cache_path, "a.cache")
			|| !join_path(entry_b, sizeof(entry_b), managed_cache_path, "b.cache")
			|| !join_path(stale_temp, sizeof(stale_temp), managed_cache_path,
				"abandoned.tmp.123")
			|| !make_directory(managed_cache_path)) return 2;
	ok &= expect(write_text(entry_a, "12345678")
		&& write_text(entry_b, "abcdefgh")
		&& write_text(stale_temp, "interrupted write")
		&& set_old_timestamp(entry_a) && set_old_timestamp(stale_temp),
		"could not create managed cache files");
	incremental_cache_touch(entry_b);
	incremental_cache_stats cache_stats;
	char cache_error[200] = {0};
	ok &= expect(incremental_cache_status(managed_cache_path, &cache_stats,
		cache_error, sizeof(cache_error)) && cache_stats.entry_count == 2
		&& cache_stats.total_bytes == 16,
		"cache status returned incorrect disk usage");
	ok &= expect(incremental_cache_prune(managed_cache_path, 8, &cache_stats,
		cache_error, sizeof(cache_error)) && cache_stats.entry_count == 1
		&& cache_stats.total_bytes == 8 && cache_stats.evicted_count == 1
		&& !file_exists(entry_a) && file_exists(entry_b)
		&& !file_exists(stale_temp),
		"disk limit did not evict the least recently used entry");
	ok &= expect(incremental_cache_clean(managed_cache_path, cache_error,
		sizeof(cache_error))
		&& incremental_cache_status(managed_cache_path, &cache_stats,
			cache_error, sizeof(cache_error))
		&& cache_stats.entry_count == 0 && cache_stats.total_bytes == 0,
		"cache clean left persistent entries behind");

#if defined(_WIN32)
	(void)_putenv_s("VITTE_CACHE_MAX_MEMORY_BYTES", "1024");
#else
	(void)setenv("VITTE_CACHE_MAX_MEMORY_BYTES", "1024", 1);
#endif
	incremental_graph *limited = incremental_graph_create();
	incremental_node_id limited_node;
	ok &= expect(limited && !incremental_graph_add_node(limited, "over-budget",
		NULL, 0, NULL, 0, &limited_node),
		"graph memory limit did not reject an oversized node table");
	incremental_graph_destroy(limited);
#if defined(_WIN32)
	(void)_putenv_s("VITTE_CACHE_MAX_MEMORY_BYTES", "");
#else
	(void)unsetenv("VITTE_CACHE_MAX_MEMORY_BYTES");
#endif
	return ok ? 0 : 1;
}
