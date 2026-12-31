---
title: Vitte-facing LLVM bindings
description: Proposed FFI and ownership boundary for a future Vitte compiler frontend using LLVM.
permalink: /backend/llvm/vitte-bindings/
section: Implementation
section_url: /compiler/
---

# Vitte-facing LLVM bindings

## Current state

The current production backend is implemented in `src/llvm_backend.c` and
calls LLVM's public C API directly. `src/llvm_target.cpp` is a small C++ bridge
for target CPU and feature validation. `include/libvitte.h` is a separate,
versioned embedding API whose implementation launches a child `vittec`
process; it is not an LLVM object API. The hosted runtime header
[`rt/vitte.h`](https://github.com/vitte-lang/vitte/blob/main/rt/vitte.h) is another C ABI and does not expose LLVM.

There is no Vitte LLVM binding module or stable binding ABI in this checkout.
The FFI is not yet a sufficient general bridge: the current backend ABI guide
records only the verified scalar calling convention. Pointer, slice, string
aggregate, and general structure ABI lowering remain outside that contract.
See [native ABI limits]({{ '/backend/llvm/abi/' | relative_url }}) and [the bootstrap stages]({{ '/bootstrap/stages/' | relative_url }}).

## Boundary to design

Keep LLVM's version-specific handles and ownership on the C side. A future
`vitte-llvm` adapter should expose a narrow, versioned C ABI that Vitte can
call, instead of binding every LLVM C symbol directly in the language
frontend. The adapter can use LLVM C API calls internally and isolate the
small C++ target-registry bridge where the C API cannot validate CPU/features.

The proposed boundary should define:

- an adapter ABI version independent of the LLVM release;
- opaque context, module, builder, type, value, target-machine, and artifact
  handles with explicit owner and lifetime rules;
- status returns and owned error records, with no C++ exceptions or LLVM
  error objects crossing the boundary;
- explicit source and output byte lengths; no implicit NUL termination;
- target triple, CPU, feature, ABI, relocation, code model, and optimization
  selection as validated inputs;
- module verification before and after optimization, explicit artifact
  emission, and deterministic disposal on every error path;
- one mutable LLVM context/module/builder per compilation job, with no sharing
  of mutable LLVM objects across threads;
- capability queries for optional LLVM components such as ORC and experimental
  debug-info APIs.

The interface must not expose LLVM C struct layouts as Vitte records. Handles
are opaque, context-scoped values. They become invalid when their owning
context or module is disposed; stale-handle use must return a defined adapter
error. The adapter owns LLVM allocations and buffers it creates. Vitte-owned
source buffers remain valid for the duration stated by each call, and emitted
buffers need an explicit release operation.

## FFI prerequisites

Before a Vitte frontend can use a conventional C wrapper, the language FFI
needs a documented and tested representation for opaque pointers, pointer
mutability/nullability, borrowed byte slices, return values, and error
ownership. LLVM handles cannot safely be guessed as integers or passed through
by-value aggregates. A temporary integer handle table is possible, but it
adds lookup, generation, and invalidation state; it should be chosen only if
raw opaque pointer FFI cannot be added safely.

The initial adapter should avoid callbacks and variadic functions. It should
use fixed signatures and make ownership explicit. Add each FFI feature only
with tests in both directions (Vitte-to-C and C-to-Vitte), target layout
checks, sanitizer coverage, and an LLVM verifier check.

## API shape, not an implemented header

The following operation groups describe a design boundary. They are not
exported function names and must not be used as if a binding library exists:

1. **Context and target:** create/dispose a context, query capabilities,
   validate a target, and create/dispose a target machine.
2. **Module:** create a named module, set target and data layout, and dispose
   it through its owning context.
3. **Types and declarations:** intern primitive types, create functions and
   globals, and inspect whether a type/signature is supported by the selected
   target ABI.
4. **Builder:** select an insertion block and build typed constants,
   arithmetic, comparisons, calls, branches, returns, and supported memory
   operations.
5. **Validation and optimization:** verify, run a named supported pipeline,
   verify again, and return a structured error on failure.
6. **Artifacts:** emit IR, bitcode, assembly, or object bytes; return explicit
   status and byte length; release adapter-owned output buffers.

The first interface should cover only the compiler's implemented lowering
subset. It must not pretend to provide full LLVM coverage or freeze an API
before Vitte has the types and memory/FFI rules needed to use it.

## Memory and concurrency

LLVM contexts own types and constants; modules own IR values; builders and
target machines have separate disposal functions. The adapter must encode
these ownership relationships and unwind partial construction in reverse
order. A Vitte allocator must never free an LLVM-owned buffer, and an LLVM
disposal must not invalidate an adapter error string that a caller still
owns.

Use one context and module per active compilation. LLVM objects that are
mutable remain confined to that compilation thread unless the specific LLVM
API documents stronger guarantees. Parallel Vitte frontend work can prepare
independent module inputs, but it must not share builders or mutate a module
concurrently. ORC thread-safe modules require their own explicit ownership
transfer and remain optional.

## Versioning and validation

The adapter ABI version changes only when its public C contract breaks. LLVM
version checks, symbol/API probes, and optional feature detection remain in
the native build system. A Vitte frontend should query adapter capabilities
instead of assuming that ORC, debug info, or a target is present. Every
supported adapter/LLVM pair needs C ABI tests, LLVM verifier tests, and
object/link/runtime evidence appropriate to its target.

No binding ABI is committed by this document. The next implementation step is
to prototype the FFI prerequisites and one small adapter operation against the
existing scalar compiler subset, then measure and test it before expanding the
surface.
