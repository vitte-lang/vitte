---
title: Parallel compilation scheduler
description: Backend-independent task DAG, bounded queue, priorities, cancellation, and worker lifecycle.
permalink: /compiler/parallel/
section: Implementation
section_url: /compiler/
---

# Parallel compilation scheduler

`incremental_task_pool` in `include/incremental.h` and `src/incremental.c`
provides a backend-independent scheduler. Callers register tasks, priorities,
estimated memory costs, and prerequisite edges before running the pool. The
scheduler rejects dependency cycles before starting workers.

## Queue and worker policy

Workers share a bounded ready queue. The scheduler prefers higher-priority
tasks and uses insertion order to break ties. Ready tasks which do not fit in
the queue wait in the task graph until a worker frees a queue slot. Task
completion releases its memory reservation and makes newly unblocked
dependents eligible. Independent Vitte modules are separate tasks; imports are
their dependency edges. Modules with more dependents receive higher priority
so their work can unblock more of the graph.

The compiler uses `VITTEC_JOBS` to set the worker count (default four, capped
at 64). `VITTEC_PARALLEL_MEMORY_BYTES` sets the estimated in-flight memory
budget (default 512 MiB). Each module reserves a coarse estimate based on its
source size. A single task whose estimate exceeds the budget runs alone so a
large source does not become uncompilable. This scheduler limit controls
concurrency estimates; it is not an operating-system RSS limit.

Work stealing is not used. LLVM module emission is a coarse task, and a
shared priority queue can keep workers occupied while respecting the import
DAG. Per-worker deques would add bookkeeping without reducing the cost of the
backend work. Finer-grained analysis tasks can justify work stealing if
profiling shows that this queue leaves workers idle.

## Cancellation and errors

Cancellation is cooperative. A task can request cancellation and inspect the
token at safe points. A failed task cancels queued and blocked tasks, then the
pool joins all running workers before returning. The result reports the
lowest task id among tasks that failed; task ids follow source graph order.
LLVM emission is not interrupted inside a single backend call. Module workers
check cancellation before emission and before cache publication, so completed
LLVM calls can stop before producing further cache side effects.

## LLVM isolation and determinism

Semantic analysis finishes before the module pool starts. Workers read the
completed HIR and intern table, while every module emission creates its own
LLVM context, module, builder, and target machine. Mutable LLVM objects are
not shared between workers. Shared target initialization is serialized in the
LLVM backend.

Scheduling order does not determine artifact order. Module objects are stored
in stable per-module paths, the linker receives them in source graph order,
and diagnostics are collected by that same order. The incremental LLVM check
compares executable behavior and object bytes against clean builds.

Run the scheduler and compiler checks with:

```sh
make LLVM_CONFIG=/nonexistent incremental-check
make llvm-incremental-check
```

The exact byte-comparison scopes for clean builds and the remaining
path-sensitive linker outputs are documented in the
[reproducibility guide]({{ '/compiler/reproducibility/' | relative_url }}).
