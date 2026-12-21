---
title: Vitte Language Server
description: Implemented LSP lifecycle, synchronization, diagnostics, formatting capability, and current feature gaps.
permalink: /tools/lsp/
section: Tools
section_url: /tools/
---

# Vitte Language Server

`vitte-lsp` is a native C server that communicates over standard input and output. It reuses the compiler for source diagnostics and is launched with:

```sh
vitte lsp --stdio
```

The server synchronizes full document text and publishes compiler-backed diagnostics for the open document. It can use the current document's module paths and installed project package roots when invoking the compiler.

The paired `vittec` compiler also exposes a batch semantic snapshot with `vittec --editor-json SOURCE...`. Its versioned JSON contains resolved compiler scopes and symbols, types, function signatures, aggregate members, visibility, and source locations. This is a whole-input check, not a cursor query; invalid or incomplete source does not yield a successful snapshot. The VS Code extension consumes it for member completion, while the current native LSP does not yet consume it for completion or navigation. See the [semantic snapshot schema]({{ '/tools/compiler-editor-api/' | relative_url }}).

## Formatting

The current `LSP_SYSTEM.md` source documents `textDocument/formatting` for an open document. The server returns one full-document replacement edit generated from the in-memory buffer and negotiated UTF-8, UTF-16, or UTF-32 positions; it does not write the file itself. Range formatting and on-type formatting are not advertised. Invalid source returns an empty edit list and a diagnostic on stderr.

## Not implemented or not advertised

The server does not currently provide completion, hover, signature help, definition or references, rename, code actions, semantic tokens, document/workspace symbols, folding, inlay hints, document links, workspace indexing, asynchronous incremental analysis, or effective cancellation. An editor extension can independently add syntax highlighting or commands, but that is not evidence that the server implements these LSP capabilities.

## Installation and compatibility

The native executable is built with the compiler toolchain and is included in current Linux/macOS source-installer paths. This checkout's tests verify selected protocol behavior on specific hosts. Use the `vitte-lsp` executable from the same toolchain as `vittec` so compiler discovery and diagnostics agree. See [`LSP_SYSTEM.md`](https://github.com/vitte-lang/vitte/blob/main/LSP_SYSTEM.md) and the [platform table]({{ '/compatibility/' | relative_url }}).
