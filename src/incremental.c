// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <errno.h>
#include <sys/stat.h>
#include <time.h>
#include "compat/windows.h"
#if defined(_WIN32)
#include <process.h>
#include <io.h>
#include <sys/utime.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <utime.h>
#include <pthread.h>
#include <unistd.h>
#endif

#include "incremental.h"
#include "hardware_profile.h"
#include "util.h"

struct incremental_node {
	char *identity;
	char **paths;
	size_t path_count;
	unsigned char *configuration;
	size_t configuration_size;
	incremental_node_id *dependencies;
	size_t dependency_count;
	size_t dependency_capacity;
	uint64_t stable_id;
	incremental_fingerprint fingerprint;
	unsigned char state;
};

struct incremental_graph {
	struct incremental_node *nodes;
	size_t count;
	size_t capacity;
	uint64_t memory_bytes;
	uint64_t memory_limit_bytes;
};

struct sha256_state {
	uint32_t h[8];
	uint64_t bits;
	unsigned char block[64];
	size_t used;
};

static atomic_uint_fast64_t module_cache_sequence = 0;

#define INCREMENTAL_DEFAULT_MEMORY_LIMIT (256ull * 1024ull * 1024ull)
#define INCREMENTAL_DEFAULT_DISK_LIMIT (1024ull * 1024ull * 1024ull)

static uint64_t
read_cache_limit(const char *variable, uint64_t fallback)
{
	const char *text = getenv(variable);
	if (!text || !*text) return fallback;
	if (*text == '-') return fallback;
	errno = 0;
	char *end = NULL;
	unsigned long long parsed = strtoull(text, &end, 10);
	if (errno || !end || *end != '\0') return fallback;
	return (uint64_t)parsed;
}

uint64_t
incremental_cache_disk_limit(void)
{
	const vitte_hardware_profile *profile = vitte_hardware_profile_current();
	uint64_t fallback = vitte_hardware_profile_is_explicit()
		? profile->cache_disk_bytes : INCREMENTAL_DEFAULT_DISK_LIMIT;
	return read_cache_limit("VITTE_CACHE_MAX_DISK_BYTES",
		fallback);
}

uint64_t
incremental_cache_memory_limit(void)
{
	const vitte_hardware_profile *profile = vitte_hardware_profile_current();
	uint64_t fallback = vitte_hardware_profile_is_explicit()
		? profile->cache_memory_bytes : INCREMENTAL_DEFAULT_MEMORY_LIMIT;
	uint64_t limit = read_cache_limit("VITTE_CACHE_MAX_MEMORY_BYTES",
		fallback);
	return limit ? limit : fallback;
}

