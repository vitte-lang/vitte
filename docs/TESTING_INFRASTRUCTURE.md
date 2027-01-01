# Test infrastructure and CI

## GitHub Actions layout

[`ci.yml`](.github/workflows/ci.yml) is the pull-request and push gate. It
builds the Make products, runs a bounded set of unit and integration suites,
checks the semantic index and scheduler, verifies generated LLVM, native
execution and scalar C ABI behavior, runs Clang's static analyzer, and builds
the CMake/Ninja Release path. It uploads the compiler, its capability output,
hashes, and test reports. The selected fast suite list is deliberate; it does
not claim to replace the complete suite.

[`ci-extended.yml`](.github/workflows/ci-extended.yml) runs weekly and can be
started manually with individual campaign switches. It covers native Linux
x86_64/ARM64 and macOS ARM64/x86_64 builds, the LLVM 23.1.8 minimum and LLVM
22.1.8 below-minimum rejection, the full registered suite including LSP,
differential/AOT/JIT/cache checks, ABI and artifact checks, compiler sanitizer
builds, and a bounded libFuzzer run. A short AFL++ compiler and JSON-RPC run is
manual opt-in. Reports and fuzz outputs are uploaded even after a failure.
Failures remain visible; the workflow does not convert an incomplete suite
into a pass.

The Make jobs force recipes on each runner because this repository tracks some
native object and executable files. Without a forced rebuild, a checkout could
reuse artifacts produced for another host architecture. MemorySanitizer is not
in the hosted sanitizer matrix: its runtime probe alone is insufficient, and
the LLVM packages used by these jobs are not built with MemorySanitizer. It
needs a separately instrumented LLVM toolchain before compiler results are
meaningful.

The focused Windows workflows remain separate: `installer-windows.yml` runs
PowerShell installer tests on Windows Server 2022 and 2025. It does not build
the Vitte compiler on Windows. The repository has no VS Code extension source
or VS Code test harness, and no FreeBSD self-hosted runner is configured, so
those are not represented as executed CI coverage. Linux and macOS installer
workflows continue to run install/verify/uninstall integration checks on
their available hosted architectures. Release workflows remain gated and are
not part of routine CI publishing.

The currently supported LLVM floor is 23.1.8. The 22.1.8 matrix entry checks
that Make's shared validator and CMake both reject a toolchain below that
floor; it is not a compatibility build. The current LLVM release matrix
therefore has one supported release line until another supported release has
been validated.

## Current validation

This checkout contains independent compiler, runtime, CLI, package-manager,
LSP, formatter, debugger, installer, and LLVM suites. A declared CI matrix is
not evidence of an executed platform result. Reports must record the host,
compiler revision, LLVM version, target, command, status, and complete output.

The current focused native backend check is:

```sh
LLVM_CONFIG=/path/to/llvm-config make llvm-native-check
```

It runs the scalar and control-flow object harness, validates LLVM object and
bitcode artifacts, and verifies that unsupported lowering fails explicitly.
The same native harness passed against an isolated compiler snapshot from
before the backend switch; details are in
[`tests/llvm/reference-baseline.md`](tests/llvm/reference-baseline.md).

The full standard-library suite is not a clean LLVM pass. Programs that use
pointers, aggregates, globals, or other unsupported lowering stop with a
backend diagnostic. This is recorded as incomplete coverage, not as success.

## Build and test commands

```sh
make clean
make LLVM_CONFIG=/path/to/llvm-config
make llvm-native-check
python3 tests/infrastructure/run.py --list
python3 tests/infrastructure/run.py --filter parser,diagnostics
```

The Python runner classifies suites independently and can produce text, JSON,
HTML, and JUnit reports. It does not turn skipped suites into passes. `make
check` returns nonzero if the build or any selected suite fails.

## Platform evidence

| Layer | Current evidence |
| --- | --- |
| Compiler build | LLVM 23.1.8 on macOS ARM64; a CMake Release build also passed on that host. |
| LLVM object generation | Host Mach-O and a cross-target x86_64 Linux ELF object verified. |
| Native execution | Focused scalar/control-flow object harness passed on macOS ARM64. |
| Full standard library | Not passed; current LLVM lowering omits language features used by package code. |
| Windows | Unsupported; native build, PE/COFF link, runtime, and execution are not validated. |
| Universal macOS package | Builder requires arm64 and x86_64 LLVM installations; no package was built here. |

## Installer workflows

Linux and macOS installer workflows select LLVM 23.1.8 or newer. The Homebrew
and MacPorts distribution repositories are separate checkouts and must be
migrated before their package metadata can be treated as compatible. The
Windows package workflow remains disabled until a native Windows LLVM build
and test report exist.

## Remaining gaps

The current suite does not establish full language parity, large-project
performance, all target ABIs, native Windows support, or complete standard
library compatibility. New backend features need focused positive and negative
fixtures, verifier checks, and behavior comparisons before they are described
as supported.
