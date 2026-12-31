---
title: Compiler architecture map
description: Source-backed overview of Vitte compilation phases and subsystem contracts.
permalink: /architecture/
section: Implementation
section_url: /compiler/
---

# Compiler architecture

The production compiler is a C11 frontend and LLVM native backend. Its source
grammar, typed checking, editor data, and VFS do not depend on LLVM. The
relevant implementation entry point is [Compiler architecture]({{
  '/compiler/' | relative_url }}); this page maps the technical contracts.

## Compilation path

1. The driver selects source files, import roots, target options, and output
   mode. The VFS canonicalizes file identities and can provide editor overlays.
2. The lexer turns source into tokens; the parser builds the syntax tree using
   [`syntax/grammar.ebnf`](https://github.com/vitte-lang/vitte/blob/main/syntax/grammar.ebnf).
3. Semantic checking resolves scopes, declarations, imports, and types. It
   produces the checked typed graph consumed by later stages.
4. HIR records typed declarations, expressions, IDs, and source locations.
   MIR projects supported control flow into validated blocks and terminators.
5. The LLVM backend lowers the supported graph to LLVM IR. LLVM's verifier
   checks modules before and after the selected optimization pipeline and
   verifies each optimization pass.
6. LLVM emits a target object. The project driver links it with the hosted C
   runtime and host toolchain when an executable is requested.

The current MIR is a validated control-flow projection; the emitter still
uses checked HIR expression payloads for operation semantics. It is not yet a
standalone optimized instruction stream.

## Invariants

- The EBNF file is the language grammar. Interactive recovery does not extend
  that grammar.
- Semantic checking and editor snapshots can run without LLVM IR generation.
- A checked graph remains owned by the frontend and is passed read-only to the
  backend. LLVM contexts, builders, modules, and targets belong to backend
  objects.
- HIR and MIR validators reject inconsistent identities, edges, definitions,
  PHI inputs, and control-flow terminators before emission.
- The backend reports unsupported lowering. A successful parse or type check
  does not imply that native code can be emitted for every construct.
- LLVM optimization flags do not authorize overflow, pointer, aliasing, or
  floating-point promises that Vitte semantics have not established.

## Subsystem guides

- [Compiler phases and contracts]({{ '/architecture/compilation-pipeline/' | relative_url }})
- [Typed graph and HIR]({{ '/architecture/typed-ir/' | relative_url }})
- [MIR and CFG invariants]({{ '/backend/llvm/mir/' | relative_url }})
- [Semantic identifiers]({{ '/architecture/semantic-identifiers/' | relative_url }})
- [Semantic index]({{ '/architecture/semantic-index/' | relative_url }})
- [Virtual file system]({{ '/architecture/vfs/' | relative_url }})
- [Runtime and ABI]({{ '/abi/' | relative_url }})
- [LLVM backend status]({{ '/backend/llvm/migration-status/' | relative_url }})

## Reproducible checks

From a source checkout with a supported local LLVM development installation:

```sh
make LLVM_CONFIG=/path/to/llvm-config .bin/vittec
make llvm-verifier-check llvm-native-check llvm-abi-check
```

These commands cover the verifier, supported native slice, and scalar host C
ABI. They do not prove full language conformance or all target links. See the
[compatibility matrix]({{ '/compatibility/' | relative_url }}) for evidence
and explicit gaps.
