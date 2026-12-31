// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#define _POSIX_C_SOURCE 200809L

#include "vfs.h"
#include "compat/windows.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

struct vfs_entry {
	char *uri;
	char *path;
	char *text;
	FileId file_id;
	DocumentId document_id;
	RevisionId revision_id;
	size_t length;
	int64_t version;
	uint64_t disk_generation;
	bool versioned;
	bool open;
	bool virtual_document;
	bool deleted;
};

struct vfs_workspace {
	char *uri;
	char *path;
};

struct vitte_vfs {
	struct vfs_entry *entries;
	size_t entry_count;
	size_t entry_capacity;
	struct vfs_workspace *workspaces;
	size_t workspace_count;
	size_t workspace_capacity;
	uint64_t disk_generation;
	uint64_t revision_sequence;
	semantic_id_registry *identities;
};

static vitte_vfs *compiler_snapshot;

static bool
prefix_equal(const char *left, const char *right, size_t length)
{
	for (size_t index = 0; index < length; ++index)
		if (!left[index] || tolower((unsigned char)left[index])
				!= tolower((unsigned char)right[index])) return false;
	return true;
}

static char *
copy_string(const char *text)
{
	if (!text) return NULL;
	size_t length = strlen(text);
	if (length == SIZE_MAX) return NULL;
	char *copy = malloc(length + 1);
	if (!copy) return NULL;
	memcpy(copy, text, length + 1);
	return copy;
}

static char *
join_path(const char *left, const char *right)
{
	if (!left || !*left) return copy_string(right ? right : "");
	if (!right || !*right) return copy_string(left);
	while (*right == '/') ++right;
	size_t left_length = strlen(left), right_length = strlen(right);
	bool slash = left[left_length - 1] != '/';
	if (left_length > SIZE_MAX - right_length - (slash ? 2 : 1)) return NULL;
	char *joined = malloc(left_length + right_length + (slash ? 2 : 1));
	if (!joined) return NULL;
	memcpy(joined, left, left_length);
	size_t offset = left_length;
	if (slash) joined[offset++] = '/';
	memcpy(joined + offset, right, right_length);
	joined[offset + right_length] = '\0';
	return joined;
}

#ifndef _WIN32
static char *
normalize_absolute_path(const char *absolute)
{
	if (!absolute || absolute[0] != '/') return NULL;
	size_t length = strlen(absolute);
	if (length > SIZE_MAX - 2 || length + 1 > SIZE_MAX / sizeof(size_t))
		return NULL;
	char *result = malloc(length + 2);
	size_t *component_starts = malloc((length + 1) * sizeof(*component_starts));
	if (!result || !component_starts) {
		free(result); free(component_starts);
		return NULL;
	}
	size_t depth = 0, output = 1, index = 1;
	result[0] = '/';
	while (index < length) {
		while (absolute[index] == '/') ++index;
		if (index >= length) break;
		size_t start = index;
		while (index < length && absolute[index] != '/') ++index;
		size_t component_length = index - start;
		if (component_length == 1 && absolute[start] == '.') continue;
		if (component_length == 2 && absolute[start] == '.'
				&& absolute[start + 1] == '.') {
			if (depth) output = component_starts[--depth];
			continue;
		}
		component_starts[depth++] = output;
		if (output > 1) result[output++] = '/';
		memcpy(result + output, absolute + start, component_length);
		output += component_length;
	}
	result[output] = '\0';
	free(component_starts);
	return result;
}
#endif

