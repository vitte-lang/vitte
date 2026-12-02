# compiler/src/ir

The compiler module in `ir.vitte` owns the native IR lifecycle, storage,
construction, validation, sealing, fingerprinting, and HIR to IR (the current
middle-level representation) lowering. The C17 driver passes the sealed
`IRContext` directly to `backend/c17/ir_emitter.vitte` for programs represented
by that lowering.
Nongeneric forms whose fields use scalar or other supported form/pick types now
lower through HIR and IR, including named initialization, nested field reads,
and mutable field writes. Generic or otherwise unsupported form layouts and
test declarations still use the AST emitter. Fixed-array and slice loops,
integer range loops, tuple/form/pick pattern bindings, value-producing `if`
expressions, fixed-array length queries, and statement matches use the native
IR path. Short-circuit boolean operators, optional coalescing and `try`,
assertions, and deferred statements are represented in the generated IR.
String and raw pointer iteration, async `await`, inline assembly, and `offsetof`
still require IR or target support that this layer does not yet provide.

IR is the lower-level compiler intermediate representation used after HIR and
before optimization/backend-specific lowering.

## Contract

- The native module owns dynamically resized arrays and releases their storage
  through `vitte::core::memory`.
- Errors use the native `IRError` code and preserve validation context.
- No dependency on `runtime/*`.
- Values, blocks, and functions have stable non-zero IDs.
- Instructions, blocks, functions, and operands are stored in dynamically
  sized arrays.
- Blocks must end in a terminator.
- Validation is deterministic and checks storage, ownership, operand, CFG,
  and terminator invariants.
- Backend-facing IR must not contain `unknown` or `error` types.
- Numeric conversions accepted by sema are represented by explicit `cast`
  instructions before backend emission.

## Model

The module owns arrays of globals, functions, and strings. Functions own their
parameters and block IDs; blocks own ordered instruction IDs and CFG edges.
Each block also records its terminator state.

The native IR type model includes:

- `void`
- `bool`
- signed and unsigned integers from 8 to 64 bits
- `f32`, `f64`, and `char`
- pointers, fixed arrays, slices, functions, named structs, opaque types, and picks

Aggregate construction and projection use `struct_make`, `struct_field`,
`load`, and `store`. The IR also supports array and pick operations, control
flow, calls, string helpers, and numeric conversions.

Common instructions include:

- `const_int`
- `const_string`
- `alloca`
- `array_make`
- `struct_make`
- `struct_field`
- `store`
- `load`
- `cast`
- `binary`
- `call`
- `return`
- `branch`
- `cond_branch`
- `unreachable`

Instructions own dynamically sized operand storage. Calls accept the number of
arguments described by the callee signature, subject to checked allocation and
the configured IR value/resource limits; there is no fixed three-argument cap.
A call may have no result when its value is intentionally discarded, but its
instruction type still records the callee return type.
Pick payload storage follows the largest declared variant payload for that pick
type; the IR and C17 backend do not impose a separate fixed operand count.

## Lifecycle

The public API initializes a building context, adds typed IR objects, validates
and seals it, and then exposes the immutable context to the backend. A failed
HIR lowering marks the context failed so partial IR cannot be sealed or emitted.

## Lowering

`vitte_ir_lower_hir` lowers the compiler HIR:

- module to module
- const declaration to global constant entry
- function declaration to function plus entry block
- block statement sequence
- return
- let as local plus optional store
- numeric `let`/`return` coercions as explicit cast instructions
- expression statement as evaluated expression with discarded result
- if as conditional branch with then/else/merge blocks
- value-producing if as branch-local stores and a merge load
- exclusive and inclusive integer range loops with break/continue targets
- fixed-array loops with one-time iterable evaluation and break/continue targets
- slice loops with one-time iterable evaluation and break/continue targets
- nested value-producing `if` expressions whose merge block continues into
  enclosing expressions and statements
- short-circuit `and` / `or` expressions with branch-local right operands
- optional values, `??` coalescing, and `try` propagation through optional returns
- `defer` bodies on normal scope exit, return, break, and continue
- assertion failure branches ending in the backend's aborting unreachable operation
- tuple construction and nested tuple/form/pick pattern tests and bindings
- integer and string literals
- variable as local load, global const reference, builtin const, or function reference
- binary expression
- call expression with signature-checked, dynamically sized args
- nongeneric form declarations and named form initializers
- form member reads and assignable field projections, including nested forms
- fixed-array construction and indexed access
- scalar and payload pick construction, tag tests, and payload extraction

The native lowerer accepts literals and references in global constant
initializers. It registers all constants before resolving them, follows
dependencies recursively independent of declaration order, and rejects cycles
with a dedicated error. Arithmetic constant expressions are not part of this
native lowerer's current subset. Unsupported declarations or nodes return an
error status and leave the context failed, so partial IR cannot be reused. The
native driver may choose its AST fallback for constructs
outside this IR model, including async tasks, inline assembly, type reflection,
and target-layout queries (`sizeof`, `alignof`, and `offsetof`). These queries
must use a target-aware lowering path instead of guessed host sizes.

## Validation

Validation records the failing invariant, instruction or block identity, and
originating source span where the IR object has one. The native CLI includes
that context in verification diagnostics. The C17 IR emitter validates the
sealed context again before generating C, so invalid IR is not emitted.

`vitte_ir_validate` checks:

- context buffers, capacities, configured limits, string ids, content hashes,
  and byte accounting are coherent
- type descriptors have kind-appropriate fields and valid element, parameter,
  return, and aggregate field types
- values have valid types and references, and parameter, instruction, function,
  global, and constant values agree with their owners
- globals have valid types and supported constant initializers
- instructions have valid result ownership, operand storage, opcode-specific
  operand counts and types, and valid aggregate, call, cast, and memory operands
- every instruction belongs to exactly one block, every produced result points
  back to its defining instruction, and recorded use counts match operands and
  phi incoming values
- instruction values and parameters are used only within their function, with
  instruction definitions preceding same-block uses and dominating reachable
  cross-block uses
- phi nodes appear before non-phi instructions and have one correctly typed
  incoming value for each predecessor
- blocks have coherent terminators and CFG edges; branch targets remain within
  their function, while predecessor and successor lists are unique and reciprocal
- functions have valid signatures and parameters, an entry block first in the
  block list, and blocks that belong to exactly one function

## Debug

`vitte_ir_dump_text` writes a compact textual module dump from validated IR
using the native Vitte formatter; it does not depend on the printer module or
an output stream. The CLI owns writing the returned text to stdout or `-o`.