static const uint32_t sha256_k[64] = {
	0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
	0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
	0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
	0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
	0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
	0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
	0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
	0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
	0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
	0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
	0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
	0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
	0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
	0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
	0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
	0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

static uint32_t
rotate_right(uint32_t value, unsigned int amount)
{
	return (value >> amount) | (value << (32 - amount));
}

static void
sha256_transform(struct sha256_state *state, const unsigned char block[64])
{
	uint32_t words[64];
	for (size_t i = 0; i < 16; ++i) {
		words[i] = ((uint32_t)block[i * 4] << 24)
			| ((uint32_t)block[i * 4 + 1] << 16)
			| ((uint32_t)block[i * 4 + 2] << 8)
			| block[i * 4 + 3];
	}
	for (size_t i = 16; i < 64; ++i) {
		uint32_t x = words[i - 15], y = words[i - 2];
		uint32_t s0 = rotate_right(x, 7) ^ rotate_right(x, 18) ^ (x >> 3);
		uint32_t s1 = rotate_right(y, 17) ^ rotate_right(y, 19) ^ (y >> 10);
		words[i] = words[i - 16] + s0 + words[i - 7] + s1;
	}
	uint32_t a = state->h[0], b = state->h[1], c = state->h[2];
	uint32_t d = state->h[3], e = state->h[4], f = state->h[5];
	uint32_t g = state->h[6], h = state->h[7];
	for (size_t i = 0; i < 64; ++i) {
		uint32_t s1 = rotate_right(e, 6) ^ rotate_right(e, 11) ^ rotate_right(e, 25);
		uint32_t choose = (e & f) ^ (~e & g);
		uint32_t t1 = h + s1 + choose + sha256_k[i] + words[i];
		uint32_t s0 = rotate_right(a, 2) ^ rotate_right(a, 13) ^ rotate_right(a, 22);
		uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
		uint32_t t2 = s0 + majority;
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	state->h[0] += a; state->h[1] += b; state->h[2] += c;
	state->h[3] += d; state->h[4] += e; state->h[5] += f;
	state->h[6] += g; state->h[7] += h;
}

static void
sha256_init(struct sha256_state *state)
{
	*state = (struct sha256_state){ .h = {
		0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
		0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
	} };
}

static void
sha256_update(struct sha256_state *state, const void *input, size_t size)
{
	const unsigned char *bytes = input;
	state->bits += (uint64_t)size * 8;
	while (size) {
		size_t take = sizeof(state->block) - state->used;
		if (take > size) take = size;
		memcpy(state->block + state->used, bytes, take);
		state->used += take;
		bytes += take;
		size -= take;
		if (state->used == sizeof(state->block)) {
			sha256_transform(state, state->block);
			state->used = 0;
		}
	}
}

static void
sha256_finish(struct sha256_state *state, incremental_fingerprint *result)
{
	uint64_t bit_count = state->bits;
	state->block[state->used++] = 0x80;
	if (state->used > 56) {
		memset(state->block + state->used, 0, 64 - state->used);
		sha256_transform(state, state->block);
		state->used = 0;
	}
	memset(state->block + state->used, 0, 56 - state->used);
	for (size_t i = 0; i < 8; ++i)
		state->block[63 - i] = (unsigned char)(bit_count >> (i * 8));
	sha256_transform(state, state->block);
	for (size_t i = 0; i < 8; ++i) {
		result->bytes[i * 4] = (unsigned char)(state->h[i] >> 24);
		result->bytes[i * 4 + 1] = (unsigned char)(state->h[i] >> 16);
		result->bytes[i * 4 + 2] = (unsigned char)(state->h[i] >> 8);
		result->bytes[i * 4 + 3] = (unsigned char)state->h[i];
	}
}

static void
sha256_u64(struct sha256_state *state, uint64_t value)
{
	unsigned char bytes[8];
	for (size_t i = 0; i < sizeof(bytes); ++i)
		bytes[i] = (unsigned char)(value >> (i * 8));
	sha256_update(state, bytes, sizeof(bytes));
}

static bool
sha256_file(struct sha256_state *state, const char *path)
{
	FILE *file = fopen(path, "rb");
	if (!file) return false;
	struct sha256_state contents;
	sha256_init(&contents);
	unsigned char buffer[8192];
	uint64_t total = 0;
	for (;;) {
		size_t count = fread(buffer, 1, sizeof(buffer), file);
		if (total > UINT64_MAX - count) {
			(void)fclose(file);
			return false;
		}
		sha256_update(&contents, buffer, count);
		total += count;
		if (count < sizeof(buffer)) {
			if (ferror(file)) { (void)fclose(file); return false; }
			if (feof(file)) break;
			if (count == 0) { (void)fclose(file); return false; }
		}
	}
	if (fclose(file) != 0) return false;
	incremental_fingerprint digest;
	sha256_finish(&contents, &digest);
	sha256_u64(state, strlen(path));
	sha256_update(state, path, strlen(path));
	sha256_u64(state, total);
	sha256_update(state, digest.bytes, sizeof(digest.bytes));
	return true;
}

static uint64_t
stable_identity_id(const char *identity)
{
	struct sha256_state state;
	incremental_fingerprint fingerprint;
	sha256_init(&state);
	sha256_update(&state, identity, strlen(identity));
	sha256_finish(&state, &fingerprint);
	uint64_t result = 0;
	for (size_t i = 0; i < sizeof(result); ++i)
		result = (result << 8) | fingerprint.bytes[i];
	return result;
}

incremental_graph *
incremental_graph_create(void)
{
	incremental_graph *graph = xcalloc(1, sizeof(incremental_graph));
	if (!graph) return NULL;
	graph->memory_bytes = sizeof(*graph);
	graph->memory_limit_bytes = incremental_cache_memory_limit();
	return graph;
}

void
incremental_graph_destroy(incremental_graph *graph)
{
	if (!graph) return;
	for (size_t i = 0; i < graph->count; ++i) {
		struct incremental_node *node = &graph->nodes[i];
		free(node->identity);
		for (size_t p = 0; p < node->path_count; ++p) free(node->paths[p]);
		free(node->paths);
		free(node->configuration);
		free(node->dependencies);
	}
	free(graph->nodes);
	free(graph);
}

bool
incremental_graph_add_node(incremental_graph *graph, const char *identity,
	const char *const *paths, size_t path_count, const void *configuration,
	size_t configuration_size, incremental_node_id *out_node)
{
	if (!graph || !identity || !*identity || (path_count && !paths)
			|| (configuration_size && !configuration)) return false;
	uint64_t node_bytes = 0;
	size_t identity_size = strlen(identity) + 1;
	if (node_bytes > UINT64_MAX - identity_size) return false;
	node_bytes += identity_size;
	if (path_count > (UINT64_MAX - node_bytes) / sizeof(char *)) return false;
	node_bytes += (uint64_t)path_count * sizeof(char *);
	if (configuration_size > UINT64_MAX - node_bytes) return false;
	node_bytes += (uint64_t)configuration_size;
	for (size_t p = 0; p < path_count; ++p) {
		if (!paths[p] || !*paths[p]) return false;
		size_t path_size = strlen(paths[p]) + 1;
		if (path_size > UINT64_MAX - node_bytes) return false;
		node_bytes += path_size;
	}
	for (size_t i = 0; i < graph->count; ++i) {
		if (strcmp(graph->nodes[i].identity, identity) == 0) {
			const struct incremental_node *existing = &graph->nodes[i];
			if (existing->path_count != path_count
					|| existing->configuration_size != configuration_size
					|| (configuration_size && memcmp(existing->configuration,
						configuration, configuration_size) != 0)) return false;
			for (size_t p = 0; p < path_count; ++p)
				if (!paths[p] || strcmp(existing->paths[p], paths[p]) != 0)
					return false;
			if (out_node) *out_node = i;
			return true;
		}
	}
	uint64_t capacity_bytes = 0;
	if (graph->count == graph->capacity) {
		if (graph->capacity > SIZE_MAX / 2) return false;
		size_t capacity = graph->capacity ? graph->capacity * 2 : 16;
		if (capacity > SIZE_MAX / sizeof(*graph->nodes)) return false;
		capacity_bytes = (uint64_t)(capacity - graph->capacity)
			* sizeof(*graph->nodes);
	}
	if (node_bytes > UINT64_MAX - graph->memory_bytes
			|| capacity_bytes > UINT64_MAX - graph->memory_bytes - node_bytes
			|| graph->memory_bytes + node_bytes + capacity_bytes
				> graph->memory_limit_bytes) return false;
	if (graph->count == graph->capacity) {
		size_t capacity = graph->capacity ? graph->capacity * 2 : 16;
		struct incremental_node *nodes = xrealloc(graph->nodes,
			capacity * sizeof(*nodes));
		if (!nodes) return false;
		memset(nodes + graph->capacity, 0,
			(capacity - graph->capacity) * sizeof(*nodes));
		graph->nodes = nodes;
		graph->capacity = capacity;
		graph->memory_bytes += capacity_bytes;
	}
	struct incremental_node *node = &graph->nodes[graph->count];
	node->identity = xstrdup(identity);
	node->paths = path_count ? xcalloc(path_count, sizeof(*node->paths)) : NULL;
	node->path_count = path_count;
	node->configuration = configuration_size
		? xcalloc(configuration_size, 1) : NULL;
	node->configuration_size = configuration_size;
	node->stable_id = stable_identity_id(identity);
	if (!node->identity || (path_count && !node->paths)
			|| (configuration_size && !node->configuration)) goto node_failure;
	for (size_t i = 0; i < path_count; ++i) {
		if (!paths[i] || !*paths[i]) goto node_failure;
		node->paths[i] = xstrdup(paths[i]);
		if (!node->paths[i]) goto node_failure;
	}
	if (configuration_size)
		memcpy(node->configuration, configuration, configuration_size);
	if (out_node) *out_node = graph->count;
	++graph->count;
	graph->memory_bytes += node_bytes;
	for (size_t i = 0; i < graph->count; ++i) graph->nodes[i].state = 0;
	return true;

node_failure:
	free(node->identity);
	if (node->paths)
		for (size_t i = 0; i < node->path_count; ++i) free(node->paths[i]);
	free(node->paths);
	free(node->configuration);
	memset(node, 0, sizeof(*node));
	return false;
}

bool
incremental_graph_add_dependency(incremental_graph *graph,
	incremental_node_id node_id, incremental_node_id dependency)
{
	if (!graph || node_id >= graph->count || dependency >= graph->count
			|| node_id == dependency) return false;
	struct incremental_node *node = &graph->nodes[node_id];
	for (size_t i = 0; i < node->dependency_count; ++i)
		if (node->dependencies[i] == dependency) return true;
	if (node->dependency_count == node->dependency_capacity) {
		if (node->dependency_capacity > SIZE_MAX / 2) return false;
		size_t capacity = node->dependency_capacity
			? node->dependency_capacity * 2 : 4;
		if (capacity > SIZE_MAX / sizeof(*node->dependencies)) return false;
		uint64_t capacity_bytes = (uint64_t)(capacity - node->dependency_capacity)
			* sizeof(*node->dependencies);
		if (capacity_bytes > UINT64_MAX - graph->memory_bytes
				|| graph->memory_bytes + capacity_bytes > graph->memory_limit_bytes)
			return false;
		incremental_node_id *dependencies = xrealloc(node->dependencies,
			capacity * sizeof(*dependencies));
		if (!dependencies) return false;
		node->dependencies = dependencies;
		node->dependency_capacity = capacity;
		graph->memory_bytes += capacity_bytes;
	}
	size_t position = node->dependency_count;
	while (position > 0) {
		incremental_node_id previous = node->dependencies[position - 1];
		uint64_t previous_id = graph->nodes[previous].stable_id;
		uint64_t new_id = graph->nodes[dependency].stable_id;
		int order = previous_id < new_id ? -1 : previous_id > new_id ? 1
			: strcmp(graph->nodes[previous].identity,
				graph->nodes[dependency].identity);
		if (order <= 0) break;
		node->dependencies[position] = previous;
		--position;
	}
	node->dependencies[position] = dependency;
	++node->dependency_count;
	for (size_t i = 0; i < graph->count; ++i) graph->nodes[i].state = 0;
	return true;
}

static bool
evaluate_node(incremental_graph *graph, incremental_node_id node_id)
{
	struct incremental_node *node = &graph->nodes[node_id];
	if (node->state == 2) return true;
	if (node->state == 1) return false;
	node->state = 1;
	struct sha256_state state;
	sha256_init(&state);
	static const char tag[] = "VITTE-RED-GREEN-NODE-v2";
	sha256_update(&state, tag, sizeof(tag));
	sha256_u64(&state, strlen(node->identity));
	sha256_update(&state, node->identity, strlen(node->identity));
	sha256_u64(&state, node->configuration_size);
	sha256_update(&state, node->configuration, node->configuration_size);
	sha256_u64(&state, node->path_count);
	for (size_t i = 0; i < node->path_count; ++i) {
		if (!sha256_file(&state, node->paths[i])) return false;
	}
	for (size_t i = 0; i < node->dependency_count; ++i) {
		incremental_node_id dependency = node->dependencies[i];
		if (!evaluate_node(graph, dependency)) return false;
		sha256_u64(&state, graph->nodes[dependency].stable_id);
		size_t identity_size = strlen(graph->nodes[dependency].identity);
		sha256_u64(&state, identity_size);
		sha256_update(&state, graph->nodes[dependency].identity, identity_size);
		sha256_update(&state, graph->nodes[dependency].fingerprint.bytes,
			INCREMENTAL_FINGERPRINT_SIZE);
	}
	sha256_finish(&state, &node->fingerprint);
	node->state = 2;
	return true;
}

bool
incremental_graph_evaluate(incremental_graph *graph)
{
	if (!graph) return false;
	for (size_t i = 0; i < graph->count; ++i) graph->nodes[i].state = 0;
	for (size_t i = 0; i < graph->count; ++i)
		if (!evaluate_node(graph, i)) {
			for (size_t j = 0; j < graph->count; ++j)
				graph->nodes[j].state = 0;
			return false;
		}
	return true;
}

uint64_t
incremental_graph_stable_id(const incremental_graph *graph,
	incremental_node_id node)
{
	return graph && node < graph->count ? graph->nodes[node].stable_id : 0;
}

const incremental_fingerprint *
incremental_graph_fingerprint(const incremental_graph *graph,
	incremental_node_id node)
{
	return graph && node < graph->count && graph->nodes[node].state == 2
		? &graph->nodes[node].fingerprint : NULL;
}

const char *
incremental_graph_identity(const incremental_graph *graph,
	incremental_node_id node)
{
	return graph && node < graph->count ? graph->nodes[node].identity : NULL;
}

bool
incremental_fingerprint_equal(const incremental_fingerprint *left,
	const incremental_fingerprint *right)
{
	return left && right && memcmp(left->bytes, right->bytes,
		INCREMENTAL_FINGERPRINT_SIZE) == 0;
}

void
incremental_fingerprint_hex(const incremental_fingerprint *fingerprint,
	char output[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1])
{
	static const char digits[] = "0123456789abcdef";
	if (!fingerprint || !output) return;
	for (size_t i = 0; i < INCREMENTAL_FINGERPRINT_SIZE; ++i) {
		output[i * 2] = digits[fingerprint->bytes[i] >> 4];
		output[i * 2 + 1] = digits[fingerprint->bytes[i] & 15];
	}
	output[INCREMENTAL_FINGERPRINT_SIZE * 2] = '\0';
}

bool
incremental_project_key(const char *project_identity,
	char output[INCREMENTAL_FINGERPRINT_SIZE * 2 + 1])
{
	if (!project_identity || !*project_identity || !output) return false;
	struct sha256_state state;
	incremental_fingerprint fingerprint;
	static const char tag[] = "VITTE-PROJECT-CACHE-v1";
	sha256_init(&state);
	sha256_update(&state, tag, sizeof(tag));
	sha256_u64(&state, strlen(project_identity));
	sha256_update(&state, project_identity, strlen(project_identity));
	sha256_finish(&state, &fingerprint);
	incremental_fingerprint_hex(&fingerprint, output);
	return true;
}

enum incremental_task_state {
	INCREMENTAL_TASK_WAITING,
	INCREMENTAL_TASK_READY,
	INCREMENTAL_TASK_QUEUED,
	INCREMENTAL_TASK_RUNNING,
	INCREMENTAL_TASK_DONE,
	INCREMENTAL_TASK_FAILED,
	INCREMENTAL_TASK_CANCELLED,
};

struct incremental_task {
	incremental_task_fn function;
	void *userdata;
	int priority;
	uint64_t memory_cost;
	incremental_task_id *prerequisites;
	size_t prerequisite_count;
	size_t prerequisite_capacity;
	incremental_task_id *dependents;
	size_t dependent_count;
	size_t dependent_capacity;
	size_t remaining_prerequisites;
	enum incremental_task_state state;
};

struct incremental_task_context {
	struct incremental_task_pool *pool;
	incremental_task_id task;
};

struct incremental_task_pool {
	size_t workers;
	size_t queue_capacity;
	uint64_t memory_budget;
	uint64_t memory_in_use;
	struct incremental_task *tasks;
	size_t task_count;
	size_t task_capacity;
	incremental_task_id *ready_queue;
	size_t queued_count;
	size_t running_count;
	size_t terminal_count;
	size_t cancelled_count;
	bool run_started;
	atomic_bool cancelled;
#if defined(_WIN32)
	CRITICAL_SECTION mutex;
	CONDITION_VARIABLE condition;
#else
	pthread_mutex_t mutex;
	pthread_cond_t condition;
#endif
};

static void
task_pool_lock(incremental_task_pool *pool)
{
#if defined(_WIN32)
	EnterCriticalSection(&pool->mutex);
#else
	(void)pthread_mutex_lock(&pool->mutex);
#endif
}

static void
task_pool_unlock(incremental_task_pool *pool)
{
#if defined(_WIN32)
	LeaveCriticalSection(&pool->mutex);
#else
	(void)pthread_mutex_unlock(&pool->mutex);
#endif
}

static void
task_pool_wait(incremental_task_pool *pool)
{
#if defined(_WIN32)
	(void)SleepConditionVariableCS(&pool->condition, &pool->mutex, INFINITE);
#else
	(void)pthread_cond_wait(&pool->condition, &pool->mutex);
#endif
}

static void
task_pool_broadcast(incremental_task_pool *pool)
{
#if defined(_WIN32)
	WakeAllConditionVariable(&pool->condition);
#else
	(void)pthread_cond_broadcast(&pool->condition);
#endif
}

static bool
task_reserve_ids(incremental_task_id **items, size_t *capacity, size_t needed)
{
	if (needed <= *capacity) return true;
	if (*capacity > SIZE_MAX / 2) return false;
	size_t next = *capacity ? *capacity * 2 : 4;
	while (next < needed) {
		if (next > SIZE_MAX / 2) return false;
		next *= 2;
	}
	if (next > SIZE_MAX / sizeof(**items)) return false;
	incremental_task_id *grown = xrealloc(*items, next * sizeof(**items));
	if (!grown) return false;
	*items = grown;
	*capacity = next;
	return true;
}

incremental_task_pool *
incremental_task_pool_create(size_t workers, size_t queue_capacity,
	uint64_t memory_budget_bytes)
{
	if (workers == 0) workers = 1;
	if (queue_capacity == 0) {
		queue_capacity = workers > SIZE_MAX / 2 ? workers : workers * 2;
	}
	if (queue_capacity == 0
			|| queue_capacity > SIZE_MAX / sizeof(incremental_task_id)) return NULL;
	incremental_task_pool *pool = xcalloc(1, sizeof(*pool));
	if (!pool) return NULL;
	pool->ready_queue = xcalloc(queue_capacity, sizeof(*pool->ready_queue));
	if (!pool->ready_queue) {
		free(pool);
		return NULL;
	}
	pool->workers = workers;
	pool->queue_capacity = queue_capacity;
	pool->memory_budget = memory_budget_bytes;
	atomic_init(&pool->cancelled, false);
#if defined(_WIN32)
	InitializeCriticalSection(&pool->mutex);
	InitializeConditionVariable(&pool->condition);
#else
	if (pthread_mutex_init(&pool->mutex, NULL) != 0) {
		free(pool->ready_queue);
		free(pool);
		return NULL;
	}
	if (pthread_cond_init(&pool->condition, NULL) != 0) {
		(void)pthread_mutex_destroy(&pool->mutex);
		free(pool->ready_queue);
		free(pool);
		return NULL;
	}
#endif
	return pool;
}

bool
incremental_task_pool_add(incremental_task_pool *pool, int priority,
	uint64_t memory_cost_bytes, incremental_task_fn function, void *userdata,
	incremental_task_id *out_task)
{
	if (!pool || !function || pool->run_started
			|| atomic_load_explicit(&pool->cancelled, memory_order_relaxed))
		return false;
	if (pool->task_count == pool->task_capacity) {
		if (pool->task_capacity > SIZE_MAX / 2) return false;
		size_t capacity = pool->task_capacity ? pool->task_capacity * 2 : 16;
		if (capacity > SIZE_MAX / sizeof(*pool->tasks)) return false;
		struct incremental_task *tasks = xrealloc(pool->tasks,
			capacity * sizeof(*tasks));
		if (!tasks) return false;
		memset(tasks + pool->task_capacity, 0,
			(capacity - pool->task_capacity) * sizeof(*tasks));
		pool->tasks = tasks;
		pool->task_capacity = capacity;
	}
	incremental_task_id id = pool->task_count++;
	pool->tasks[id].function = function;
	pool->tasks[id].userdata = userdata;
	pool->tasks[id].priority = priority;
	pool->tasks[id].memory_cost = memory_cost_bytes;
	pool->tasks[id].state = INCREMENTAL_TASK_WAITING;
	if (out_task) *out_task = id;
	return true;
}

bool
incremental_task_pool_add_dependency(incremental_task_pool *pool,
	incremental_task_id task_id, incremental_task_id prerequisite_id)
{
	if (!pool || pool->run_started || task_id >= pool->task_count
			|| prerequisite_id >= pool->task_count || task_id == prerequisite_id)
		return false;
	struct incremental_task *task = &pool->tasks[task_id];
	for (size_t i = 0; i < task->prerequisite_count; ++i)
		if (task->prerequisites[i] == prerequisite_id) return true;
	struct incremental_task *prerequisite = &pool->tasks[prerequisite_id];
	if (!task_reserve_ids(&task->prerequisites, &task->prerequisite_capacity,
			task->prerequisite_count + 1)
		|| !task_reserve_ids(&prerequisite->dependents,
			&prerequisite->dependent_capacity, prerequisite->dependent_count + 1))
		return false;
	task->prerequisites[task->prerequisite_count++] = prerequisite_id;
	prerequisite->dependents[prerequisite->dependent_count++] = task_id;
	return true;
}

static bool
task_pool_acyclic(const incremental_task_pool *pool)
{
	if (pool->task_count == 0) return true;
	if (pool->task_count > SIZE_MAX / sizeof(size_t)
			|| pool->task_count > SIZE_MAX / sizeof(incremental_task_id)) return false;
	size_t *remaining = xcalloc(pool->task_count, sizeof(*remaining));
	incremental_task_id *ready = xcalloc(pool->task_count, sizeof(*ready));
	if (!remaining || !ready) {
		free(remaining);
		free(ready);
		return false;
	}
	size_t head = 0, tail = 0;
	for (size_t i = 0; i < pool->task_count; ++i) {
		remaining[i] = pool->tasks[i].prerequisite_count;
		if (remaining[i] == 0) ready[tail++] = i;
	}
	while (head < tail) {
		incremental_task_id task = ready[head++];
		const struct incremental_task *entry = &pool->tasks[task];
		for (size_t i = 0; i < entry->dependent_count; ++i) {
			incremental_task_id dependent = entry->dependents[i];
			if (--remaining[dependent] == 0) ready[tail++] = dependent;
		}
	}
	bool acyclic = tail == pool->task_count;
	free(remaining);
	free(ready);
	return acyclic;
}

static bool
task_has_higher_priority(const struct incremental_task_pool *pool,
	incremental_task_id left, incremental_task_id right)
{
	int left_priority = pool->tasks[left].priority;
	int right_priority = pool->tasks[right].priority;
	return left_priority > right_priority
		|| (left_priority == right_priority && left < right);
}

static void
task_pool_fill_queue(incremental_task_pool *pool)
{
	while (pool->queued_count < pool->queue_capacity) {
		incremental_task_id best = SIZE_MAX;
		for (size_t i = 0; i < pool->task_count; ++i) {
			if (pool->tasks[i].state != INCREMENTAL_TASK_READY) continue;
			if (best == SIZE_MAX || task_has_higher_priority(pool, i, best))
				best = i;
		}
		if (best == SIZE_MAX) return;
		pool->tasks[best].state = INCREMENTAL_TASK_QUEUED;
		pool->ready_queue[pool->queued_count++] = best;
	}
}

static bool
task_fits_memory_budget(const incremental_task_pool *pool,
	const struct incremental_task *task)
{
	if (pool->memory_budget == 0 || pool->memory_in_use == 0) return true;
	return pool->memory_in_use < pool->memory_budget
		&& task->memory_cost <= pool->memory_budget - pool->memory_in_use;
}

static size_t
task_pool_find_runnable(const incremental_task_pool *pool)
{
	size_t best_position = SIZE_MAX;
	for (size_t i = 0; i < pool->queued_count; ++i) {
		incremental_task_id candidate = pool->ready_queue[i];
		if (!task_fits_memory_budget(pool, &pool->tasks[candidate])) continue;
		if (best_position == SIZE_MAX || task_has_higher_priority(pool,
				candidate, pool->ready_queue[best_position])) best_position = i;
	}
	return best_position;
}

static void
task_pool_cancel_pending(incremental_task_pool *pool)
{
	pool->queued_count = 0;
	for (size_t i = 0; i < pool->task_count; ++i) {
		struct incremental_task *task = &pool->tasks[i];
		if (task->state == INCREMENTAL_TASK_WAITING
				|| task->state == INCREMENTAL_TASK_READY
				|| task->state == INCREMENTAL_TASK_QUEUED) {
			task->state = INCREMENTAL_TASK_CANCELLED;
			++pool->terminal_count;
			++pool->cancelled_count;
		}
	}
}

static bool
task_pool_all_terminal(const incremental_task_pool *pool)
{
	return pool->terminal_count == pool->task_count;
}

static void
task_pool_worker(incremental_task_pool *pool)
{
	for (;;) {
		task_pool_lock(pool);
		if (atomic_load_explicit(&pool->cancelled, memory_order_relaxed))
			task_pool_cancel_pending(pool);
		else
			task_pool_fill_queue(pool);
		if (task_pool_all_terminal(pool)) {
			task_pool_unlock(pool);
			return;
		}
		size_t position = task_pool_find_runnable(pool);
		if (position == SIZE_MAX) {
			task_pool_wait(pool);
			task_pool_unlock(pool);
			continue;
		}
		incremental_task_id id = pool->ready_queue[position];
		for (size_t i = position + 1; i < pool->queued_count; ++i)
			pool->ready_queue[i - 1] = pool->ready_queue[i];
		--pool->queued_count;
		struct incremental_task *task = &pool->tasks[id];
		task->state = INCREMENTAL_TASK_RUNNING;
		++pool->running_count;
		if (pool->memory_budget != 0)
			pool->memory_in_use += task->memory_cost;
		task_pool_fill_queue(pool);
		task_pool_unlock(pool);

		incremental_task_context context = { .pool = pool, .task = id };
		bool started = !atomic_load_explicit(&pool->cancelled,
			memory_order_relaxed);
		bool succeeded = !started || task->function(&context, task->userdata);

		task_pool_lock(pool);
		if (pool->memory_budget != 0) {
			if (task->memory_cost <= pool->memory_in_use)
				pool->memory_in_use -= task->memory_cost;
			else
				pool->memory_in_use = 0;
		}
		if (pool->running_count) --pool->running_count;
		if (!started) {
			task->state = INCREMENTAL_TASK_CANCELLED;
			++pool->terminal_count;
			++pool->cancelled_count;
		} else if (succeeded) {
			task->state = INCREMENTAL_TASK_DONE;
			++pool->terminal_count;
			if (!atomic_load_explicit(&pool->cancelled,
					memory_order_relaxed)) {
				for (size_t i = 0; i < task->dependent_count; ++i) {
					struct incremental_task *dependent =
						&pool->tasks[task->dependents[i]];
					if (dependent->remaining_prerequisites > 0
							&& --dependent->remaining_prerequisites == 0)
						dependent->state = INCREMENTAL_TASK_READY;
				}
			}
		} else {
			task->state = INCREMENTAL_TASK_FAILED;
			++pool->terminal_count;
			atomic_store_explicit(&pool->cancelled, true,
				memory_order_relaxed);
		}
		if (atomic_load_explicit(&pool->cancelled, memory_order_relaxed))
			task_pool_cancel_pending(pool);
		else
			task_pool_fill_queue(pool);
		task_pool_broadcast(pool);
		task_pool_unlock(pool);
	}
}

#if defined(_WIN32)
static unsigned __stdcall
task_pool_worker_entry(void *argument)
{
	task_pool_worker(argument);
	return 0;
}
#else
static void *
task_pool_worker_entry(void *argument)
{
	task_pool_worker(argument);
	return NULL;
}
#endif

bool
incremental_task_pool_run(incremental_task_pool *pool,
	incremental_task_id *failed_task, size_t *cancelled_count)
{
	if (failed_task) *failed_task = SIZE_MAX;
	if (cancelled_count) *cancelled_count = 0;
	if (!pool || pool->run_started) return false;
	pool->run_started = true;
	if (!task_pool_acyclic(pool)) return false;
	for (size_t i = 0; i < pool->task_count; ++i) {
		struct incremental_task *task = &pool->tasks[i];
		task->remaining_prerequisites = task->prerequisite_count;
		task->state = task->remaining_prerequisites == 0
			? INCREMENTAL_TASK_READY : INCREMENTAL_TASK_WAITING;
	}
	task_pool_lock(pool);
	if (!atomic_load_explicit(&pool->cancelled, memory_order_relaxed))
		task_pool_fill_queue(pool);
	task_pool_unlock(pool);
	if (pool->task_count != 0 && !task_pool_all_terminal(pool)) {
		size_t workers = pool->workers < pool->task_count
			? pool->workers : pool->task_count;
		size_t started = 0;
#if defined(_WIN32)
		HANDLE *threads = workers > 1
			? xcalloc(workers - 1, sizeof(*threads)) : NULL;
		if (workers > 1 && threads) {
			for (; started + 1 < workers; ++started) {
				uintptr_t handle = _beginthreadex(NULL, 0,
					task_pool_worker_entry, pool, 0, NULL);
				if (!handle) break;
				threads[started] = (HANDLE)handle;
			}
		}
		task_pool_worker(pool);
		for (size_t i = 0; i < started; ++i) {
			(void)WaitForSingleObject(threads[i], INFINITE);
			(void)CloseHandle(threads[i]);
		}
		free(threads);
#else
		pthread_t *threads = workers > 1
			? xcalloc(workers - 1, sizeof(*threads)) : NULL;
		if (workers > 1 && threads) {
			for (; started + 1 < workers; ++started)
				if (pthread_create(&threads[started], NULL,
					task_pool_worker_entry, pool) != 0) break;
		}
		task_pool_worker(pool);
		for (size_t i = 0; i < started; ++i)
			(void)pthread_join(threads[i], NULL);
		free(threads);
#endif
	}
	bool succeeded = true;
	for (size_t i = 0; i < pool->task_count; ++i) {
		if (pool->tasks[i].state == INCREMENTAL_TASK_FAILED) {
			succeeded = false;
			if (failed_task && *failed_task == SIZE_MAX) *failed_task = i;
		}
	}
	if (cancelled_count) *cancelled_count = pool->cancelled_count;
	if (atomic_load_explicit(&pool->cancelled, memory_order_relaxed))
		succeeded = false;
	return succeeded;
}

void
incremental_task_pool_cancel(incremental_task_pool *pool)
{
	if (!pool) return;
	atomic_store_explicit(&pool->cancelled, true, memory_order_relaxed);
	task_pool_lock(pool);
	task_pool_broadcast(pool);
	task_pool_unlock(pool);
}

bool
incremental_task_cancelled(const incremental_task_context *context)
{
	return !context || !context->pool
		|| atomic_load_explicit(&context->pool->cancelled, memory_order_relaxed);
}

incremental_task_id
incremental_task_current_id(const incremental_task_context *context)
{
	return context ? context->task : SIZE_MAX;
}

void
incremental_task_pool_destroy(incremental_task_pool *pool)
{
	if (!pool) return;
	for (size_t i = 0; i < pool->task_count; ++i) {
		free(pool->tasks[i].prerequisites);
		free(pool->tasks[i].dependents);
	}
	free(pool->tasks);
	free(pool->ready_queue);
#if defined(_WIN32)
	DeleteCriticalSection(&pool->mutex);
#else
	(void)pthread_cond_destroy(&pool->condition);
	(void)pthread_mutex_destroy(&pool->mutex);
#endif
	free(pool);
}

struct parallel_bridge {
	incremental_parallel_fn function;
	void *userdata;
};

static bool
parallel_bridge_run(incremental_task_context *context, void *userdata)
{
	struct parallel_bridge *bridge = userdata;
	if (incremental_task_cancelled(context)) return true;
	return bridge->function(incremental_task_current_id(context), bridge->userdata);
}

bool
incremental_parallel_run(size_t count, size_t workers,
	incremental_parallel_fn function, void *userdata)
{
	if (!function) return false;
	if (count == 0) return true;
	struct parallel_bridge bridge = { .function = function, .userdata = userdata };
	incremental_task_pool *pool = incremental_task_pool_create(workers, 0, 0);
	if (!pool) return false;
	bool added = true;
	for (size_t i = 0; i < count; ++i)
		if (!incremental_task_pool_add(pool, 0, 0, parallel_bridge_run,
				&bridge, NULL)) {
			added = false;
			break;
		}
	bool succeeded = added && incremental_task_pool_run(pool, NULL, NULL);
	incremental_task_pool_destroy(pool);
	return succeeded;
}

static bool
write_u64(FILE *stream, uint64_t value)
{
	unsigned char bytes[8];
	for (size_t i = 0; i < sizeof(bytes); ++i) {
		bytes[i] = (unsigned char)(value & 0xffu);
		value >>= 8;
	}
	return fwrite(bytes, 1, sizeof(bytes), stream) == sizeof(bytes);
}

static bool
read_u64(FILE *stream, uint64_t *value)
{
	unsigned char bytes[8];
	if (fread(bytes, 1, sizeof(bytes), stream) != sizeof(bytes)) return false;
	*value = 0;
	for (size_t i = 0; i < sizeof(bytes); ++i)
		*value |= (uint64_t)bytes[i] << (i * 8);
	return true;
}

static bool
copy_bytes(FILE *input, FILE *output, uint64_t size)
{
	unsigned char buffer[8192];
	while (size) {
		size_t wanted = size < sizeof(buffer) ? (size_t)size : sizeof(buffer);
		size_t count = fread(buffer, 1, wanted, input);
		if (count != wanted) return false;
		if (output && fwrite(buffer, 1, count, output) != count) return false;
		size -= count;
	}
	return true;
}

static bool
stream_size(FILE *stream, uint64_t *size)
{
	if (fseek(stream, 0, SEEK_END) != 0) return false;
	long end = ftell(stream);
	if (end < 0 || fseek(stream, 0, SEEK_SET) != 0) return false;
	*size = (uint64_t)end;
	return true;
}

static bool
sha256_stream(FILE *stream, uint64_t size, incremental_fingerprint *result)
{
	struct sha256_state state;
	sha256_init(&state);
	unsigned char buffer[8192];
	while (size) {
		size_t wanted = size < sizeof(buffer) ? (size_t)size : sizeof(buffer);
		size_t count = fread(buffer, 1, wanted, stream);
		if (count != wanted) return false;
		sha256_update(&state, buffer, count);
		size -= count;
	}
	sha256_finish(&state, result);
	return true;
}

bool
incremental_query_cache_load(const char *path,
	const incremental_fingerprint *fingerprint, FILE *result_output)
{
	if (!path || !fingerprint || !result_output) return false;
	FILE *cache = fopen(path, "rb");
	if (!cache) return false;
	static const unsigned char magic[] = "VITTE-QUERY-CACHE\0\1";
	unsigned char header[sizeof(magic)];
	unsigned char stored[INCREMENTAL_FINGERPRINT_SIZE];
	unsigned char expected_payload[INCREMENTAL_FINGERPRINT_SIZE];
	uint64_t result_size = 0;
	bool ok = fread(header, 1, sizeof(header), cache) == sizeof(header)
		&& memcmp(header, magic, sizeof(magic)) == 0
		&& fread(stored, 1, sizeof(stored), cache) == sizeof(stored)
		&& memcmp(stored, fingerprint->bytes, sizeof(stored)) == 0
		&& fread(expected_payload, 1, sizeof(expected_payload), cache)
			== sizeof(expected_payload)
		&& read_u64(cache, &result_size) && result_size <= LONG_MAX;
	long data_start = ok ? ftell(cache) : -1;
	long cache_end = -1;
	if (ok && data_start >= 0 && fseek(cache, 0, SEEK_END) == 0)
		cache_end = ftell(cache);
	if (cache_end < data_start || (uint64_t)(cache_end - data_start) != result_size)
		ok = false;
	if (ok) {
		incremental_fingerprint actual_payload;
		ok = fseek(cache, data_start, SEEK_SET) == 0
			&& sha256_stream(cache, result_size, &actual_payload)
			&& memcmp(actual_payload.bytes, expected_payload,
				sizeof(expected_payload)) == 0
			&& fseek(cache, data_start, SEEK_SET) == 0
			&& copy_bytes(cache, result_output, result_size);
	}
	if (fclose(cache) != 0) ok = false;
	if (!ok) return false;
	incremental_cache_touch(path);
	return fflush(result_output) == 0
		&& fseek(result_output, 0, SEEK_SET) == 0;
}

bool
incremental_query_cache_publish(const char *path,
	const incremental_fingerprint *fingerprint, FILE *result_input)
{
	if (!path || !fingerprint || !result_input) return false;
	uint64_t result_size;
	if (!stream_size(result_input, &result_size) || result_size > LONG_MAX
			|| fseek(result_input, 0, SEEK_SET) != 0) return false;
	incremental_fingerprint payload;
	if (!sha256_stream(result_input, result_size, &payload)
			|| fseek(result_input, 0, SEEK_SET) != 0) return false;
	size_t path_size = strlen(path);
	if (path_size > SIZE_MAX - 48) return false;
	char *temporary = xcalloc(path_size + 48, 1);
	if (!temporary) return false;
	uint64_t sequence = atomic_fetch_add_explicit(&module_cache_sequence, 1,
		memory_order_relaxed);
#if defined(_WIN32)
	(void)snprintf(temporary, path_size + 48, "%s.tmp.%ld.%llu", path,
		(long)_getpid(), (unsigned long long)sequence);
#else
	(void)snprintf(temporary, path_size + 48, "%s.tmp.%ld.%llu", path,
		(long)getpid(), (unsigned long long)sequence);
#endif
	FILE *cache = fopen(temporary, "wb");
	if (!cache) { free(temporary); return false; }
	static const unsigned char magic[] = "VITTE-QUERY-CACHE\0\1";
	bool ok = fwrite(magic, 1, sizeof(magic), cache) == sizeof(magic)
		&& fwrite(fingerprint->bytes, 1, sizeof(fingerprint->bytes), cache)
			== sizeof(fingerprint->bytes)
		&& fwrite(payload.bytes, 1, sizeof(payload.bytes), cache)
			== sizeof(payload.bytes)
		&& write_u64(cache, result_size)
		&& copy_bytes(result_input, cache, result_size)
		&& fflush(cache) == 0;
	if (fclose(cache) != 0) ok = false;
	if (ok) {
#if defined(_WIN32)
		ok = MoveFileExA(temporary, path,
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
		ok = rename(temporary, path) == 0;
#endif
	}
	if (!ok) (void)remove(temporary);
	free(temporary);
	(void)fseek(result_input, 0, SEEK_SET);
	return ok;
}

bool
incremental_module_cache_load(const char *path,
	const incremental_fingerprint *fingerprint, FILE *object_output,
	FILE *bitcode_output)
{
	if (!path || !fingerprint || !object_output || !bitcode_output) return false;
	FILE *cache = fopen(path, "rb");
	if (!cache) return false;
	static const unsigned char magic[] = "VITTE-MODULE-CACHE\0\2";
	unsigned char header[sizeof(magic)];
	unsigned char stored[INCREMENTAL_FINGERPRINT_SIZE];
	unsigned char expected_payload[INCREMENTAL_FINGERPRINT_SIZE];
	uint64_t object_size = 0, bitcode_size = 0;
	bool ok = fread(header, 1, sizeof(header), cache) == sizeof(header)
		&& memcmp(header, magic, sizeof(magic)) == 0
		&& fread(stored, 1, sizeof(stored), cache) == sizeof(stored)
		&& memcmp(stored, fingerprint->bytes, sizeof(stored)) == 0
		&& fread(expected_payload, 1, sizeof(expected_payload), cache)
			== sizeof(expected_payload)
		&& read_u64(cache, &object_size) && read_u64(cache, &bitcode_size)
		&& object_size <= LONG_MAX && bitcode_size <= LONG_MAX;
	long data_start = ok ? ftell(cache) : -1;
	long cache_end = -1;
	if (ok && data_start >= 0 && fseek(cache, 0, SEEK_END) == 0)
		cache_end = ftell(cache);
	if (cache_end < data_start || object_size > UINT64_MAX - bitcode_size
			|| (uint64_t)(cache_end - data_start) != object_size + bitcode_size)
		ok = false;
	if (ok) {
		incremental_fingerprint actual_payload;
		ok = fseek(cache, data_start, SEEK_SET) == 0
			&& sha256_stream(cache, object_size + bitcode_size, &actual_payload)
			&& memcmp(actual_payload.bytes, expected_payload,
				sizeof(expected_payload)) == 0
			&& fseek(cache, data_start, SEEK_SET) == 0
			&& copy_bytes(cache, object_output, object_size)
			&& copy_bytes(cache, bitcode_output, bitcode_size);
	}
	if (fclose(cache) != 0) ok = false;
	if (!ok) {
		return false;
	}
	incremental_cache_touch(path);
	return fflush(object_output) == 0 && fflush(bitcode_output) == 0
		&& fseek(object_output, 0, SEEK_SET) == 0
		&& fseek(bitcode_output, 0, SEEK_SET) == 0;
}

bool
incremental_module_cache_publish(const char *path,
	const incremental_fingerprint *fingerprint, FILE *object_input,
	FILE *bitcode_input)
{
	if (!path || !fingerprint || !object_input || !bitcode_input) return false;
	uint64_t object_size, bitcode_size;
	if (!stream_size(object_input, &object_size)
			|| !stream_size(bitcode_input, &bitcode_size)) return false;
	if (object_size > UINT64_MAX - bitcode_size
			|| fseek(object_input, 0, SEEK_SET) != 0
			|| fseek(bitcode_input, 0, SEEK_SET) != 0) return false;
	struct sha256_state payload_state;
	incremental_fingerprint payload_fingerprint;
	sha256_init(&payload_state);
	unsigned char payload_buffer[8192];
	uint64_t remaining = object_size;
	while (remaining) {
		size_t wanted = remaining < sizeof(payload_buffer)
			? (size_t)remaining : sizeof(payload_buffer);
		size_t count = fread(payload_buffer, 1, wanted, object_input);
		if (count != wanted) return false;
		sha256_update(&payload_state, payload_buffer, count);
		remaining -= count;
	}
	remaining = bitcode_size;
	while (remaining) {
		size_t wanted = remaining < sizeof(payload_buffer)
			? (size_t)remaining : sizeof(payload_buffer);
		size_t count = fread(payload_buffer, 1, wanted, bitcode_input);
		if (count != wanted) return false;
		sha256_update(&payload_state, payload_buffer, count);
		remaining -= count;
	}
	sha256_finish(&payload_state, &payload_fingerprint);
	if (fseek(object_input, 0, SEEK_SET) != 0
			|| fseek(bitcode_input, 0, SEEK_SET) != 0) return false;
	size_t path_size = strlen(path);
	if (path_size > SIZE_MAX - 48) return false;
	char *temporary = xcalloc(path_size + 48, 1);
	if (!temporary) return false;
#if defined(_WIN32)
	uint64_t sequence = atomic_fetch_add_explicit(&module_cache_sequence, 1,
		memory_order_relaxed);
	(void)snprintf(temporary, path_size + 48, "%s.tmp.%ld.%llu", path,
		(long)_getpid(), (unsigned long long)sequence);
#else
	uint64_t sequence = atomic_fetch_add_explicit(&module_cache_sequence, 1,
		memory_order_relaxed);
	(void)snprintf(temporary, path_size + 48, "%s.tmp.%ld.%llu", path,
		(long)getpid(), (unsigned long long)sequence);
#endif
	FILE *cache = fopen(temporary, "wb");
	if (!cache) { free(temporary); return false; }
	static const unsigned char magic[] = "VITTE-MODULE-CACHE\0\2";
	bool ok = fwrite(magic, 1, sizeof(magic), cache) == sizeof(magic)
		&& fwrite(fingerprint->bytes, 1, sizeof(fingerprint->bytes), cache)
			== sizeof(fingerprint->bytes)
		&& fwrite(payload_fingerprint.bytes, 1,
			sizeof(payload_fingerprint.bytes), cache)
			== sizeof(payload_fingerprint.bytes)
		&& write_u64(cache, object_size) && write_u64(cache, bitcode_size)
		&& copy_bytes(object_input, cache, object_size)
		&& copy_bytes(bitcode_input, cache, bitcode_size)
		&& fflush(cache) == 0;
	if (fclose(cache) != 0) ok = false;
	if (ok) {
#if defined(_WIN32)
		ok = MoveFileExA(temporary, path,
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
		ok = rename(temporary, path) == 0;
#endif
	}
	if (!ok) (void)remove(temporary);
	free(temporary);
	(void)fseek(object_input, 0, SEEK_SET);
	(void)fseek(bitcode_input, 0, SEEK_SET);
	return ok;
}

static int
compare_paths(const void *left, const void *right)
{
	const char *const *a = left;
	const char *const *b = right;
	return strcmp(*a, *b);
}

static void
set_error(char *error, size_t error_size, const char *message,
	const char *path)
{
	if (!error || error_size == 0) return;
	(void)snprintf(error, error_size, message, path ? path : "(unknown)");
}

bool
incremental_snapshot_write(FILE *stream, const void *configuration,
	size_t configuration_size, const char *const *source_paths,
	size_t source_count, char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!stream || (configuration_size && !configuration)
			|| (source_count && !source_paths)) {
		set_error(error, error_size, "invalid incremental snapshot input: %s",
			NULL);
		return false;
	}
	if (source_count > SIZE_MAX / sizeof(const char *)) {
		set_error(error, error_size, "too many incremental input files: %s",
			NULL);
		return false;
	}
	const char **sorted = source_count
		? xcalloc(source_count, sizeof(*sorted)) : NULL;
	if (source_count && !sorted) {
		set_error(error, error_size, "cannot allocate incremental source list: %s",
			NULL);
		return false;
	}
	for (size_t i = 0; i < source_count; ++i) {
		if (!source_paths[i] || source_paths[i][0] == '\0') {
			free(sorted);
			set_error(error, error_size, "invalid incremental source path: %s",
				NULL);
			return false;
		}
		sorted[i] = source_paths[i];
	}
	if (source_count > 1)
		qsort(sorted, source_count, sizeof(*sorted), compare_paths);
	size_t unique_count = 0;
	for (size_t i = 0; i < source_count; ++i) {
		if (i == 0 || strcmp(sorted[i], sorted[i - 1]) != 0)
			++unique_count;
	}
	static const unsigned char magic[] = "VITTE-ARTIFACT-CACHE\0\1";
	bool ok = fwrite(magic, 1, sizeof(magic), stream) == sizeof(magic)
		&& write_u64(stream, (uint64_t)configuration_size)
		&& (!configuration_size
			|| fwrite(configuration, 1, configuration_size, stream) == configuration_size)
		&& write_u64(stream, (uint64_t)unique_count);
	for (size_t i = 0; i < source_count && ok; ++i) {
		if (i > 0 && strcmp(sorted[i], sorted[i - 1]) == 0) continue;
		const char *path = sorted[i];
		size_t path_size = strlen(path);
		if (!write_u64(stream, (uint64_t)path_size)
				|| fwrite(path, 1, path_size, stream) != path_size) {
			ok = false;
			break;
		}
		FILE *source = fopen(path, "rb");
		if (!source) {
			set_error(error, error_size,
				"cannot read incremental input file '%s'", path);
			ok = false;
			break;
		}
		if (fseek(source, 0, SEEK_END) != 0) {
			set_error(error, error_size,
				"cannot seek incremental input file '%s'", path);
			(void)fclose(source);
			ok = false;
			break;
		}
		long end = ftell(source);
		if (end < 0 || fseek(source, 0, SEEK_SET) != 0) {
			set_error(error, error_size,
				"cannot measure incremental input file '%s'", path);
			(void)fclose(source);
			ok = false;
			break;
		}
		uint64_t remaining = (uint64_t)end;
		if (!write_u64(stream, remaining)) ok = false;
		unsigned char buffer[8192];
		while (ok && remaining != 0) {
			size_t wanted = remaining < sizeof(buffer)
				? (size_t)remaining : sizeof(buffer);
			size_t count = fread(buffer, 1, wanted, source);
			if (count != wanted || fwrite(buffer, 1, count, stream) != count) {
				set_error(error, error_size,
					"cannot snapshot incremental input file '%s'", path);
				ok = false;
				break;
			}
			remaining -= count;
		}
		if (ok && fgetc(source) != EOF) {
			set_error(error, error_size,
				"incremental input changed while being read: '%s'", path);
			ok = false;
		}
		if (ferror(source) && ok) {
			set_error(error, error_size,
				"cannot finish snapshot of incremental input file '%s'", path);
			ok = false;
		}
		if (fclose(source) != 0 && ok) {
			set_error(error, error_size,
				"cannot close incremental input file '%s'", path);
			ok = false;
		}
	}
	free(sorted);
	if (!ok && (!error || !error[0]))
		set_error(error, error_size, "cannot write incremental snapshot: %s",
			"stream");
	if (ok && fflush(stream) != 0) {
		set_error(error, error_size, "cannot flush incremental snapshot: %s",
			"stream");
		ok = false;
	}
	return ok;
}

static char *
cache_join_path(const char *directory, const char *name)
{
	size_t directory_size = strlen(directory), name_size = strlen(name);
	bool separator = directory_size > 0 && directory[directory_size - 1] != '/'
		&& directory[directory_size - 1] != '\\';
	if (directory_size > SIZE_MAX - name_size - (separator ? 2 : 1)) return NULL;
	size_t size = directory_size + name_size + (separator ? 2 : 1);
	char *path = xcalloc(size, 1);
	memcpy(path, directory, directory_size);
	if (separator) path[directory_size++] = '/';
	memcpy(path + directory_size, name, name_size + 1);
	return path;
}

struct cache_maintenance_lock {
#if defined(_WIN32)
	HANDLE handle;
	OVERLAPPED overlapped;
#else
	int descriptor;
#endif
};

static bool
cache_lock_acquire(const char *directory, struct cache_maintenance_lock *lock)
{
	char *path = cache_join_path(directory, ".vitte-cache.lock");
	if (!path) return false;
#if defined(_WIN32)
	lock->handle = CreateFileA(path, GENERIC_READ | GENERIC_WRITE,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
		FILE_ATTRIBUTE_NORMAL, NULL);
	free(path);
	if (lock->handle == INVALID_HANDLE_VALUE) return false;
	memset(&lock->overlapped, 0, sizeof(lock->overlapped));
	if (!LockFileEx(lock->handle, LOCKFILE_EXCLUSIVE_LOCK, 0,
		MAXDWORD, MAXDWORD, &lock->overlapped)) {
		CloseHandle(lock->handle);
		return false;
	}
#else
	lock->descriptor = open(path, O_CREAT | O_RDWR, 0600);
	free(path);
	if (lock->descriptor < 0) return false;
	struct flock request = {
		.l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 0,
	};
	if (fcntl(lock->descriptor, F_SETLKW, &request) != 0) {
		(void)close(lock->descriptor);
		return false;
	}
#endif
	return true;
}

static void
cache_lock_release(struct cache_maintenance_lock *lock)
{
#if defined(_WIN32)
	(void)UnlockFileEx(lock->handle, 0, MAXDWORD, MAXDWORD, &lock->overlapped);
	(void)CloseHandle(lock->handle);
#else
	struct flock request = {
		.l_type = F_UNLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 0,
	};
	(void)fcntl(lock->descriptor, F_SETLK, &request);
	(void)close(lock->descriptor);
#endif
}

struct cache_scan_state {
	incremental_cache_stats stats;
	char *oldest_path;
	uint64_t oldest_time;
	bool found_oldest;
	bool failed;
};

static bool
cache_is_temporary(const char *name)
{
	return strstr(name, ".tmp.") != NULL || strcmp(name, ".vitte-cache.lock") == 0;
}

static void
cache_scan_file(struct cache_scan_state *scan, const char *path,
	uint64_t size, uint64_t modified, const char *name)
{
	if (cache_is_temporary(name)) return;
	if (scan->stats.total_bytes > UINT64_MAX - size
			|| scan->stats.entry_count == UINT64_MAX) {
		scan->failed = true;
		return;
	}
	scan->stats.total_bytes += size;
	++scan->stats.entry_count;
	if (scan->found_oldest && modified >= scan->oldest_time) return;
	char *copy = xstrdup(path);
	if (!copy) { scan->failed = true; return; }
	free(scan->oldest_path);
	scan->oldest_path = copy;
	scan->oldest_time = modified;
	scan->found_oldest = true;
}

#if !defined(_WIN32)
static uint64_t
cache_file_access_order(const struct stat *status)
{
	if (status->st_mtime < 0) return 0;
	return (uint64_t)status->st_mtime;
}
#endif

static void
cache_scan_directory(struct cache_scan_state *scan, const char *directory)
{
#if defined(_WIN32)
	char *pattern = cache_join_path(directory, "*");
	if (!pattern) { scan->failed = true; return; }
	WIN32_FIND_DATAA data;
	HANDLE search = FindFirstFileA(pattern, &data);
	free(pattern);
	if (search == INVALID_HANDLE_VALUE) { scan->failed = true; return; }
	do {
		if (strcmp(data.cFileName, ".") == 0
				|| strcmp(data.cFileName, "..") == 0) continue;
		char *path = cache_join_path(directory, data.cFileName);
		if (!path) { scan->failed = true; break; }
		if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				&& !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
			cache_scan_directory(scan, path);
		} else if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
			ULARGE_INTEGER modified;
			modified.LowPart = data.ftLastWriteTime.dwLowDateTime;
			modified.HighPart = data.ftLastWriteTime.dwHighDateTime;
			ULARGE_INTEGER size;
			size.LowPart = data.nFileSizeLow;
			size.HighPart = data.nFileSizeHigh;
			cache_scan_file(scan, path, size.QuadPart, modified.QuadPart,
				data.cFileName);
		}
		free(path);
	} while (FindNextFileA(search, &data));
	(void)FindClose(search);
#else
	DIR *stream = opendir(directory);
	if (!stream) { scan->failed = true; return; }
	struct dirent *entry;
	while ((entry = readdir(stream)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0
				|| strcmp(entry->d_name, "..") == 0) continue;
		char *path = cache_join_path(directory, entry->d_name);
		if (!path) { scan->failed = true; break; }
		struct stat status;
		if (lstat(path, &status) != 0) {
			free(path);
			scan->failed = true;
			break;
		}
		if (S_ISDIR(status.st_mode))
			cache_scan_directory(scan, path);
		else if (S_ISREG(status.st_mode))
			cache_scan_file(scan, path, (uint64_t)status.st_size,
				cache_file_access_order(&status), entry->d_name);
		free(path);
		if (scan->failed) break;
	}
	if (closedir(stream) != 0) scan->failed = true;
#endif
}

static bool
cache_scan(const char *directory, struct cache_scan_state *scan)
{
	memset(scan, 0, sizeof(*scan));
	struct stat status;
	if (stat(directory, &status) != 0 || !S_ISDIR(status.st_mode)) return false;
	cache_scan_directory(scan, directory);
	return !scan->failed;
}

static bool
cache_cleanup_stale_temps(const char *directory)
{
#if defined(_WIN32)
	FILETIME current_filetime;
	GetSystemTimeAsFileTime(&current_filetime);
	ULARGE_INTEGER current;
	current.LowPart = current_filetime.dwLowDateTime;
	current.HighPart = current_filetime.dwHighDateTime;
	const uint64_t stale_age = 86400ull * 10000000ull;
	char *pattern = cache_join_path(directory, "*");
	if (!pattern) return false;
	WIN32_FIND_DATAA data;
	HANDLE search = FindFirstFileA(pattern, &data);
	free(pattern);
	if (search == INVALID_HANDLE_VALUE) return false;
	bool ok = true;
	do {
		if (strcmp(data.cFileName, ".") == 0
				|| strcmp(data.cFileName, "..") == 0) continue;
		char *path = cache_join_path(directory, data.cFileName);
		if (!path) { ok = false; break; }
		if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				&& !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
			ok = cache_cleanup_stale_temps(path);
		} else if (strstr(data.cFileName, ".tmp.") != NULL) {
			ULARGE_INTEGER modified;
			modified.LowPart = data.ftLastWriteTime.dwLowDateTime;
			modified.HighPart = data.ftLastWriteTime.dwHighDateTime;
			if (current.QuadPart > modified.QuadPart
					&& current.QuadPart - modified.QuadPart > stale_age)
				ok = DeleteFileA(path) != 0;
		}
		free(path);
		if (!ok) break;
	} while (FindNextFileA(search, &data));
	(void)FindClose(search);
	return ok;
#else
	DIR *stream = opendir(directory);
	if (!stream) return false;
	bool ok = true;
	time_t now = time(NULL);
	struct dirent *entry;
	while ((entry = readdir(stream)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0
				|| strcmp(entry->d_name, "..") == 0) continue;
		char *path = cache_join_path(directory, entry->d_name);
		if (!path) { ok = false; break; }
		struct stat status;
		if (lstat(path, &status) != 0) ok = false;
		else if (S_ISDIR(status.st_mode))
			ok = cache_cleanup_stale_temps(path);
		else if (strstr(entry->d_name, ".tmp.") != NULL
				&& now > status.st_mtime
				&& now - status.st_mtime > 86400)
			ok = unlink(path) == 0;
		free(path);
		if (!ok) break;
	}
	if (closedir(stream) != 0) ok = false;
	return ok;
#endif
}

