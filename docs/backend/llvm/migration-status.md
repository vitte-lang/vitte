---
title: LLVM native backend status
description: Current LLVM backend architecture, verified toolchains, and explicit migration limits.
permalink: /backend/llvm/migration-status/
section: Implementation
section_url: /compiler/
---

# LLVM native backend status

LLVM is the only native code-generation backend in the compiler build. Make and
CMake both produce the `vittec` executable with the official LLVM C API. Make
also owns the complete tool, test, install, and libvitte graph; CMake is a
developer build for `vittec`. Both routes call the same LLVM selector and C API
probe so `llvm-config` cannot validate one installation while CMake links
another. The frontend and type checker remain C code and do not include LLVM
headers. A semantic-only compiler invocation does not initialize LLVM targets.

This switch does not establish full language conformance. The backend lowers
the language and standard-library cases covered by the current native suites,
and emits explicit diagnostics for unsupported constructs. The full language
surface and all target-specific C ABI classifications are not yet covered.

The checked typed graph is exposed as an indexed, LLVM-independent HIR snapshot
for lowering and editor semantic output. See [the HIR snapshot design]({{ '/backend/llvm/hir/' | relative_url }}).

## Toolchain selection

The compiler build requires a locally installed LLVM development toolchain. It
does not download LLVM. Make discovers a local `llvm-config` in `PATH`, common
system/Homebrew prefixes, `CMAKE_PREFIX_PATH`, or `LLVM_DIR`. Use
`LLVM_CONFIG=/absolute/path` or `LLVM_VERSION=23.1.8` to select an installed
version. `LLVM_MIN_VERSION` sets the accepted floor. The supported minimum is
23.1.8: it is the first release for which this checkout has a complete native
build and runtime test record. LLVM 22.1.8 contains the required declarations
in its official tagged headers, but it has not passed this compiler's build and
runtime suite and is therefore a compatibility candidate, not a supported
minimum.

`LLVM_LINK_MODE=shared|static` controls linkage. Shared compiler builds need
the matching LLVM shared library at runtime. Static builds use the C++ driver
because LLVM component archives can expose C++ runtime symbols. CMake accepts
`LLVM_DIR`, `CMAKE_PREFIX_PATH`, `VITTE_LLVM_MIN_VERSION`, and an optional exact
`VITTE_LLVM_VERSION`. `LLVM_JIT=auto|on|off` makes ORC LLJIT optional; the
default enables it only when the installed package provides the component.
`VITTE_LLVM_JIT=AUTO|ON|OFF` provides the same choice in CMake. AOT builds
require LLVM Core, Analysis, Passes, BitWriter, the target interfaces, and the
host target, but they do not require ORC.

The local verified installation is LLVM 23.1.8 on macOS arm64 with host triple
`arm64-apple-darwin25.6.0`. No other LLVM release or host has passed the full
compiler test suite in this worktree.

| LLVM release | C API header/API audit | Compiler build | Native tests | Support status |
| --- | --- | --- | --- | --- |
| [22.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-22.1.8) | Required declarations found in the release tag | Not run | Not run | Candidate only; below the supported minimum |
| [23.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.8) | `llvm-config`, header checks, and C compile probe pass | Make and CMake | Native objects, loops, ABI, DWARF | Supported and tested on macOS arm64 |
| 23.1.0–23.1.7 | Not individually audited in this checkout | Not run | Not run | Not claimed |

The compiler executable itself is dynamically linked to LLVM in the default
shared configuration. Native AOT programs link the Vitte runtime and system
libraries and do not need LLVM at execution time.

## LLVM C API inventory

The lowering backend uses the public `llvm-c` interface. A small C++ bridge
uses LLVM's public MC target registry to validate CPU names and feature names;
this is needed because LLVM's C target-machine constructor can accept invalid
strings without returning a useful validation error. The local toolchain probe
checks the presence of the requested C and C++ headers and compiles calls to
the APIs used for module creation and verification, target-machine
configuration, bitcode, PassBuilder, debug metadata, and error handling. ORC
declarations and calls are included in that probe only when JIT is enabled.
`llvm-config` components and
built targets are checked before linking. The `BitReader.h`, `Linker.h`, and
`Object.h` declarations are compile-probed when the matching LLVM components
exist; those optional libraries are not linked and the current backend does not
call them.

