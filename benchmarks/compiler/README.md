# Vitte compiler benchmarks

Run the compiler phase benchmark from a source checkout:

```sh
vitte bench compiler
vitte bench compiler --iterations 21 --json /tmp/vitte-benchmark.json
vitte bench compiler --source tests/vitte/native.vit --qbe-target arm64_apple
```

The runner measures frontend validation, QBE IL emission, QBE assembly
generation, native C compiler/assembler/linker work on the generated assembly
and hosted runtime, a complete native build, and execution of one warmed executable.
It uses one warm-up and reports raw samples, median, nearest-rank p90, minimum,
maximum, and sample standard deviation. Set `VITTEC`, `VITTE`, `VITTE_QBE` (or
`QBE`), and `VITTE_QBE_TARGET` to select tools and a target explicitly.

The default fixture is `tests/vitte/native.vit`. It is a small compiler smoke
fixture, not a representative application benchmark. The complete-build phase
includes driver startup and the full pipeline. The native compile/link phase
reuses the measured QBE assembly and times the C compiler, assembler, runtime
compilation, and linker together; it does not separate those subprocess stages
or measure peak memory.
The executable is run once before its samples so first-launch validation on
platforms such as macOS is not counted as steady-state program execution.

The current compiler driver has no Vitte `-O` levels. Consequently, this runner
does not compare optimization modes and does not claim an optimization gain.
QBE's own transformations remain part of the backend build.
