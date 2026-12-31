---
title: Compiler semantic snapshot for editors
description: Machine-readable semantic scope snapshots emitted by vittec for editor integrations.
permalink: /tools/compiler-editor-api/
section: Tools
section_url: /tools/
---

# Compiler semantic snapshot for editors

`vittec --editor-json` performs the compiler's ordinary parse and semantic check, then writes a versioned JSON snapshot to standard output. It exposes compiler-resolved scope and symbol facts without asking an editor to recreate type checking.

```sh
VITTE_PATH=package vittec --editor-json src/main.vit > semantic.json
```

The option implies `--check` and does not emit LLVM IR. It accepts the same source-file list, target selection, definitions, and import environment as `vittec --check`. Standard input can be selected with `-`. Compiler diagnostics remain on standard error. Invalid or incomplete input produces the ordinary nonzero compiler status and no successful JSON document.

## Schema versions 1 and 2

The top-level object contains:

| Field | Meaning |
| --- | --- |
| `schema` | The fixed string `vitte.semantic-analysis`. |
| `schemaVersion` | Integer schema version. Version 1 is accepted for compatibility; the compiler emits version `2`. |
| `complete` | `true` only for a completed semantic pass. |
| `scopes` | Compiler scopes with response-local numeric `id`, `kind`, and `parent` ID or `null`. |
| `symbols` | Resolved bindings, each associated with its lexical `scope` ID. |
| `imports` | Direct `#import` directives with resolved module paths, source positions, semantic usage, and import-name collisions. |
| `occurrences` | Resolved declaration and use sites in the root source and loaded module units. |
| `calls` | Version 2 only: checked call edges keyed by stable caller and callee `FunctionId`. |

Each symbol includes response-local `id`, local `name`, compiler `qualifiedName`, `kind`, `type`, `mutable`, `exported`, `threadLocal`, and `location`. Version 2 adds nullable `stableId`, `typeId`, and `functionId` strings. Their domains are explicit (`symbol:`, `type:`, and `function:`) so consumers do not lose 64-bit identity through JSON number rounding. Response-local IDs remain scoped to one response. Stable IDs identify entities inside a checked compilation snapshot; they are not promised to survive source edits, target changes, compiler versions, or different module-loading contexts. A declaration visible through more than one lexical scope can appear more than once; use stable identity plus scope and qualified name when identifying an entry.

`location` is `null` when the compiler has no user-source location. Otherwise it contains the source `path`, and zero-based `line` and `character`. The character value follows the compiler's lexer column count; it is not guaranteed to be an LSP UTF-16 column for non-ASCII text or tabs.

Each `occurrences` entry contains `name`, `kind`, `symbolId`, `definition`, `location`, `length`, `declaration`, and `type`. Version 2 adds nullable `stableId` and `typeId`: declaration and use occurrences share the same symbol ID, and field occurrences share their field ID, including fields with the same spelling in different aggregates. `symbolId` remains response-local and field occurrences use `null`. `definition` and `location` have the same location shape as symbols. `length` counts UTF-8 bytes. `type` is the resolved type snapshot, including aggregate members when known. Positions still need conversion to the client's negotiated LSP encoding.

Version 2 `calls` entries contain `callerId`, `calleeId`, `targetSymbolId`, `calleeName`, `length`, and `location`. Caller and callee IDs are `FunctionId` values from the same checked snapshot. The edge is present only when the compiler resolves the callee to a function declaration. The native LSP and VS Code extension use these edges for call hierarchy rather than matching procedure names. The snapshot includes modules loaded by that root compilation; it is not a reverse-import index for every workspace source.

Each `imports` entry has `modulePath`, the compiler-resolved `resolvedPath` (or `null`), `resolved`, `used`, `ambiguous`, and a `location` for the directive. `used` is set when semantic checking resolves a source type or value through that direct import. `ambiguous` is set when imported scopes introduce the same visible name, since reordering those directives could change which declaration wins. The array describes imports in the checked root source and is emitted only after a complete successful semantic pass.

`type` is `null` for unresolved type information. Otherwise it has a compiler type `kind`, human-readable `display`, and byte `size` and `alignment` when known. These layout values depend on the selected target. Function types add a `function` object with ordered parameter names and types, `returnType`, and `variadism` (`none`, `c`, or `slice`). Aggregate types may add `members`: struct and union fields include names, resolved display types, offsets, and sizes; enum members include names.

Example excerpt:

```json
{
  "schema": "vitte.semantic-analysis",
  "schemaVersion": 2,
  "complete": true,
  "scopes": [
    {"id": 0, "kind": "unit", "parent": null},
    {"id": 1, "kind": "function", "parent": 0}
  ],
  "symbols": [
    {
      "id": 0,
      "scope": 0,
      "name": "sum",
      "stableId": "symbol:8a4c26d52a74b81f",
      "typeId": "type:4244b30b781c2f01",
      "functionId": "function:91d57aa2831c4f55",
      "qualifiedName": "sum",
      "kind": "function",
      "type": {
        "kind": "function",
        "display": "function",
        "size": null,
        "alignment": null,
        "function": {
          "parameters": [{"name": "left", "type": "i32"}],
          "returnType": "i32",
          "variadism": "none"
        }
      },
      "mutable": false,
      "exported": false,
      "threadLocal": false,
      "location": {"path": "src/main.vit", "line": 4, "character": 0}
    }
  ],
  "occurrences": [],
  "calls": []
}
```

