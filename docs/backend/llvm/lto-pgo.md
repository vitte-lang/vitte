---
title: LTO and PGO
description: LLVM link-time and instrumentation profile workflows supported by vittec.
permalink: /backend/llvm/lto-pgo/
section: Implementation
section_url: /compiler/
---

# Link-time and profile-guided optimization

`vittec` emits verified LLVM bitcode to the selected compiler driver for an
LTO link. LTO is available for executable and shared-library outputs. Static
archives contain their input objects and are not LTO links.

```sh
vittec build main.vit --emit=exe --lto=off -O2 -o build/main
vittec build main.vit --emit=exe --lto=thin -O2 -o build/main
vittec build main.vit --emit=exe --lto=full -O2 -o build/main
```

`--lto=off` is the default. Full LTO uses `-flto=full`; ThinLTO uses
`-flto=thin` and selects LLD through the Clang driver. A cache directory is
optional and must already exist:

```sh
mkdir -p build/thinlto-cache
vittec build main.vit --emit=exe --lto=thin \
  --thinlto-cache-dir=build/thinlto-cache -O2 -o build/main
```

The cache option is forwarded in the native linker's argument form for the
target: `--thinlto-cache-dir` for LLD ELF links and `-cache_path_lto` for
Darwin LLD links. ThinLTO and full LTO rely on the selected Clang-compatible
driver and a linker with the corresponding LLVM support. The compiler does not
download or select a linker automatically. Use `--linker=/path/to/clang` or
`VITTE_LTO_CLANG` to choose the driver. ThinLTO requests LLD; a missing or
incompatible driver/linker is reported by the link step.

Full LTO optimizes the linked bitcode as a combined program. ThinLTO records
module summaries and lets LLD import and optimize selected definitions across
modules. Vitte gives unexported definitions internal LLVM linkage and keeps
exported definitions and external declarations externally visible. Symbol
resolution and cross-module internalization are delegated to LLVM and the
linker. Weak/COMDAT selection and duplicate-definition errors follow the
linker's rules; Vitte has no separate LTO deduplication pass. LLD controls
backend parallelism and ThinLTO cache reuse; `vittec` does not currently expose
a worker-count option or its own symbol-visibility policy.

LTO and PGO currently reject `--incremental`, because the incremental path
links separate module artifacts and does not yet cache LTO summaries or PGO
state. These options also do not apply to standalone LLVM IR, bitcode,
assembly, or object output.

## Instrumentation PGO

PGO is opt-in. Build an instrumented executable, run representative workloads
with an output path for the raw profiles, merge those profiles with the
matching `llvm-profdata`, then build with the merged profile:

```sh
vittec build main.vit --emit=exe --profile-generate -O2 -o build/main-instrumented
LLVM_PROFILE_FILE='build/profiles/run-%p.profraw' build/main-instrumented
llvm-profdata merge -o build/profile.profdata build/profiles/*.profraw
llvm-profdata show build/profile.profdata
vittec build main.vit --emit=exe --profile-use=build/profile.profdata \
  -O2 -o build/main
```

Create the `build/profiles` directory before running the instrumented binary.
`%p` gives each process a separate raw profile. Run every workload that should
influence optimization before merging. `llvm-profdata merge` supports weighted
profile inputs and multiple workers; this driver does not automate profile
collection, weighting, or merging.

`--profile-generate` uses instrumentation and requires an executable output.
`--profile-use=FILE` accepts an executable or shared-library output. When PGO
is requested without `--lto`, `vittec` selects Full LTO; specify
`--lto=thin` to use ThinLTO. `--lto=off` cannot be combined with PGO. The
profile must be readable. LLVM validates its format and reports incompatible
or missing function data during link-time optimization; depending on the
profile and linker, stale or absent per-function data can be a warning rather
than a hard error. The compiler does not claim that a readable profile matches
the current program.

## Toolchain and evidence

The tested local combination is LLVM/Clang/LLD 23.1.8 on macOS ARM64. The
`llvm-lto-check` target builds and runs the same 10,000-iteration loop with
LTO off, Full LTO, and ThinLTO; it checks ThinLTO cache population, creates and
merges an instrumentation profile, consumes it, and rejects an invalid
profile without replacing an existing output. It prints five-run median
build-and-link times and executable sizes, separates cold and warm ThinLTO
cache timings, and records the PGO generation/use build costs. These
small-fixture measurements are smoke data, not a representative application
benchmark or a performance claim. No other LLVM major version or host linker
has been verified here.
