---
title: Freestanding feasibility
description: Current runtime, entry-point, linker, and bare-metal boundaries in the LLVM backend.
permalink: /backend/llvm/freestanding/
section: Implementation
section_url: /compiler/
---

# Freestanding feasibility

Vitte does not currently have a supported freestanding or bare-metal build
mode. `--freestanding`, `--no-stdlib`, and `--no-runtime` are rejected with an
explicit diagnostic. The compiler does not claim kernel, firmware, or embedded
target support based on LLVM target registration or object emission alone.

## Current behavior

- Direct `vittec` does not implicitly compile the Vitte package library.
  Imports are explicit in source and resolved through local paths and
  `VITTE_PATH`. The `vitte` project driver adds the configured package and
  standard-library roots to that search path; there is no option that filters
  only the standard-library root.
- `--emit=llvm-ir`, `llvm-bc`, `asm`, or `obj` does not link the Vitte C
  runtime or a system C startup. It is an intermediate artifact, not proof
  that a final target can run it. `print` and related output lower to external
  `vitte_io_output_*` calls that still need definitions.
- Executable and shared-library links use a compiler driver. The executable
  path emits a hosted C `main` wrapper for the selected Vitte entry procedure
  and normally compiles `vitte.c` plus `vitte_io.c` when present. The C
  compiler also supplies its platform startup files and default system
  libraries. There is no current switch to omit those parts independently.
- `-m SYMBOL` chooses which Vitte procedure the hosted wrapper calls;
  `-e SYMBOL` exports a procedure under a C symbol. Neither controls the
  executable's linker entry point. There is no public linker-script or
  Vitte-section-placement option. `--link-file` is for native input objects
  or source files, not a linker-script contract.
- The current backend has no documented startup ABI, interrupt/vector table
  ABI, syscall layer, boot protocol, memory-map contract, or target runtime
  for bare metal. Target CPU and ABI flags do not provide these pieces.

This means a user can produce an LLVM object with no linked runtime, then
experiment with an external linker and startup object. That path remains a
manual native integration exercise; it is not advertised as freestanding
Vitte support.

## Proposed option meanings

If the backend grows a verified freestanding path, keep the controls distinct:

| Proposed option | Intended meaning |
| --- | --- |
| `--no-stdlib` | Exclude the configured Vitte standard-library search root while retaining explicitly configured user package roots. Imports of excluded modules should fail as ordinary missing imports. |
| `--no-runtime` | Do not compile or link Vitte's hosted C runtime. The target C startup and system libraries remain in use unless freestanding mode is also selected. |
| `--freestanding` | Disable the hosted Vitte entry wrapper, Vitte runtime, C startup files, and default system libraries. Require a supported target, explicit entry symbol, and a linker configuration that defines memory regions and sections. |

The flags should not silently imply one another. `--freestanding` can imply
`--no-runtime` and `--no-stdlib` only when that relationship is shown in
`capabilities` and diagnostics; the individual settings must remain
inspectable. A custom linker script and entry point need separate, validated
options, for example `--linker-script=PATH` and `--entry=SYMBOL`. These options
are proposals, not accepted CLI syntax today.

## Validation required before a support claim

A future implementation needs evidence for the selected triple and toolchain
covering at least:

1. A custom entry procedure lowered and exported without emitting hosted
   `main`.
2. Linker-script and section placement, entry address, symbol retention, and
   relocation behavior for the target object format.
3. Absence of unintended references to the Vitte runtime, C runtime, startup
   objects, allocator, or hosted I/O in a no-runtime artifact.
4. Explicit implementations or diagnostics for allocation, panic/trap,
   initialization, termination, external calls, and any runtime-backed Vitte
   operations used by the source.
5. Link and execution evidence on a real emulator or board, including memory
   layout and boot protocol. A successful link or LLVM verifier pass alone is
   insufficient.

The current target matrix validates selected object emission and one narrow
hosted link path. It does not satisfy this freestanding evidence list. See
the [LLVM target guide]({{ '/backend/llvm/cross-compilation/' | relative_url }}), [ABI guide]({{ '/backend/llvm/abi/' | relative_url }}), and
[runtime debugging guide]({{ '/backend/llvm/runtime-debugging/' | relative_url }}) for the adjacent current
contracts.
