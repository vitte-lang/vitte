---
title: Semantic identifiers
description: Typed identities, symbol resolution, and stability across Vitte revisions.
permalink: /architecture/semantic-identifiers/
section: Implementation
section_url: /compiler/
---

# Semantic identifiers

Vitte exposes twelve distinct 64-bit identifier types in
[`include/semantic_ids.h`](https://github.com/vitte-lang/vitte/blob/main/include/semantic_ids.h). Zero is invalid. The
types cannot be mixed accidentally in C, and each ID is derived from a
domain-separated canonical identity key. `hir_id` remains a compact index into
one HIR snapshot; it is not a persistent semantic identity.

| ID | Identity represented | Owner |
| --- | --- | --- |
| `FileId` | Canonical source path (absent for non-file VFS documents) | VFS and HIR module |
| `DocumentId` | Canonical document URI | VFS and semantic server |
| `ModuleId` | Canonical source path plus module namespace | HIR |
| `RevisionId` | Accepted document revision epoch | VFS |
| `SymbolId` | Module, semantic scope, kind, qualified/local name, and declaration location | HIR symbol |
| `TypeId` | Nominal identity for named aliases; structural semantic shape for anonymous types, including pointer qualifiers and aggregate members | HIR type |
| `ScopeId` | Module, scope class, and deterministic scope slot in that graph snapshot | HIR scope |
| `FunctionId` | Declared function's `SymbolId` | HIR declaration |
| `FieldId` | Owner `TypeId`, field ordinal, and field name | HIR field |
| `SyntaxNodeId` | Module, HIR expression slot, expression kind, and source location | HIR expression |
| `GenericParameterId` | Generic alias identity and parameter slot (Vitte currently supports one parameter per alias) | HIR generic type/substitution |
| `QueryId` | Monotonic request number within one semantic-server process | LSP server |

## Resolution rules

Name resolution remains the checker's job. HIR does not resolve a name by
`SymbolId` or by spelling alone: it records the exact `scope_object` selected
by checking and indexes that object by pointer. It also maps checked
declarations by their exact declaration object. A location-and-identifier key
joins the checker binding with its declaration where the checker represents
those as separate objects.

Each binding's `SymbolId` includes its semantic scope, object kind, qualified
identity, local name, and line/column location. Different declarations with
the same spelling remain distinct across scopes. Multiple import views of one
declaration intentionally converge on that declaration's symbol identity.
Imported bindings preserve the checker's resolved object identity; their
references do not fall back to a global name-only lookup. Type aliases retain their qualified identity, generic
parameters include their owning alias, and fields include their owning type
and position. A function's ID is derived from its declaration symbol.

The checked expression records (`expression.symbol` and identifier access
objects) are used to connect references to symbols. For an import or alias,
the result therefore follows the binding selected by the checker, including
shadowing and the imported object's qualified identity.

## Stability across revisions

The ID registry hashes a canonical key with domain separation. It retains exact
keys and rejects a detected same-domain hash collision within that registry
instead of merging the entries. The hash is for identity and reproducibility,
not for security. The same key yields the same numeric ID in separate
registries, but IDs with different keys or domains are not interchangeable.

The following guarantees apply:

- `FileId` and `ModuleId` remain the same when the canonical source path and
  namespace remain the same. A path or namespace change produces a new HIR
  identity. A live VFS rename carries the existing `FileId` and `DocumentId`
  with the renamed entry.
- A VFS `DocumentId` follows its document through an observed rename and stays
  stable while the VFS entry exists. Reopening after the entry has been
  discarded derives it from the then-current canonical URI.
- A VFS `RevisionId` stays unchanged when an update has identical text. A
  changed accepted text receives a new ID. Revision sequence numbers are
  process-local and are not intended to compare revisions from separate VFS
  sessions.
- `SymbolId`, `TypeId`, `FunctionId`, `FieldId`, `GenericParameterId`, and
  `SyntaxNodeId` repeat across HIR builds when their complete canonical keys
  repeat. Changing a declaration's name, module, owning scope, or line/column
  changes its `SymbolId`. A named alias keeps its nominal `TypeId` when its
  definition changes; anonymous structural types change IDs when their shape
  changes.
- `ScopeId` and `SyntaxNodeId` are deterministic for the same graph traversal.
  Inserting an earlier scope or expression can change their slots and therefore
  their IDs. These IDs do not yet promise edit-stable syntax tracking.
- `QueryId` is unique and ordered only within one server process.

Callers that need to track a symbol through edits that move source locations or
restructure scopes should use the current source identity and re-resolve it;
this version does not claim that source offsets or traversal slots survive such
edits. The compiler's semantic resolution remains authoritative after every
revision.

## Integration points

`hir_unit` owns its ID registry and exposes the typed IDs on modules, types,
scopes, symbols, declarations, expressions, fields, and generic substitutions.
The VFS owns document, file, and revision IDs. The LSP server assigns query IDs
to requests. No ID requires LLVM state, and HIR construction does not emit LLVM
IR.
