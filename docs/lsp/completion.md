# Completion and semantic features

Completion, completion-item resolution, hover, definition, declaration,
type-definition, implementation, references, rename, signature help,
semantic tokens, document/workspace symbols, code actions, inlay hints, code
lens, folding, and call/type hierarchy are not implemented by the native
server. It does not advertise these capabilities.

The compiler does not yet expose a stable editor-facing semantic snapshot for
unsaved documents. Implementing these features correctly requires a compiler
API that returns symbol identities, scopes, inferred types, source ranges,
documentation, and diagnostics without terminating the server on incomplete
input. Until then, a text-based completion or rename implementation would
produce incorrect results for shadowed names and incomplete programs.

The native C server delegates full-document formatting to the same
`vitte-fmt` engine used by the CLI and returns a TextEdit against the open
buffer. Range and on-type formatting remain unavailable; the server does not
provide a second formatter.
