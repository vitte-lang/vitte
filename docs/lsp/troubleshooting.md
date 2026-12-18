# Troubleshooting

- If diagnostics say `vittec` is missing, set `VITTEC` to the matching
  compiler executable. The server writes startup and process errors to stderr.
- If a standard or local import is unresolved, check `VITTE_PATH`, the
  workspace `package/` directory, and `.vitte/packages/`.
- If diagnostics lag or show `LSP001`, simplify the current file or inspect
  compiler stderr; the current synchronous analysis limit is five seconds.
- The server negotiated full text synchronization. Incremental `didChange`
  ranges are logged and ignored; a conforming client must send full text.
- Windows native execution is not supported. Running the Linux binary under
  WSL checks Linux programs and is not Windows-native LSP support.
