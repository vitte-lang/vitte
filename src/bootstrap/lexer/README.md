# Bootstrap C lexer

`lexer.c` implements the C17 seed lexer. Its input buffer is borrowed and must
remain valid while tokens are used; token lexemes point into that buffer.
Offsets and half-open spans use bytes. Lines and columns are 1-based, count
Unicode scalar values, and advance four columns for each tab. LF, CRLF and CR
each start one new line. A leading UTF-8 BOM is skipped while byte offsets
remain anchored to the original input.

Identifiers use Unicode 16.0.0 `XID_Start` and `XID_Continue` rules, with
underscore accepted at the start. The lexer supports binary, octal, decimal
and hexadecimal integers; decimal and hexadecimal floats; separators; checked
unsigned 64-bit integer bounds; strings and character literals; nested block
comments; and longest-match operators.

String and character escapes are `\\`, `\'`, `\"`, `\0`, `\a`, `\b`, `\f`,
`\n`, `\r`, `\t`, `\v`, `\xNN`, `\uNNNN` and `\UNNNNNNNN`. Line comments
end at LF or CR. Invalid UTF-8, identifiers, literals, escapes and explicitly
invalid operator spellings produce bounded diagnostics with byte spans.

Defaults are 1 GiB per source, 16,777,216 tokens and 4,096 nested block
comments. The lexer exposes configurable limits, validation, statistics,
fingerprints and reset/destroy lifecycle operations. The native compiler uses
the Vitte implementation in `src/compiler/lexer/lexer.vitte`; this C module is
used by the bootstrap compiler and compatibility tests.
