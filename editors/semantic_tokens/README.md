# Vitte editor service

`engine.py` provides a lightweight lexer, UTF-16 ranges, local symbol indexing,
semantic-token classification, and a formatter that expands leading tabs to
four-space indentation. Its vocabulary is packaged in
`grammar/vitte_highlight_grammar.json` and checked against
`syntax/keywords.txt`; types and lexical forms follow `syntax/grammar.ebnf`.

`diagnostics.py` checks a temporary copy of an unsaved buffer with the real
`vitte check` command and maps the compiler's `file:line:column: error: ...`
output to LSP diagnostics. The helper does not depend on a JSON diagnostic mode.
`server.py` implements stdio LSP features including incremental sync, semantic
tokens, local completion/navigation, signatures, workspace symbols, formatting,
and compiler-backed diagnostics.

Launch with `editors/vitte-editor lsp --stdio`. Initialization options accept a
`compiler` executable and a `diagnostics` boolean. Set the compiler to the
repository's `.bin/vitte` driver or an installed `vitte` command.

The local symbol index is intentionally approximate; `vitte check` remains the
authoritative parser and semantic validator. Formatting only normalizes leading
whitespace and does not rewrite program structure.
