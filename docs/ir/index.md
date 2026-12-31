---
title: Vitte intermediate representations
description: Typed HIR, MIR, and the generated LLVM IR boundary.
permalink: /ir/
section: Implementation
section_url: /compiler/
---

# Intermediate representations

Vitte currently has an LLVM-independent typed checked graph, an indexed HIR
snapshot, a validated MIR control-flow projection, and backend-generated LLVM
IR. These are separate representations with different ownership and support
contracts.

## Representation map

- **Checked typed graph:** the checker resolves names, types, conversions, and
  expression payloads. Its ownership remains with the frontend.
- **HIR:** indexes modules, declarations, symbols, scopes, types, expressions,
  and source locations. See [HIR details]({{
  '/backend/llvm/hir/' | relative_url }}).
- **MIR:** projects function control flow into typed blocks, temporaries,
  operands, PHI edges, and terminators. See [MIR details]({{
  '/backend/llvm/mir/' | relative_url }}).
- **LLVM IR:** target-aware IR emitted by `src/llvm_backend.c`. See [LLVM
  status]({{ '/backend/llvm/migration-status/' | relative_url }}).

The current backend validates HIR and MIR, but still reads checked HIR
expression payloads while emitting LLVM. MIR is not yet a fully independent
lowering instruction stream, and Vitte does not implement a general MIR
optimizer.

## Invariants and checks

HIR IDs are meaningful within the documented identity registry. MIR values
have one definition, operand edges agree with use lists, PHI inputs name
predecessors, branch targets belong to the same function, and each completed
block has one terminator. `hir_validate` and `mir_validate` reject malformed
graphs before emission.

LLVM modules are checked before optimization, after optimization, and between
passes when pass verification is enabled. No `nsw`, `nuw`, `inbounds`,
fast-math, or aliasing attributes are added unless the source contract can
justify them.

## Inspect and verify

```sh
vittec --emit=llvm-ir -o build/example.ll example.vit
make llvm-verifier-check LLVM_CONFIG=/path/to/llvm-config
make llvm-native-check LLVM_CONFIG=/path/to/llvm-config
```

The compiler does not currently expose public `dump-hir`, `dump-mir`, or
`dump-cfg` CLI commands. Do not infer that a proposed CLI name is implemented.
