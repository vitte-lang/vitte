# Architecture

`lsp/main.c` handles command-line options. `lsp/transport.c` reads and writes
LSP frames; `lsp/json.c` validates bounded JSON and exposes its fields;
`lsp/server.c` owns lifecycle, documents, positions, diagnostics, and compiler
process management.

The server is a small POSIX C process with no external JSON library. It invokes
the configured `VITTEC` executable (or discovers the sibling/PATH `vittec`)
using `fork` and `exec`, passes the current in-memory document to
`vittec --check --diagnostic-format json -` over a pipe, and translates the
compiler's diagnostics to `textDocument/publishDiagnostics`. This reuses the
real lexer, parser, type checker, import resolver, and diagnostic codes. It
does not link or execute QBE.

Compiler subprocesses run with the workspace as their working directory and
an explicit `VITTE_PATH` assembled from the source directory, workspace package
directories, the installed standard library, and the caller's existing search
path. The source text remains in memory in the server and pipe; no scratch
source file is created. Imported files are read by the compiler using its
normal import resolver.

The current implementation handles one protocol message and one compiler
analysis at a time. It has no project index, semantic cache, background worker,
or request cancellation. An analysis is terminated after five seconds.