char *
vfs_path_canonicalize(const char *path)
{
	if (!path || !*path) return NULL;
#ifdef _WIN32
	char *resolved = vitte_realpath(path);
	if (!resolved) return NULL;
	for (char *cursor = resolved; *cursor; ++cursor)
		if (*cursor == '\\') *cursor = '/';
	return resolved;
#else
	char *absolute = NULL;
	if (path[0] == '/') {
		absolute = copy_string(path);
	} else {
		char *cwd = getcwd(NULL, 0);
		absolute = cwd ? join_path(cwd, path) : NULL;
		free(cwd);
	}
	char *normalized = normalize_absolute_path(absolute);
	free(absolute);
	if (!normalized) return NULL;
	char *resolved = realpath(normalized, NULL);
	if (resolved) {
		free(normalized);
		return resolved;
	}

	/* Resolve every existing parent, which folds symlinked workspace roots
	 * into the same key even when the final file is virtual or not created yet. */
	char *ancestor = copy_string(normalized);
	if (!ancestor) { free(normalized); return NULL; }
	char *suffix = copy_string("");
	if (!suffix) { free(ancestor); free(normalized); return NULL; }
	while (ancestor && *ancestor) {
		resolved = realpath(ancestor, NULL);
		if (resolved) break;
		char *slash = strrchr(ancestor, '/');
		if (!slash) {
			free(ancestor);
			ancestor = copy_string("/");
			break;
		}
		char *name = copy_string(slash + 1);
		char *next_suffix = name ? (*suffix ? join_path(name, suffix)
			: copy_string(name)) : NULL;
		if (slash == ancestor) {
			free(ancestor);
			ancestor = copy_string("/");
		} else {
			*slash = '\0';
		}
		free(name); free(suffix); suffix = next_suffix;
		if (!ancestor || !suffix) break;
		if (strcmp(ancestor, "/") == 0) break;
	}
	if (!suffix) {
		free(resolved); free(ancestor); free(normalized);
		return NULL;
	}
	if (!resolved) {
		resolved = realpath(ancestor ? ancestor : "/", NULL);
	}
	char *canonical = resolved ? (*suffix ? join_path(resolved, suffix)
		: copy_string(resolved)) : copy_string(normalized);
	free(resolved); free(ancestor); free(suffix); free(normalized);
	return canonical;
#endif
}

static int
hex_value(unsigned char value)
{
	if (value >= '0' && value <= '9') return value - '0';
	if (value >= 'a' && value <= 'f') return value - 'a' + 10;
	if (value >= 'A' && value <= 'F') return value - 'A' + 10;
	return -1;
}

char *
vfs_uri_to_path(const char *uri)
{
	if (!uri || !prefix_equal(uri, "file://", 7)) return NULL;
	const char *path = uri + 7;
	if (*path != '/') {
		if (!prefix_equal(path, "localhost/", 10)) return NULL;
		path += 9;
	}
	size_t length = strlen(path);
	char *decoded = malloc(length + 1);
	if (!decoded) return NULL;
	size_t output = 0;
	for (size_t index = 0; index < length; ++index) {
		unsigned char value = (unsigned char)path[index];
		if (value == '%') {
			if (length - index < 3) { free(decoded); return NULL; }
			int high = hex_value((unsigned char)path[index + 1]);
			int low = hex_value((unsigned char)path[index + 2]);
			if (high < 0 || low < 0) { free(decoded); return NULL; }
			value = (unsigned char)((high << 4) | low);
			index += 2;
		}
		if (!value) { free(decoded); return NULL; }
		decoded[output++] = (char)value;
	}
	decoded[output] = '\0';
#ifdef _WIN32
	if (output >= 3 && decoded[0] == '/' && decoded[2] == ':')
		memmove(decoded, decoded + 1, output);
#endif
	char *canonical = vfs_path_canonicalize(decoded);
	free(decoded);
	return canonical;
}

