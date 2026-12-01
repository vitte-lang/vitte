# Native Vitte source manager

`source.vitte` implements all source-manager functions from
`src/bootstrap/source/source.h` using Vitte strings and arrays. It has no
`export extern proc` bindings and depends only on the native Unicode module.

The manager owns registered names, paths, source contents, and line-offset
indexes. Source IDs are stable, one-based, and bounded to the parser's 32-bit
file-ID range. Nonempty paths must be unique. Input source must be valid UTF-8.

Line indexing recognizes LF, CRLF, and lone CR. Locations use 1-based lines
and columns; UTF-8 scalars count as one column and tabs advance four columns.
Slices and spans use half-open byte offsets. Validation and fingerprints avoid
pointer values and allocator state.
