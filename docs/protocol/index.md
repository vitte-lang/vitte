---
title: Compiler and editor protocols
description: JSON-RPC LSP transport, lifecycle, negotiated encoding, and versioned Vitte extensions.
permalink: /protocol/
section: Implementation
section_url: /compiler/
---

# Compiler and editor protocols

The native language server speaks JSON-RPC 2.0 over stdio with LSP
`Content-Length` framing. Stdout is protocol-only; diagnostics and service
logs are written to stderr. The implementation and current capability table
are maintained on the [Language Server]({{ '/tools/lsp/' | relative_url }})
page and in [`LSP_SYSTEM.md`](https://github.com/vitte-lang/vitte/blob/main/LSP_SYSTEM.md).

## Session and text model

The server implements `initialize`, `initialized`, `shutdown`, `exit`, full
document synchronization, and workspace/document notifications. It accepts
UTF-8, UTF-16, or UTF-32 position encoding negotiation; UTF-16 is the default.
Documents carry versions, and stale updates are ignored. Editor buffers and
VFS snapshots take priority over disk contents while open.

The Vitte extension negotiation is
`initialize.params.experimental.vitte.protocolVersion: 1`. The supported
custom requests are `vitte/session`, `vitte/typeInformation`, and
`vitte/statistics`; their schemas and limits are listed in the LSP reference.
Unknown request methods return JSON-RPC method-not-found errors. Unknown
notifications do not receive replies.

## Implemented and absent capabilities

Current document requests include diagnostics, hover, completion and resolve,
signature help, definitions, declarations, type definitions, references,
rename and prepare-rename, document symbols, semantic tokens, inlay hints,
formatting, highlights, links, folding, and selection ranges. Only advertised
requests are part of the server contract.

The server does not advertise workspace symbols, implementations, code
actions, code lens, call hierarchy, or type hierarchy. It has no exhaustive
closed-file workspace index. Cancellation is cooperative; synchronous
analysis triggered by a document change is not interrupted by a later
`$/cancelRequest` notification.

## Analysis boundary

The server process stays alive across requests, but document analysis invokes
the compiler's editor JSON path when an opened document changes. That path
does not emit LLVM IR. Hover and other lookups over the accepted snapshot do
not invoke a compiler process per request. Each change still performs a full
semantic pass for the document and its loaded module graph; the server does
not keep compiler frontend state or index all closed workspace files.

See [VFS]({{ '/architecture/vfs/' | relative_url }}) for URI, overlay,
snapshot, rename, and deletion rules and [semantic snapshot API]({{
  '/tools/compiler-editor-api/' | relative_url }}) for JSON field semantics.
