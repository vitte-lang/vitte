# Module and import behavior in Vitte 0.1.1

The import-capable compiler in this release is the C17 bootstrap CLI. Its
filesystem discovery is implemented by `src/bootstrap/cli/entry.c`; the import
graph in `src/bootstrap/import` owns logical module names, import edges, and
dependency ordering. Semantic analysis enforces symbol visibility. The direct
native frontend does not yet resolve source imports.

## Names and source files

The canonical import spelling uses `::`, for example
`use core::types::option::{Option};`. The bootstrap CLI also accepts `/` in
place of `::`; both spellings map each path component to a directory. A module
named `core::types::option` can be found as one of:

- `core/types/option.vit`
- `core/types/option.vitte`
- `core/types/option/mod.vit`
- `core/types/option/mod.vitte`

Empty paths, repeated or trailing separators, invalid UTF-8, and characters
outside the identifier/path grammar are rejected before file lookup. `.` and
`..` are not module-name components. Resolution is relative to the importing
file's directory and then its parent directories; imports do not accept
filesystem-relative spellings such as `./foo`.

## Search roots and precedence

The CLI checks roots in this order:

1. Entries in `VITTE_MODULE_PATH`, from left to right. The path-list separator
   is `:` on Unix-like systems and `;` on Windows. These explicit roots take
   precedence over nearby packages.
2. The importing file's directory and up to eleven parent directories,
   trying module files directly and under `.vitte/modules`.
3. `modules/core/src` discovered from an ancestor in a Vitte source checkout.
   Its `Vitte.toml` package name permits the `core::...` prefix.
4. The per-user module directory (`$XDG_DATA_HOME/vitte/modules`, otherwise
   `$HOME/.local/share/vitte/modules`, or `%LOCALAPPDATA%/Vitte/modules` on
   Windows), the install tree beside the executable, then
   `/usr/local/share/vitte/modules` and `/usr/share/vitte/modules` on Unix.

A root may be a package root or its source directory. When the source directory
is used, its `Vitte.toml` or the manifest in its parent supplies the package
name accepted as a module prefix.
Within each root, `.vit` is preferred to `.vitte`, then `mod.vit` to
`mod.vitte`.

## Imports, exports, and cycles

The parser accepts module aliases, grouped imports, nested groups, and glob
imports. Groups are flattened to fully qualified imported items; a glob must
be a terminal `::*` path, not a member inside a group. Explicit exports expose
declarations from the current module. Re-exporting an imported declaration is
unsupported and is rejected during semantic analysis before HIR/IR lowering.

Duplicate imports, conflicting aliases, ambiguous glob names, and access to a
private declaration are errors. Module identity uses the canonical path and
the filesystem's physical file identity, so alternate relative spellings,
symlinks, and case variants on a case-insensitive filesystem resolve to one
source. Case variants on a case-sensitive filesystem remain distinct. Path
separators are normalized to `/` for identity.

The CLI discovers all imported sources before semantic analysis and resolves
the complete dependency graph. Transitive cycles are rejected with the cycle
path and the import locations that form its edges. A missing, malformed, or
unreadable module aborts compilation before a partial program is emitted.

## Ownership and cache lifetime

There is no persistent module-source cache or resolver cache in the CLI. The
module set owns each source buffer for one compiler invocation and maps the
combined source back to its original files; the import graph owns its copied
names, paths, and edges for that same invocation. Canonical physical paths
prevent duplicate loads within the invocation. A later compiler invocation
re-reads files and reads `VITTE_MODULE_PATH` again, so source edits and root
changes do not reuse stale cached contents.

The graph API in `src/bootstrap/import/import.h` is filesystem-independent.
It does not expose the legacy `vitte_import_resolver_*` or
`vitte_import_result_t` APIs described by older copies of this README.
