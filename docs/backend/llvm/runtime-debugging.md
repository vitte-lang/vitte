---
title: LLVM runtime and native debugging
description: Hosted runtime linking and currently available native debug information.
permalink: /backend/llvm/runtime-debugging/
section: Implementation
section_url: /compiler/
---

# LLVM runtime and native debugging

## Runtime boundary

LLVM is a build-time dependency of the experimental compiler only. An AOT
executable contains target machine code and the selected Vitte C runtime
sources; it does not load LLVM. The current linker driver compiles `rt/vitte.c`
and, when present, `rt/vitte_io.c` into native output and links the host math
library on non-Windows targets. Static archives contain the emitted object and
do not include runtime objects.

The checked-in runtime remains the hosted runtime shared with the existing
compiler. Its public C entry points and package APIs are not renamed by this
backend change. Allocation uses the C allocation family, `String` is represented
by the existing `{ data, length, capacity }` ABI, and descriptor I/O remains
caller-buffer based. It has no tracing collector, VM, or bare-metal startup
layer. The Windows CRT branch and non-host system interfaces still need their
own complete platform validation.

This does not make the entire standard library usable from LLVM yet. The
current lowering slice handles scalar types and direct calls with scalar
arguments and results. The runtime's pointer, aggregate, `String`, slice,
buffer, filesystem, and descriptor APIs cannot all be lowered through Vitte
source yet. The `String` target layout is checked by the ABI probe, but a
source-level `String` value is not a supported LLVM IR value. C scalar ABI
interoperability is covered by `make llvm-abi-check`; aggregate arguments and
returns are rejected with a diagnostic. Math and other external C routines
still need per-API call and link tests before they can be described as
supported.

The hosted entry wrapper calls the selected `proc()` and returns status zero.
It does not add a separate LLVM runtime initialization protocol. A native
executable therefore needs the platform C startup objects and linker, but no
LLVM shared library. Current direct AOT validation is on macOS arm64 with the
installed LLVM 23.1.8 toolchain; it is not evidence for the other listed
targets.

## Debug metadata

The LLVM C API `DIBuilder` path supports:

- `-g1`: DWARF source line tables for emitted LLVM artifacts.
- `-g`: DWARF compile units, functions, lexical blocks, scalar parameters,
  scalar locals, and source locations.
- `-g0`: no debug metadata.

For example, `vittec build main.vit -g -O0 --emit=exe` keeps the full scalar
debug records without running the optimization pipeline. `-g -O2` keeps the
compile unit, function and line records that survive optimization; a local
removed or folded by LLVM may correctly appear as unavailable in a debugger.
`make llvm-debug-check` verifies both builds and asks LLDB to resolve `add` to
`debug.vit:2` and list its parameter metadata without launching the process.

The metadata records the Vitte source path and source locations carried by the
checked expression tree. Debug types currently cover Bool, integer, rune, and
floating scalar types. Aggregate layouts, aliases as distinct debug types,
optimized variable-location accuracy, and complete stack traces across runtime
frames are not yet covered. LLVM's DWARF C API is marked experimental; the
implementation is currently built and tested only with LLVM 23.1.8.

DWARF has no standard Vitte language identifier. The current compile unit uses
the C language identifier so existing DWARF consumers can decode the C-shaped
native ABI and scalar types; the producer and source filenames identify Vitte
as the source language. This is a tooling compatibility choice, not a claim
that the input is C.

The target machine emits DWARF on the tested Mach-O host. macOS executable and
shared-library builds use `dsymutil` to create the adjacent `.dSYM` bundle
before publishing the artifact. `llvm-debug-check` also emits an x86-64 COFF
object and inspects its CodeView function, parameter, local and line records
with `llvm-readobj`. PDB creation, Windows linker integration and inspection
inside a Windows debugger remain untested. PDB needs the Windows linker and SDK
path, which this backend does not yet provide. GDB was unavailable on the
current host, so only LLDB metadata lookup was checked.
`llvm-dwarfdump --verify` validates the generated host `.dSYM`; LLDB maps the
`add` symbol to its Vitte source line and reads the parameter records. Process
launch under LLDB, live frame values, stepping and attach remain unverified in
this environment.

## VS Code DAP handoff

The extension's existing native DAP adapter uses LLDB and DWARF. A launch
configuration may select `"debugInfo": "lines"` (the default, maps to `-g1`)
or `"debugInfo": "full"` (maps to `-g`). Example:

```json
{
  "type": "vitte",
  "request": "launch",
  "name": "Vitte: Debug with full DWARF",
  "program": "${file}",
  "nativeBackend": true,
  "debugInfo": "full"
}
```

The selected compiler must implement the requested flag. The extension's native
adapter remains opt-in and platform-gated; this does not change the default
debugger or claim support for GDB, PDB, or all VS Code hosts.

DWARF gives the adapter the source locations, function scopes and scalar
variable records needed to bind source breakpoints and report frames. Step
operations depend on line-table quality and can skip optimized code. Variable
inspection follows the locations LLVM preserves; optimized-away values are not
recoverable. Memory inspection and expression evaluation are debugger-adapter
features rather than compiler metadata, and the language currently defines no
exception model for the adapter to expose. These boundaries are the first DAP
integration contract; they do not imply that every DAP request is implemented
or tested by the compiler.