| Header | Use in Vitte | LLVM 23.1.8 status | Stability note |
| --- | --- | --- | --- |
| `Core.h` | Contexts, modules, types, builders, globals, version query | Compile-probed | Public C API |
| `Analysis.h` | Verify modules before and after optimization | Compile-probed | Public C API |
| `Target.h`, `TargetMachine.h` | Target lookup, target machine, layout and object emission | Compile-probed | Public C API |
| `BitWriter.h` | LLVM bitcode output | Compile-probed | Public C API |
| `BitReader.h` | Audited for future bitcode input | Compile-probed when component exists; not linked | Not used |
| `Linker.h` | Audited for future module linking | Compile-probed when component exists; not linked | Not used |
| `DebugInfo.h` | DWARF metadata and local-variable locations | Compile-probed | Header marks the C debug-info API experimental; isolated in the backend and tested on 23.1.8 |
| `Transforms/PassBuilder.h` | New pass manager optimization pipelines | Compile-probed | Public C API |
| `Orc.h`, `LLJIT.h` | Optional host JIT entry point | Compile-probed when ORC is enabled | LLVM marks the C ORC/LLJIT API experimental; compiled out when JIT is disabled |
| `Object.h` | Audited for future object inspection | Compile-probed when component exists; not linked | Not used |
| `Error.h` | PassBuilder and ORC error ownership | Compile-probed | Public C API |

## Lowering and validation boundary

The backend consumes the semantically checked `struct unit` as its current
backend-neutral typed representation. It builds LLVM IR directly; it does not
translate another backend's intermediate language. It verifies modules before
and after PassBuilder optimization and enables per-pass verification. Target
triple and data layout come from the selected target machine.