static char *
path_to_uri(const char *path)
{
	static const char hex[] = "0123456789ABCDEF";
	size_t length = strlen(path);
	if (length > (SIZE_MAX - 9) / 3) return NULL;
#ifdef _WIN32
	const char *prefix = (length >= 2 && path[1] == ':') ? "file:///" : "file://";
#else
	const char *prefix = "file://";
#endif
	size_t prefix_length = strlen(prefix);
	char *uri = malloc(prefix_length + length * 3 + 1);
	if (!uri) return NULL;
	memcpy(uri, prefix, prefix_length);
	size_t offset = prefix_length;
	for (size_t index = 0; index < length; ++index) {
		unsigned char value = (unsigned char)path[index];
#ifdef _WIN32
		if (value == '\\') value = '/';
#endif
		if ((value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z')
				|| (value >= '0' && value <= '9') || value == '/' || value == '-'
				|| value == '_' || value == '.' || value == '~') {
			uri[offset++] = (char)value;
		} else {
			uri[offset++] = '%';
			uri[offset++] = hex[value >> 4];
			uri[offset++] = hex[value & 15];
		}
	}
	uri[offset] = '\0';
	return uri;
}

char *
vfs_path_to_uri(const char *path)
{
	char *canonical = vfs_path_canonicalize(path);
	char *uri = canonical ? path_to_uri(canonical) : NULL;
	free(canonical);
	return uri;
}

char *
vfs_uri_canonicalize(const char *uri)
{
	if (!uri || !*uri) return NULL;
	if (!prefix_equal(uri, "file://", 7)) {
		const char *colon = strchr(uri, ':');
		if (!colon || colon == uri) return copy_string(uri);
		size_t length = strlen(uri), scheme_length = (size_t)(colon - uri);
		char *canonical = malloc(length + 1);
		if (!canonical) return NULL;
		for (size_t index = 0; index < scheme_length; ++index)
			canonical[index] = (char)tolower((unsigned char)uri[index]);
		memcpy(canonical + scheme_length, colon, length - scheme_length + 1);
		return canonical;
	}
	char *path = vfs_uri_to_path(uri);
	char *canonical = path ? path_to_uri(path) : NULL;
	free(path);
	return canonical;
}

vitte_vfs *
vfs_create(void)
{
	vitte_vfs *filesystem = calloc(1, sizeof(*filesystem));
	if (!filesystem) return NULL;
	filesystem->identities = semantic_ids_create();
	if (!filesystem->identities) { free(filesystem); return NULL; }
	return filesystem;
}

static void
entry_clear(struct vfs_entry *entry)
{
	free(entry->uri); free(entry->path); free(entry->text);
	*entry = (struct vfs_entry){0};
}

void
vfs_destroy(vitte_vfs *filesystem)
{
	if (!filesystem) return;
	for (size_t index = 0; index < filesystem->entry_count; ++index)
		entry_clear(&filesystem->entries[index]);
	for (size_t index = 0; index < filesystem->workspace_count; ++index) {
		free(filesystem->workspaces[index].uri);
		free(filesystem->workspaces[index].path);
	}
	free(filesystem->entries); free(filesystem->workspaces);
	semantic_ids_destroy(filesystem->identities);
	free(filesystem);
}

static bool
grow_entries(vitte_vfs *filesystem)
{
	if (filesystem->entry_count < filesystem->entry_capacity) return true;
	size_t capacity = filesystem->entry_capacity ? filesystem->entry_capacity * 2 : 16;
	if (capacity < filesystem->entry_capacity
			|| capacity > SIZE_MAX / sizeof(*filesystem->entries)) return false;
	struct vfs_entry *grown = realloc(filesystem->entries,
		capacity * sizeof(*grown));
	if (!grown) return false;
	filesystem->entries = grown;
	filesystem->entry_capacity = capacity;
	return true;
}

static bool
grow_workspaces(vitte_vfs *filesystem)
{
	if (filesystem->workspace_count < filesystem->workspace_capacity) return true;
	size_t capacity = filesystem->workspace_capacity
		? filesystem->workspace_capacity * 2 : 4;
	if (capacity < filesystem->workspace_capacity
			|| capacity > SIZE_MAX / sizeof(*filesystem->workspaces)) return false;
	struct vfs_workspace *grown = realloc(filesystem->workspaces,
		capacity * sizeof(*grown));
	if (!grown) return false;
	filesystem->workspaces = grown;
	filesystem->workspace_capacity = capacity;
	return true;
}

static struct vfs_entry *
entry_for_uri(vitte_vfs *filesystem, const char *uri, bool create)
{
	char *canonical_uri = vfs_uri_canonicalize(uri);
	if (!canonical_uri) return NULL;
	char *path = vfs_uri_to_path(canonical_uri);
	for (size_t index = 0; index < filesystem->entry_count; ++index) {
		struct vfs_entry *entry = &filesystem->entries[index];
		bool same = path ? entry->path && strcmp(path, entry->path) == 0
			: !entry->path && entry->uri
				&& strcmp(canonical_uri, entry->uri) == 0;
		if (same) { free(canonical_uri); free(path); return entry; }
	}
	if (!create || !grow_entries(filesystem)) {
		free(canonical_uri); free(path); return NULL;
	}
	char key[64];
	DocumentId document_id = {0};
	FileId file_id = {0};
	if (!semantic_document_id(filesystem->identities, canonical_uri,
			&document_id)) {
		free(canonical_uri); free(path); return NULL;
	}
	if (path) {
		if (!semantic_file_id(filesystem->identities, path, &file_id)) {
			free(canonical_uri); free(path); return NULL;
		}
	}
	struct vfs_entry *entry = &filesystem->entries[filesystem->entry_count++];
	(void)snprintf(key, sizeof(key), "document:%016llx:initial",
		(unsigned long long)document_id.value);
	RevisionId revision_id = {0};
	if (!semantic_revision_id(filesystem->identities, key, &revision_id)) {
		free(canonical_uri); free(path); --filesystem->entry_count; return NULL;
	}
	*entry = (struct vfs_entry){ .uri = canonical_uri, .path = path,
		.file_id = file_id, .document_id = document_id,
		.revision_id = revision_id };
	return entry;
}

static void
remove_entry_at(vitte_vfs *filesystem, size_t index)
{
	entry_clear(&filesystem->entries[index]);
	memmove(&filesystem->entries[index], &filesystem->entries[index + 1],
		(filesystem->entry_count - index - 1) * sizeof(*filesystem->entries));
	--filesystem->entry_count;
}

bool
vfs_add_workspace(vitte_vfs *filesystem, const char *uri)
{
	if (!filesystem || !uri) return false;
	char *path = vfs_uri_to_path(uri);
	char *canonical_uri = path ? path_to_uri(path) : NULL;
	if (!path || !canonical_uri) { free(path); free(canonical_uri); return false; }
	for (size_t index = 0; index < filesystem->workspace_count; ++index) {
		if (strcmp(filesystem->workspaces[index].uri, canonical_uri) == 0) {
			free(path); free(canonical_uri); return true;
		}
	}
	if (!grow_workspaces(filesystem)) { free(path); free(canonical_uri); return false; }
	filesystem->workspaces[filesystem->workspace_count++] =
		(struct vfs_workspace){ .uri = canonical_uri, .path = path };
	return true;
}

bool
vfs_remove_workspace(vitte_vfs *filesystem, const char *uri)
{
	if (!filesystem || !uri) return false;
	char *canonical = vfs_uri_canonicalize(uri);
	if (!canonical) return false;
	for (size_t index = 0; index < filesystem->workspace_count; ++index) {
		if (strcmp(filesystem->workspaces[index].uri, canonical) != 0) continue;
		free(filesystem->workspaces[index].uri);
		free(filesystem->workspaces[index].path);
		memmove(&filesystem->workspaces[index], &filesystem->workspaces[index + 1],
			(filesystem->workspace_count - index - 1) * sizeof(*filesystem->workspaces));
		--filesystem->workspace_count;
		free(canonical);
		return true;
	}
	free(canonical);
	return false;
}

size_t
vfs_workspace_count(const vitte_vfs *filesystem)
{
	return filesystem ? filesystem->workspace_count : 0;
}

const char *
vfs_workspace_uri(const vitte_vfs *filesystem, size_t index)
{
	return filesystem && index < filesystem->workspace_count
		? filesystem->workspaces[index].uri : NULL;
}

const char *
vfs_workspace_path(const vitte_vfs *filesystem, size_t index)
{
	return filesystem && index < filesystem->workspace_count
		? filesystem->workspaces[index].path : NULL;
}

static bool
set_entry_text(vitte_vfs *filesystem, struct vfs_entry *entry,
	const char *text, size_t length,
	int64_t version, bool versioned)
{
	if (versioned && version < 0) return false;
	if (versioned && entry->open && entry->versioned && version < entry->version)
		return false;
	if (length == SIZE_MAX) return false;
	char *copy = malloc(length + 1);
	if (!copy) return false;
	if (length) memcpy(copy, text, length);
	copy[length] = '\0';
	bool same_contents = entry->text && entry->length == length
		&& memcmp(entry->text, copy, length) == 0;
	if (!same_contents) {
		if (filesystem->revision_sequence == UINT64_MAX) { free(copy); return false; }
		char key[96];
		(void)snprintf(key, sizeof(key), "document:%016llx:revision:%llu",
			(unsigned long long)entry->document_id.value,
			(unsigned long long)++filesystem->revision_sequence);
		RevisionId revision_id = {0};
		if (!semantic_revision_id(filesystem->identities, key, &revision_id)) {
			free(copy); return false;
		}
		entry->revision_id = revision_id;
	}
	free(entry->text);
	entry->text = copy;
	entry->length = length;
	entry->version = version;
	entry->versioned = versioned;
	entry->open = true;
	entry->deleted = false;
	entry->virtual_document = !entry->path;
	return true;
}

bool
vfs_open_document(vitte_vfs *filesystem, const char *uri, const char *text,
	size_t length, int64_t version, bool versioned)
{
	if (!filesystem || !uri || (!text && length)) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, true);
	return entry && set_entry_text(filesystem, entry, text ? text : "", length,
		version, versioned);
}