## Cursor query schema version 1

`vittec --editor-query LINE CHARACTER` resolves the identifier or struct field at one zero-based source position and returns its compiler symbol plus the resolved references retained for that symbol. It accepts exactly one source file, implies `--check`, suppresses LLVM output, and emits one `vitte.semantic-query` JSON object. The source remains a normal compiler input; `-` reads the current editor buffer from standard input.

For stdin-backed editor buffers, pass the saved document path as import context:

```sh
vittec --editor-json --editor-source-path /work/app/main.vit - < current-buffer.vit
```

`--editor-source-path` is accepted with one stdin source in either editor mode and lets relative imports resolve as if the buffer came from that path. `--editor-vfs-snapshot PATH` is accepted with `--editor-json`; it loads open document overlays and deletion tombstones before resolving imports. The snapshot is a local compiler-process input written by the LSP and is not a portable interchange file. Open module buffers take precedence over disk contents.

For `--editor-query`, `LINE` is zero-based. `CHARACTER` is a zero-based compiler lexer column: Unicode scalar values count as one column and tabs advance to the next eight-column tab stop. An LSP client must convert its UTF-16 position before making the request.

The result contains `schema`, `schemaVersion`, `complete`, the queried `position`, `symbol`, and `references`. `symbol` is `null` when the cursor is not on a compiler-resolved identifier or field. Otherwise it includes a response-local symbol ID, qualified name, kind, type, and declaration location. Scope symbols also include mutability and visibility. Field identities use their source declaration location, so concrete generic field instantiations refer back to the same declaration. Each reference has a source `path`, zero-based compiler `line` and `character`, identifier `length`, and a `declaration` flag.

When the position is inside the callee of a checked call or inside a checked field/index chain, an optional `expression` object reports the enclosing postfix expression `kind` (`call`, `field`, or `index`) and its checked `type`. When the position is inside a checked call's callee, optional `call.type` separately reports that call's result type, even if a surrounding member chain has another final type. This lets an editor follow results such as `make().inner.value` without re-deriving receiver types from the source text. The `symbol` remains the identifier or field directly under the cursor; `expression.type` describes the enclosing postfix expression.

The persistent `vittec serve --stdio` server analyzes an opened document revision with `--editor-json`, retains that checked snapshot in the server process, and serves supported standard LSP requests plus `vitte/typeInformation` and the versioned `vitte/semanticSnapshot` method from it. Hover, definition, references, semantic tokens, inlay hints and call hierarchy therefore do not start a compiler process or rerun semantic analysis for each cursor position. The snapshot method returns the same schema v2 analysis held for the open document; it does not run LLVM generation. For a successfully analyzed document with no imports, adding or removing only whitespace or line comments at end of file preserves the checked snapshot and diagnostics: the server advances the document revision and skips another compiler invocation. It does not reuse parser, type-checker or HIR objects for other edits. Code edits, edits before the end of the source, imported documents, and invalid prior analyses still run a complete analysis.

The separately maintained VS Code language server routes supported semantic requests through this persistent stdio session. For older compiler versions or an unavailable persistent server, it can use the cancellable `--editor-query` compatibility path, which starts a compiler process on a cache miss. The cursor query returns resolved occurrences in the root source and loaded module units, but not a complete workspace-wide graph of every possible importer. The CLI query does not preserve compiler state across uncached requests.

## Boundaries

`--editor-json` remains a whole-input snapshot. `--editor-query` is a one-position request over a complete check, so invalid or incomplete source does not yield partial semantic results. It does not preserve compiler state across requests or return a complete workspace-wide reference graph. The native server reuses the whole-input snapshot across cursor requests for the current open document revision and for the narrow trailing-trivia case described above; it does not yet expose a general `vitte/semanticQuery` endpoint or incrementally reuse parser/type-checker/HIR state after code edits. `vitte/statistics` reports `semanticReuse.total` and `semanticReuse.trailingTrivia`; `analysisRuns` counts full compiler analyses. Vitte does not currently support overloaded procedure declarations or generic procedure instantiation; call types and signatures reflect the callable selected by the active compiler grammar and checker. Generic aggregate fields report concrete substituted types when a concrete instantiation is checked. Scope-local IDs are not persistent database keys.

The native `vitte-lsp` consumes the batch semantic snapshot for open documents. The separately maintained Vitte VS Code extension requests that snapshot from the persistent server for checked inlay hints, declaration lenses and function-identity call hierarchy. Its cursor-query compatibility path is used only when the persistent server is unavailable or unsupported; field rename refuses to use unchecked same-name matches when compiler-resolved references are unavailable. Semantic tokens use compiler occurrence roles for checked source and lexical coloring for incomplete or unclassified spans. References remain scoped to checked occurrences in the root source and loaded modules, with a bounded workspace source scan for unavailable symbol classes and reverse importers. The `--editor-json` import facts support removal of resolved, unused, non-ambiguous imports and sorting of contiguous groups whose imported names do not collide. Add-import fixes require one source candidate and a compiler query proving that the missing symbol resolves to that candidate's declaration. `Fix All` combines non-overlapping safe imports, whitespace, and compiler edits. Invalid or incomplete input receives no compiler-backed import refactorings. See the [native language server]({{ '/tools/lsp/' | relative_url }}) and [VS Code extension]({{ '/tools/vscode-extension/' | relative_url }}) pages for their current capabilities.
