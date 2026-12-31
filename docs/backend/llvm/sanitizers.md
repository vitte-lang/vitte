---
title: Sanitizers
description: Sanitizer coverage for vittec and Vitte-generated programs.
permalink: /backend/llvm/sanitizers/
section: Implementation
section_url: /compiler/
---

# Sanitizers

Sanitizers need both instrumentation and a matching runtime. Vitte separates
instrumentation of the compiler executable from instrumentation of generated
Vitte programs; enabling one does not enable the other. The runtime belongs to
the C/LLVM toolchain selected for the target.

## Instrumenting `vittec`

Set `VITTE_COMPILER_SANITIZER` when building the compiler. This applies the
selected Clang/GCC sanitizer to the C and C++ project targets built by Make,
including `vittec`, and their final links. It does not instrument programs
generated from Vitte source:

```sh
make sanitizer-runtime-check VITTE_COMPILER_SANITIZER=address \
  CC=clang CXX=clang++
make VITTE_COMPILER_SANITIZER=address CC=clang CXX=clang++
```

The supported build values are `address`, `undefined`, `leak`, `thread`, and
`memory`. `sanitizer-runtime-check` compiles and starts small C and C++ probe
programs with the selected compiler drivers before the `vittec` build proceeds.
It checks the host toolchain only. A sanitizer build setting is part of the
normal Make build inputs, so use the same setting for subsequent builds. Use
`VITTE_COMPILER_SANITIZER=none` for a normal compiler build.

The build does not rebuild shared LLVM, libc, or other system dependencies.
Reports therefore do not cover the internals of those prebuilt libraries, and
crossing an uninstrumented boundary can create sanitizer-specific blind spots
or false positives.

MemorySanitizer requires instrumented dependencies for useful results. A
`vittec` process linked against an ordinary, uninstrumented LLVM build can
still have blind spots inside LLVM and the C++ standard library. The probe
confirms runtime startup, not complete dependency coverage.

## Instrumenting generated Vitte programs

The LLVM backend supports these generated-program modes:

| Option | Applied to generated code | Runtime and limits |
| --- | --- | --- |
| `--sanitize=thread` | LLVM TSan module and function passes instrument Vitte function memory accesses. The target driver also passes `-fsanitize=thread` when linking and compiling the hosted C runtime and C source link inputs. | Requires a compatible compiler-driver TSan runtime. Instrumented object or IR output needs the consumer to link that runtime. |
| `--sanitize=memory` | LLVM MSan pass instruments Vitte functions. | Linux x86/x86_64, MIPS64, PPC64, SystemZ, AArch64, LoongArch64, or Hexagon target triples only; the final link driver must have an MSan runtime for that exact target. C source link inputs are instrumented; prebuilt native objects may not be. MSan is not available for Darwin in this backend. |
| `--sanitize=leak` | No LLVM function pass is needed; LeakSanitizer intercepts allocation and deallocation at process level. | Final compiler-driver link only with `--emit=exe`. Requires the selected driver's LSan runtime. |

For example:

```sh
VITTE_CC=clang vittec build main.vit --sanitize=thread --emit=exe -o build/main
vittec main.vit --sanitize=thread --emit=obj -o build/main.o
vittec build main.vit --target=x86_64-unknown-linux-gnu \
  --sanitize=memory --emit=exe -o build/main-msan
vittec build main.vit --sanitize=leak --emit=exe -o build/main-lsan
```

For standalone object, assembly, LLVM IR, or bitcode output, the mode adds
instrumentation when the format can carry it, but no sanitizer runtime is
linked. The eventual consumer link must select the matching sanitizer runtime.
For an executable/shared-library output, failure to find that runtime is
reported by the selected compiler driver. Cross-target runtime availability
must be checked with the actual target compiler and sysroot; a host probe does
not establish cross-target support.

Generated AddressSanitizer and UndefinedBehaviorSanitizer are deliberately not
accepted. The LLVM C PassBuilder path available here did not instrument every
generated memory access for ASan, and this backend has no UBSan instrumentation
pass. The CLI reports this limitation rather than passing only a runtime link
flag. Both remain available for the compiler itself through
`VITTE_COMPILER_SANITIZER` when the selected toolchain supports them.

Only one generated-program sanitizer can be selected in one invocation. The
JIT does not load sanitizer runtimes and rejects `--sanitize`. TSan, MSan, and
LSan availability depends on the platform, compiler runtime, linker, and
target sysroot; the option does not imply support on every target.

## Verification

`make llvm-sanitizer-check` checks TSan/MSan IR instrumentation, the MSan
non-Linux diagnostic, and explicit rejection of generated ASan/UBSan.
`make sanitizer-runtime-check VITTE_COMPILER_SANITIZER=NAME CC=... CXX=...`
checks that the selected host C and C++ compiler drivers can link and start
their sanitizer runtimes. Successful startup is runtime evidence for that
specific host toolchain; it is not evidence that a particular bug is present
or detectable.
