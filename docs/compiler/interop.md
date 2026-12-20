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

proc vitte_increment(value: *i32) -> i32
    *value = *value + 1
    return *value
```

```sh
vitte build --static-lib \
  --export vitte_add --export vitte_increment \
  -o libvitte_example.a library.vit
```

Use `--shared-lib` instead of `--static-lib` to request a shared library. The host C toolchain must support the requested artifact format. Export names must refer to procedures in the compilation; an unknown name is diagnosed.

## Types, layout, and ABI obligations

The repository's FFI tests exercise `i32`, `i64`, `f64`, `Bool`, no-result procedures, raw pointers, and a simple structure passed by value on the tested host. These checks are evidence for those test configurations, not a promise that every aggregate, target ABI, or compiler combination interoperates identically.

For structures, verify C size, alignment, and field offsets against the Vitte layout before passing values across the boundary. Prefer pointers to explicitly defined C-compatible buffers when portability matters. Avoid assuming that a Vitte `String`, array, or other runtime representation is interchangeable with a C string or C container: the FFI does not create conversions, ownership rules, or automatic lifetime management.

Vitte pointers are raw addresses. A caller must ensure that every pointer is non-null when dereferenced, points to enough accessible storage, is aligned for its target type, remains alive for the complete call, and is not concurrently mutated in a way that violates the native code's requirements. External code can invalidate these conditions without a Vitte diagnostic.

## Errors and limitations

The compiler can diagnose malformed external declarations and missing requested export procedures. Missing native definitions, incompatible object formats, unresolved symbols, ABI mismatches, and runtime loader failures are reported by the native linker or operating system, or may cause undefined behavior when the declarations disagree with the implementation.

The current boundary does not provide automatic C header parsing, generated bindings, ownership annotations, exception translation, callbacks with managed lifetimes, or a portable cross-platform ABI. The host's compiler, assembler, linker, SDK/sysroot, runtime, and target must match. See the [CLI build options]({{ '/cli/' | relative_url }}) and [platform matrix]({{ '/compatibility/' | relative_url }}).

## Verification

The repository FFI suite builds and runs Vitte-to-C calls through object files, static archives, and shared libraries, and C-to-Vitte calls through static and shared libraries. It covers scalar values, `Bool`, `f64`, no-result calls, pointers, and one simple by-value structure fixture. The test result is specific to the host toolchain on which the suite is run.
