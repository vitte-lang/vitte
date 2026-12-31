---
title: Vitte MIR and control-flow graph
description: Typed, target-independent CFG invariants between HIR and LLVM emission.
permalink: /backend/llvm/mir/
section: Implementation
section_url: /compiler/
---

# Vitte MIR and control-flow graph

## Role

MIR is a typed, target-independent control-flow projection between the checked
HIR snapshot and LLVM. It records function bodies as basic blocks with
explicit terminators, typed temporaries, operations, predecessor relations,
and source locations. It contains no LLVM handles, target triples, calling
conventions, data-layout values, or machine-specific attributes.

The initial MIR covers the currently lowered scalar subset. Operations include
constants, symbols, loads, stores, allocation, unary and binary operations,
calls, conversions, memory and aggregate operations, output, parameter values,
scope lifetime markers, PHIs, branches, returns, and unreachable terminators.
An explicitly tagged HIR payload operation remains for constructs that do not
yet have a dedicated MIR lowering.

## HIR to MIR invariants

- Every MIR function refers to one HIR declaration and starts at one entry
  block.
- Every block belongs to exactly one function and has one final terminator.
- A branch targets blocks in the same function. Conditional branches have one
  condition value and two targets.
- Every MIR temporary has one defining instruction and a canonical HIR type
  ID. Each value carries an indexed linked list of its uses; every operand edge
  appears once in that list and once in its instruction's operand range.
- PHI inputs pair one value with one predecessor block.
- Function bodies, conditions, and initializers keep their HIR expression IDs
  and source locations. MIR symbol IDs resolve through the same HIR snapshot.
- The builder records reachability, predecessor lists, and loop headers. Blocks
  with no path from the function entry are marked dead.

`mir_validate` checks the function and block ranges, terminators, branch
targets, predecessor references, PHI edges, temporary definitions, and def-use
records before native code generation proceeds.

## MIR to LLVM IR

The compiler builds and validates MIR before target-machine creation. LLVM
lowering still uses the checked HIR expression payloads for operation semantics
and currently constructs the LLVM CFG from those payloads; MIR is the
target-independent CFG contract and validation boundary, not yet the sole
instruction stream consumed by the emitter.

Mutable values use entry-block allocation and stores, which LLVM can promote
to SSA. Branch and loop blocks become LLVM basic blocks. HIR joins represented
by MIR PHIs are currently rederived by the emitter and become LLVM PHIs. LLVM's
verifier checks the generated module before optimization, PassBuilder verifies
each pass, and the module is checked again afterward.

The current MIR computes reachability, loop-header markers, predecessor lists,
and def-use edges. It does not compute dominators, post-dominators, detailed
loop analysis, or liveness. A pass that needs those analyses should use LLVM's
analysis managers after lowering rather than add a second implementation to
MIR. Return and unreachable terminators are explicit; MIR does not yet run a
post-dominator analysis to diagnose every path that misses a return.

## Current limits

MIR IDs live for one compilation snapshot. The current pass does not yet
perform general liveness, register allocation, alias analysis, or independent
optimization. Aggregate, pointer, slice, and iterator lowering retain the
native backend limits described in [the migration status]({{ '/backend/llvm/migration-status/' | relative_url }}).
