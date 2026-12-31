---
title: Hardware profiles
description: Memory, cache, index, optimization, and parallelism presets for vittec.
permalink: /compiler/hardware-profiles/
section: Implementation
section_url: /compiler/
---

# Hardware profiles

Select a preset with `vittec --hardware-profile=NAME` or
`VITTE_HARDWARE_PROFILE=NAME`. `vittec profile [NAME]` prints the effective
limits for the current host without compiling a source file. The default is
`balanced`; it leaves existing defaults in place until a profile is selected.

| Profile | Worker ceiling | Memory ceiling | Host RAM fraction ceiling | LLVM level | Persistent cache | Parallel module compilation |
| --- | ---: | ---: | ---: | --- | --- | --- |
| `minimal` | 1 | 128 MiB | 15% | O0 | off | off |
| `low-memory` | 1 | 384 MiB | 35% | O0 | on | off |
| `balanced` | 4 | 2 GiB | 50% | O1 | on | on |
| `performance` | 16 | 8 GiB | 60% | O3 | on | on |
| `server` | 32 | 16 GiB | 70% | O2 | on | on |

The effective memory ceiling is the smaller of the profile ceiling, the RAM
fraction ceiling, and the addressable `size_t` range. Worker counts are also
clamped to the detected online CPU count. Cache memory gets one eighth of the
budget, parallel work gets one half, and the semantic index gets the remainder.
The disk cache has a separate per-profile limit. These are compiler-managed
budgets: LLVM, the C runtime, the operating system, and unrelated processes can
still use additional memory. The scheduler uses estimated per-module costs, so
the parallel budget is not an operating-system memory limit.

The profiles feed the existing incremental scheduler, persistent cache, and
semantic-index defaults. They do not start a parallel compilation unless the
current artifact route uses the incremental module scheduler. `VITTEC_JOBS`
can lower concurrency; an explicit hardware profile remains the upper bound.
`VITTEC_PARALLEL_MEMORY_BYTES`, `VITTE_CACHE_MAX_MEMORY_BYTES`, and
`VITTE_CACHE_MAX_DISK_BYTES` remain explicit overrides. A profile's LLVM level
is used only when no `-O` option was provided.

## Phase memory measurements

For a direct LLVM compilation, set `VITTE_PROFILE_METRICS=1`. `vittec` then
writes three byte counts to standard error: the process high-water RSS before
the LLVM call, the increase in that high-water mark during the call, and the
total high-water RSS at return. The second value is the process high-water
increment attributable to the phase boundary; it is not LLVM's private heap
size, and it can be zero when frontend memory already set a higher peak.
Incremental artifact cache hits do not run LLVM and therefore do not print
phase measurements. This keeps the report explicit about the memory the host
APIs can measure without presenting an estimate as isolated backend memory.

## Host coverage

The profile definitions are architecture-neutral apart from host CPU and RAM
discovery. On the current development host, the five profiles and their
effective limits were exercised on Apple Silicon macOS. The LLVM backend also
emitted i386 Linux and AArch64 Linux objects on that host; this checks object
generation, not runtime performance on those architectures. No Raspberry Pi
3B+, Xeon DL360 G7, Intel Mac, i386 Linux, or separate ARM64 Linux machine was
available for execution in this workspace. The 32-bit address-space clamp is
implemented but has not been run on a 32-bit host. Those hardware and
operating-system combinations still need machine runs before performance
claims can be made for them.
