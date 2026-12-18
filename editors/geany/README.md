# Vitte support for Geany

This integration configures `.vit` programs and `.vitl` modules, indentation and
syntax highlighting from the current reserved-word/type set. It adds editor
commands backed by the existing `vitte` driver and the local helper.

## Install

```sh
./editors/geany/install_geany.sh
```

Use `GEANY_HOME=/path/to/geany` to select a configuration directory. The
installer supports `--dry-run`, `--no-backup`, `--wd=file|project|current`, and
`--uninstall`. Restart Geany after installation.

## File and project actions

The filetype menu offers Check, Build, Run, Emit IR, formatting, symbols, and
project check/format. Compiler diagnostics use the compiler's existing
`file:line:column: error: message` output. There are no separate compiler
commands for lexing, parsing, AST dumps, or test declarations.

The helper also provides a small LSP service for token highlighting,
completion, navigation, and diagnostics by invoking `vitte check` on a
temporary copy of the current buffer. It does not claim semantic features that
the compiler does not expose. Python 3 is required for the helper.

Installation records files and settings it changes. Uninstall restores files
that have not been edited since installation.
