---
title: Compiler architecture
description: Follow Vitte source through its C frontend, semantic analysis, and LLVM backend.
permalink: /compiler/
section: Implementation
section_url: /compiler/
---

# Compiler architecture

The Vitte compiler is implemented in C. Its frontend and semantic analysis
preserve the language grammar and type rules independently of LLVM. LLVM is the
only supported native code generation backend.

## Compilation path

1. The source loader reads `.vit` files and imported `.vitl` modules.
2. The lexer in `src/lex.c` produces tokens, including indentation and line-boundary tokens.
3. The parser in `src/parse.c` constructs the syntax tree described by `syntax/grammar.ebnf`.
4. Semantic checking in `src/check.c` resolves names and checks types, operations, calls, and pointer qualifiers.
5. The LLVM lowering in `src/llvm_backend.c` lowers the currently supported source subset to LLVM IR.
6. LLVM verifies and emits host object code; the `vitte` driver compiles the hosted C runtime and links the final program.

The exact file boundaries can change with compiler development. The [source tree](https://github.com/vitte-lang/vitte/tree/main/src), [grammar](https://github.com/vitte-lang/vitte/blob/main/syntax/grammar.ebnf), and tests are the implementation references.

## Frontend contract

The grammar has significant indentation with exactly four spaces per increased
block level. It describes procedures and external procedures, imports, globals,
structures, bindings, assignment, return, output, conditionals, loops, calls,
indexing, arrays, operators, and pointer forms.

Parsing does not imply support in the current LLVM lowering. Unsupported forms
produce a backend diagnostic. The backend must not redefine the grammar or
silently approximate the language's semantics.

In `vittec --editor-json` mode, the lexer and parser recover from malformed
interactive input. The parser synchronizes at statement and declaration
boundaries, retains complete neighboring syntax, and reports one focused
diagnostic for each failed region. An incomplete string is represented by its
available text. The recovery path does not extend the grammar; ordinary
compilation keeps its fail-fast behavior.

## Diagnostics and outputs

`vitte check` runs source checks without creating a linked native program.
`vitte build` invokes LLVM object generation and the native linker. `vitte
emit-ir` exposes LLVM IR. Diagnostics can be printed as text, simple text, JSON,
JSONL, or SARIF with the driver's documented global option.

Direct `vittec` builds can emit LLVM IR, bitcode, assembly, target objects,
executables, static archives, and shared libraries. Link-time optimization and
instrumentation PGO are opt-in and depend on a compatible Clang/linker pair;
see the [LTO and PGO workflow]({{ '/backend/llvm/lto-pgo/' | relative_url }}).
The [compatibility matrix]({{ '/compatibility/' | relative_url }}) distinguishes
LLVM backend availability from object emission, linking, runtime coverage, and
execution evidence for each target family.

Vitte also has a direct C interoperability boundary through `extern proc`,
explicit linker inputs, and selected procedure exports. This is host-ABI-
sensitive and is documented separately in [Native C interoperability]({{
'/compiler/interop/' | relative_url }}).

## Build and test

From a source checkout, select `configs/macos.mk` or `configs/linux.mk`, then
run `make LLVM_CONFIG=/path/to/llvm-config .bin/vittec` and `make
llvm-native-check`. Reproducibility guarantees, verification commands, and
remaining path/toolchain limits are documented in the
[reproducibility guide]({{ '/compiler/reproducibility/' | relative_url }}).
The full standard-library suite still exercises features
that the LLVM backend does not lower, so a subset pass is not a full language
compatibility result.

## Known gaps

The LLVM lowering is incomplete for aggregates, pointers, uninitialized
globals, array and iterator loops, value-producing loop exits, and parts of the
runtime. It does lower initialized scalar globals and range/`while` loops with
`break` and `continue`. Generic procedures,
enum/match syntax, module-qualified identifiers, import aliases, a
language-wide ownership/lifetime system, and a complete Windows-native
pipeline remain unsupported. Incremental module builds and a persistent cache
are implemented, with the current limits documented in the
[incremental query guide]({{ '/compiler/incremental/' | relative_url }}).
