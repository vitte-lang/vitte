---
title: Vitte high-level IR
description: Immutable, indexed typed HIR snapshots shared by the LLVM backend and editor semantic queries.
permalink: /backend/llvm/hir/
section: Implementation
section_url: /compiler/
---

# Vitte high-level IR

## Snapshot and ownership

`hir_build` creates an immutable, indexed HIR snapshot after semantic checking.
It is independent of LLVM and is shared by the native backend and semantic
editor output. The snapshot owns its indexes and ID tables; the checked unit,
type store, scopes, and expression payloads remain borrowed and must outlive the
HIR snapshot.

The checker already produces the language's normalized typed expression graph.
HIR records each expression's kind, source location, canonical type ID,
resolved symbol ID, lexical scope ID, owning module ID, and ordered child IDs.
The checked expression pointer carries operation and literal payloads. This
keeps casts, name resolution, generic instantiations, and diagnostics in one
semantic pipeline instead of implementing those rules a second time.

## Indexed data

- Modules have snapshot IDs and parent-to-imported-module edges.
- Declarations point to their resolved symbol and use HIR expression IDs for
  function bodies and global or constant initializers.
- Symbols identify either a checked declaration or a scope object.
- Types use the type store's interned nodes; alias instantiations expose their
  generic parameter, argument type, and resolved type as substitution records.
- Scopes preserve parent links and their checked scope class.
- Expressions preserve ordered edges, source positions, explicit and inserted
  casts (including source type, cast operation, and whether the checker inserted
  them), resolved accesses, and canonical result types.

IDs are deterministic for the same checked graph and valid for that snapshot's
lifetime. They are not persisted across edits yet. `hir_validate` checks every
module, type, substitution, scope, symbol, declaration, expression, and edge
before the backend uses the snapshot.

## Backend and editor use

`llvm_backend_emit` accepts a validated HIR snapshot and validates its MIR CFG
projection before emitting LLVM. Declaration passes iterate HIR declaration
ranges, then reach body and initializer payloads through HIR expression IDs.
The editor's semantic JSON and symbol query use HIR scope and symbol IDs, so
their identities match the compiler snapshot. See [the MIR and CFG invariants]({{ '/backend/llvm/mir/' | relative_url }}).

LLVM lowering uses entry-block `alloca` storage for mutable locals and lets
LLVM's optimization passes promote memory to SSA values. Control-flow values
that need explicit joins use PHI nodes. The current native tests cover short
circuit PHIs, branches, returns, loops, `break`/`continue`, and all six
optimization levels.

## Current boundary

The HIR index is a borrowed view over the checker's typed graph, not yet a
fully owning serialization format. Several language constructs are represented
by the checker but remain unsupported by native lowering, including aggregates,
array iteration and pointer operations. Symbol IDs are snapshot-local; a
persistent cross-edit identity scheme is still needed before the HIR can back a
long-lived semantic service directly.
