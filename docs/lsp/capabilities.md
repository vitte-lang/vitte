# Protocol and capabilities

The wire protocol is JSON-RPC 2.0 framed with byte-counted `Content-Length`
headers. The server bounds headers to 8 KiB, messages to 16 MiB, JSON nesting to
128 levels, and JSON tokens to one million. It handles fragmented input,
unknown methods, invalid requests, invalid JSON, shutdown, exit, and oversized
or invalid framing without writing ordinary logs to stdout.

Implemented lifecycle and notifications:

- `initialize`, `initialized`, `shutdown`, `exit`.
- `textDocument/didOpen`, `didChange`, `didSave`, `didClose`.
- `textDocument/publishDiagnostics` from the server.
- `$/cancelRequest` is accepted as a notification but cannot cancel the
  synchronous compiler process.

The server negotiates UTF-8, UTF-16, or UTF-32 positions from the client's
`general.positionEncodings`, defaulting to UTF-16. It advertises full document
synchronization (`change: 1`) only. It does not advertise completion, hover,
navigation, references, rename, symbols, semantic tokens, code actions,
range/on-type formatting, code lens, inlay hints, folding, workspace indexing, or pull
diagnostics.
