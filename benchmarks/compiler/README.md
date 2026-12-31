# Vitte compiler and LSP benchmarks

## Industrial suite

Build the compiler and run the complete reproducible suite:

```sh
make benchmark-industrial LLVM_CONFIG=/path/to/llvm-config \
  BENCH_ARGS='--iterations 101 --warmups 3 --json benchmarks/compiler/results/run.json'
```

The Python runner uses only the standard library. It records the exact
commands, compiler hash and version, Git revision/dirty state, LLVM and C
toolchain versions, target triple, host model, fixture hashes, raw samples,
and nearest-rank P50/P95/P99. Use at least 100 measured samples for a useful
empirical P99. The default is 101 samples after three warm-ups.

`VITTE_PROFILE_METRICS=1` enables monotonic phase timers in `vittec`. The
instrumentation is disabled by default and writes only to stderr when enabled.
The suite measures:

| Area | Measurement |
| --- | --- |
| Process startup | Time from spawning `vittec -v` to process completion |
| Parsing | Lexer and parser together, since the current parser consumes lexer tokens directly |
| Semantic analysis | Type and symbol checking, then HIR construction as a separate phase |
| LLVM | MIR construction, LLVM IR lowering/verification, optimization/verification, and target code generation |
| Linking | LLVM driver's link subprocess and a separate host-driver link of an already-built Vitte object plus prebuilt runtime objects |
| Total build | End-to-end `vittec --emit=exe`, including frontend, backend, runtime and link driver |
| CPU | Child process user plus system CPU time, where the OS resource API is available |
| Memory | Compiler-reported frontend and process high-water RSS; per-process samples are not inferred from unrelated children |
| Artifact size | Source, LLVM IR, native object, and linked executable bytes |
| Execution | Fixed loop workload and its checked `benchmark-ok` output |
| Incremental | Repeated verified artifact cache hits and alternating one-literal source edits |
| Persistent LSP | Startup/initialize, repeated hover and completion requests against one analyzed open document, and full-document change plus diagnostics in a reused process |

The report keeps wall times, compiler-internal times, CPU time, and memory
measurements separate. LLVM optimization timing includes pass-manager setup
and verification. LLVM additional peak RSS is only the increase in the
process high-water mark, not isolated live memory. LSP and external linker
child RSS are explicitly unavailable. The persistent LSP probe checks that
the server's analysis-run count stays unchanged across hover and completion
requests; the measured requests use the already-open document's resident
semantic snapshot. It does not represent cold indexing of a large workspace or
a memoized response cache. Execution latency includes process
startup and output. Cross-target object emission is outside this host
benchmark; this suite does not claim cross-architecture execution results.

Performance objectives and the evidence currently available for them are
tracked in [`../../docs/performance-targets.md`](../../docs/performance-targets.md).

To select different inputs, pass `--source` for the supported LLVM workload
and `--frontend-source` for parsing/semantic work. The default frontend source
is also the fixture used by the legacy benchmark records.

## Historical migration comparison

The `baseline-*.json` records are measurements from the former QBE pipeline.
They retain their original raw samples. The newer LLVM benchmark has different
stage boundaries and the LLVM migration does not yet lower every type accepted
by the frontend. Compare only shared phases with matching host, fixture, and
method metadata. In particular, do not treat QBE assembly time as LLVM native
code generation time. The historical records did not store a source digest or
per-phase CPU/RSS, so those comparisons must be marked incomplete rather than
filled with estimated values.

`python3 benchmarks/compiler/compare.py AFTER.json BEFORE.json` reports which
shared frontend comparison is supported and the metadata that prevents other
comparisons. It does not rescale results across hosts or guess missing phases.
For the saved QBE records, use `--warmups 1` with the industrial runner so the
shared phase has the same warm-up count as the historical measurement.

The recorded 2026-12-30 Apple M4 run is in
`results/after-2026-12-30-macos-arm64.json`; its shared-phase comparison is in
`results/comparison-2026-12-30-macos-arm64.txt`. The report marks the measured
working tree as dirty. Treat these numbers as evidence for that exact local
build and host, not as release or cross-platform performance claims.
The companion `results/after-2026-12-30-macos-arm64-objectives.json` adds
completion samples and the persistent-server invariant showing that hover and
completion do not increase the analysis-run counter.

## Small legacy smoke benchmark

The existing small smoke benchmark remains available:

```sh
LLVM_CONFIG=/path/to/llvm-config python3 benchmarks/compiler/measure.py --iterations 21
```

It measures the current supported LLVM fixture at process level. Use the
industrial suite for phase timings, percentiles, CPU/RSS, incremental builds,
and persistent LSP latency.
