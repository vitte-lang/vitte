# Native Vitte lexer

`lexer.vitte` is the native compiler lexer, implemented in Vitte. Its token
kinds, public function names and helper queries mirror
`src/bootstrap/lexer/lexer.h`; the module has no `export extern proc` bindings.

## Contract

- Source offsets and token spans are half-open byte ranges.
- Lines and columns are 1-based. Columns count Unicode scalar values; each tab
  advances four columns. LF, CRLF and CR each start one new line. Byte spans
  and columns are tracked independently.
- The lexer stores tokens in a Vitte array and owns a terminated copy of each
  token lexeme. `reset` and `destroy` release those copies.
- UTF-8 decoding and identifier classification use
  `compiler::unicode::unicode`; identifiers follow the full Unicode 16.0.0
  XID_Start and XID_Continue tables, with underscore accepted at the start.
- A UTF-8 BOM is skipped at the beginning of a source file. It remains part of
  the source byte offsets, so the first token begins after the three BOM bytes.
- Whitespace and comments are skipped. Block comments may nest up to the
  configured depth.
- Number support includes binary, octal, decimal and hexadecimal integers,
  decimal and hexadecimal floats, digit separators, and checked unsigned
  64-bit integer range validation. A leading minus is a separate token.
- String and character literals validate the bootstrap escape set.
- Supported escapes are `\\`, `\'`, `\"`, `\0`, `\a`, `\b`, `\f`, `\n`,
  `\r`, `\t`, `\v`, `\xNN`, `\uNNNN` and `\UNNNNNNNN`.
- Operators use longest-match ordering. The lexer also recognizes several
  explicitly invalid operator spellings as one diagnostic span.
- `//` comments end at LF or CR; nested `/* ... */` comments are supported.
- Source size defaults to 1 GiB, token count to 16,777,216, and nested comment
  depth to 4,096. Limits can be lowered through `vitte_lexer_set_limits`.
- Token limits, validation, statistics and FNV fingerprints are implemented
  in Vitte.

The native frontend pipeline calls this lexer directly and converts its token
records for the parser. The C lexer under `src/bootstrap/` remains the seed's
reference implementation; it is not the active lexer inside the native
frontend. The root build uses that seed to compile the Vitte frontend modules.

The lexer is intentionally a whole-source pass: `vitte_lexer_run` emits the
complete token array, including EOF. Call `vitte_lexer_reset` to reuse a lexer
for another source, or `vitte_lexer_destroy` when the token stream is no longer
needed.