bool
vfs_update_document(vitte_vfs *filesystem, const char *uri, const char *text,
	size_t length, int64_t version, bool versioned)
{
	if (!filesystem || !uri || (!text && length)) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, true);
	return entry && set_entry_text(filesystem, entry, text ? text : "", length,
		version, versioned);
}

bool
vfs_document_ids(vitte_vfs *filesystem, const char *uri, FileId *file_id,
	DocumentId *document_id, RevisionId *revision_id)
{
	if (!filesystem || !uri || (!file_id && !document_id && !revision_id))
		return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, true);
	if (!entry) return false;
	if (file_id) *file_id = entry->file_id;
	if (document_id) *document_id = entry->document_id;
	if (revision_id) *revision_id = entry->revision_id;
	return true;
}

bool
vfs_close_document(vitte_vfs *filesystem, const char *uri)
{
	if (!filesystem || !uri) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, false);
	if (!entry || !entry->open) return false;
	entry->open = false;
	free(entry->text); entry->text = NULL; entry->length = 0;
	entry->versioned = false; entry->version = 0;
	if (!entry->deleted)
		remove_entry_at(filesystem, (size_t)(entry - filesystem->entries));
	return true;
}

bool
vfs_create_virtual_document(vitte_vfs *filesystem, const char *uri,
	const char *text, size_t length, int64_t version)
{
	if (!filesystem || !uri || prefix_equal(uri, "file:", 5)) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, true);
	return entry && set_entry_text(filesystem, entry, text ? text : "", length,
		version, true);
}

