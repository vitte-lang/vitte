# Visual Studio Code

The extension in `vscode/VitteLangVsCode-main` runs its bundled TypeScript
language service by default. To select the native C process instead, configure
the executable and arguments in the workspace or user settings:

```json
{
  "vitte.lsp.path": "/absolute/path/to/vitte-lsp",
  "vitte.lsp.args": ["--stdio"]
}
```

The extension recognizes the native server's compiler-release version string
when it is selected as an external executable. Its native feature set is only
document synchronization and compiler diagnostics. The VS Code handshake has
not yet been exercised end to end with this native server; the extension's
bundled TypeScript server remains the normal, separately implemented service.
