# Vitte memory system

## Language contract

The frontend retains the existing Vitte type and memory rules independently of
LLVM. Vitte has pointers, fixed-size arrays, structures, mutable bindings, and
runtime allocation APIs, but it does not have a general ownership checker,
garbage collector, or lifetime system. Non-null does not prove that an address
is valid, live, or within an allocation.

The C runtime provides allocation and byte-operation helpers. Callers remain
responsible for sizes, alignment, lifetimes, aliasing, and matching deallocation.
Raw pointer indexing can validate arithmetic and null cases where the runtime
path is used; it cannot establish allocation bounds without a length contract.

## LLVM backend boundary

The current LLVM lowering supports a limited scalar and control-flow slice.
General pointer values, aggregate parameters and returns, structure layout,
fixed-size array operations, globals, and parts of the runtime are not fully
lowered. These are compiler limitations, not changes to the Vitte language
semantics. The backend should reject unsupported constructs clearly rather than
emit approximate behavior.

## Validation

C runtime memory tests and LLVM scalar/control-flow object tests are separate.
The latter compare the same expected behavior recorded in
[`tests/llvm/reference-baseline.md`](tests/llvm/reference-baseline.md). This
does not validate all pointer programs or the complete standard library. The
full package suite still reaches LLVM lowering that is not implemented.

## Safety limits

Sanitizers on the compiler or C runtime do not automatically instrument all
LLVM-generated Vitte code. No blanket memory-safety claim follows from a
successful frontend check, an object emission, or an isolated runtime test.
