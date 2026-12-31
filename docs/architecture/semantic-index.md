---
title: Global semantic index
description: Incremental, bounded module snapshots and completeness-aware semantic queries.
permalink: /architecture/semantic-index/
section: Implementation
section_url: /compiler/
---

# Global semantic index

`include/semantic_index.h` defines an LLVM-independent index for modules,
declarations and definitions, references, imports and exports, types,
functions,
fields, call edges, and module dependencies. `semantic_index_publish_hir_module`
projects one checked HIR module into the index; callers provide its current
`RevisionId` from the VFS. The record publication API is also available to
other frontends and tools.

## Incremental publication

The unit of publication is a complete module snapshot. The index first checks
the input and budgets, deep-copies it into staging storage, then swaps that
module's old snapshot in one commit. A cancellation or failed allocation leaves
the old snapshot in place. Modules can be published or removed independently;
the module directory uses a hash table, while each module owns compact arrays
for its semantic facts.

HIR references use the exact symbol objects selected by semantic checking.
Field accesses keep `FieldId`s, call edges carry caller/callee IDs and call
sites, and imports retain resolved target modules and dependency edges. Export
flags and whether declarations have definitions are stored as facts rather
than inferred from names.

## Bounds and completeness

`semantic_index_options` caps module count, record count, and accounted
resident bytes. The byte budget includes module metadata, records, copied
strings, and the module hash table; allocator bookkeeping is excluded. Defaults
are 100,000 modules, five million records, and 512 MiB. A single module update
must fit in the budget while its old revision is still available for an atomic
replacement.

Publication accepts cancellation and batched progress callbacks. It checks for
cancellation during validation, HIR traversal, and record copying. Queries take
a work budget and a caller-owned result buffer. They report the number of
records examined, truncation, index generation, and a `complete` flag. That flag
is true only after the workspace enumerator marks its inventory complete and
the query finishes without exhausting its work or result budget. A partial
result is therefore never labeled exhaustive.

Returned module views and query names are borrowed from the index. They remain
valid until the next publication or removal; callers serialize reads with
updates. Stable IDs identify entities across revisions, while the module's
`RevisionId` tells consumers which snapshot supplied the facts.

## Scale check

`make semantic-index-check` inserts 100,000 synthetic file modules under the
configured byte and record limits, then checks global symbol references,
declarations and exports, call edges, imports and dependencies, result-budget
completeness, and atomic cancellation. A separate HIR projection check verifies
declaration, export, type, and field identities. This exercises the index
representation without creating 100,000 physical source files or asking the
parser to analyze them.
