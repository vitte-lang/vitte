// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#ifndef VITTE_VFS_H
#define VITTE_VFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "semantic_ids.h"

typedef struct vitte_vfs vitte_vfs;

enum vfs_file_change {
	VFS_FILE_CREATED = 1,
	VFS_FILE_CHANGED = 2,
	VFS_FILE_DELETED = 3,
};

vitte_vfs *vfs_create(void);
void vfs_destroy(vitte_vfs *filesystem);

/* URI helpers preserve non-file virtual URIs and canonicalize file URIs. */
char *vfs_uri_canonicalize(const char *uri);
char *vfs_uri_to_path(const char *uri);
char *vfs_path_canonicalize(const char *path);
char *vfs_path_to_uri(const char *path);

bool vfs_add_workspace(vitte_vfs *filesystem, const char *uri);
bool vfs_remove_workspace(vitte_vfs *filesystem, const char *uri);
size_t vfs_workspace_count(const vitte_vfs *filesystem);
const char *vfs_workspace_uri(const vitte_vfs *filesystem, size_t index);
const char *vfs_workspace_path(const vitte_vfs *filesystem, size_t index);

/* Open editor buffers outrank disk contents until closed. Versions must move
 * forward for a versioned document. Text is copied and remains UTF-8 bytes. */
bool vfs_open_document(vitte_vfs *filesystem, const char *uri,
	const char *text, size_t length, int64_t version, bool versioned);
bool vfs_update_document(vitte_vfs *filesystem, const char *uri,
	const char *text, size_t length, int64_t version, bool versioned);
bool vfs_close_document(vitte_vfs *filesystem, const char *uri);
bool vfs_create_virtual_document(vitte_vfs *filesystem, const char *uri,
	const char *text, size_t length, int64_t version);
bool vfs_delete_uri(vitte_vfs *filesystem, const char *uri);
bool vfs_rename_uri(vitte_vfs *filesystem, const char *old_uri,
	const char *new_uri);
bool vfs_note_external_change(vitte_vfs *filesystem, const char *uri,
	enum vfs_file_change change);
bool vfs_document_ids(vitte_vfs *filesystem, const char *uri,
	FileId *file_id, DocumentId *document_id, RevisionId *revision_id);

/* Returns an owned copy. A deleted file is masked from the disk backend. */
bool vfs_read_uri(vitte_vfs *filesystem, const char *uri,
	char **contents, size_t *length, bool *from_editor);
bool vfs_read_path(vitte_vfs *filesystem, const char *path,
	char **contents, size_t *length, bool *from_editor);

/* Snapshots are independent copies of currently open file and virtual buffers. */
vitte_vfs *vfs_snapshot(const vitte_vfs *filesystem);
bool vfs_snapshot_write(const vitte_vfs *snapshot, FILE *stream);

/* Compiler-side snapshot support used by the semantic server's child process. */
bool vfs_compiler_load_snapshot(const char *path);
FILE *vfs_compiler_open_path(const char *path, bool *masked);

#endif
