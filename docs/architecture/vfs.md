---
title: Vitte Virtual File System
description: URI, snapshots and editor overlays used by the compiler and language server.
permalink: /architecture/vfs/
section: Implementation
section_url: /compiler/
---

# Virtual File System

`include/vfs.h` defines the shared VFS interface implemented by `src/vfs.c`.
It has a disk backend and an in-memory editor overlay. LSP documents, including
unsaved files and non-file virtual URIs, are versioned entries. The compiler
uses the same path canonicalization and consults a VFS snapshot before opening
an imported source from disk.

## Identity and content priority

File URIs are percent-decoded, converted to absolute paths and canonicalized.
Existing symlinks resolve to their targets. For a path that does not exist,
the nearest existing parent is canonicalized and the remaining path components
are normalized. Consequently, a file opened through a symlink shares its VFS
identity with the target path. Non-file schemes keep their URI as a virtual
identity and can hold editor content without a disk path.

An open document's UTF-8 bytes and LSP version form the active editor overlay.
Versioned changes older than the active version are rejected; equal versions
are allowed for a save carrying the same version. The open buffer takes
precedence over disk reads, including when a file watcher reports an external
change. Closing the document drops the editor overlay and exposes current disk
contents, unless a deletion tombstone masks that path.

The VFS records workspace roots, file versions, external-change generations,
deletions and renames. A rename of an open document preserves its in-memory
text under the new canonical URI and tombstones the old path. A deletion keeps
an already-open buffer readable to the editor while preventing the compiler
from falling back to the deleted disk entry after close.

## Snapshots and compiler use

`vfs_snapshot` copies open file buffers and tombstones into an independent
point-in-time VFS. The language server writes a versioned binary snapshot to a
private temporary file for each compiler analysis. `vittec --editor-vfs-snapshot`
loads it before parsing imports. `module_resolve` checks the snapshot for each
candidate module before trying `fopen`, so an unsaved module edit overrides the
disk version and a new unsaved module can satisfy a regular module candidate.
The snapshot is local to the compiler child process and uses the host's byte
order; it is not a cache artifact or a cross-machine interchange format.

The root document itself is sent on stdin. `--editor-source-path` gives it the
canonical file path or a stable synthetic VFS name, preserving import context
and source locations. Non-file virtual roots do not resolve relative disk
imports; workspace package roots still apply.

## LSP events

The server updates the overlay on `didOpen`, full-text `didChange`, `didSave`
and `didClose`. Workspace folder changes maintain multiple roots. It handles
`workspace/didCreateFiles`, `didRenameFiles`, `didDeleteFiles`, and
`didChangeWatchedFiles`; file changes invalidate disk state and reanalyze open
documents while editor overlays retain priority. URI encoding and client
position encoding are separate: URI bytes are percent-decoded as UTF-8 paths,
and text offsets are translated to the negotiated UTF-8, UTF-16 or UTF-32
position units.

The VFS API exposes `vfs_read_uri` and `vfs_read_path`, owned immutable
snapshots, workspace roots, monotonic version checks, and compiler-side snapshot
loading. Source files outside the VFS continue to use normal filesystem reads.
