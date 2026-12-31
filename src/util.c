// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "compat/windows.h"

#ifdef _WIN32
#define VITTE_GETLINE vitte_getline
#else
#define VITTE_GETLINE getline
#endif

#include <sys/stat.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "util.h"
#include "diagnostic.h"
// Remove safety macros:
#undef malloc
#undef calloc
#undef realloc
#undef strdup

const char **sources;
const char **full_sources;
size_t nsources;
static size_t source_capacity;

void
source_registry_set_capacity(size_t capacity)
{
	source_capacity = capacity;
}

int
source_registry_add(const char *path)
{
	for (size_t i = 1; i <= nsources; ++i) {
		if (full_sources[i] && strcmp(full_sources[i], path) == 0) {
			return (int)i;
		}
	}
	if (nsources >= (size_t)INT_MAX) abort();
	if (nsources + 1 >= source_capacity) {
		size_t capacity = source_capacity ? source_capacity : 8;
		while (capacity <= nsources + 1) {
			if (capacity > SIZE_MAX / 2 / sizeof(*sources)) abort();
			capacity *= 2;
		}
		sources = xrealloc((void *)sources, capacity * sizeof(*sources));
	full_sources = xrealloc((void *)full_sources,
			capacity * sizeof(*full_sources));
		source_capacity = capacity;
	}
	++nsources;
	((const char **)sources)[nsources] = xstrdup(path);
	((const char **)full_sources)[nsources] = xstrdup(path);
	return (int)nsources;
}

uint32_t
fnv1a(uint32_t hash, unsigned char c)
{
	return (hash ^ c) * 16777619;
}

uint32_t
fnv1a_u32(uint32_t hash, uint32_t u32)
{
	hash = fnv1a(hash, (u32) & 0xFF);
	hash = fnv1a(hash, (u32 >> 8) & 0xFF);
	hash = fnv1a(hash, (u32 >> 16) & 0xFF);
	hash = fnv1a(hash, (u32 >> 24) & 0xFF);
	return hash;
}

uint32_t
fnv1a_u64(uint32_t hash, uint64_t u64)
{
	hash = fnv1a(hash, (u64) & 0xFF);
	hash = fnv1a(hash, (u64 >> 8) & 0xFF);
	hash = fnv1a(hash, (u64 >> 16) & 0xFF);
	hash = fnv1a(hash, (u64 >> 24) & 0xFF);
	hash = fnv1a(hash, (u64 >> 32) & 0xFF);
	hash = fnv1a(hash, (u64 >> 40) & 0xFF);
	hash = fnv1a(hash, (u64 >> 48) & 0xFF);
	hash = fnv1a(hash, (u64 >> 56) & 0xFF);
	return hash;
}

uint32_t
fnv1a_size(uint32_t hash, size_t sz)
{
	for (size_t i = 0; i < sizeof(sz); i++) {
		hash = fnv1a(hash, sz & 0xFF);
		sz >>= 8;
	}
	return hash;
}

uint32_t
fnv1a_s(uint32_t hash, const char *str)
{
	unsigned char c;
	while ((c = *str++)) {
		hash = fnv1a(hash, c);
	}
	return hash;
}

int
xfprintf(FILE *restrict f, const char *restrict fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = xvfprintf(f, fmt, ap);
	va_end(ap);
	return n;
}

int
xvfprintf(FILE *restrict f, const char *restrict fmt, va_list ap)
{
	int n = vfprintf(f, fmt, ap);
	if (f != stderr && n < 0) {
		perror("fprintf");
		exit(EXIT_ABNORMAL);
	}
	return n;
}

void *
xcalloc(size_t n, size_t s)
{
	void *p = calloc(n, s);
	if (!p && s) {
		abort();
	}
	return p;
}

void *
xrealloc(void *p, size_t s)
{
	p = realloc(p, s);
	if (!p && s) {
		abort();
	}
	return p;
}

char *
xstrdup(const char *s)
{
	char *ret = strdup(s);
	if (!ret) {
		abort();
	}
	return ret;
}

char *
gen_name(int *id, const char *fmt)
{
	int n = snprintf(NULL, 0, fmt, *id);
	char *str = xcalloc(1, n + 1);
	snprintf(str, n + 1, fmt, *id);
	++*id;
	return str;
}

void
append_buffer(char **buf, size_t *restrict ln, size_t *restrict cap,
		const char *b, size_t sz)
{
	if (*ln + sz >= *cap) {
		*cap += *ln + sz + 1;
		*buf = xrealloc(*buf, *cap);
	}
	memcpy(*buf + *ln, b, sz);
	*ln += sz;
	(*buf)[*ln] = '\0';
}

void
errline(struct location loc)
{
	if (!full_sources || loc.file < 0 || loc.lineno < 1 || loc.colno < 1) {
		return;
	}
	const char *path = full_sources[loc.file];
	if (!path) return;
	struct stat filestat;
	if (stat(path, &filestat) == -1 || !S_ISREG(filestat.st_mode)) {
		return;
	}

	FILE *src = fopen(path, "r");
	if (!src) {
		return;
	}
	char *line = NULL;
	size_t sz = 0;
	ssize_t len;
	int n = 0;
	while (n < loc.lineno) {
		if ((len = VITTE_GETLINE(&line, &sz, src)) == -1) {
			fclose(src);
			free(line);
			return;
		}
		n += 1;
	}
	if (line) {
		bool color = diagnostic_color_enabled();
		xfprintf(stderr, "\n");
		int lineno_width = xfprintf(stderr, "%d", loc.lineno);
		xfprintf(stderr, " |\t%s%s%*c |\t%*c",
				line, line[len - 1] == '\n' ? "" : "\n",
				lineno_width, ' ', loc.colno - 1, ' ');
		if (color) {
			xfprintf(stderr, "\x1b[31m^\x1b[0m\n\n");
		} else {
			xfprintf(stderr, "^\n\n");
		}
		free(line);
	}
	fclose(src);
}
