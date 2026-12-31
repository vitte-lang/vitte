---
title: ABI and native interfaces
description: Target-specific Vitte runtime ABI, C interop, and supported aggregate boundary.
permalink: /abi/
section: Implementation
section_url: /compiler/
---

# ABI and native interfaces

An ABI depends on a target triple, data layout, operating system, calling
convention, and native toolchain. Vitte does not define one cross-platform
binary layout for all targets.

## Current contracts

- The hosted runtime exposes `VITTE_RUNTIME_ABI_VERSION == 1` from
  [`rt/vitte.h`](https://github.com/vitte-lang/vitte/blob/main/rt/vitte.h). It uses the platform C ABI and explicit
  allocation ownership. See [Runtime ABI]({{ '/runtime/' | relative_url }}).
- The LLVM backend tests scalar calls between Vitte and C, pointers, small
  integer structures, and indirect `String` parameters/results on the recorded
  host. See [LLVM C ABI]({{
  '/backend/llvm/abi/' | relative_url }}).
- Small contiguous integer-only structures (1, 2, 4, or 8 bytes) and 24-byte
  `String` values have tested host ABI lowering. Other aggregate layouts are
  rejected until the selected target ABI has a classifier.
- `extern proc` and exported symbols must match the selected host ABI. The
  checker cannot validate the implementation behind an external symbol or
  prove pointer lifetime and ownership.

## Inspect and test

```sh
vittec --target-info=x86_64-unknown-linux-gnu
make llvm-abi-check LLVM_CONFIG=/path/to/llvm-config
```

`target-info` describes LLVM data-layout facts. It is not a target support
certificate. Object generation, linker availability, runtime compatibility,
and execution need separate evidence in the
[compatibility matrix]({{ '/compatibility/' | relative_url }}).