bool
vfs_delete_uri(vitte_vfs *filesystem, const char *uri)
{
	if (!filesystem || !uri) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, true);
	if (!entry) return false;
	entry->deleted = true;
	entry->disk_generation = ++filesystem->disk_generation;
	if (!entry->open) {
		free(entry->text); entry->text = NULL; entry->length = 0;
	}
	return true;
}

static bool
path_in_tree(const char *path, const char *root)
{
	if (!path || !root) return false;
	size_t length = strlen(root);
	return strcmp(path, root) == 0
		|| (strncmp(path, root, length) == 0 && path[length] == '/');
}

static char *
rebase_path(const char *path, const char *old_root, const char *new_root)
{
	if (!path_in_tree(path, old_root)) return NULL;
	const char *suffix = path + strlen(old_root);
	return join_path(new_root, suffix);
}

static bool
rename_directory_prefix(vitte_vfs *filesystem, const char *old_path,
	const char *new_path)
{
	bool directory = false;
	struct stat status;
	if (stat(old_path, &status) == 0 && S_ISDIR(status.st_mode)) directory = true;
	for (size_t index = 0; index < filesystem->workspace_count; ++index)
		if (path_in_tree(filesystem->workspaces[index].path, old_path))
			directory = true;
	for (size_t index = 0; index < filesystem->entry_count; ++index) {
		const struct vfs_entry *entry = &filesystem->entries[index];
		if (entry->open && entry->path && strcmp(entry->path, old_path) != 0
				&& path_in_tree(entry->path, old_path)) directory = true;
	}
	if (!directory) return false;
	for (size_t index = 0; index < filesystem->workspace_count; ++index) {
		struct vfs_workspace *workspace = &filesystem->workspaces[index];
		if (!path_in_tree(workspace->path, old_path)) continue;
		char *path = rebase_path(workspace->path, old_path, new_path);
		char *uri = path ? path_to_uri(path) : NULL;
		if (!path || !uri) { free(path); free(uri); return false; }
		free(workspace->path); free(workspace->uri);
		workspace->path = path; workspace->uri = uri;
	}
	for (size_t index = 0; index < filesystem->entry_count; ++index) {
		struct vfs_entry *entry = &filesystem->entries[index];
		if (!entry->open || !entry->path || !path_in_tree(entry->path, old_path))
			continue;
		char *path = rebase_path(entry->path, old_path, new_path);
		char *uri = path ? path_to_uri(path) : NULL;
		if (!path || !uri) { free(path); free(uri); return false; }
		free(entry->path); free(entry->uri);
		entry->path = path; entry->uri = uri; entry->deleted = false;
	}
	return true;
}

