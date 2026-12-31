---
title: Local compiler observability
description: Structured local compiler and semantic-server statistics.
permalink: /observability/
section: Implementation
section_url: /compiler/
---

# Local compiler observability

Vitte exposes opt-in statistics for one compiler invocation and cumulative
statistics from a running semantic server. Both outputs stay on the local
machine. The compiler does not upload metrics or source data.

## One compiler invocation

Write a versioned JSON record with `--stats-json`:

```sh
vittec build src/main.vit --stats-json build/compile-stats.json -o build/main
```

The file uses the `vitte.compilation-statistics` schema, version 1. Its top
level fields are:

| Field | Contents |
| --- | --- |
| `metadata` | Target, optimization selection, and LLVM pipeline name. |
| `phaseSeconds` | Wall time accumulated for parse and lex, semantic checking, HIR and MIR construction, LLVM IR generation, optimization, sanitizer instrumentation, verification, native code generation, and target linking. |
| `counts` | Input files, lexer tokens, allocated AST records, HIR symbols, types, modules, generic substitutions, and LLVM basic blocks and instructions. |
| `resources` | Compiler process CPU time and peak resident memory, the frontend high-water mark through HIR, the additional high-water mark after LLVM, and the selected memory budget when known. |
| `cache` | Module and artifact hits/misses, interface recomputations, and invalidations. |
| `semantic` | Reserved request and cancellation counters; compiler invocations report these as unavailable. The persistent LSP uses its own response schema. |
| `errors` | Number of diagnostics recorded by the invocation. |
| `availability` | Whether optional measurements are available and complete for this run. |

Durations are wall-clock seconds. `inputFiles` counts source paths passed on
the command line. A phase that did not run is `null`; frontend counts are
available after parsing, and HIR counts after HIR construction succeeds.
`processCpuSeconds` is CPU time consumed by
the compiler process; `peakRssBytes` is the operating system's process high
water mark. `frontendThroughHirPeakRssBytes` samples that same process high
water mark after HIR. `llvmAdditionalPeakRssBytes` is the increase in the
process high-water mark observed after LLVM work, so it is an incremental
high-water estimate rather than an isolated LLVM allocation measurement. A
missing operating-system measurement is JSON `null`. Token count
includes emitted non-EOF parser tokens, including separators, but excludes
lexer replay and error sentinels. `astNodes` counts parser-allocated AST
records, including list and parameter records. LLVM counts are collected after
optimization; they are `null` when a module or whole-artifact cache hit means
the invocation did not emit every module. `llvmPipeline` identifies the
selected aggregate pipeline; individual pass timings are not available.

Some cache counters do not exist on every code path. Unmeasured invalidations,
semantic requests, and cancellations are `null`, and the corresponding
`availability` flags are false. Interface recomputations count cache misses
for module interfaces, not every semantic operation. A zero is a measured
zero; `null` means unavailable. The compiler exits with its ordinary status
even when statistics are requested. It writes one JSON file and does not send
metrics to a service.

Set `VITTE_PROFILE_METRICS=1` to also print human-readable phase durations to
standard error. This environment option does not write a file by itself.

## Persistent semantic server

While `vittec serve --stdio` is running, send the JSON-RPC request
`vitte/statistics`. The response uses `vitte.server-statistics`, version 1,
and reports open/analyzed documents, analysis run count and duration, failures,
diagnostics, semantic requests, document invalidations, cancellation
notifications, server-process CPU time, and server peak RSS. The `cache`
object reports resident document snapshots; analysis hit/miss counts are
currently `null` because the server does not measure them separately. The
`semanticReuse` object counts semantic snapshot reuse, currently limited to
adding or removing trailing whitespace or line comments in a successfully
analyzed document without imports. That case reuses the checked snapshot and diagnostic payload;
it does not cache or incrementally rebuild parser, type-checker, or HIR objects.

`analysisRuns`, durations, and diagnostic counts are cumulative for the server
session. `documentInvalidations` counts open documents marked for refresh by
document changes, saves, or workspace/file changes; a trailing-trivia semantic
reuse still counts as a document invalidation. `publishedDiagnostics` counts
diagnostic entries sent over the session, and `errorDiagnostics` counts
entries with error severity.

`cancellationNotifications` counts notifications received. Semantic handlers
currently run synchronously over the in-memory snapshot, so this is not a
count of work successfully cancelled. Server CPU excludes CPU consumed by
compiler child processes. Each analysis remains a separate `vittec` process;
its phase metrics can be captured with direct compiler `--stats-json` runs,
but the server does not currently aggregate child-process phase data.

The semantic server does not generate LLVM IR for analysis requests. Statistics
are returned in the existing protocol response and require no extra compiler
invocation. No telemetry is transmitted externally.
