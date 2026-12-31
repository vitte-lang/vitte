// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#include "compat/windows.h"

#ifdef _WIN32
#define VITTE_LSTAT vitte_lstat
#else
#define VITTE_LSTAT lstat
#endif

#include <stdint.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "check.h"
#include "identifier.h"
#include "lex.h"
#include "mod.h"
#include "profile_metrics.h"
#include "parse.h"
#include "scope.h"
#include "util.h"
#include "vfs.h"

static char *
path_in_root(const char *root, size_t rootlen, const char *module,
	const char *suffix)
{
	size_t len = rootlen + (rootlen && root[rootlen - 1] != '/' ? 1 : 0)
		+ strlen(module) + strlen(suffix) + 1;
	char *path = xcalloc(len, 1);
	if (rootlen) {
		memcpy(path, root, rootlen);
		if (root[rootlen - 1] != '/') {
			path[rootlen++] = '/';
		}
	}
	strcpy(path + rootlen, module);
	strcat(path, suffix);
	return path;
}

static FILE *
open_candidate(const char *root, size_t rootlen, const char *module,
	const char *suffix, char **outpath, bool *masked)
{
	char *path = path_in_root(root, rootlen, module, suffix);
	FILE *file = vfs_compiler_open_path(path, masked);
	if (file) {
		char *canonical = vfs_path_canonicalize(path);
		*outpath = canonical ? canonical : path;
		if (canonical) free(path);
	} else if (masked && *masked) {
		char *canonical = vfs_path_canonicalize(path);
		*outpath = canonical ? canonical : path;
		if (canonical) free(path);
	} else {
		free(path);
	}
	return file;
}

static bool
module_filename(const char *name, size_t *module_len)
{
	size_t len = strlen(name);
	if (len <= 5 || strcmp(name + len - 5, ".vitl") != 0 || name[0] == '.') {
		return false;
	}
	len -= 5;
	if (!((name[0] >= 'A' && name[0] <= 'Z') ||
		(name[0] >= 'a' && name[0] <= 'z') || name[0] == '_')) {
		return false;
	}
	for (size_t i = 1; i < len; ++i) {
		if (!((name[i] >= 'A' && name[i] <= 'Z') ||
			(name[i] >= 'a' && name[i] <= 'z') ||
			(name[i] >= '0' && name[i] <= '9') || name[i] == '_')) {
			return false;
		}
	}
	*module_len = len;
	return true;
}

static bool
directory_has_modules(const char *path)
{
	DIR *dir = opendir(path);
	if (!dir) return false;
	struct dirent *entry;
	bool found = false;
	while ((entry = readdir(dir))) {
		size_t module_len;
		if (!module_filename(entry->d_name, &module_len)) continue;
		char *file = path_in_root(path, strlen(path), entry->d_name, "");
		struct stat st;
		found = VITTE_LSTAT(file, &st) == 0 && S_ISREG(st.st_mode);
		free(file);
		if (found) break;
	}
	closedir(dir);
	return found;
}

static FILE *
open_module_candidate(const char *root, size_t rootlen,
	const char *module, char **outpath, bool *is_package,
	char **package_root)
{
	*is_package = false;
	*package_root = NULL;
	bool masked = false;
	FILE *file = open_candidate(root, rootlen, module, ".vitl", outpath,
		&masked);
	if (file || masked) {
		return file;
	}
	file = open_candidate(root, rootlen, module, "/mod.vitl", outpath,
		&masked);
	if (file || masked) {
		return file;
	}
	const char *basename = strrchr(module, '/');
	basename = basename ? basename + 1 : module;
	size_t len = strlen(module) + strlen(basename) + 2;
	char *entry = xcalloc(len, 1);
	snprintf(entry, len, "%s/%s", module, basename);
	file = open_candidate(root, rootlen, entry, ".vitl", outpath, &masked);
	free(entry);
	if (file || masked) return file;

	char *directory = path_in_root(root, rootlen, module, "");
	struct stat st;
	if (stat(directory, &st) == 0 && S_ISDIR(st.st_mode) &&
		directory_has_modules(directory)) {
		*outpath = directory;
		*is_package = true;
		if (rootlen) {
			*package_root = xcalloc(rootlen + 1, 1);
			memcpy(*package_root, root, rootlen);
		} else {
			*package_root = xstrdup(".");
		}
		return NULL;
	}
	free(directory);
	return NULL;
}

static FILE *
open_relative_module(const char *source_path, const char *module,
	char **outpath, bool *is_package, char **package_root)
{
	if (!source_path || source_path[0] == '<') {
		return NULL;
	}
	const char *slash = strrchr(source_path, '/');
	const char *root = ".";
	size_t rootlen = 1;
	if (slash) {
		root = source_path;
		rootlen = slash == source_path ? 1 : (size_t)(slash - source_path);
	}
	return open_module_candidate(root, rootlen, module, outpath,
		is_package, package_root);
}

