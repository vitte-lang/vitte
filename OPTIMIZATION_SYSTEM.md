# LLVM backend and optimization status

## Current architecture

The compiler is written in C and uses the LLVM C API for native code
 generation. The frontend and semantic checker remain independent of LLVM. The
LLVM backend is the only supported native code generation path.

`src/llvm_backend.c` creates and verifies LLVM modules, configures a host
TargetMachine, emits LLVM IR, bitcode, assembly, and native objects, and runs
the LLVM PassBuilder pipeline. `src/llvm_driver.c` owns target and artifact
selection. `src/eval.c` continues to evaluate compile-time expressions; it is
not a general optimizer.

## Optimization levels

The backend accepts `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, and `-Oz`. It uses LLVM's
standard PassBuilder pipelines. `-Os` and `-Oz` use the `O2` pipeline with
LLVM function size attributes because LLVM 23.1.8 removed the former size-level
pipeline spellings. Each module is verified before and after the applicable
pipeline.

This is pipeline integration, not evidence that every Vitte construct is
optimized correctly. The differential behavior reference is limited to the
scalar and ordinary-branch fixture documented in
[`tests/llvm/reference-baseline.md`](tests/llvm/reference-baseline.md).

## Not implemented

There is no Vitte-specific HIR optimizer, MIR, interprocedural cache, LTO or
ThinLTO workflow, PGO profile workflow, loop transformation framework, or
incremental object cache. LLVM's pass manager must not be used to mask missing
language lowering or undefined Vitte semantics. No optimization claim is made
for unsupported aggregates, pointers, globals, loops, or full standard-library
programs.

## Measurement

`benchmarks/compiler/measure.py` records compiler phases and native execution
for the current LLVM path. Run it only on a stable host and report compiler
revision, LLVM version, target, source input, cold/warm state, repetitions, and
summary statistics. Historical benchmark records describe earlier builds and
are not comparable unless their workloads and toolchain are identical.

## Validation

The current focused check is:

```sh
make LLVM_CONFIG=/path/to/llvm-config llvm-native-check
```

The full standard-library suite is not a clean LLVM backend pass because some
source programs use constructs that the current lowering does not support.
