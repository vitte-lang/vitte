---
title: JIT and incremental compilation
description: One-shot LLVM ORC execution and the current AOT module-cache boundary.
permalink: /jit/
section: Implementation
section_url: /compiler/
---

# JIT and incremental compilation

The LLVM ORC path is optional at compiler build time. When built with LLJIT,
`vittec jit FILE` performs a one-shot host execution for the backend-supported
source subset. It is experimental, runs with the compiler process's
permissions, is not sandboxed, and does not provide an external runtime symbol
bridge. See [JIT and incremental artifact caching]({{
  '/backend/llvm/jit-incremental/' | relative_url }}).

`vittec repl` is unavailable because the frontend does not expose a persistent
interactive compilation session.

Incremental AOT builds have separate scope: `--incremental` can reuse
versioned module objects and verified bitcode for supported executable,
static-library, and shared-library output. The compiler still parses and
checks the complete source graph on each invocation; persistent HIR or
diagnostic reuse is not implemented. Interface changes invalidate dependent
modules, and unrelated module artifacts can be reused.

```sh
vittec build main.vitte --emit=exe --incremental -o build/main
vittec cache status build/main.vitte-modcache
vittec cache clean build/main.vitte-modcache
make llvm-incremental-check LLVM_CONFIG=/path/to/llvm-config
```

The incremental AOT path is not a persistent JIT session and is not the LSP
document cache. Its target, LLVM, runtime, optimization, and integrity
requirements are recorded in the guide above.
