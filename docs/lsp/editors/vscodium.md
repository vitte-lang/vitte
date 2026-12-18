# VSCodium

The Vitte extension uses its bundled TypeScript language service by default.
Set its `vitte.lsp.path` setting to an explicit native `vitte-lsp` executable
to select the C server; this provides compiler diagnostics and document
synchronization only. No VSCodium client test is claimed.
