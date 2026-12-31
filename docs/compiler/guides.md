---
title: Compiler engineering guides
description: Entry point to compiler builds, incremental queries, scheduling, reproducibility, and C interop.
permalink: /compiler/guides/
section: Implementation
section_url: /compiler/
---

# Compiler engineering guides

The main [compiler overview]({{ '/compiler/' | relative_url }}) describes the
frontend and LLVM lowering boundary. The pages below document individual
engineering contracts and their current limits.

| Topic | Guide | Scope |
| --- | --- | --- |
| Phases | [Compilation pipeline]({{ '/architecture/compilation-pipeline/' | relative_url }}) | Source loading through object emission and linking. |
| Incremental compilation | [Query engine](incremental.md) | Content fingerprints, dependency invalidation, interface reuse, module artifacts, and cache limits. |
| Parallel work | [Scheduler](parallel.md) | Dependency DAG, priority queue, cancellation, memory reservations, and LLVM object isolation. |
| Reproducibility | [Builds and artifacts](reproducibility.md) | Hash inputs, ordering, deterministic archives, path-sensitive outputs, and remaining variation. |
| Native C interop | [FFI boundary](interop.md) | External function declarations, scalar ABI, linking inputs, and ownership constraints. |

The generic query engine is independent of LLVM. Current semantic interface
reuse does not serialize AST, typed expressions, HIR, or diagnostics, so
parsing and checking still run for each compiler invocation. Native incremental
object and bitcode reuse is documented separately from persistent LSP session
reuse.

Build and test commands are recorded with each guide. Their passing scope is
limited to the fixture and host described there; unsupported source constructs
and target runtimes remain explicit gaps.
