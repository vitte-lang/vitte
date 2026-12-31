---
title: Building and bootstrap model
description: Host compiler, LLVM, Make, and CMake requirements for building the Vitte compiler from source.
permalink: /bootstrap/
section: Implementation
section_url: /compiler/
---

# Build and bootstrap model

The Vitte compiler is implemented in C and uses LLVM's C API for native code
generation. This repository does not bootstrap `vittec` from Vitte source and
does not provide a self-hosting stage-0/stage-1 compiler chain.

The intended route is incremental: keep the current native compiler as Stage 0,
teach it to compile a constrained Vitte compiler source, then use that compiler
to rebuild the same source through Stage 2 and Stage 3. This is a design and
readiness plan, not an implemented bootstrap command. The concrete stages,
gates, reproducibility checks, and reasons the first stage is not ready are in
[Bootstrap stages]({{ '/bootstrap/stages/' | relative_url }}).

## Host requirements

A source build needs a host C/C++ toolchain, LLVM development headers and
libraries, `llvm-config`, and Make. Python supports build helpers and test
orchestration. The supported minimum LLVM version recorded for this checkout
is 23.1.8. The compiler does not fetch LLVM automatically; see the
[build-system guide]({{ '/build-system/' | relative_url }}).

```sh
cp configs/linux.mk config.mk
make LLVM_CONFIG=/path/to/llvm-config .bin/vittec
```

Select `configs/macos.mk` on macOS. Make builds compiler tools, test binaries,
runtime objects, and `libvitte`; CMake is a separate developer build path for
`vittec` only.

## Not established

There is no verified hermetic bootstrap, compiler self-hosting check, source
archive rebuild attestation, freestanding stage-0, or native Windows compiler
bootstrap. Successful C/LLVM compilation establishes only the selected host
build path. See [platform evidence]({{ '/compatibility/' | relative_url }})
and [freestanding limits]({{ '/backend/llvm/freestanding/' | relative_url }}).

The LLVM C API and the compiler's public C API also have different purposes.
`libvitte` currently starts a child `vittec` process; it does not expose an
in-process LLVM builder. A Vitte frontend needs a separately designed FFI
boundary before it can own or drive LLVM safely. See the
[Vitte-facing LLVM binding design]({{
  '/backend/llvm/vitte-bindings/' | relative_url }}).
