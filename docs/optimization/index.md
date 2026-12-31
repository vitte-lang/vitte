---
title: Optimization guide
description: LLVM optimization profiles, verified passes, LTO, PGO, and semantic limits.
permalink: /optimization/
section: Implementation
section_url: /compiler/
---

# Optimization

LLVM performs the backend optimization pipeline after Vitte semantic checking
and lowering. The compiler verifies generated modules before and after the
pipeline and can verify each pass. The checked-in options are documented in
[LLVM optimization boundaries]({{ '/backend/llvm/optimizations/' | relative_url }}).

| Level | Pipeline | Code-generation setting |
| --- | --- | --- |
| `-O0` | `default<O0>` | None |
| `-O1` | `default<O1>` | Less |
| `-O2` | `default<O2>` | Default |
| `-O3` | `default<O3>` | Aggressive |
| `-Os` | `default<O2>` with size attributes | Less |
| `-Oz` | `default<O2>` with minimum-size attributes | Less |

Vitte does not currently add integer no-overflow, `inbounds` GEP, fast-math,
or aliasing promises to encourage LLVM transformations. Do not infer
language-level guarantees from an optimization level.

## Profiles and whole-program modes

Named build profiles and rejected option combinations are in
[build profiles]({{ '/backend/llvm/build-profiles/' | relative_url }}).
Link-time optimization and instrumentation PGO use a compatible Clang/LLD
driver and have a narrower platform evidence set; see
[LTO and PGO]({{ '/backend/llvm/lto-pgo/' | relative_url }}).

Run the supported-slice differential check with:

```sh
make llvm-native-check LLVM_CONFIG=/path/to/llvm-config
```

It compares the current scalar/control-flow fixtures across optimization
levels. It does not establish equivalence for all source constructs or
performance competitiveness.
