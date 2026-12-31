---
title: LLVM backend
description: Current LLVM backend design, target support, linker behavior, and migration status.
permalink: /backend/llvm/
section: Implementation
section_url: /compiler/
---

# LLVM backend

LLVM is the compiler's native code-generation backend. The frontend and
semantic analysis remain independent of LLVM. Backend coverage is still a
subset of Vitte, and LLVM target availability does not establish a working
linker, runtime, standard library, or executable on that target.

## Guides

- [Cross compilation, CPU baselines, and target features](cross-compilation.md)
- [Named build profiles and compatibility rules](build-profiles.md)
- [Freestanding feasibility and current bare-metal boundary](freestanding.md)
- [Linker selection, system libraries, RPATH, PIE, and response files](linkers.md)
- [LTO and profile-guided optimization](lto-pgo.md)
- [Vitte ABI and C interoperability](abi.md)
- [Vitte-facing LLVM binding design](vitte-bindings.md)
- [HIR, MIR, and control-flow invariants](hir.md) and [MIR details](mir.md)
- [LLVM optimization boundaries](optimizations.md)
- [Generated-code safety and LLVM poison](safety.md)
- [Executable hardening and target limits](hardening.md)
- [Sanitizers for the compiler and generated programs](sanitizers.md)
- [JIT and incremental artifact caching](jit-incremental.md)
- [Runtime and native debugging](runtime-debugging.md)
- [Migration status and tested boundaries](migration-status.md)

Use the [compatibility matrix]({{ '/compatibility/' | relative_url }}) for
separate evidence about LLVM targets, object emission, linking, runtime
coverage, and execution.