The covered lowering includes integer, floating-point, boolean, pointer,
array, slice, and structure types; direct and external calls; literals;
arithmetic, comparisons, logical operators and tested numeric casts; mutable
locals and parameters; scalar globals; structure field reads and writes;
array and slice indexing; checked bounds and null access; branches; returns;
and range and `while` loops with `break` and `continue`. Local uninitialized
storage is allocated without inventing an initial value. Native tests cover
the supported fixtures at `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, and `-Oz`.
Integer division and remainder use the signed or unsigned operation selected
by the checked Vitte type. Integer arithmetic does not add `nsw` or `nuw`, and
the backend does not add fast-math or aliasing promises. LLVM's struct-field
GEP builder marks typed field access `inbounds`; this is limited to the field
address computed from the already typed structure pointer.

The C ABI subset currently supports scalar values, pointers, contiguous
integer-only structures with total size 1, 2, 4, or 8 bytes on tested 64-bit
host ABIs, and indirect `String`/`Slice` parameters and results on tested
64-bit targets. The latter follows the target convention: the tested x86_64
Clang ABI uses `byval` parameters, while tested Darwin arm64 uses an aligned
pointer; aggregate results use `sret`. A 16-byte structure and mixed
floating-point/integer aggregate layouts remain explicit errors until a
target-specific classifier covers them. Host ABI tests run on the local macOS
arm64 host; cross-target IR probes do not count as execution or runtime ABI
validation on those targets.

Still incomplete are array and iterator loops, value-producing loop exits,
tuple unpacking, aggregate global initializers, general target-specific C
aggregate classification, callbacks and variadic calls, and constructs that
the backend diagnoses as unsupported. The frontend can parse and type-check
some programs that native code generation cannot yet lower. The backend
reports those cases rather than emitting partial code.

The Make targets cover distinct boundaries:

- `make llvm-check` creates, verifies, and emits a small LLVM module.
- `make llvm-native-check` runs scalar, global, aggregate, indexing,
  control-flow and loop object tests at `-O0`,
  `-O1`, `-O2`, `-O3`, `-Os`, and `-Oz`, compares the native scalar/control
  report byte-for-byte against `-O0`, and checks bitcode, assembly, and
  available target object formats.
- `make llvm-lto-check` verifies Full LTO, ThinLTO with cache, instrumentation
  profile generation/merge/use, invalid-profile failure, output preservation,
  and records three-run link/build timings for a loop fixture.
- `make llvm-target-matrix-check` attempts real object emission for the listed
  x86, ARM, RISC-V, PowerPC, MIPS, SPARC, SystemZ, LoongArch, and WebAssembly
  triples, including a Windows COFF object. The current 32-bit PowerPC, MIPS,
  and SPARC failures are expected data-model diagnostics, not successful
  target support.
- `make llvm-os-matrix-check` verifies object formats for Linux, Apple, Windows,
  BSD, Solaris/illumos, Haiku, Android, WASI, and freestanding triples. It does
  not run cross linkers or claim target runtimes.
- `make llvm-cpu-check` verifies generic/native selection, same-architecture
  native CPU use, named CPU/features, target-specific feature lookup, and clear
  rejection of incompatible CPU/feature settings on the local LLVM registry.
- `make llvm-link-check` checks automatic/explicit LLD selection, library paths,
  RPATH, PIE flags, response-file quoting, and a missing compiler-driver error.
- `make llvm-abi-check` checks scalar Vitte/C calls, supported small aggregate
  calls, String parameter and result ABI, and host static/shared library
  linking. Unsupported aggregate layouts must fail with a diagnostic.
- `make llvm-debug-check` checks DWARF line tables, scalar parameters/locals,
  macOS dSYM generation, and an AOT executable without LLVM runtime linkage.
- `make llvm-incremental-check` compares the current artifact reuse path with
  clean builds, including source/interface edits and build-option changes.
- `make incremental-check` verifies the LLVM-independent query engine, graph
  invalidation, retry behavior, persistent query payloads, and parallel work.

Both incremental checks pass. The generic query cache can persist caller-owned
analysis payloads, and the LLVM path uses it for semantic-interface summaries.
The current frontend still parses, checks, and lowers the full source graph on
each invocation; its AST, typed expressions, HIR, and diagnostics are not
serialized yet.

The full repository `make check` suite, including the language,
standard-library, LLVM native, ABI, memory, and LSP suites, passed on the local
macOS arm64 host after the current backend fixes. Cross-target object emission
is available only when LLVM contains the requested target; target runtime,
ABI, linker, and execution support are not implied by that fact. See the
[cross compilation guide]({{ '/backend/llvm/cross-compilation/' | relative_url }}) for CPU/feature selection and
the current link boundary.

LTO and instrumentation PGO use a Clang-compatible link driver and the
corresponding LLVM linker support. LLVM/Clang/LLD 23.1.8 on macOS ARM64 passes
the focused end-to-end LTO/PGO check. Other compiler versions and linkers have
not been checked. LTO and PGO are not available with incremental module
linking.

## CLI and project driver

The single compiler target is `.bin/vittec`. `--emit-ir` remains a compatibility
alias for verified LLVM IR. The `vitte` project driver asks `vittec` for LLVM
objects, then links the object with the hosted C runtime and requested native
inputs. `--entry-wrapper` is an internal driver option for the Vitte `main`
entrypoint. Direct executable, object, bitcode, assembly, archive, shared
library, target, optimization, debug, and JIT options are handled by the same
compiler binary.

The JSON source-map sidecar formerly used by the native debugger frontend is
not produced through the LLVM path yet. DWARF line tables are available with
`-g1` and scalar variable metadata with `-g`.

## Distribution status

Source installers validate a local LLVM toolchain and do not download LLVM.
Linux package setup uses the signed apt.llvm.org repository when the system
packages do not satisfy the minimum. The macOS universal package requires
matching arm64 and x86_64 LLVM toolchains; its release workflow remains gated
until both are present. Native Windows packaging stays disabled pending a
Windows-hosted build and execution suite. Homebrew and MacPorts taps live in
separate repositories and have not been migrated here.

A release claim still requires full language/runtime regression coverage,
additional LLVM version and host validation, installer validation on every
supported platform, and reproducible package evidence. No public package has
been published from these local changes.

## Migration acceptance snapshot

This snapshot records what is demonstrated by this checkout as of 2026-12-31.
It is not a release-complete declaration.

| Acceptance area | Status | Evidence and remaining boundary |
| --- | --- | --- |
| LLVM-only native backend; QBE removed as a functional dependency | Verified locally | Make/CMake use LLVM. The installer dependency check and current compiler build pass. |
| Reference-valid programs and invalid-program diagnostics | Partial | Maintained compiler, standard-library, and negative diagnostic suites run on the host. The corpus is not an exhaustive executable form of the whole language specification. |
| LLVM verifier and native execution | Verified locally | Modules are verified before and after optimization; host native tests execute on macOS arm64. |
| Runtime and standard library | Verified for maintained host suites | `make check` exercises runtime, memory runtime, standard library, LLVM, and LSP fixtures on this host. Unsupported backend constructs remain diagnosed. |
| Optimization levels | Verified for maintained native fixtures | `-O0`, `-O1`, `-O2`, `-O3`, `-Os`, and `-Oz` are checked against the unoptimized behavior on the host. |
| ABI | Partial | Scalar and selected pointer, String/Slice, and small aggregate cases are tested on 64-bit macOS arm64. General target-specific aggregate classification is not implemented. |
| Official target support | Partial | LLVM object-format matrices pass where the target model is supported. Cross-target linking, runtime ABI, and execution are not thereby verified. |
| Persistent semantic server and VitteLangVsCode | Verified on the local macOS arm64 setup | Native JSON-RPC and VS Code E2E tests cover completion, signature help, symbols, navigation, references, rename, and the advertised capability subset. The extension delegates semantic requests to the persistent compiler and retains lexical completion while a token is incomplete. |
| Regression suites | Host-only | `make check` and the extension's unit and VS Code suites are run locally; other operating systems and architectures need their own CI runners. |
| Benchmarks | Available, not final | The checked-in result files contain measured local macOS ARM64 samples. They predate the final editor-protocol spelling fix and are not cross-host release comparisons. |
| Packaging | Partial | Local installer/dependency checks pass. The separate platform packaging repositories and all target install paths have not been validated here. |
| Documentation | Matches documented implementation boundaries | The known incomplete language, ABI, platform, and packaging areas are listed in this status and linked guides. |

The acceptance criteria are therefore **not all met**. In particular, full
language conformance, broad target-specific ABI support, native execution on
every announced target, and platform-wide packaging evidence remain open.
