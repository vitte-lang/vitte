---
title: LLVM generated-code safety
description: LLVM flags and exceptional cases currently used by Vitte lowering.
permalink: /backend/llvm/safety/
section: Implementation
section_url: /compiler/
---

# LLVM generated-code safety

This document describes the current LLVM lowering slice. It is not a claim
that the LLVM verifier proves every source-level memory or ABI property. A
lowering change must preserve a language rule or reject the operation until
that rule is explicit.

## Arithmetic and LLVM poison

Integer addition, subtraction, and multiplication are emitted without `nsw`
or `nuw`. Those flags would turn overflow into poison and are not justified by
a language-wide checked-overflow guarantee. LLVM's default integer
instructions therefore remain bit-vector operations; Vitte does not promise a
portable signed-overflow result beyond its documented language rules.

Dynamic integer division and remainder check for a zero divisor before
`sdiv`, `udiv`, `srem`, or `urem`. Signed division and remainder also check
the signed minimum with `-1`, the other LLVM poison case. The failing branch
calls `llvm.trap` and ends in `unreachable`; the invalid operands never reach
the arithmetic instruction. Compile-time evaluation already rejects these
cases. This backend trap is an implementation behavior, not a broader
cross-backend source-language overflow specification.

There are no shift operators in the current source grammar. The backend rejects
shift HIR rather than emit `shl`, `lshr`, or `ashr` without a proven valid shift
count. LLVM shifts with a count at least the operand width would produce
poison.

The current floating lowering does not attach fast-math flags. Floating divide
and remainder retain LLVM's normal IEEE-style behavior, including infinities
and NaNs. Floating equality uses ordered equality; inequality uses unordered
or-not-equal, so NaN compares unequal as in the host C semantics used by
constant evaluation. Ordered relational comparisons remain false for NaN.

## Values, memory, and pointers

The current lowering does not intentionally create `undef` or `freeze` values.
Supported local bindings require an initializer before a load is lowered.
Unsupported uninitialized or aggregate cases are rejected rather than filled
with `undef`.

The current backend does not lower user pointer dereferences or pointer
arithmetic, and it emits no `getelementptr inbounds`. It adds no `noalias`,
`nonnull`, `dereferenceable`, or `noundef` attributes. These LLVM attributes
can let optimization assume facts that Vitte's current type and ownership
rules do not establish. Supported scalar local loads and stores use ordinary
LLVM memory operations; global alignment is conservatively set to one byte.
The backend does not claim that a pointer is live, mapped, in bounds, or
properly aligned merely because it has a pointer type.

## Conversions, calls, and ABI

Integer width conversions use the resolved signedness and LLVM's truncation or
extension instructions. Floating-to-integer lowering is rejected because the
source rule for NaN and out-of-range values is not defined. There is no
fast-math permission to discard NaNs, signed zero, or infinities. Calls use the
declared Vitte/C function type; the backend currently adds only the
`signext`/`zeroext` attributes required for narrow C integer ABI values. It
does not infer pointer validity, aliasing, or non-returning behavior from an
external declaration. The backend does not synthesize operating-system system
calls: external runtime and C functions remain ordinary target ABI calls, and
the target runtime is responsible for any system-call policy.

LLVM's `inbounds`, `nsw`, `nuw`, fast-math, and aliasing attributes are semantic
promises, not optimization hints. Current lowering emits none of those
promises. LLVM verification checks IR well-formedness; it cannot establish
that a source program's pointer lifetime, external calling convention, or
memory safety contract is correct.

## Scope and checks

The supported native scalar tests exercise integer arithmetic, floating
comparisons, conversions, globals, branches, and optimized builds. The
pointer, aggregate, and currently unsupported conversion paths are not covered
by those tests and remain outside the guarantees of this lowering slice. See
the [optimization boundary]({{ '/backend/llvm/optimizations/' | relative_url }})
and [backend migration status]({{ '/backend/llvm/migration-status/' | relative_url }})
for the broader implementation boundary.
