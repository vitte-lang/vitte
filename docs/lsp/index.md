# Vitte Language Server

`vitte-lsp` is a native C program using the Language Server Protocol over
stdin/stdout. It is installed beside `vittec` on the POSIX platforms for which
the source installer currently builds. The only implemented language feature
is compiler-backed diagnostics; the server does not claim IDE features it
cannot compute from compiler data.

```sh
vitte-lsp --stdio
vitte lsp
```

The process is local and offline. It sends open document text through stdin to
the local `vittec --check` process. It does not write editor buffers into the
workspace, invoke QBE, run program code, install dependencies, or contact the
package registry.

Read [architecture](architecture.md), [installation](installation.md),
[capabilities](capabilities.md), [diagnostics](diagnostics.md),
[performance limits](performance.md), and
[troubleshooting](troubleshooting.md). Editor examples are in
[`editors/`](editors/).
