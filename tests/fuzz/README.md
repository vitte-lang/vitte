# Fuzz campaigns

The repository keeps the seed corpora under `tests/fuzz/corpus`. AFL++ output,
including `crashes/` and `hangs/`, belongs under `.cache/fuzz/afl` so active
campaigns do not rewrite tracked seeds. Minimized, confirmed defects are
promoted to `tests/fuzz/regressions/<target>/` and kept as ordinary test inputs.

## libFuzzer

`tests/fuzz/fuzz_all.c` is a coverage-guided in-process harness. It sends raw
bytes through the tolerant lexer/parser, then generates bounded valid programs
whose values and operation sequence come from the input for semantic checking
and LLVM IR generation. Other modes exercise JSON parsing, framed and raw
protocol transport, VFS/document operations, semantic identifiers, persistent
cache operations (including corrupted entries), and diagnostic source-table
lifetime. The compiler entry point is called in the same
process, so libFuzzer coverage reaches lexer, parser, semantic resolution,
type checking, HIR, MIR, LLVM IR generation, diagnostics, and Unicode handling.

Use a Clang toolchain built with libFuzzer support:

```sh
make fuzz-libfuzzer CC=clang CXX=clang++
make fuzz-libfuzzer-smoke CC=clang CXX=clang++
mkdir -p .cache/fuzz/libfuzzer/corpus .cache/fuzz/libfuzzer/artifacts
cp -R tests/fuzz/corpus/all/. .cache/fuzz/libfuzzer/corpus/
.cache/fuzz/libfuzzer/vitte-fuzz -max_len=65536 -timeout=10 \
  -artifact_prefix=.cache/fuzz/libfuzzer/artifacts/ .cache/fuzz/libfuzzer/corpus
```

The harness combines AddressSanitizer and UndefinedBehaviorSanitizer with
libFuzzer. Keep a copy of the exact command and compiler/toolchain version with
any promoted finding. Minimize a finding with libFuzzer's `-minimize_crash=1`
and retain the minimized bytes in the corpus or regression directory.

libFuzzer is the primary in-process campaign because it observes coverage in
the frontend and library APIs without spawning `vittec` for each input. AFL++
uses separate instrumented executable campaigns for command-line compiler
inputs and real JSON-RPC sessions. Both use the same tracked seed material;
their engine-specific queues stay under `.cache/fuzz` until minimized and
promoted.

## AFL++

AFL++ instruments the compiler binary itself and is useful for longer source
campaigns. Build in a dedicated checkout or worktree so AFL-instrumented
objects do not replace the ordinary build:

```sh
make clean
make CC=afl-clang-fast CXX=afl-clang-fast++
VITTE_AFL_TARGET="$PWD/.bin/vittec" scripts/run_afl_campaign.sh compiler-check
VITTE_AFL_TARGET="$PWD/.bin/vittec" scripts/run_afl_campaign.sh compiler-llvm
VITTE_AFL_TARGET="$PWD/.bin/vitte-lsp" scripts/run_afl_campaign.sh lsp
```

The source campaigns use `@@` and the tracked Vitte source corpus. The LSP
campaign feeds tracked Content-Length framed JSON-RPC messages over stdin. Use
`AFL_FUZZ`, `VITTE_AFL_OUTPUT`, and `VITTE_AFL_TARGET` to select tools, output,
and binaries. Existing campaigns resume from their `fuzzer_stats` directory.
Run `afl-cmin` on a copy of `queue/` to reduce a corpus; run `afl-tmin` on a
crash before promotion. Preserve the original finding in `.cache/fuzz/afl`
until the regression is committed and replayed.

## Regression policy

For every confirmed defect, add the minimized input under
`tests/fuzz/regressions/<target>/`, add a stable replay to the corresponding
unit or integration test, and record the discovered behavior plus expected
result in that directory's `README.md`. Keep a reduced version in the main
campaign corpus so later fuzz sessions continue near the repaired path. Do not
promote inputs that only trigger an expected diagnostic or an out-of-scope
timeout as a compiler defect.
