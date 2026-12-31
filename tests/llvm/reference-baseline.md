# LLVM native reference baseline

This file records the behavior comparison used before removing the legacy
native object path from the maintained build. It is an evidence record; the
current test suite does not require the old generator or executable.

## Reference snapshot

- Vitte source revision: `4246724287807397443ca4ce894091938f0e66df`
- Reference compiler: built from that revision in an isolated `/tmp` directory
- Reference host: macOS Apple Silicon (`arm64-apple-darwin`)
- Reference native target: `arm64_apple`
- Reference test source: `tests/llvm/llvm-native.vit`
- Reference C harness: `tests/llvm/native_host.c`

The reference source was exported with `git archive`, built with the then-current
Makefile, and used to emit/link an object for the same Vitte fixture consumed by
the LLVM backend. The old compiler, generator, and generated files were kept
outside the working tree.

## Compared behavior

The shared C harness passed against both compiler objects. It checks:

- Signed and unsigned width-preserving function calls and returns.
- Integer and floating-point addition, multiplication, division, remainder,
  negation, comparisons, and explicit conversions.
- Local bindings, mutation, conditional branches with and without `else`, and
  return values from each path.
- Short-circuit behavior, including whether the right-hand external function
  call executes.

The expected values and control-flow assertions live in `native_host.c`. The
recorded stdout is retained in `reference-native.stdout`; the differential
target checks the current LLVM object against that reference observation, so it
does not depend on rebuilding the old compiler or QBE assembler versions.

## Current LLVM check

On 2026-12-29, the same harness passed using LLVM 23.1.8 on arm64 macOS. The
focused command also verified optimized object behavior and artifact formats:

```sh
make LLVM_CONFIG=/opt/homebrew/Cellar/llvm/23.1.8/bin/llvm-config llvm-native-check
```

This baseline covers only the fixture above. It does not establish parity for
pointers, aggregates, globals, loops, all runtime calls, all valid language
programs, cross-platform ABIs, or the full standard library. The LLVM backend
must continue to report unsupported lowering explicitly for those cases.

## Differential suite

`make differential-check` combines the legacy stdout baseline with optimized
and unoptimized AOT behavior, incremental/cache versus clean AOT, serial versus
parallel artifact checks, and CLI versus persistent LSP document symbols. When
LLVM ORC is enabled, set `VITTE_ALLOW_JIT_TEST_EXECUTION=1` to compare the JIT
semantic sentinel with AOT.

Cross-architecture execution is opt-in through `VITTE_DIFFERENTIAL_RUNNERS`, a
JSON object mapping target triples to runner argument arrays. For example:

```sh
VITTE_DIFFERENTIAL_RUNNERS='{"aarch64-unknown-linux-gnu":["qemu-aarch64","-L","/usr/aarch64-linux-gnu"]}' make differential-check
```

Target execution also needs a working target linker and sysroot. Without a
runner, the existing target matrix checks emitted objects only and the
differential script reports execution as skipped.
