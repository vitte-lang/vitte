# Bootstrap IR

This ISO C17 IR is used by the bootstrap compiler between validated HIR and
the C17 backend. The native Vitte IR implementation lives in
`src/compiler/ir/ir.vitte`; its lowering subset is documented separately.

## Storage and contract

- `vitte_ir_context_t` owns dynamically resized arrays for strings, types,
  values, instructions, blocks, functions, and globals.
- Public IDs are stable, 1-based IDs; zero means absent or invalid.
- Instruction operands and function signatures use checked dynamic storage.
- Calls are checked against the callee signature and have no fixed
  three-argument limit. The configured IR value and allocation limits still
  apply.
- `vitte_ir_seal` validates the complete module and marks it immutable. A
  failed seal or HIR lowering marks the context failed. The C17 emitter accepts
  only sealed, validated IR.
- The IR type enum has no `unknown` or `error` type. HIR types unsupported by
  this lowerer fail before backend emission. Invalid, `undef`, and `poison`
  values are rejected by validation because this backend has no faithful
  representation for them.

## Representation

The IR type API includes `void`, `bool`, signed and unsigned integers from 8 to
64 bits, `f32`, `f64`, `char`, pointers, fixed arrays, slices, function types,
structs, and opaque types. The current HIR lowerer maps scalar, pointer,
reference, array, slice, and function types. It rejects HIR types outside that
subset before lowering function bodies.

The instruction API covers integer and floating arithmetic, comparisons,
casts, memory operations, GEP, strings, slices, phi/select, calls, branches,
returns, and unreachable terminators. Validation checks opcode-specific
operand counts and types, ownership, CFG edges, and terminators.

## HIR lowering

The bootstrap lowerer supports procedures, parameters, blocks, returns, local
bindings, assignments, conditionals, loops, literals, constant references,
unary and binary expressions, calls, casts, and the supported pointer/array/
slice operations. Unsupported HIR forms are rejected during lowering.

Global `const` initializers support literals, references to other constants,
and checked unary, binary, and cast expressions. All constant declarations are
registered before evaluation; dependencies are resolved recursively, so source
declaration order does not constrain references. Cycles fail with a dedicated
IR error and the initializer source span. `static` declarations are currently
rejected by this lowerer.

## Validation diagnostics

Validation records the failing invariant, IR construct ID, opcode where
applicable, and source span from the originating instruction, block, or
function. The CLI includes this context in IR verification diagnostics.
