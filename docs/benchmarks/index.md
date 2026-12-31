---
title: Compiler benchmarks
description: Reproducible compiler phase, memory, artifact, incremental, and LSP measurements.
permalink: /benchmarks/
section: Implementation
section_url: /compiler/
---

# Benchmarks

Performance goals are targets, not achieved guarantees. The current benchmark
protocol records the host, source and artifact hashes, compiler/LLVM/toolchain
versions, options, raw samples, CPU/RSS observations, and P50/P95/P99. See the
[suite description](https://github.com/vitte-lang/vitte/blob/main/benchmarks/compiler/README.md) for what each timer
measures and which work is not separated.

Run the industrial suite from a source checkout:

```sh
make benchmark-industrial LLVM_CONFIG=/path/to/llvm-config \
  BENCH_ARGS='--iterations 101 --warmups 3 --json benchmarks/compiler/results/run.json'
```

The suite covers startup, lexing/parsing, semantic analysis, HIR, MIR, LLVM
lowering and verification, optimization, native emission, host linking,
incremental compilation, generated-program execution, and persistent LSP
queries. Individual metrics only claim the phase actually timed; for example,
lexing and parsing are measured together because the parser consumes lexer
tokens directly.

Existing measurements are host- and fixture-specific. They do not establish
performance on Raspberry Pi, older Xeon, Intel Mac, i386, or ARM64 Linux
machines without matching reports. The [performance targets]({{
  '/performance-targets/' | relative_url }}) page lists measured gaps as well
as objectives.
