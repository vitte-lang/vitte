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

- [Cross compilation, CPU baselines, and target features]({{ '/backend/llvm/cross-compilation/' | relative_url }})
- [Named build profiles and compatibility rules]({{ '/backend/llvm/build-profiles/' | relative_url }})
- [Freestanding feasibility and current bare-metal boundary]({{ '/backend/llvm/freestanding/' | relative_url }})
- [Linker selection, system libraries, RPATH, PIE, and response files]({{ '/backend/llvm/linkers/' | relative_url }})
- [LTO and profile-guided optimization]({{ '/backend/llvm/lto-pgo/' | relative_url }})
- [Vitte ABI and C interoperability]({{ '/backend/llvm/abi/' | relative_url }})
- [Vitte-facing LLVM binding design]({{ '/backend/llvm/vitte-bindings/' | relative_url }})
- [HIR, MIR, and control-flow invariants]({{ '/backend/llvm/hir/' | relative_url }}) and [MIR details]({{ '/backend/llvm/mir/' | relative_url }})
- [LLVM optimization boundaries]({{ '/backend/llvm/optimizations/' | relative_url }})
- [Generated-code safety and LLVM poison]({{ '/backend/llvm/safety/' | relative_url }})
- [Executable hardening and target limits]({{ '/backend/llvm/hardening/' | relative_url }})
- [Sanitizers for the compiler and generated programs]({{ '/backend/llvm/sanitizers/' | relative_url }})
- [JIT and incremental artifact caching]({{ '/backend/llvm/jit-incremental/' | relative_url }})
- [Runtime and native debugging]({{ '/backend/llvm/runtime-debugging/' | relative_url }})
- [Migration status and tested boundaries]({{ '/backend/llvm/migration-status/' | relative_url }})

Use the [compatibility matrix]({{ '/compatibility/' | relative_url }}) for
separate evidence about LLVM targets, object emission, linking, runtime
coverage, and execution.