bool
vfs_rename_uri(vitte_vfs *filesystem, const char *old_uri, const char *new_uri)
{
	if (!filesystem || !old_uri || !new_uri) return false;
	char *new_canonical = vfs_uri_canonicalize(new_uri);
	char *new_path = vfs_uri_to_path(new_uri);
	if (!new_canonical) { free(new_path); return false; }
	char *old_path = vfs_uri_to_path(old_uri);
	if (old_path && new_path && rename_directory_prefix(filesystem,
			old_path, new_path)) {
		free(old_path); free(new_path); free(new_canonical);
		return true;
	}
	free(old_path);
	struct vfs_entry *entry = entry_for_uri(filesystem, old_uri, false);
	bool was_open = entry && entry->open;
	if (!entry) entry = entry_for_uri(filesystem, old_uri, true);
	if (!entry) { free(new_path); free(new_canonical); return false; }
	size_t entry_index = (size_t)(entry - filesystem->entries);
	struct vfs_entry *destination = entry_for_uri(filesystem, new_uri, false);
	if (destination == entry) {
		free(new_canonical); free(new_path); return true;
	}
	if (destination) {
		if (destination->open) {
			free(new_canonical); free(new_path); return false;
		}
		size_t destination_index = (size_t)(destination - filesystem->entries);
		remove_entry_at(filesystem, destination_index);
		if (destination_index < entry_index) --entry_index;
		entry = &filesystem->entries[entry_index];
	}
	if (was_open && entry->path) {
		if (!grow_entries(filesystem)) {
			free(new_canonical); free(new_path); return false;
		}
		entry = &filesystem->entries[entry_index];
		struct vfs_entry *tombstone =
			&filesystem->entries[filesystem->entry_count++];
		*tombstone = (struct vfs_entry){
			.uri = copy_string(entry->uri),
			.path = copy_string(entry->path),
			.deleted = true,
			.disk_generation = ++filesystem->disk_generation,
		};
		if (!tombstone->uri || !tombstone->path) {
			entry_clear(tombstone);
			--filesystem->entry_count;
			free(new_canonical); free(new_path); return false;
		}
	} else {
		entry->deleted = true;
		entry->disk_generation = ++filesystem->disk_generation;
	}
	if (!was_open) { free(new_canonical); free(new_path); return true; }
	free(entry->uri); free(entry->path);
	entry->uri = new_canonical;
	entry->path = new_path;
	entry->virtual_document = !new_path;
	entry->deleted = false;
	return true;
}

bool
vfs_note_external_change(vitte_vfs *filesystem, const char *uri,
	enum vfs_file_change change)
{
	if (!filesystem || !uri) return false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri,
		change == VFS_FILE_DELETED);
	if (!entry) return change != VFS_FILE_DELETED;
	entry->disk_generation = ++filesystem->disk_generation;
	if (change == VFS_FILE_DELETED) {
		entry->deleted = true;
		if (!entry->open) { free(entry->text); entry->text = NULL; entry->length = 0; }
	} else {
		entry->deleted = false;
	}
	return true;
}

static bool
read_stream(FILE *stream, char **contents, size_t *length)
{
	char *data = NULL;
	size_t used = 0, capacity = 0;
	for (;;) {
		if (used == capacity) {
			size_t next = capacity ? capacity * 2 : 4096;
			if (next < capacity || next == SIZE_MAX) { free(data); return false; }
			char *grown = realloc(data, next + 1);
			if (!grown) { free(data); return false; }
			data = grown; capacity = next;
		}
		size_t requested = capacity - used;
		size_t count = fread(data + used, 1, requested, stream);
		used += count;
		if (count < requested) {
			if (ferror(stream)) { free(data); return false; }
			if (feof(stream)) break;
			if (count == 0) { free(data); return false; }
		}
	}
	if (!data) {
		data = malloc(1);
		if (!data) return false;
	}
	data[used] = '\0';
	*contents = data; *length = used;
	return true;
}

bool
vfs_read_path(vitte_vfs *filesystem, const char *path, char **contents,
	size_t *length, bool *from_editor)
{
	if (!filesystem || !path || !contents || !length) return false;
	*contents = NULL; *length = 0;
	if (from_editor) *from_editor = false;
	char *canonical = vfs_path_canonicalize(path);
	if (!canonical) return false;
	for (size_t index = 0; index < filesystem->entry_count; ++index) {
		struct vfs_entry *entry = &filesystem->entries[index];
		if (!entry->path || strcmp(entry->path, canonical) != 0) continue;
		if (entry->open && entry->text) {
			char *copy = malloc(entry->length + 1);
			if (!copy) { free(canonical); return false; }
			memcpy(copy, entry->text, entry->length + 1);
			*contents = copy; *length = entry->length;
			if (from_editor) *from_editor = true;
			free(canonical); return true;
		}
		if (entry->deleted) {
			free(canonical);
			return false;
		}
	}
	FILE *stream = fopen(canonical, "rb");
	free(canonical);
	if (!stream) return false;
	bool ok = read_stream(stream, contents, length);
	if (fclose(stream) != 0) ok = false;
	if (!ok) { free(*contents); *contents = NULL; *length = 0; }
	if (ok && from_editor) *from_editor = false;
	return ok;
}

