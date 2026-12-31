---
title: LLVM target ABI and C interoperability
description: Current target data layout, C calling convention, exported symbols, and aggregate ABI rules.
permalink: /backend/llvm/abi/
section: Implementation
section_url: /compiler/
---

# Vitte native ABI and C interoperability

## Scope

The LLVM migration implements a target-specific C ABI subset. Target data
comes from the selected LLVM target machine's `DataLayout`; it is not inferred
from the build host when an explicit target triple is supplied. Inspect a
target with:

```sh
.bin/vittec-llvm --target-info=arm64-apple-darwin
```

The report includes the normalized triple, endianness, exact LLVM data-layout
string, pointer width and alignment, primitive size and alignment, and the
field offsets of the runtime `String` record. LLVM's ABI size and alignment
queries are the authority for target-specific padding. The compiler checks
that Vitte's scalar byte sizes and runtime `String` layout agree with the
selected target before emitting LLVM code.

The hosted runtime's public C API is declared in `rt/vitte.h` and currently
uses `VITTE_RUNTIME_ABI_VERSION == 1`. Its ownership, lifecycle, concurrency,
and platform limits are documented in [Hosted runtime]({{ '/runtime/' | relative_url }}).

## Scalar representation

| Vitte type | LLVM value type | C counterpart | Storage size |
| --- | --- | --- | --- |
| `Bool` | `i1` | `_Bool` / `bool` | 1 byte |
| `i8`, `u8` | `i8` | `int8_t`, `uint8_t` | 1 byte |
| `i16`, `u16` | `i16` | `int16_t`, `uint16_t` | 2 bytes |
| `i32`, `u32` | `i32` | `int32_t`, `uint32_t` | 4 bytes |
| `i64`, `u64` | `i64` | `int64_t`, `uint64_t` | 8 bytes |
| `int`, `uint`, `rune` | `i32` | fixed-width `int32_t` family | 4 bytes |
| `f32`, `f64` | `float`, `double` | `float`, `double` | 4 and 8 bytes |
| `size`, `uintptr` | target-sized integer | `size_t`, `uintptr_t` | target pointer width |

Signedness is a Vitte type property; LLVM integer types carry only a bit
width. The LLVM target machine handles register and stack placement under the
target's C ABI. Alignment is target-dependent and is printed by
`--target-info`; it is not promised to equal the type's byte size on every
target. Endianness also comes from the target data layout.

Generic type aliases have no separate runtime representation after semantic
resolution: an instance uses the ABI of its resolved type, if that type is
within the scalar slice above. A generic alias that resolves to a structure,
array, pointer, or another unsupported type does not gain native lowering from
being generic.

`Bool` occupies one byte in memory. In LLVM IR it is `i1`; function parameters
and results carry `zeroext` so C `_Bool` uses the target's expected C
extension. `i8`/`i16` and their unsigned counterparts carry `signext` or
`zeroext` on declarations, definitions, and call sites. Wider integer and
floating values use the target's default C classification.

## Function ABI, symbols, and libraries

Vitte procedures and `extern proc` declarations use LLVM's C calling
convention. The external declaration's Vitte identifier is the C symbol name.
The compiler emits unexported Vitte definitions with internal linkage. Pass
`-e symbol` to publish a Vitte procedure with that exact symbol; it receives
external linkage and default visibility. The same exported symbols can be
placed in static archives or shared libraries by `--emit=staticlib` and
`--emit=sharedlib`. On Darwin, the shared-link driver gives the dylib an
`@rpath/<output-name>` install name so the path remains valid after staged
output is atomically renamed.

The `llvm-abi-check` target builds a C executable against a Vitte static
archive and a shared library. It checks Vitte-to-C calls and C-to-Vitte calls
for booleans, signed and unsigned 8/16/32/64-bit integers, `f32`/`f64`, and
24-byte `String` parameters and results. The C harness also checks a two-i32
structure passed by value. `tests/ffi/run.py` exercises pointer identity and
an eight-byte structure on the recorded host. The test compares LLVM's target
`String` layout report with C `offsetof`, `sizeof`, and alignment assertions.

`--target-info=TRIPLE` reports an ABI model; it does not prove that a system
linker, SDK, runtime, or executable environment is installed for that target.
The Make target supports macOS and Linux hosts; this workspace run was verified
on macOS arm64 only.

## Aggregate and pointer boundary

The runtime representation of `String` is:

```c
struct vitte_string {
    const char *data;
    size_t length;
    size_t capacity;
};
```

`data` is byte-oriented and consumers must use the explicit `length` and
`capacity`; this interface does not promise NUL termination. LLVM's target
layout report computes the record's size, alignment, and offsets. On supported
64-bit targets, C ABI `String` and `Slice` parameters use an indirect pointer
to caller-owned storage and results use a hidden `sret` pointer. The parameter
attribute follows the target ABI: the tested Darwin AArch64 form is an aligned
pointer, while x86_64 uses LLVM `byval`. The ABI fixture exercises `String` in
both call directions on macOS arm64.

Pointers can cross the C boundary as ordinary pointer values. Vitte pointer
dereference and indexing are lowered with runtime null/bounds checks where
the language type carries the required information. These checks do not prove
that a non-null external pointer is live, aligned, or large enough; those
remain caller obligations.

On the supported 64-bit host ABI subset, C structures with only contiguous
integer fields and a total size of 1, 2, 4, or 8 bytes use an integer LLVM ABI
value. The test covers a two-i32 structure. Other structure layouts, including
16-byte aggregates and mixed floating-point/integer fields, are rejected
until a target-specific classifier is implemented. No general C-compatible
Vitte structure layout is promised.

Tuples, unions, function pointers, variadic procedures, non-C calling
conventions, and unsupported structure classifications remain outside this
ABI slice. The hosted C runtime header remains the source of truth for C
callers and does not by itself prove a Vitte lowering exists for every
declared function.

The current parser does not expose a C variadic function declaration, and the
native backend rejects indirect calls, so variadic calls and C callbacks are
not claimed. Extern declarations use the platform C calling convention only.

## Verification

Run the bidirectional native ABI checks with the LLVM toolchain for the host:

```sh
make llvm-abi-check LLVM_CONFIG=/path/to/llvm-config \
  PLATFORM=macos ARCH=aarch64
```

On LLVM 23.1.8/macOS arm64, the target passed with both shared and static LLVM
linkage. The shared run also checked the PowerPC64 big-endian and i386 pointer
layouts reported by LLVM.

The target verifies scalar calls in both directions, C `_Bool` and small
integer extension attributes, supported small structures, indirect `String`
parameters and results, static and shared library linking, runtime loading of
the shared library, and the `String` record layout. It also checks that
unclassified 16-byte structure declarations fail explicitly. Shared LLVM
builds query an i386 target for 32-bit pointer width and emit an ELF32 object
for that target; they query a PowerPC64 target for big-endian layout. These
checks do not claim ABI coverage for other operating systems or architectures.

See [LLVM and Vitte-specific optimization boundaries]({{ '/backend/llvm/optimizations/' | relative_url }}) for
the tested pipelines and the transformations that remain in the frontend.