static bool
cache_remove_tree(const char *directory, bool preserve_lock)
{
#if defined(_WIN32)
	char *pattern = cache_join_path(directory, "*");
	if (!pattern) return false;
	WIN32_FIND_DATAA data;
	HANDLE search = FindFirstFileA(pattern, &data);
	free(pattern);
	if (search == INVALID_HANDLE_VALUE) return false;
	bool ok = true;
	do {
		if (strcmp(data.cFileName, ".") == 0
				|| strcmp(data.cFileName, "..") == 0
				|| (preserve_lock && strcmp(data.cFileName,
					".vitte-cache.lock") == 0)) continue;
		char *path = cache_join_path(directory, data.cFileName);
		if (!path) { ok = false; break; }
		if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				&& !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
			ok = cache_remove_tree(path, false)
				&& RemoveDirectoryA(path) != 0;
		else
			ok = DeleteFileA(path) != 0;
		free(path);
		if (!ok) break;
	} while (FindNextFileA(search, &data));
	(void)FindClose(search);
	return ok;
#else
	DIR *stream = opendir(directory);
	if (!stream) return false;
	bool ok = true;
	struct dirent *entry;
	while ((entry = readdir(stream)) != NULL) {
		if (strcmp(entry->d_name, ".") == 0
				|| strcmp(entry->d_name, "..") == 0
				|| (preserve_lock && strcmp(entry->d_name,
					".vitte-cache.lock") == 0)) continue;
		char *path = cache_join_path(directory, entry->d_name);
		if (!path) { ok = false; break; }
		struct stat status;
		if (lstat(path, &status) != 0) ok = false;
		else if (S_ISDIR(status.st_mode))
			ok = cache_remove_tree(path, false) && rmdir(path) == 0;
		else
			ok = unlink(path) == 0;
		free(path);
		if (!ok) break;
	}
	if (closedir(stream) != 0) ok = false;
	return ok;
#endif
}

