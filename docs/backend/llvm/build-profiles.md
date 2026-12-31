---
title: LLVM build profiles
description: Named Vitte compiler configurations and their compatibility rules.
permalink: /backend/llvm/build-profiles/
section: Implementation
section_url: /compiler/
---

# LLVM build profiles

`vittec --build-profile=NAME` selects one named compiler configuration. It
sets Vitte's supported LLVM optimization, debug-information, LTO, and PGO
settings. It is not a pass-through for arbitrary Clang flags. Existing
individual options remain available when a build profile is not selected.
The named profiles are currently a direct `vittec` interface. The `vitte
build` project driver retains its separate object-plus-system-link workflow;
it does not yet accept these profile names because it does not own the LLVM
LTO/PGO link path.

| Profile | Configuration | Requirements |
| --- | --- | --- |
| `debug` | `-O0`, full debug information, LTO off | LLVM artifact output. |
| `release` | `-O2`, no debug information, LTO off | LLVM artifact output. |
| `release-size` | `-Os`, no debug information, LTO off | LLVM artifact output. |
| `release-min-size` | `-Oz`, no debug information, LTO off | LLVM artifact output. |
| `release-lto` | `-O2`, no debug information, ThinLTO by default | Executable or shared-library link. `--lto=full` selects Full LTO. |
| `release-pgo` | `-O2`, no debug information, Full LTO by default | Requires `--profile-generate` for a training executable or `--profile-use=FILE` for an optimized executable/shared library. ThinLTO can be selected with `--lto=thin`. |
| `sanitize` | `-O1`, line debug information | Requires one `--sanitize=leak|thread|memory` and `--emit=exe`, so the selected runtime is linked. Target/runtime limits still apply. |
| `coverage` | Not available | LLVM source and branch coverage mapping is not implemented. `--profile-generate` produces PGO data, not coverage reports. |

Examples:

```sh
vittec build main.vit --build-profile=debug -o build/main-debug
vittec build main.vit --build-profile=release -o build/main
vittec build main.vit --build-profile=release-size -o build/main-small
vittec build main.vit --build-profile=release-min-size -o build/main-tiny
vittec build main.vit --build-profile=release-lto -o build/main-lto
vittec build main.vit --build-profile=release-pgo \
  --profile-use=build/profile.profdata -o build/main-pgo
vittec build main.vit --build-profile=sanitize --sanitize=thread \
  -o build/main-tsan
```

For `release-pgo`, the training build and optimized build use the same named
profile with different instrumentation options. Run the training executable
with `LLVM_PROFILE_FILE` set, merge raw files with the matching
`llvm-profdata`, then supply the merged file with `--profile-use`. This
workflow is described in the [LTO and PGO guide]({{ '/backend/llvm/lto-pgo/' | relative_url }}).

## Compatibility rules

- A build profile can be specified once and applies to an LLVM artifact build,
  not `check`, editor inspection, target-info, or JIT mode.
- At most one `-O` optimization level and one debug-information option among
  `-g0`, `-g1`, and `-g` may be supplied. An explicit setting can accompany a
  profile only when it matches that profile; otherwise the compiler reports a
  conflict.
- `release-lto` and `release-pgo` require ThinLTO or Full LTO. Other profiles
  select LTO off. `--thinlto-cache-dir` requires ThinLTO.
- If a build profile is selected, `--profile-generate` and `--profile-use`
  require `release-pgo`. Without `--build-profile`, the existing standalone
  PGO workflow remains available.
- PGO and sanitizer instrumentation are rejected together for
  `release-pgo`. Collect PGO data from an unsanitized executable.
- `--incremental` cannot be combined with LTO or PGO because the incremental
  linker does not yet cache their module summaries or profile state.
- LeakSanitizer requires an executable output. The JIT does not load
  sanitizer runtimes. ThreadSanitizer and MemorySanitizer require a compatible
  target runtime and link driver as detailed in the
  [sanitizer guide]({{ '/backend/llvm/sanitizers/' | relative_url }}).
- A `--hardware-profile` can be used with a build profile. The build profile
  controls optimization and debug information; the hardware profile continues
  to control memory budgets, caches, indexing, and concurrency.

`vittec capabilities` reports whether LLVM build profiles are available in
the installed compiler and reports `coverage` as unavailable. A release
profile does not imply a supported linker, runtime, or target SDK; those still
depend on the selected platform and toolchain.
