---
title: Hosted runtime guide
description: Memory ownership, lifecycle, C ABI, I/O, and threading limits of the Vitte runtime.
permalink: /runtime/details/
section: Implementation
section_url: /compiler/
---

# Hosted runtime guide

The authoritative runtime reference is the [runtime overview]({{
  '/runtime/' | relative_url }}), backed by `rt/vitte.c`, `rt/vitte_io.c`, and
`rt/vitte.h`.

## Contract

The runtime is hosted C code. It has no required initialization call, garbage
collector, automatic object lifetime system, or bare-metal startup layer.
Allocations use explicit owner pointers and matching free functions. Realloc
preserves the prior owner on failure. Strings and slices carry explicit byte
length/capacity fields; the runtime cannot validate an arbitrary non-null
address or infer its lifetime.

The ABI header reports version 1. It uses the target's native C calling
convention and target-sized `size_t`/`uintptr_t`; the version is not a wire
format or a promise of binary compatibility across platforms. Some legacy
helpers use shared scratch storage, so the complete runtime is not globally
thread-safe even though selected atomic entry points are sequentially
consistent.

## Topics

- [Runtime ABI and ownership]({{ '/runtime/' | relative_url }})
- [Scalar C interoperability]({{ '/backend/llvm/abi/' | relative_url }})
- [Generated-code safety]({{ '/backend/llvm/safety/' | relative_url }})
- [Sanitizer boundaries]({{ '/backend/llvm/sanitizers/' | relative_url }})

Generated AOT executables link hosted runtime objects and system libraries;
they do not load LLVM. The currently supported LLVM lowering does not expose
every C runtime pointer, aggregate, filesystem, or descriptor API to Vitte
source. See [LLVM migration status]({{ '/backend/llvm/migration-status/' | relative_url }}).