bool
vfs_read_uri(vitte_vfs *filesystem, const char *uri, char **contents,
	size_t *length, bool *from_editor)
{
	if (!filesystem || !uri || !contents || !length) return false;
	*contents = NULL; *length = 0;
	if (from_editor) *from_editor = false;
	struct vfs_entry *entry = entry_for_uri(filesystem, uri, false);
	if (entry) {
		if (entry->open && entry->text) {
			char *copy = malloc(entry->length + 1);
			if (!copy) return false;
			memcpy(copy, entry->text, entry->length + 1);
			*contents = copy; *length = entry->length;
			if (from_editor) *from_editor = true;
			return true;
		}
		if (entry->deleted || !entry->path) return false;
	}
	char *path = vfs_uri_to_path(uri);
	bool ok = path && vfs_read_path(filesystem, path, contents, length,
		from_editor);
	free(path);
	return ok;
}

vitte_vfs *
vfs_snapshot(const vitte_vfs *filesystem)
{
	if (!filesystem) return NULL;
	vitte_vfs *snapshot = vfs_create();
	if (!snapshot) return NULL;
	snapshot->disk_generation = filesystem->disk_generation;
	for (size_t index = 0; index < filesystem->workspace_count; ++index) {
		if (!grow_workspaces(snapshot)) { vfs_destroy(snapshot); return NULL; }
		struct vfs_workspace *target = &snapshot->workspaces[snapshot->workspace_count++];
		target->uri = copy_string(filesystem->workspaces[index].uri);
		target->path = copy_string(filesystem->workspaces[index].path);
		if (!target->uri || !target->path) { vfs_destroy(snapshot); return NULL; }
	}
	for (size_t index = 0; index < filesystem->entry_count; ++index) {
		const struct vfs_entry *source = &filesystem->entries[index];
		if (!source->open && !source->deleted) continue;
		if (!grow_entries(snapshot)) { vfs_destroy(snapshot); return NULL; }
		struct vfs_entry *target = &snapshot->entries[snapshot->entry_count++];
		*target = *source;
		target->uri = copy_string(source->uri);
		target->path = copy_string(source->path);
		target->text = source->open && source->text
			? malloc(source->length + 1) : NULL;
		if (target->text) memcpy(target->text, source->text, source->length + 1);
		if (!target->uri || (source->path && !target->path)
				|| (source->open && source->text && !target->text)) {
			vfs_destroy(snapshot); return NULL;
		}
	}
	return snapshot;
}

static bool
write_bytes(FILE *stream, const void *data, size_t length)
{
	return !length || fwrite(data, 1, length, stream) == length;
}

bool
vfs_snapshot_write(const vitte_vfs *snapshot, FILE *stream)
{
	if (!snapshot || !stream) return false;
	static const unsigned char magic[8] = {'V','I','T','T','E','V','F','S'};
	const uint32_t version = 1;
	uint64_t count = 0;
	for (size_t index = 0; index < snapshot->entry_count; ++index)
		if (snapshot->entries[index].path
				&& (snapshot->entries[index].open || snapshot->entries[index].deleted))
			++count;
	if (!write_bytes(stream, magic, sizeof(magic))
			|| !write_bytes(stream, &version, sizeof(version))
			|| !write_bytes(stream, &count, sizeof(count))) return false;
	for (size_t index = 0; index < snapshot->entry_count; ++index) {
		const struct vfs_entry *entry = &snapshot->entries[index];
		if (!entry->path || (!entry->open && !entry->deleted)) continue;
		size_t path_length = strlen(entry->path);
		if (path_length > UINT32_MAX) return false;
		uint32_t path_size = (uint32_t)path_length;
		uint32_t flags = (entry->open ? 1u : 0u) | (entry->deleted ? 2u : 0u);
		uint64_t text_size = entry->open ? (uint64_t)entry->length : 0;
		uint64_t document_version = entry->versioned ? (uint64_t)entry->version : 0;
		if (!write_bytes(stream, &path_size, sizeof(path_size))
				|| !write_bytes(stream, &flags, sizeof(flags))
				|| !write_bytes(stream, &document_version, sizeof(document_version))
				|| !write_bytes(stream, &text_size, sizeof(text_size))
				|| !write_bytes(stream, entry->path, path_length)
				|| !write_bytes(stream, entry->text, (size_t)text_size)) return false;
	}
	return fflush(stream) == 0;
}

