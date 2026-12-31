---
title: Self-hosting bootstrap stages
description: Stage 0 through Stage 3 design, prerequisites, and convergence evidence for a future Vitte compiler.
permalink: /bootstrap/stages/
section: Implementation
section_url: /compiler/
---

# Self-hosting bootstrap stages

## Status

Self-hosting is a future direction, not a feature of this checkout. `vittec`
is currently a C compiler that uses LLVM's C API. There is no compiler
implementation in Vitte source, no stage manifest, and no bootstrap build
command. The LLVM backend also lowers only a subset of the language. Keep the
native C compiler as the seed until each replacement component has equivalent
behavior and recorded tests.

The intended chain is:

```text
host C/C++ toolchain + LLVM -> Stage 0 (current native vittec)
Stage 0 + Vitte compiler source -> Stage 1
Stage 1 + the same Vitte compiler source -> Stage 2
Stage 2 + the same Vitte compiler source -> Stage 3
```

## Stage 0: native seed compiler

Stage 0 is the current C implementation built from this checkout with the
selected host C/C++ toolchain and local LLVM development package. Make is the
complete build route; CMake is a developer build for `vittec`. The seed
requires a host C/C++ compiler and LLVM 23.1.8 or newer as recorded by the
current build policy. It is not a freestanding stage-0 and does not have a
hermetic source-archive attestation.

The seed remains the reference implementation and recovery path throughout
bootstrap work. A self-hosting milestone must not remove the C implementation
or change the default compiler until the new stage passes the same conformance
and ABI checks for its declared language subset.

## Stage 1: compile Vitte compiler sources with Stage 0

Stage 1 will be the first native executable produced by compiling Vitte source
with Stage 0. No such source tree exists yet. The initial implementation must
be small enough for Stage 0's actual parser, type checker, and LLVM lowering;
unsupported constructs cannot be hidden behind a bootstrap-only fallback.

Before a Stage 1 compiler is practical, Vitte needs enough implemented
language and runtime support to express the selected compiler components:

- byte-oriented source buffers, file loading, diagnostics, and explicit
  allocation ownership;
- data structures and control flow for lexing, parsing, scopes, type checking,
  and typed intermediate representations;
- a defined error/status convention and stable command-line behavior;
- FFI support for the chosen LLVM boundary, including the exact pointer,
  string, and output ownership forms used by that boundary;
- native code generation and linking for every construct used by the Stage 1
  source.

The transition should happen one component at a time: add a Vitte module,
compile it with Stage 0, and compare its observable behavior against the
corresponding C implementation. Do not start by replacing the whole compiler.

## Stage 2: rebuild the same source with Stage 1

Stage 2 is Stage 1 compiling the exact same Vitte compiler source, with the
same target, LLVM, runtime, native toolchain, and build options used for Stage
1. The build must preserve an explicit record of compiler identity and all
inputs. Stage 2 must pass the same compiler tests as Stage 1 and must produce
the same semantic results, diagnostics, and native outputs for the supported
corpus.

Differences between Stage 1 and Stage 2 are investigated. A timestamp, source
path, link UUID, or other known non-semantic input is not silently stripped
from an artifact and called convergence; normalization rules must be declared
and the original bytes retained for review.

## Stage 3: convergence and reproducibility

Stage 3 is Stage 2 compiling the same source again. The initial convergence
gate is Stage 2 and Stage 3 byte equality for compiler artifacts when all
inputs are pinned and output paths are normalized. The gate also requires
matching version/capability output and identical test results. If a target
linker or debug metadata makes a particular binary non-reproducible, compare
the compiler's emitted LLVM IR, object sections, and normalized diagnostics
separately, document the remaining source of variation, and do not claim full
binary convergence.

The result is a reproducible chain, not just three successful builds. Store
the compiler and source hashes, LLVM and native tool versions, target triple,
sysroot/SDK identity, options, environment, test reports, and per-stage
artifact digests. Re-run the chain from a clean checkout before calling it a
release gate.

## Differential and convergence evidence

Every increment needs tests at more than one boundary:

1. Compare lexing, parsing, semantic diagnostics, and symbol/type snapshots
   between the new Vitte component and the current C implementation.
2. Compare generated LLVM IR after removing only documented path or module
   metadata differences; verify both modules with LLVM's verifier.
3. Compare object and executable behavior for valid fixtures, including
   runtime and C ABI checks. Preserve invalid-program expected diagnostics.
4. Compare Stage 1, Stage 2, and Stage 3 compiler versions, capabilities,
   diagnostics, test results, and artifact digests.

The current full language and standard-library suites are not a clean LLVM
pass, so their present status is not a valid baseline for claiming compiler
parity. Bootstrap work must first establish a passing, versioned subset and
grow that subset without changing expected results to force agreement.

## Prerequisites that remain open

- A Vitte implementation of compiler components and a Stage 0-compatible
  compiler entry point.
- A documented, versioned Vitte-to-LLVM FFI boundary; see
  [LLVM bindings]({{ '/backend/llvm/vitte-bindings/' | relative_url }}).
- A Vitte memory and error model suitable for compiler-owned data, without
  requiring a garbage collector.
- Deterministic source, target, LLVM, runtime, linker, and SDK selection.
- A Stage 0/Stage 1 differential corpus and an executable Stage 1-to-3 driver.
- Successful language, runtime, ABI, and package tests for each claimed stage.

Until these exist, `make .bin/vittec` builds only the current native seed.
