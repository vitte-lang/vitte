---
title: Native C interoperability
description: Declare host procedures, link native inputs, and export Vitte procedures with the current C ABI boundary.
permalink: /compiler/interop/
section: Implementation
section_url: /compiler/
---

# Native C interoperability

Vitte can call native procedures declared with `extern proc`. The driver can link an object or C source file with `--link-file`, or locate a native library with `-L` and `-l`. It can also build static or shared libraries from Vitte source and expose selected procedures with `--export`.

This boundary uses the host C ABI. The declaration, native implementation, target, and linker inputs must agree on symbol spelling, argument layout, return convention, alignment, and calling convention. The type checker does not prove that the external implementation respects pointer validity, ownership, thread safety, or memory lifetime.

## Calling a native procedure

Declare the external symbol at top level. An external declaration has no Vitte body:

```vit
extern proc host_sum(left: i32, right: i32) -> i32
extern proc host_scale(value: f64) -> f64
extern proc host_truth(value: i32) -> Bool
extern proc host_unit()

proc main()
    host_unit()
    if host_sum(19, 23) == 42 and host_scale(2.5) == 5.0 and host_truth(42)
        println("native call succeeded")
```

The host code must define those exact symbol names and compatible parameter and result types. `Bool` crosses this boundary as the compiler's integer-compatible Boolean representation; both sides must use the ABI convention exercised by the current toolchain. A no-result external declaration corresponds to a C `void` procedure.

Compile a C implementation to an object file, then pass that object to the Vitte driver:

```sh
cc -c host.c -o host.o
vitte build --link-file host.o -o app main.vit
```

The driver also accepts C source files as link inputs. For an archive or shared library, use a search directory and a library name:

```sh
vitte build -L ./native -l host -o app main.vit
```

Shared-library discovery at runtime is controlled by the operating system's loader and environment. The compiler does not copy or deploy native libraries for the program.

## Exporting Vitte procedures

Select Vitte procedures for an output library with `--export NAME`. A library build does not automatically make every procedure an external ABI entry point:

```vit
proc vitte_add(left: i32, right: i32) -> i32
    return left + right

proc vitte_scale(value: f64) -> f64
    return value * 2.0
```

```sh
vitte build --static-lib \
  --export vitte_add --export vitte_scale \
  -o libvitte_example.a library.vit
```

Use `--shared-lib` instead of `--static-lib` to request a shared library. The host C toolchain must support the requested artifact format. Export names must refer to procedures in the compilation; an unknown name is diagnosed.

## Types, layout, and ABI obligations

The focused `make llvm-abi-check` suite covers scalar integers, `Bool`, `f32`, `f64`, no-result procedures, and `String` parameters/results in both directions on the recorded host. `tests/ffi/run.py` also checks pointers, small structures, and object/static/shared linking on that host. These results do not establish support for every C type or target ABI.

Pointers cross the C boundary as pointer values. On supported 64-bit targets, 24-byte `String` and `Slice` values use target-specific indirect argument and result conventions. Contiguous integer-only structures with total size 1, 2, 4, or 8 bytes are supported by the current 64-bit host ABI subset. Other aggregate layouts are rejected explicitly until a target-specific ABI classifier is available. The checker cannot prove pointer lifetime, ownership, alignment, or external implementation behavior.

Where pointer operations are available in the frontend or runtime, pointers remain raw addresses: callers must ensure non-nullness before dereference, sufficient accessible storage, correct alignment, live storage for the full call, and synchronization around shared mutation. The current native ABI subset does not make these obligations safe or automatic.

## Errors and limitations

The compiler can diagnose malformed external declarations and missing requested export procedures. Missing native definitions, incompatible object formats, unresolved symbols, ABI mismatches, and runtime loader failures are reported by the native linker or operating system, or may cause undefined behavior when the declarations disagree with the implementation.

The current boundary does not provide automatic C header parsing, generated bindings, ownership annotations, exception translation, callbacks with managed lifetimes, or a portable cross-platform ABI. The host's compiler, assembler, linker, SDK/sysroot, runtime, and target must match. See the [CLI build options]({{ '/cli/' | relative_url }}) and [platform matrix]({{ '/compatibility/' | relative_url }}).

## Verification

`make llvm-abi-check` builds and runs focused Vitte/C checks through static and shared libraries on supported hosts. `python3 tests/ffi/run.py .bin/vitte cc` exercises pointer and simple-structure calls plus object/static/shared linking. Each result applies only to the recorded host and toolchain.
