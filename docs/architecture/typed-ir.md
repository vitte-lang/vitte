---
title: Checked Vitte representation
description: Typed frontend graph invariants, ownership, and current lowering limits.
permalink: /architecture/typed-ir/
section: Implementation
section_url: /compiler/
---

# Checked Vitte representation

## Boundary

`check()` converts the parser-owned `ast_unit` to the checked `struct unit`
declared in `include/check.h`. Function bodies use the typed expression nodes
from `include/expr.h`; declarations hold canonical function and value types
from `include/types.h`. The LLVM backend consumes this graph.

This checked graph serves as Vitte's initial high-level IR boundary. It is
independent of either native backend and avoids making editor or semantic
queries initialize LLVM. A duplicate HIR would currently repeat type and
resolution data without adding a transformation or ownership boundary.

## Invariants available after checking

- Function declarations have a resolved function type.
- Checked expressions carry their result type.
- Identifier accesses refer to resolved scope objects.
- Allowed implicit conversions have been made explicit in the expression tree.
- Module declarations are reachable through `unit.modules`.
- Source locations remain attached to declarations and expressions.

Backends receive the checked graph as `const` and must not mutate it. The
frontend retains ownership until `unit_destroy()` and scope cleanup complete.
Backend-only values, target layout and LLVM handles belong to backend context,
not to the checked graph.

## Current limits

The graph remains close to source constructs: it has no explicit basic blocks,
def-use chains, liveness data or lowered control-flow operations. The LLVM
slice lowers typed expression trees and function calls; short-circuit `and`
and `or` become LLVM basic blocks and PHI nodes during lowering. Local
bindings, ordinary branches, loops, aggregate layout and general control-flow
joins are not supported there yet.

The current evidence does not justify a separate MIR. LLVM already provides
target-level CFG and data-flow passes. Revisit MIR if Vitte-specific ownership,
control-flow, specialization or incremental transformations need a stable
representation before LLVM lowering.