static FILE *
open_module(const struct ident *ident, const char *source_path,
	char **outpath, bool *is_package, char **package_root)
{
	char name[IDENT_BUFSIZ];
	ident_unparse_static(ident, name);
	for (size_t i = 0; name[i]; ++i) {
		if (name[i] == ':' && name[i + 1] == ':') {
			name[i] = '/';
			memmove(name + i + 1, name + i + 2, strlen(name + i + 2) + 1);
		}
	}
	FILE *file = open_relative_module(source_path, name, outpath,
		is_package, package_root);
	if (file || *is_package) {
		return file;
	}
	const char *search = getenv("VITTE_PATH");
	if (!search) {
		search = ".";
	}
	const char *root = search;
	for (;;) {
		const char *end = strchr(root, ':');
		size_t rootlen = end ? (size_t)(end - root) : strlen(root);
		FILE *file = open_module_candidate(root, rootlen, name, outpath,
			is_package, package_root);
		if (file || *is_package || !end) {
			return file;
		}
		root = end + 1;
	}
}

static int
compare_module_names(const void *left, const void *right)
{
	const char *const *a = left;
	const char *const *b = right;
	return strcmp(*a, *b);
}

static struct ast_unit *
package_ast(struct context *ctx, struct ident *ident, const char *directory,
	const char *root)
{
	DIR *dir = opendir(directory);
	if (!dir) return NULL;
	size_t count = 0;
	size_t capacity = 0;
	char **names = NULL;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		size_t module_len;
		if (!module_filename(entry->d_name, &module_len)) continue;
		char *file = path_in_root(directory, strlen(directory), entry->d_name, "");
		struct stat st;
		bool regular = VITTE_LSTAT(file, &st) == 0 && S_ISREG(st.st_mode);
		free(file);
		if (!regular) continue;
		if (count == capacity) {
			capacity = capacity ? capacity * 2 : 8;
			names = xrealloc(names, capacity * sizeof(*names));
		}
		names[count] = xcalloc(module_len + 1, 1);
		memcpy(names[count], entry->d_name, module_len);
		count++;
	}
	closedir(dir);
	if (!count) {
		free(names);
		return NULL;
	}
	qsort(names, count, sizeof(*names), compare_module_names);

	char *anchor = path_in_root(root, strlen(root), ".vitte-package", ".vitl");
	struct ast_unit *unit = xcalloc(1, sizeof(*unit));
	vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	struct ast_imports **next = &unit->subunits.imports;
	for (size_t i = 0; i < count; ++i) {
		struct ast_imports *import = xcalloc(1, sizeof(*import));
		vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
		import->loc = (struct location){ .file = 0, .lineno = 1, .colno = 1 };
		import->source_path = xstrdup(anchor);
		import->ident = intern_ident(ctx->itbl,
			intern_copy(ctx->itbl, names[i]), ident);
		*next = import;
		next = &import->next;
		free(names[i]);
	}
	free(names);
	free(anchor);
	return unit;
}

struct scope *
module_resolve(struct context *ctx, const struct ast_decls *defines,
	struct ident *ident, const char *source_path, struct unit **outunit,
	bool *cyclic)
{
	*cyclic = false;
	uint32_t hash = ident_hash(FNV1A_INIT, ident);
	struct modcache **bucket = &ctx->modcache[hash % MODCACHE_BUCKETS];
	for (; *bucket; bucket = &(*bucket)->next) {
		if ((*bucket)->ident == ident) {
			if ((*bucket)->loading) {
				*cyclic = true;
				*outunit = NULL;
				return NULL;
			}
			*outunit = (*bucket)->unit;
			return (*bucket)->scope;
		}
	}

	struct lexer lexer = {0};
	char *path = NULL;
	bool is_package = false;
	char *package_root = NULL;
	FILE *f = open_module(ident, source_path, &path,
		&is_package, &package_root);
	if (!f && !is_package) {
		*outunit = NULL;
		return NULL;
	}
	struct ast_unit *aunit = is_package
		? package_ast(ctx, ident, path, package_root)
		: xcalloc(1, sizeof(struct ast_unit));
	if (!is_package && aunit)
		vitte_profile_counter_add(VITTE_PROFILE_AST_NODES, 1);
	if (!aunit) {
		free(package_root);
		free(path);
		*outunit = NULL;
		return NULL;
	}
	struct modcache *item = xcalloc(1, sizeof(struct modcache));
	item->ident = ident;
	item->loading = true;
	item->next = *bucket;
	*bucket = item;

	if (!is_package) {
		int source_file = source_registry_add(path);
		lex_init(&lexer, f, source_file, ctx->itbl);
		parse(&lexer, &aunit->subunits);
		lex_finish(&lexer);
	}

	// TODO: Free unused bits
	struct unit *u = xcalloc(1, sizeof(*u));
	u->ns = ident;
	u->source_path = xstrdup(path);
	u->package_module = is_package;
	u->ast = aunit;
	struct scope *scope = check_internal(ctx->store, ctx->modcache,
		ctx->scopes,
		ctx->is_test, ctx->mainsym, ctx->mainident, defines, aunit,
		u, ctx->itbl, true);

	free(package_root);
	free(path);
	item->scope = scope;
	item->unit = u;
	item->loading = false;
	*outunit = u;
	return scope;
}
