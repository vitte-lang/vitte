# Vitte editor support

`syntax/grammar.ebnf` and `syntax/keywords.txt` are the source of truth for
editor tokens. The supported source extensions are `.vit` and `.vitl`; the
obsolete `.vitte` alias is not registered. Blocks use four-space significant
indentation and `#` line comments, as in the compiler grammar.

## Available integrations

The native `vitte-lsp` executable is implemented in C and is installed next to
`vittec` by the Linux and macOS installers. At this stage it provides the LSP
3.17 lifecycle, full document synchronization, negotiated UTF-8/16/32 position
encodings, and diagnostics produced by `vittec --check`. It deliberately does
not advertise completion, hover, navigation, refactoring, semantic tokens,
formatting, or indexing until those features use compiler-owned semantic data.
See `LSP_SYSTEM.md` for the tested scope and platform limits.

- **Vim/Neovim:** add `editors/vim` to `runtimepath`; file detection,
  highlighting, indentation, completion, quickfix `check`, and helper commands
  for build, run, QBE IR, formatting, and symbols.
- **Emacs:** load `editors/emacs/vitte-mode.el`; highlighting, indentation,
  completion, formatting, check/build/run/IR commands, and optional Eglot LSP.
- **Geany:** install with `./editors/geany/install_geany.sh`; filetype,
  snippets, compiler actions, and the helper LSP service.
- **Nano:** load `editors/nano/vitte.nanorc`.
- **VS Code/VSCodium:** the extension source and TextMate grammar are in
  `vscode/VitteLangVsCode-main`; extension installation is performed by that
  editor's extension manager. The Windows helper accepts only a local VSIX and
  verifies its publisher, name, and SHA-256 before invoking the editor CLI.
  The extension uses its bundled TypeScript service by default. Its optional
  `vitte.lsp.path` setting can launch the native C server for diagnostics;
  that external client connection has not yet been smoke-tested in VS Code.
- **Neovim:** a manual Neovim 0.11+ configuration example is in
  `editors/neovim/vitte-lsp.lua`.
- **Helix:** a manual language-server stanza is in
  `editors/helix/languages.toml`; its Tree-sitter grammar setup remains a
  separate requirement.
- **Tree-sitter:** grammar, generated parser, and highlight queries are in
  `editors/tree-sitter`.

Sublime Text, Kate, Gedit/GNOME Text Editor, TextMate, BBEdit, Zed, Micro,
JetBrains IDEs, and Notepad++ do not yet have maintained native-LSP adapters in
this repository. Clients that support generic LSP can launch `vitte-lsp`, but
that fact alone is not an official tested editor integration.

`make install` and the Linux/macOS package installers place these resources in
`$PREFIX/share/vitte/editors/` and the LSP pages in
`$PREFIX/share/doc/vitte/lsp/`. They do not edit editor preferences or install
extensions automatically. Geany's own installer can add/remove its scoped
integration. Vim, Emacs, Nano, and VS Code can be configured using their
documented local integration paths; unrelated settings remain untouched by
the Vitte package uninstaller.

The compiler driver currently supports `check`, `emit-ir`, `build`, and `run`.
Editor helpers do not invent compiler commands for AST, lexer, parser, or test
execution. The helper adds local-only formatting, symbol listing and tags.

## Snippets and helper

The validated snippet source is `snippets/catalog.json`; generated files are
kept alongside the Vim, Emacs, Geany, and VS Code integrations.

```sh
python3 -m editors.cli --help
python3 editors/vitte-editor snippets
python3 editors/vitte-editor lsp --stdio
python3 editors/sync_grammar.py
```

Set `VITTE_BINARY` or the editor-specific compiler option if `vitte` is not on
`PATH`. The repository driver is `.bin/vitte`.

## Checks

```sh
python3 editors/tests/check.py
python3 editors/tests/test_tools.py
npm --prefix editors/tree-sitter test
python3 editors/sync_grammar.py --check
```
