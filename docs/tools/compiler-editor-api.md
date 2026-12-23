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

The option implies `--check` and does not emit QBE IR. It accepts the same source-file list, target selection, definitions, and import environment as `vittec --check`. Standard input can be selected with `-`. Compiler diagnostics remain on standard error. Invalid or incomplete input produces the ordinary nonzero compiler status and no successful JSON document.

## Schema version 1

The top-level object contains:

| Field | Meaning |
| --- | --- |
| `schema` | The fixed string `vitte.semantic-analysis`. |
| `schemaVersion` | Integer schema version, currently `1`. |
| `complete` | `true` only for a completed semantic pass. |
| `scopes` | Compiler scopes with response-local numeric `id`, `kind`, and `parent` ID or `null`. |
| `symbols` | Resolved bindings, each associated with its lexical `scope` ID. |
| `imports` | Direct `#import` directives with resolved module paths, source positions, semantic usage, and import-name collisions. |

Each symbol includes response-local `id`, local `name`, compiler `qualifiedName`, `kind`, `type`, `mutable`, `exported`, `threadLocal`, and `location`. IDs are only stable within one response. A declaration visible through more than one lexical scope can appear more than once; use scope and qualified name together when identifying an entry.

`location` is `null` when the compiler has no user-source location. Otherwise it contains the source `path`, and zero-based `line` and `character`. The character value follows the compiler's lexer column count; it is not guaranteed to be an LSP UTF-16 column for non-ASCII text or tabs.

Each `imports` entry has `modulePath`, the compiler-resolved `resolvedPath` (or `null`), `resolved`, `used`, `ambiguous`, and a `location` for the directive. `used` is set when semantic checking resolves a source type or value through that direct import. `ambiguous` is set when imported scopes introduce the same visible name, since reordering those directives could change which declaration wins. The array describes imports in the checked root source and is emitted only after a complete successful semantic pass.

`type` is `null` for unresolved type information. Otherwise it has a compiler type `kind`, human-readable `display`, and byte `size` and `alignment` when known. These layout values depend on the selected target. Function types add a `function` object with ordered parameter names and types, `returnType`, and `variadism` (`none`, `c`, or `slice`). Aggregate types may add `members`: struct and union fields include names, resolved display types, offsets, and sizes; enum members include names.

Example excerpt:

```json
{
  "schema": "vitte.semantic-analysis",
  "schemaVersion": 1,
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
  ]
}
```

## Cursor query schema version 1

`vittec --editor-query LINE CHARACTER` resolves the identifier or struct field at one zero-based source position and returns its compiler symbol plus the resolved references retained for that symbol. It accepts exactly one source file, implies `--check`, suppresses QBE output, and emits one `vitte.semantic-query` JSON object. The source remains a normal compiler input; `-` reads the current editor buffer from standard input.

For stdin-backed editor buffers, pass the saved document path as import context:

```sh
vittec --editor-query 12 8 --editor-source-path /work/app/main.vit - < current-buffer.vit
```

`LINE` is zero-based. `CHARACTER` is a zero-based compiler lexer column: Unicode scalar values count as one column and tabs advance to the next eight-column tab stop. An LSP client must convert its UTF-16 position before making the request. `--editor-source-path` is accepted only with one stdin source and lets relative imports resolve as if the buffer came from that path.

The result contains `schema`, `schemaVersion`, `complete`, the queried `position`, `symbol`, and `references`. `symbol` is `null` when the cursor is not on a compiler-resolved identifier or field. Otherwise it includes a response-local symbol ID, qualified name, kind, type, and declaration location. Scope symbols also include mutability and visibility. Field identities use their source declaration location, so concrete generic field instantiations refer back to the same declaration. Each reference has a source `path`, zero-based compiler `line` and `character`, identifier `length`, and a `declaration` flag.

When the position is inside the callee of a checked call or inside a checked field/index chain, an optional `expression` object reports the enclosing postfix expression `kind` (`call`, `field`, or `index`) and its checked `type`. When the position is inside a checked call's callee, optional `call.type` separately reports that call's result type, even if a surrounding member chain has another final type. This lets an editor follow results such as `make().inner.value` without re-deriving receiver types from the source text. The `symbol` remains the identifier or field directly under the cursor; `expression.type` describes the enclosing postfix expression.

The separately maintained VS Code language server issues this query against the latest document version for hover, definition, member completion, references, and field rename. It cancels obsolete subprocess requests and keeps a short cache for the same source version and cursor. This compiler change provides the query contract; it does not modify the extension repository. The compiler still performs a full semantic pass per uncached query; this API does not incrementally reuse parser or type-checker state. References include resolved occurrences in the root source and its loaded module units, but they are not a complete workspace-wide graph of every possible importer.

## Boundaries

`--editor-json` remains a whole-input snapshot. `--editor-query` is a one-position request over a complete check, so invalid or incomplete source does not yield partial semantic results. It does not preserve compiler state across requests or return a complete workspace-wide reference graph. Vitte does not currently support overloaded procedure declarations or generic procedure instantiation; call types and signatures reflect the callable selected by the active compiler grammar and checker. Generic aggregate fields report concrete substituted types when a concrete instantiation is checked. Scope-local IDs are not persistent database keys.

The native `vitte-lsp` does not yet consume the cursor-query API. The Vitte VS Code extension uses the query for compiler-resolved hover and definitions, checked member completion through expression chains, references in the root source's loaded module units, and field rename from those checked locations. It refuses field rename when checked references are unavailable, because source-name matching alone cannot distinguish same-named fields on unrelated types. The `--editor-json` import facts support removal of resolved, unused, non-ambiguous imports and sorting of contiguous groups whose imported names do not collide. Add-import fixes require one source candidate and a cursor query proving that the missing symbol resolves to that candidate's declaration. `Fix All` combines non-overlapping safe imports, whitespace, and compiler edits. Invalid or incomplete input receives no compiler-backed import refactorings. See the [native language server]({{ '/tools/lsp/' | relative_url }}) and [VS Code extension]({{ '/tools/vscode-extension/' | relative_url }}) pages for their current capabilities.
