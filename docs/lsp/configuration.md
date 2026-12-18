# Configuration

The server uses the ordinary environment variables already understood by
Vitte:

| Variable | Use |
| --- | --- |
| `VITTEC` | Explicit path to the matching compiler. |
| `VITTE_PATH` | Colon-separated compiler module search path. |
| `VITTE_PACKAGE_PATH` | Fallback module path when `VITTE_PATH` is unset. |

Workspace initialization uses `rootUri`, then the first `workspaceFolders`
entry, then legacy `rootPath`, then the process working directory. Analysis
adds the workspace's `.vitte/packages` and `package/` directories when present.

No `workspace/configuration` settings are advertised. There is no LSP setting
for diagnostics, package indexing, or trace level yet.
