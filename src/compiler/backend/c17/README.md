# Vitte native C17 backend

This directory contains the compiler-side backend implementation in Vitte.
The bootstrap C implementation is kept under `src/bootstrap/backend/c17` and
is not linked by these modules.

## Pipeline

There are two separate native emission paths:

- `ir_emitter.vitte` accepts a sealed IR context and returns a complete C17
  source string.
- `module.vitte`, `program.vitte`, and `translation_unit.vitte` collect module
  declarations and fragments, then emit the aggregate through `backend.vitte`.
  This assembly path does not call `ir_emitter.vitte`.

`backend.vitte` owns the native C17 output state and callback API.
Its `vitte_c17_file_writer` and `vitte_c17_writer_from_file` helpers adapt a
borrowed `FILE *` to that callback API; they do not close the stream.
`writer.vitte` provides memory, callback, `FILE *`, and path sinks. Path output
uses `C17PathSink` with `vitte_c17_writer_init_path` and an explicit flush.
Reset clears the writer's own output buffer and logical counters. This also
clears memory-writer output; data already delivered to a callback or FILE
cannot be rolled back.

`ast_emitter.vitte` maps optional types to nullable C pointers (reusing pointer
representations for optional pointers, references, and strings). Form layouts
are emitted after their by-value form dependencies; pointer, reference,
optional, and dynamic-array fields do not require a complete nested layout.
By-value form cycles are rejected with a codegen error.

## IR coverage

The IR emitter maps scalar integer, boolean, floating-point, pointer, array,
slice, struct and opaque types. It emits arithmetic and comparison operations,
casts, loads, stores, address calculations, calls, string/slice operations,
conditional and direct branches, returns and unreachable blocks. String
constants are emitted as stable byte arrays, avoiding dependence on the host
execution character set. Strings use NUL termination, so embedded NUL bytes
are rejected before C emission. Concat and substring operations include
runtime helpers only when needed. `phi` values are copied on incoming edges
using temporary snapshots, preserving parallel-copy semantics.
`switch` remains unsupported because the current IR instruction has no case
table.

IR `pick` payload slots are eight bytes each. C17 emission accepts only `bool`,
integer types up to 64 bits, `f32`, `f64`, `char`, and pointers in those slots;
unsupported payload types are rejected before emitting C. Arrays use pointer
representations in the IR backend. Signed narrow-width bitwise results are
converted from their explicit bit pattern, avoiding implementation-defined
out-of-range signed casts. Signed left shifts preserve valid negative results
and abort on overflow or invalid shift counts.

The IR emitter declares aggregate tags before their layouts and emits a C
prototype for every function before any function body, so recursive and
forward calls use valid C17 declarations. Signed integer constants preserve
their IR width, empty structs use the backend's placeholder member, and
bitcasts copy object representations through `memcpy` with a compile-time size
check. The emitter rejects incomplete by-value types, invalid external C
names (including C keywords and reserved leading underscores), generated-name
collisions, weak linkage, and non-C calling conventions with an explicit
error. Internal function symbols include their stable IR function ID, so
same-named imported functions remain distinct. Signed and unsigned integer
arithmetic is range checked; divide-by-zero, signed division overflow, and
invalid shift counts abort instead of invoking C undefined behavior. Float to
integer conversions are range checked. Integer truncation and signed bitwise
results use explicit width-aware bit conversions instead of implementation-
defined out-of-range signed casts.
Ordinary root-level exported AST procedures keep their C symbol when it is a
safe C17 identifier; namespaced exports use the injective `vitte_export_`
mangling. The established `api_` and `vitte_api_` export prefixes retain their
explicit C names and are checked for collisions. `main` is lowered to the
generated C entry wrapper.

The native driver compiles generated C with `-std=c17 -pedantic-errors` and
links with the selected C compiler's math library. Object and executable
outputs are written to unique temporary paths and replace the destination
only after successful compilation or linking.
Configured output limits are checked while both the AST and IR emitters grow
their C source buffers; the driver also accounts for the complete multi-unit
output before accepting it.

## Remaining backend limits

Runtime integer overflow handling is incomplete across the two emission
routes: the IR route checks integer operations, while the AST route still emits
direct C arithmetic and does not honor `overflow_checks` uniformly. The IR
route supports only the host C ABI and the default/C calling conventions;
other conventions fail before emission. C compiler diagnostics are not yet
mapped back to the originating Vitte span. Runtime builtin behavior has not
been fully reconciled between AST and IR routes. Keep release C-29 deferred
until those gaps are closed and the generated C is checked on every supported
host toolchain.

The native Vitte IR declaration and C17 emitter now cover the bootstrap IR's
`Slice` type, `ConstantString` values, and six string/slice opcodes.

## Bootstrap boundary

The files here contain no `extern proc` bindings to `src/bootstrap/backend`.
The root compiler build still uses the bootstrap compiler to compile Vitte
sources; that is a separate bootstrap stage. The C files remain available as
reference until the Vitte compiler can compile itself.
