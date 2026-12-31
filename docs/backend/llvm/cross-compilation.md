---
title: LLVM cross compilation
description: Select and validate LLVM targets, CPU baselines, instruction features, and cross-link inputs.
permalink: /backend/llvm/cross-compilation/
section: Implementation
section_url: /compiler/
---

# LLVM targets and cross compilation

`--target` selects an LLVM target triple for LLVM IR, assembly, and object
generation. The object format follows the triple. For example:

```sh
vittec build main.vit --target=x86_64-unknown-linux-gnu \
  --cpu=generic --emit=obj -o build/main-linux-x86_64.o
vittec build main.vit --target=aarch64-unknown-linux-gnu \
  --cpu=generic --emit=obj -o build/main-linux-aarch64.o
vittec build main.vit --target=arm64-apple-darwin \
  --cpu=generic --emit=obj -o build/main-macos-arm64.o
vittec build main.vit --target=x86_64-pc-windows-msvc \
  --cpu=generic --emit=obj -o build/main-windows-x86_64.obj
vittec build main.vit --target=x86_64-unknown-freebsd \
  --cpu=generic --emit=obj -o build/main-freebsd-x86_64.o
vittec build main.vit --target=wasm32-wasi \
  --cpu=generic --emit=obj -o build/main-wasi.o
```

Each target must be present in the LLVM installation used to build `vittec`
and linked into that compiler. Shared LLVM builds register all targets compiled
into the installed LLVM library. The current static component list links only
the host target, so a static `vittec` build cannot emit cross-target objects.
`vittec --list-targets` lists its backend and object-emission capabilities;
`vittec --target-info=TRIPLE` reports LLVM layout information. These commands
do not inspect a system SDK or certify a linker, startup files, Vitte runtime,
standard library, or executable on that target. The current checked matrix
records successful object emission for the triples above except that complete
32-bit pointer data models still block some targets; see
[platform evidence]({{ '/compatibility/' | relative_url }}).

## CPU and instruction features

When neither a triple nor CPU is provided, `vittec` uses the host CPU and the
features reported by LLVM. An explicit target with no CPU uses LLVM's generic
target baseline. Set `--cpu=generic` explicitly when producing a portable
architecture baseline. LLVM's generic baseline is target-specific; it does
not promise one binary that runs on every architecture.

`--cpu=native` uses the host CPU and its detected features. It accepts a target
triple with the same architecture, including a different OS triple, and rejects
a different architecture. Such an artifact still requires a processor that
supports the host CPU's enabled instructions. `native` is intended for local
builds, not portable distribution.

Named CPU and feature spellings are checked against the selected LLVM target's
public processor-feature registry before code generation. Each feature must
include `+` or `-`; names depend on the target backend. On x86, common names
include `sse2`, `avx2`, and `avx512f`; AArch64 commonly uses `neon` and `sve`,
while RISC-V feature names come from LLVM's RISC-V backend.

```sh
# Keep LLVM's generic x86-64 baseline.
vittec build main.vit --target=x86_64-unknown-linux-gnu \
  --cpu=generic --emit=obj -o build/main.o

# Select a named CPU and confirm the requested feature is part of that CPU.
vittec build main.vit --target=x86_64-unknown-linux-gnu \
  --cpu=haswell --features=+avx2 --emit=obj -o build/main-haswell.o

# Deliberately raise the minimum ISA requirement for a generic CPU.
vittec build main.vit --target=x86_64-unknown-linux-gnu \
  --cpu=generic --features=+avx2 --emit=obj -o build/main-avx2.o
```

For a named CPU, enabling a feature outside that CPU's LLVM baseline is an
error. With `generic`, an explicit feature is allowed and changes the minimum
hardware requirement. LLVM may use enabled instructions when lowering the
program; Vitte does not automatically add `-march=native` or enable optional
features for a cross target. The compiler does not yet publish a per-target
CPU compatibility catalogue.

## Toolchain inputs and link boundary

`--abi`, `--relocation-model`, and `--code-model` configure LLVM's target
machine. `--sysroot=DIR` supplies a target system root to the link driver.
`--sdk=DIR` supplies an Apple SDK and is accepted only for Apple target
triples. `--linker=NAME` chooses a linker and `--linker=PATH` chooses a
target-capable compiler driver (normally Clang); see the
[linker guide]({{ '/backend/llvm/linkers/' | relative_url }}). `--runtime=DIR`
selects a Vitte runtime source directory. When
LLVM code generation always uses the selected CPU and feature set. When a
Clang driver path is selected, those target options are also forwarded to the
C runtime compilation. GCC-compatible drivers compile the C runtime with their
default CPU because LLVM may know CPU names that the selected GCC release does
not; the emitted Vitte object still uses the requested LLVM configuration.

```sh
vittec build main.vit --target=aarch64-unknown-linux-gnu \
  --cpu=generic --sysroot=/opt/aarch64/sysroot \
  --linker=/opt/llvm/bin/clang --emit=exe -o build/main-aarch64

vittec build main.vit --target=arm64-apple-darwin \
  --sdk="$(xcrun --show-sdk-path)" --linker="$(xcrun --find clang)" \
  --emit=exe -o build/main-macos
```

Cross linking also needs a compatible linker, startup objects, system
libraries, target runtime, and standard-library sources. LLVM target
availability alone cannot supply them. The end-to-end link path currently
verified here is the macOS ARM64 host. Other listed targets have object-emission
evidence only; the compiler does not claim their cross executables run. The
`x86_64-pc-windows-msvc` triple can emit COFF objects, but executable/shared
linking currently stops with an explicit diagnostic because the `clang-cl`,
Windows SDK, and MSVC CRT path is not implemented. Static archive creation does
not perform a target system link.

If the link driver is missing, `vittec` reports its name and operating-system
error. If the driver starts but cannot find the requested sysroot, SDK, target
libraries, or linker, its diagnostic is printed with the compiler's target
link failure. Set `--linker` explicitly when the host `CC` is not a
Clang-compatible cross driver. Object-only commands do not require a target
linker or SDK.

## Current validation

The focused CPU check exercises generic and native host builds, a same-ISA
cross triple, a named x86 CPU with AVX2, rejection of an incompatible feature,
and clear diagnostics for unknown CPU/feature names and a different-ISA native
request. `make llvm-cpu-check` runs it. This verifies option handling on the
local LLVM 23.1.8/macOS ARM64 setup; it does not test generated AVX, SVE, or
RISC-V binaries on those CPUs.