static bool
read_exact(FILE *stream, void *data, size_t length)
{
	return !length || fread(data, 1, length, stream) == length;
}

bool
vfs_compiler_load_snapshot(const char *path)
{
	if (!path) return false;
	FILE *stream = fopen(path, "rb");
	if (!stream) return false;
	unsigned char magic[8];
	uint32_t version = 0;
	uint64_t count = 0;
	static const unsigned char expected[8] = {'V','I','T','T','E','V','F','S'};
	bool ok = read_exact(stream, magic, sizeof(magic))
		&& memcmp(magic, expected, sizeof(magic)) == 0
		&& read_exact(stream, &version, sizeof(version)) && version == 1
		&& read_exact(stream, &count, sizeof(count)) && count <= 100000;
	vitte_vfs *snapshot = ok ? vfs_create() : NULL;
	if (!snapshot) ok = false;
	for (uint64_t index = 0; ok && index < count; ++index) {
		uint32_t path_size = 0, flags = 0;
		uint64_t document_version = 0, text_size = 0;
		ok = read_exact(stream, &path_size, sizeof(path_size))
			&& read_exact(stream, &flags, sizeof(flags))
			&& read_exact(stream, &document_version, sizeof(document_version))
			&& read_exact(stream, &text_size, sizeof(text_size))
			&& path_size > 0 && path_size <= 1024 * 1024
			&& (flags & ~3u) == 0
			&& document_version <= INT64_MAX
			&& text_size <= 64u * 1024u * 1024u
			&& ((flags & 1u) || text_size == 0);
		if (!ok) break;
		char *raw_path = malloc((size_t)path_size + 1);
		char *text = malloc((size_t)text_size + 1);
		if (!raw_path || !text) {
			free(raw_path); free(text); ok = false; break;
		}
		ok = read_exact(stream, raw_path, path_size)
			&& read_exact(stream, text, (size_t)text_size);
		if (ok && memchr(raw_path, '\0', path_size)) ok = false;
		raw_path[path_size] = '\0';
		text[text_size] = '\0';
		char *canonical = ok ? vfs_path_canonicalize(raw_path) : NULL;
		free(raw_path);
		if (!canonical) { free(text); ok = false; break; }
		char *uri = path_to_uri(canonical);
		struct vfs_entry *entry = uri ? entry_for_uri(snapshot, uri, true) : NULL;
		free(uri);
		if (!entry) { free(canonical); free(text); ok = false; break; }
		free(entry->path); entry->path = canonical;
		free(entry->text);
		entry->open = (flags & 1u) != 0;
		entry->deleted = (flags & 2u) != 0;
		entry->versioned = true;
		entry->version = (int64_t)document_version;
		entry->text = text;
		entry->length = (size_t)text_size;
	}
	if (fclose(stream) != 0) ok = false;
	if (!ok) { vfs_destroy(snapshot); return false; }
	vfs_destroy(compiler_snapshot);
	compiler_snapshot = snapshot;
	return true;
}

FILE *
vfs_compiler_open_path(const char *path, bool *masked)
{
	if (masked) *masked = false;
	if (!path) return NULL;
	if (!compiler_snapshot) return fopen(path, "r");
	char *canonical = vfs_path_canonicalize(path);
	if (!canonical) return fopen(path, "r");
	struct vfs_entry *entry = NULL;
	for (size_t index = 0; index < compiler_snapshot->entry_count; ++index) {
		if (compiler_snapshot->entries[index].path
				&& strcmp(compiler_snapshot->entries[index].path, canonical) == 0) {
			entry = &compiler_snapshot->entries[index]; break;
		}
	}
	free(canonical);
	if (!entry) return fopen(path, "r");
	if (entry->deleted && !entry->open) {
		if (masked) *masked = true;
		return NULL;
	}
	if (!entry->open || !entry->text) return fopen(path, "r");
	FILE *stream = tmpfile();
	if (!stream) { if (masked) *masked = true; return NULL; }
	if (entry->length && fwrite(entry->text, 1, entry->length, stream)
			!= entry->length) {
		fclose(stream); if (masked) *masked = true; return NULL;
	}
	if (fflush(stream) != 0 || fseek(stream, 0, SEEK_SET) != 0) {
		fclose(stream); if (masked) *masked = true; return NULL;
	}
	return stream;
}
