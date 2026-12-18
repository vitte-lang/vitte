# Vitte native C FFI — implementation status

This report describes the FFI implemented in this checkout. It is not a
promise that every C declaration or target ABI is supported. The source
grammar and QBE backend remain unchanged.

## Architecture and calling a C function

`extern proc` is parsed as a body-less function declaration, checked by the
normal Vitte type checker, emitted as a call to the declared linker symbol,
and resolved by the host C linker. The build driver compiles Vitte to QBE IL,
QBE assembly, then links the assembly with `rt/vitte.c` and (when present)
`rt/vitte_io.c`.

```vitte
extern proc host_sum(left: i32, right: i32) -> i32

proc main()
    println(host_sum(19, 23))
```

Native object files and libraries can be added in order:

```sh
vitte build main.vit --link-file ./build/host.o
vitte build main.vit -L ./lib -l example
vitte build main.vit --link ./libexample.a
```

`--link-file` accepts an existing object or linker input and can be repeated.
`-L DIR`, `-l NAME`, and `--link NAME` are passed as distinct arguments to the
host linker; their order is retained. The driver does not run shell text from
these options. Runtime dependencies are linked before user-provided libraries;
`-lm` is appended by the driver. There is no `pkg-config` integration or
manifest schema for native dependencies yet.

## Exporting Vitte procedures to C

Without changing the source grammar, the compiler accepts repeatable `-e
NAME`; the `vitte` driver exposes this as `--export NAME`:

```sh
vitte build library.vit --export add --static-lib -o libexample.a
vitte build library.vit --export add --shared-lib -o libexample.dylib
```

The exported linker name is exactly the ASCII Vitte procedure name. Name
remapping, data exports, automatic export of internal procedures, runtime
startup/finalization APIs, and manifest-driven export lists are not
implemented. Each requested name must resolve to a Vitte procedure with a
body. Exported signatures go through the compiler's existing exported-type
checks. A library build currently requires explicit `.vit` sources; a
manifest does not yet describe its export list or native dependencies.

The static archive contains generated Vitte code and the hosted runtime
objects. Its consumer must link any native dependencies needed by that code
(including the platform math library where required). Shared libraries are
linked with the host compiler and include the runtime source. The compiler
does not install libraries, set global loader paths, or inject a runtime
search path into consuming executables.

## Type and ABI boundary

Vitte's fixed-width `i8/u8` through `i64/u64`, `f32/f64`, `Bool`, and pointer
types can be used in direct external declarations. `size` and pointers are
currently 64-bit on the compiler's configured targets. The language does not
provide C's implementation-dependent `long`, `long double`, `wchar_t`, or
target-specific typedefs as distinct types. `char` signedness is not modeled;
use `i8` or `u8` only when the C declaration's signedness is known.

`String` is Vitte's three-word `{data, length, capacity}` value, not `char *`.
Pass a C string through an explicitly declared `*const u8`/`*u8` and manage
its NUL terminator and lifetime yourself. There are no general conversion
helpers or ownership tracking at this boundary. C pointers are unsafe: static
types cannot verify allocation bounds, liveness, aliasing, or that a declared
signature matches the binary symbol.

QBE emits target-specific calls and aggregate layouts, but the project has
not established a portable C ABI contract for every aggregate, variadic
call, callback, or target. A successful link only resolves a symbol; it does
not prove that a foreign declaration has the same prototype. Do not pass a
Vitte `String`, slice, union, or arbitrary structure by value as if it were a
C type unless that exact layout and call have been checked against C for the
target in question.

## Verified scope

The host verification in this checkout is macOS 26.7.4, arm64, Apple Clang
21, with QBE's `arm64_apple` target. `tests/ffi/run.py` compiles and executes:

- Vitte calling C through an object file, a static library (`-L/-l`), and a
  shared library.
- C calling Vitte through generated static and shared libraries.
- `i32`, `f64`, `Bool`, and `void` arguments/results, a mutable `i32*`
  argument, multiple exports, and rejection of an unknown export name.
- A two-`i32` C structure exchanged by value in both directions; the C test
  asserts its size, alignment, and field offset at compile time.
- Paths containing spaces for a native library search directory.
- The repository's C-hosted `native_extern.vit` and `native_struct.vit`
  fixtures, including Vitte receiving a C structure by value and passing it
  back to C by value.

These results are host evidence only; they do not prove other macOS versions,
x86_64, Linux, Windows, FreeBSD, or a cross-compiled target ABI.

## Compatibility matrix

| Host / target | Status | Evidence |
| --- | --- | --- |
| macOS arm64 / QBE `arm64_apple` | Tested, partial | Native C/Vitte calls and static/shared library tests in this checkout. |
| macOS x86_64 | Untested | No ABI run in this work. |
| Linux x86_64 or arm64 | Untested | Driver has host link branches, but no FFI test run here. |
| Linux riscv64 | Untested | QBE target mapping is not ABI validation. |
| Windows x86_64 or ARM64 | Unsupported by current native driver/backend path | No PE/COFF FFI validation. |
| FreeBSD and other BSDs | Untested | No FFI test run here. |

## Data models, safety, and performance

Only the host's default LP64 ABI was exercised (64-bit pointers and `long`).
ILP32 targets are not configured by the current QBE driver. LLP64, including
Windows x64, is not supported by this native build path. Vitte's `size` and
pointer layouts come from the compiler target configuration, but C `long`,
`size_t`, `ptrdiff_t`, and `long double` aliases are not imported from the
target C headers. Endianness and per-field C layout are not validated
automatically.

No FFI call-latency, conversion, allocation, or memory-usage benchmark was
run, so no performance claim is made. The normal runtime and memory suites
passed in `make check`, but this work did not run a sanitizer campaign over
foreign pointers or allocator ownership. The FFI remains unsafe at the
boundary.

## Not implemented

- Dynamic loading (`dlopen`/`LoadLibrary`) and safe symbol invocation. The
  current language cannot yet express and invoke arbitrary function pointers
  with a validated ABI.
- Callbacks from C into Vitte, including callbacks arriving on foreign
  threads; function-pointer ABI and lifetime support are absent.
- Correct general C variadic calls, including `printf` family functions.
- C header parsing, `vitte-bindgen`, generated wrappers, and `headergen`.
- C `union`, bitfields, anonymous/packed/flexible structures, and imported
  macro/type/constant evaluation.
- ABI layout assertions generated from `sizeof`, `_Alignof`, and `offsetof`;
  broad structure-by-value validation across target ABIs.
- `ffi` standard package, `pkg-config`, native package manifest declarations,
  and registry bindings.
- Sanitizer-backed FFI safety validation and cross-platform ABI CI.

These are real gaps, not promises deferred behind empty modules. Do not treat
the implemented direct-call and export path as memory-safe or portable beyond
the evidence above.

The current source syntax also has no general structure member-access
expression, so Vitte procedures cannot yet inspect C structure fields without
a C helper. The structure-call test intentionally consumes an opaque value
and verifies the ABI boundary rather than claiming field-access support.

## Files changed for this phase

- `src/main.c`: repeatable `-e NAME` C-symbol export selection without a
  source-language keyword.
- `scripts/vitte`: `--export`, static/shared library output, and native linker
  input options; preserves linker argument order and builds fresh archives.
- `scripts/vitte_cli.py` and `CLI_SYSTEM.md`: public command help and usage.
- `tests/ffi/run.py` and `tests/infrastructure/run.py`: executable ABI suite
  integrated with the existing test runner.
- `docs/ffi/index.md`: public-facing status summary.

No lexer/parser grammar, VS Code extension, syntax highlighting, or editor
configuration file was changed for this phase.