void
incremental_cache_touch(const char *path)
{
#if defined(_WIN32)
	HANDLE file = CreateFileA(path, FILE_WRITE_ATTRIBUTES,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE) return;
	FILETIME now;
	GetSystemTimeAsFileTime(&now);
	(void)SetFileTime(file, NULL, NULL, &now);
	(void)CloseHandle(file);
#else
	(void)utime(path, NULL);
#endif
}

bool
incremental_cache_status(const char *directory, incremental_cache_stats *stats,
	char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!directory || !stats) {
		set_error(error, error_size, "invalid cache directory: %s", NULL);
		return false;
	}
	struct cache_maintenance_lock lock;
	if (!cache_lock_acquire(directory, &lock)) {
		set_error(error, error_size, "cannot lock cache directory '%s'", directory);
		return false;
	}
	struct cache_scan_state scan;
	bool ok = cache_scan(directory, &scan);
	if (ok) {
		*stats = scan.stats;
		stats->disk_limit_bytes = incremental_cache_disk_limit();
		stats->memory_limit_bytes = incremental_cache_memory_limit();
	} else {
		set_error(error, error_size, "cannot inspect cache directory '%s'", directory);
	}
	free(scan.oldest_path);
	cache_lock_release(&lock);
	return ok;
}

bool
incremental_cache_prune(const char *directory, uint64_t max_disk_bytes,
	incremental_cache_stats *stats, char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!directory) {
		set_error(error, error_size, "invalid cache directory: %s", NULL);
		return false;
	}
	struct cache_maintenance_lock lock;
	if (!cache_lock_acquire(directory, &lock)) {
		set_error(error, error_size, "cannot lock cache directory '%s'", directory);
		return false;
	}
	incremental_cache_stats result = {0};
	bool ok = cache_cleanup_stale_temps(directory);
	for (;;) {
		struct cache_scan_state scan;
		if (!cache_scan(directory, &scan)) {
			free(scan.oldest_path);
			ok = false;
			break;
		}
		result.entry_count = scan.stats.entry_count;
		result.total_bytes = scan.stats.total_bytes;
		if (result.total_bytes <= max_disk_bytes || !scan.found_oldest) {
			free(scan.oldest_path);
			break;
		}
		if (remove(scan.oldest_path) != 0) {
			set_error(error, error_size, "cannot evict cache entry '%s'",
				scan.oldest_path);
			free(scan.oldest_path);
			ok = false;
			break;
		}
		++result.evicted_count;
		free(scan.oldest_path);
	}
	if (ok) {
		result.disk_limit_bytes = max_disk_bytes;
		result.memory_limit_bytes = incremental_cache_memory_limit();
		if (stats) *stats = result;
	} else if (!error || !error[0]) {
		set_error(error, error_size, "cannot prune cache directory '%s'", directory);
	}
	cache_lock_release(&lock);
	return ok;
}

bool
incremental_cache_clean(const char *directory, char *error, size_t error_size)
{
	if (error && error_size) error[0] = '\0';
	if (!directory) {
		set_error(error, error_size, "invalid cache directory: %s", NULL);
		return false;
	}
	struct cache_maintenance_lock lock;
	if (!cache_lock_acquire(directory, &lock)) {
		set_error(error, error_size, "cannot lock cache directory '%s'", directory);
		return false;
	}
	bool ok = cache_remove_tree(directory, true);
	if (!ok)
		set_error(error, error_size, "cannot clean cache directory '%s'", directory);
	cache_lock_release(&lock);
	return ok;
}
