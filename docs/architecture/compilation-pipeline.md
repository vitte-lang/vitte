---
title: Vitte compilation phases
description: Responsibilities, boundaries, and source locations of each compiler phase.
permalink: /architecture/compilation-pipeline/
section: Implementation
section_url: /compiler/
---

# Vitte compilation phases

This guide follows a source file from its bytes to a native executable. A
phase can reject a program even when earlier phases accepted it; the language
grammar and current LLVM lowering are related but distinct.

## 1. Input and module loading

`vittec` receives source paths and command options. The module loader resolves
`.vitl` imports through the importing source and configured Vitte roots. The
shared VFS (`include/vfs.h`, `src/vfs.c`) canonicalizes file URIs and paths and
can overlay versioned editor text over disk content. A non-file editor URI can
hold virtual text, but does not itself supply relative disk imports.

## 2. Lexing and parsing

`src/lex.c` produces tokens with source positions, indentation, and logical
line boundaries. `src/parse.c` builds the syntax tree described by
[`syntax/grammar.ebnf`](https://github.com/vitte-lang/vitte/blob/main/syntax/grammar.ebnf). Ordinary compilation
reports lexical or syntax errors. Editor analysis uses parser recovery to
retain valid neighboring declarations and statements while reporting the
malformed region; this path does not change the official grammar.

## 3. Semantic checking

`src/check.c` resolves names against lexical scopes and loaded modules,
checks declarations, function calls, assignments, types, pointer qualifiers,
and constant expressions, and emits structured diagnostics. The checker
produces typed expression records and canonical types. Conversions permitted
by the language are explicit in the checked graph. Semantic analysis can
finish without creating an LLVM module.

## 4. HIR and MIR

HIR (`src/hir.c`) indexes the checked graph with module, scope, symbol, type,
expression, declaration, and source-location facts. Its snapshot borrows the
checked unit and must not outlive it. IDs are documented in
[Semantic identifiers]({{ '/architecture/semantic-identifiers/' | relative_url }});
they do not all promise stable syntax tracking across edits.

MIR (`src/mir.c`) projects supported function control flow into blocks,
temporaries, operands, predecessor edges, and terminators. `mir_validate`
checks these structures before backend emission. The current emitter still
uses checked HIR expression payloads to lower operations; MIR is not yet the
only source of backend instructions.

## 5. LLVM lowering and optimization

`src/llvm_backend.c` constructs LLVM types, functions, blocks, and values for
the implemented lowering slice. `src/llvm_target.cpp` validates CPU and
feature names against the selected LLVM target registry. A target machine
provides the triple and data layout. Modules are verified before
optimization, after optimization, and after each pass when the selected
pipeline requests verification.

The checked matrix covers scalar values, calls, mutable scalar locals,
branches, loops, conversions, initialized scalar globals, and supported
control flow. Aggregates, general pointer operations, array writes, and broad
runtime use remain outside the native lowering contract. The exact boundary
is listed in [LLVM migration status]({{ '/backend/llvm/migration-status/' | relative_url }}).

## 6. Artifact emission and linking

Direct `vittec` can emit LLVM IR, bitcode, assembly, target objects, and linked
artifacts where the requested mode and toolchain are available. The project
driver compiles a Vitte entry wrapper and hosted runtime, then invokes a host
C compiler driver for native linking. The compiler executable needs LLVM at
runtime in the default shared-link configuration; generated AOT executables
do not load LLVM.

```sh
vittec --check main.vit
vittec --emit=llvm-ir -o build/main.ll main.vit
vitte build main.vit -o build/main
```

`--emit=llvm-ir` writes backend IR, not a portable interchange ABI. The
generated module may still contain runtime calls and requires compatible
linking inputs for execution.

## Diagnostics and evidence

The compiler can emit text, simple text, JSON, JSONL, or SARIF diagnostics.
Frontend diagnostics describe source failures; backend diagnostics describe
unsupported lowering or target/link configuration. Do not treat successful
parsing, checking, IR verification, or object emission individually as proof
of a runnable target. The tests and CI layers for these boundaries are mapped
in [test infrastructure]({{ '/contributing/' | relative_url }}) and the
[compatibility matrix]({{ '/compatibility/' | relative_url }}).
