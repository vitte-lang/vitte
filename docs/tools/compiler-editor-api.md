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

Each symbol includes response-local `id`, local `name`, compiler `qualifiedName`, `kind`, `type`, `mutable`, `exported`, `threadLocal`, and `location`. IDs are only stable within one response. A declaration visible through more than one lexical scope can appear more than once; use scope and qualified name together when identifying an entry.

`location` is `null` when the compiler has no user-source location. Otherwise it contains the source `path`, and zero-based `line` and `character`. The character value follows the compiler's lexer column count; it is not guaranteed to be an LSP UTF-16 column for non-ASCII text or tabs.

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

## Boundaries

This is a whole-input snapshot. It does not answer cursor-position queries, return reference edges, provide overload resolution by call-site location, preserve a snapshot for invalid intermediate source, or send incremental updates. Generic aggregate declarations that do not have a concrete resolved layout may not include a concrete member shape. Scope-local IDs are not persistent database keys.

The native `vitte-lsp` does not yet consume this snapshot for completion or navigation. The Vitte VS Code extension uses it to augment member completion with compiler-resolved fields, including inferred local aggregate types, when the current source can be checked. Invalid or incomplete input falls back to bounded source-derived results, and other extension features remain source-derived unless their documentation says otherwise. The snapshot is still a batch interface, not a cursor query or incremental editor protocol. See the [native language server]({{ '/tools/lsp/' | relative_url }}) and [VS Code extension]({{ '/tools/vscode-extension/' | relative_url }}) pages for their current capabilities.
