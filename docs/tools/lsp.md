---
title: Vitte Language Server
description: Persistent JSON-RPC semantic server for Vitte editors.
permalink: /tools/lsp/
section: Tools
section_url: /tools/
---

# Vitte Language Server

Start the persistent server with:

```sh
vittec serve --stdio
```

The command is also available as `vitte-lsp --stdio`. The stdio transport uses
JSON-RPC 2.0 messages framed with `Content-Length` headers. The server follows
the LSP lifecycle (`initialize`, `initialized`, `shutdown`, `exit`) and supports
UTF-8, UTF-16, or UTF-32 positions negotiated during initialization. One server
process is one editor session. The VFS retains multiple workspace roots,
canonicalizes file URIs through symlinks, and reanalyzes open documents when
workspace roots change.

An editor can negotiate the versioned Vitte protocol by sending
`initialize.params.experimental.vitte.protocolVersion: 1`. An unsupported
version is rejected. The server also provides `vitte/session`,
`vitte/typeInformation`, and `vitte/statistics`; statistics use the
`vitte.server-statistics` schema version 1.

`vitte/statistics` reports analysis durations, counts, diagnostics, semantic
requests, document invalidations, cancellation notifications, process CPU, and
peak RSS. The server reports resident document snapshots but does not yet
measure general snapshot cache hits or misses. `semanticReuse` counts one
narrow case: adding or removing trailing whitespace or a line comment in a
valid document with no imports reuses its snapshot and diagnostics. Cancellation
counts are received notifications; requests are synchronous and may already
have completed. See the [observability guide]({{ '/observability/' | relative_url }})
for field definitions and the distinction between server and compiler process
metrics.

## Semantic requests

The server implements diagnostics and full document synchronization, full and
range formatting, newline-triggered on-type formatting, hover, completion and
completion resolve, signature help, definition, declaration and type definition,
references, document highlights, import links, folding and selection ranges,
inlay hints for inferred local variable types, prepare rename and rename,
document symbols, and full semantic tokens. It accepts `$/cancelRequest`; semantic lookups are short synchronous
queries over cached snapshots, so a cancellation arriving after a response has
completed has no effect. Compiler analysis is bounded by a five-second timeout.

Opening or changing a document runs the compiler's parse and semantic check for
that new document version and stores the resulting semantic snapshot in the
server process, except for the narrow trailing-trivia reuse case described
above. Code edits still rerun the full compiler frontend; parser, type-checker,
and HIR objects are not incrementally reused across them. Hover, navigation,
references, rename, symbols, and type information then read the current
snapshot without starting another compiler process.
Analysis uses `vittec --editor-json`, which does not emit LLVM IR. Unsaved text
from `didOpen`, `didChange`, and `didSave` is the input. A point-in-time VFS
snapshot carries open imported documents into the compiler process, so their
editor buffers take precedence over disk contents. File create, delete, rename,
and watched-change notifications update VFS state and reanalyze open documents.
Editor parsing recovers at statement and declaration boundaries. It keeps
complete declarations and statements around an incomplete line, while omitting
the malformed statement or declaration from that analysis. Syntax diagnostics
are still published, and semantic queries can use the unaffected symbols. The
normal compiler path remains fail-fast and uses the same official grammar.

The snapshot records resolved declarations and occurrences in the root source
and its loaded modules. Workspace symbols are not advertised because the server
does not index every file in the project. Completion supports visible snapshot
symbols and direct aggregate member access such as `value.field`; it does not
evaluate arbitrary expressions to infer a completion receiver. Formatting
does not write files itself. Range formatting returns an edit only when the
formatter can preserve all text outside the requested full-line range.

Implementation, code actions, code lens, call hierarchy, type hierarchy, and
workspace symbols are not advertised because the current semantic snapshot does
not provide the required relationships or an exhaustive closed-file index.

Non-file URIs can hold virtual documents; relative disk imports are unavailable
for those documents. Closing a document drops its editor overlay and returns
reads to the disk backend. The VFS tracks deletion tombstones and rekeys open
buffers on file rename. See the [VFS architecture]({{ '/architecture/vfs/' | relative_url }})
for the snapshot format and overlay rules.

See the [semantic snapshot schema]({{ '/tools/compiler-editor-api/' | relative_url }})
for the versioned compiler data consumed by the server.

## Platform support

The native stdio server currently uses POSIX process and pipe APIs and is built
for supported Linux and macOS toolchains. `vittec serve --stdio` locates the
matching `vitte-lsp` beside `vittec` or on `PATH`; `VITTEC` can select the
compiler used for document analysis. Use binaries from the same toolchain so
the language server, compiler, and semantic snapshot schema agree.
