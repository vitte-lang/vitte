# Vitte editor support

`syntax/grammar.ebnf` and `syntax/keywords.txt` are the source of truth for
editor tokens. The supported source extensions are `.vit` and `.vitl`; the
obsolete `.vitte` alias is not registered. Blocks use four-space significant
indentation and `#` line comments, as in the compiler grammar.

## Available integrations

The native `vitte-lsp` executable is implemented in C and is installed next to
`vittec` by the Linux and macOS installers. It implements the LSP lifecycle,
versioned full-document synchronization, negotiated UTF-8/16/32 position
encodings, compiler diagnostics, formatting, and the semantic document
requests listed in `LSP_SYSTEM.md`. It keeps a semantic snapshot for an open
document version; each open or edit still runs a full compiler semantic pass,
while hover and navigation read the resident snapshot. Closed workspace files
are not indexed exhaustively. See `LSP_SYSTEM.md` for exact capabilities and
platform limits.

- **Vim/Neovim:** add `editors/vim` to `runtimepath`; file detection,
  highlighting, indentation, completion, quickfix `check`, and helper commands
  for build, run, LLVM IR, formatting, and symbols.
- **Emacs:** load `editors/emacs/vitte-mode.el`; highlighting, indentation,
  completion, formatting, check/build/run/IR commands, and optional Eglot LSP.
- **Geany:** install with `./editors/geany/install_geany.sh`; filetype,
  snippets, compiler actions, and the helper LSP service.
- **Nano:** load `editors/nano/vitte.nanorc`.
- **VS Code/VSCodium:** the official extension is maintained in the separate
  `vitte-lang/VitteLangVsCode` repository. Its client and TypeScript language
  server are separate from this native C LSP. It can select an external stdio
  server; see the extension's versioned capability and test documentation
  before treating that integration or a platform as validated.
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
