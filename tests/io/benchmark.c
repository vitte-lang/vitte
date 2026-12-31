// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include "vitte.h"

#define ITERATIONS UINT64_C(200000)
#define ROUNDS 3

void vitte_io_benchmark_reset(void);
uint64_t vitte_io_benchmark_reads(void);
uint64_t vitte_io_benchmark_writes(void);

static const uint64_t buffer_sizes[] = {256, 1024, 4096, 8192, 65536};

struct measurement {
	uint64_t elapsed_ns;
	uint64_t system_calls;
};

static uint64_t
now_ns(void)
{
	struct timespec value;
	if (clock_gettime(CLOCK_MONOTONIC, &value) != 0) {
		perror("clock_gettime");
		exit(EXIT_FAILURE);
	}
	return (uint64_t)value.tv_sec * UINT64_C(1000000000)
		+ (uint64_t)value.tv_nsec;
}

static struct measurement
measure_write(int descriptor, uint64_t capacity)
{
	unsigned char local_buffer[1];
	unsigned char *buffer = capacity ? malloc((size_t)capacity) : local_buffer;
	if (!buffer) {
		perror("malloc write buffer");
		exit(EXIT_FAILURE);
	}
	const unsigned char byte = 0x5a;
	uint64_t length = 0;
	vitte_io_benchmark_reset();
	uint64_t start = now_ns();
	if (capacity == 0) {
		for (uint64_t i = 0; i < ITERATIONS; ++i) {
			if (vitte_io_write_all(descriptor, &byte, 1) != 1) {
				perror("direct write");
				exit(EXIT_FAILURE);
			}
		}
	} else {
		for (uint64_t i = 0; i < ITERATIONS; ++i) {
			if (vitte_io_buffered_write(descriptor, buffer, capacity,
					&length, &byte, 1) != 1) {
				perror("buffered write");
				exit(EXIT_FAILURE);
			}
		}
		if (vitte_io_buffered_flush(descriptor, buffer, &length) != 0) {
			perror("buffered flush");
			exit(EXIT_FAILURE);
		}
	}
	struct measurement result = {
		.elapsed_ns = now_ns() - start,
		.system_calls = vitte_io_benchmark_writes(),
	};
	if (capacity) free(buffer);
	return result;
}

static struct measurement
measure_read(int descriptor, uint64_t capacity)
{
	unsigned char local_buffer[1];
	unsigned char *buffer = capacity ? malloc((size_t)capacity) : local_buffer;
	if (!buffer) {
		perror("malloc read buffer");
		exit(EXIT_FAILURE);
	}
	uint64_t position = 0;
	uint64_t available = 0;
	vitte_io_benchmark_reset();
	uint64_t start = now_ns();
	if (capacity == 0) {
		for (uint64_t i = 0; i < ITERATIONS; ++i) {
			unsigned char byte;
			if (vitte_io_read(descriptor, &byte, 1) != 1) {
				perror("direct read");
				exit(EXIT_FAILURE);
			}
		}
	} else {
		for (uint64_t i = 0; i < ITERATIONS; ++i) {
			if (vitte_io_buffered_read_byte(descriptor, buffer, capacity,
					&position, &available) < 0) {
				perror("buffered read");
				exit(EXIT_FAILURE);
			}
		}
	}
	struct measurement result = {
		.elapsed_ns = now_ns() - start,
		.system_calls = vitte_io_benchmark_reads(),
	};
	if (capacity) free(buffer);
	return result;
}

static void
sort_measurements(struct measurement samples[ROUNDS])
{
	for (size_t i = 0; i < ROUNDS; ++i) {
		for (size_t j = i + 1; j < ROUNDS; ++j) {
			if (samples[j].elapsed_ns < samples[i].elapsed_ns) {
				struct measurement temporary = samples[i];
				samples[i] = samples[j];
				samples[j] = temporary;
			}
		}
	}
}

static void
report(const char *operation, const char *mode, uint64_t capacity,
	struct measurement sample)
{
	double seconds = (double)sample.elapsed_ns / 1000000000.0;
	printf("operation=%s mode=%s bytes=%" PRIu64
		" buffer_bytes=%" PRIu64 " median_ns=%" PRIu64
		" bytes_per_second=%.0f mean_ns_per_byte=%.2f"
		" system_calls_per_run=%" PRIu64 "\n",
		operation, mode, ITERATIONS, capacity, sample.elapsed_ns,
		(double)ITERATIONS / seconds, (double)sample.elapsed_ns / ITERATIONS,
		sample.system_calls);
}

static void
run_case(const char *operation, uint64_t capacity, int descriptor,
	struct measurement (*measure)(int, uint64_t))
{
	struct measurement samples[ROUNDS];
	for (size_t round = 0; round < ROUNDS; ++round) {
		samples[round] = measure(descriptor, capacity);
	}
	struct measurement calls = samples[0];
	sort_measurements(samples);
	struct measurement median = samples[ROUNDS / 2];
	median.system_calls = calls.system_calls;
	report(operation, capacity ? "buffered" : "direct", capacity, median);
}

int
main(void)
{
	int sink = open("/dev/null", O_WRONLY);
	int source = open("/dev/zero", O_RDONLY);
	if (sink < 0 || source < 0) {
		perror("open benchmark devices");
		return EXIT_FAILURE;
	}
	printf("sink=/dev/null source=/dev/zero iterations=%" PRIu64
		" rounds=%d\n", ITERATIONS, ROUNDS);
	for (size_t index = 0;
			index < sizeof(buffer_sizes) / sizeof(buffer_sizes[0]); ++index) {
		run_case("write", buffer_sizes[index], sink, measure_write);
		run_case("read", buffer_sizes[index], source, measure_read);
	}
	run_case("write", 0, sink, measure_write);
	run_case("read", 0, source, measure_read);
	if (close(sink) != 0 || close(source) != 0) {
		perror("close benchmark descriptors");
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}
