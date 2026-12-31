---
title: LLVM and Vitte optimization boundaries
description: LLVM pass pipelines, target code generation levels, and optimization correctness boundaries.
permalink: /backend/llvm/optimizations/
section: Implementation
section_url: /compiler/
---

# LLVM and Vitte optimization boundaries

## LLVM pipelines

The compiler uses LLVM's public new-pass-manager C API and binds each module
to the `TargetMachine` and its `DataLayout` before optimization. The selected
pipeline is passed to `LLVMRunPasses`; verification is enabled after each pass,
and the module is verified both before and after the pipeline.

| CLI level | PassBuilder pipeline | Target code-generation level |
| --- | --- | --- |
| `-O0` | `default<O0>` | None |
| `-O1` | `default<O1>` | Less |
| `-O2` | `default<O2>` | Default |
| `-O3` | `default<O3>` | Aggressive |
| `-Os` | `default<O2>` plus `optsize` on definitions | Less |
| `-Oz` | `default<O2>` plus `minsize` on definitions | Less |

LLVM 23.1.8 no longer accepts `default<Os>` and `default<Oz>`. The size
attributes select the size-aware transforms while preserving the maintained
PassBuilder pipeline. Pass membership is deliberately left to LLVM because it
changes across releases and targets. Instruction combining, constant
propagation, SCCP, dead-code elimination, inlining, CFG simplification, SROA,
GVN, loop transforms, vectorization, tail-call transforms, and memory-to-register
promotion are LLVM responsibilities when enabled by the selected pipeline.
Vitte does not add overflow, fast-math, `inbounds`, or aliasing promises to
make those passes more aggressive.

## Transformations before LLVM

The checker already resolves names, canonicalizes types, inserts conversions
that the language permits, evaluates required compile-time expressions, and
resolves generic type aliases to canonical type instances. The type store
deduplicates structurally equal generic alias instances. These are semantic
operations, not a general optimizer. Function generic specialization is not
implemented by this backend.

The checked HIR records inserted conversions and resolved symbols. MIR records
control-flow joins and storage operations, but does not yet run a Vitte-specific
optimization pass. In particular, it does not delete branches, fold arbitrary
typed expressions, remove allocations, or rewrite loop bodies. LLVM handles
those transformations after lowering. Mutable scalar locals use entry-block
allocas, which LLVM can promote through its memory-to-register pipeline.

This boundary avoids changing language behavior before the backend has an
explicit semantic rule to preserve. A Vitte-side optimization should be added
only with a specified rule and a differential test against the unoptimized
path. Compile-time evaluation remains limited to contexts the language already
requires to be constant.

## Differential checks

`make llvm-native-check` runs scalar expressions, short-circuit calls, branches,
early returns, conversions, globals, and loops at all six levels. The native C
harness checks expected results, prints a stable scalar report, and compares
the reports from `-O1`, `-O2`, `-O3`, `-Os`, and `-Oz` byte-for-byte with `-O0`.
LLVM verifies the module before and after optimization and verifies every pass.

This test covers the current native scalar slice. It does not establish
equivalence for aggregate, pointer, iterator, runtime-library, or currently
unsupported conversion lowering.
