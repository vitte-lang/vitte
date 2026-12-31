---
title: Cross-compilation guide
description: Current target-object, linker, sysroot, and runtime boundaries for Vitte cross builds.
permalink: /cross-compilation/
section: Implementation
section_url: /compiler/
---

# Cross-compilation

Selecting an LLVM triple can produce a target object without providing a
complete cross toolchain. The build also needs a target-compatible C linker
driver, runtime, system libraries, SDK or sysroot, and ABI agreement.

## Current boundary

The checked-in target tests attempt object emission across several LLVM
backends and object formats. The validated cross-link path is narrower: the
current documentation records macOS ARM64 to macOS x86_64 object and link
coverage. It does not claim general Linux, Windows, BSD, WASI, or bare-metal
cross execution.

`--sysroot` and `--sdk` pass paths to the selected native link toolchain on
supported paths. They do not manufacture target libraries. Use `--target`
only with a matching toolchain and inspect `target-info` before relying on
data layout; see the [target guide]({{ '/targets/' | relative_url }}).

## Reproducible commands

```sh
vittec --target-info=aarch64-unknown-linux-gnu
vittec --target=aarch64-unknown-linux-gnu --emit=obj \
  -o build/module.o module.vit
make llvm-target-matrix-check LLVM_CONFIG=/path/to/llvm-config
```

The object command is an emission check only. Link and execute it with the
matching target toolchain before describing the target as supported. The
complete target matrix and failures are recorded in
[compatibility]({{ '/compatibility/' | relative_url }}) and [LLVM cross
compilation]({{ '/backend/llvm/cross-compilation/' | relative_url }}).
