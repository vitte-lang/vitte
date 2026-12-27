# Vitte cross-compilation system: implementation and evidence

## Status

The repository does not yet have a general cross-compilation toolchain. This
change establishes explicit target triples, host reporting, rejects target
requests that do not have a configured toolchain, and adds tested cross-build
smokes for macOS ARM64 to macOS x86_64 and Windows x86_64. The macOS path uses
Apple Clang, Apple's SDK, QBE's `amd64_apple` backend, and Rosetta for
execution. The Windows path uses Docker, MinGW-w64 and QBE's `amd64_win`
backend to create PE/COFF files, but has not executed them on Windows. Neither
smoke is a complete ABI or operating-system certification.

The compiler remains C, QBE remains the backend, and no Vitte grammar or
keyword changed. `vittec` still emits QBE IL. The shell driver selects QBE,
rewrites Apple's section directives for Mach-O, invokes the C compiler to
assemble and link the Vitte runtime, and launches the resulting executable
for `run`.

## Build, host, and target

- **Build** is the machine on which the compiler itself is built. This work
  does not add compiler self-cross-build support.
- **Host** is the machine running `vitte` and `vittec`. `vitte target host`
  detects this machine; it does not report a requested program target.
- **Target** is the machine for the generated program. `build --target TRIPLE`
  selects it only for the target triples listed as supported below.

For the tested cross case:

```text
Build:  aarch64-apple-darwin (the local Mac)
Host:   aarch64-apple-darwin (the local Mac)
Target: x86_64-apple-darwin
```

`VITTE_TARGET` and `VITTE_QBE_TARGET` remain low-level legacy overrides. They
do not describe an ABI, choose a sysroot, or guarantee that the compiler,
assembler, C runtime, and linker agree. Use `--target` for the validated path.

## Target registry and QBE

`scripts/vitte_cli.py` holds the CLI registry. Records include the target
triple, architecture, OS family, ABI label, object format, pointer width,
endianness, QBE target name, whether the driver has a mapping, and whether a
cross-build smoke test exists. `vitte target list --installed` means only
that the installed QBE reports the named backend. It does not mean the host
has a compiler, linker, SDK, runtime, or a runnable target.

On the inspected Mac, Homebrew QBE 1.3 reported these backends with `qbe -h`:

```text
amd64_sysv, amd64_apple, amd64_win, arm64, arm64_apple, rv64
```

QBE's local help did not report a version. Backend presence is not evidence
that every OS ABI using the architecture is supported. `amd64_win` emits the
Windows x64 ABI. The Docker cross-build can assemble and link a sample PE with
MinGW-w64, but the normal `scripts/vitte` target registry still does not select
Windows, and the resulting files have not been run on Windows. QBE reports no
`arm64_win` target.

## Implemented command behavior

```sh
vitte target host [--format=json]
vitte target list [--installed] [--format=json]
vitte target info x86_64-apple-darwin [--format=json]
vitte build main.vit --target x86_64-apple-darwin -o build/main-x86_64
```

For macOS builds, `--cc PATH` selects a Clang-compatible compiler and
`--sdk DIR` or `--sysroot DIR` supplies `-isysroot DIR`; the two directory
options are aliases and cannot be combined. Paths are passed as separate
arguments, so spaces are preserved. The driver requires an Apple Silicon
macOS host and Clang for this target path. It rejects `--linker`: Apple Clang chooses the
linker from its toolchain/SDK, and this implementation does not claim to
override that choice. `run --target` rejects a different CPU architecture;
build the artifact and run it on a matching machine or emulator instead.

The driver rejects every other `--target` triple with an explanation that
the target is registered for study but has no validated build toolchain.
It does not silently pair a QBE backend with the host's default C compiler.

## Tested cross-build pipeline

On macOS 26.7.4, Apple Silicon (`arm64`), using Apple Clang 21.0.0, the local
macOS SDK, QBE, and the repository runtime:

1. `vittec` generated QBE IL with `-a x86_64`.
2. QBE generated assembly using `amd64_apple`.
3. QBE's generic section names were mapped to Mach-O section names.
4. Apple Clang assembled and linked the generated code and the C runtime with
   `-arch x86_64`.
5. `file` identified a 64-bit x86_64 Mach-O executable and `lipo -archs`
   reported only `x86_64`.
6. Rosetta executed `tests/vitte/native.vit` and printed `native-ok` with exit
   status 0.

The test includes integer and floating-point operations, aggregate arguments,
global state, arrays, loops, and string equality against the C runtime. During
this investigation, string equality exposed a real ABI error: QBE IL passed
the `String` aggregates by value while `vitte_strcmp` accepts pointers to
those aggregates. `src/gen.c` now passes their addresses. This fixes the
observed crash on the tested path, but it does not validate all FFI signatures,
variadic calls, callbacks, or every aggregate layout.

The same native fixture was explicitly built with
`--target aarch64-apple-darwin --sdk <macOS SDK>`, inspected as ARM64 Mach-O,
and executed on the host. This is native-target smoke evidence, not
cross-compilation evidence.

The repeatable cross test is conditional in `tests/cli/run`: on Apple Silicon
macOS it builds to a path containing spaces, supplies a Clang wrapper and SDK
path containing spaces, checks the file format and architecture, and executes
under Rosetta when Rosetta is available. It also builds and executes the same
fixture as an explicit ARM64 target with the same spaced compiler and SDK
paths. If Rosetta is unavailable, the x86 build and inspection still run, and
execution is reported as skipped.

## Compatibility matrix

“Smoke-tested” means the specific test above passed, not that every standard
library procedure, FFI ABI, or production workload is supported. “Mapped”
means only that the driver or registry knows a QBE target name.

| Target | QBE | Evidence in this checkout | Status |
| --- | --- | --- | --- |
| `aarch64-apple-darwin` | `arm64_apple` | Explicit SDK build and execution on macOS ARM64 | Native smoke-tested; not a cross-target certification |
| `x86_64-apple-darwin` | `amd64_apple` | Cross-build from macOS ARM64, Mach-O inspection, Rosetta execution | Cross-build smoke-tested; broader support remains partial |
| `x86_64-unknown-linux-gnu` | `amd64_sysv` | Host mapping only; no macOS cross sysroot/link/run test | Unvalidated for cross builds |
| `aarch64-unknown-linux-gnu` | `arm64` | Prior Linux AArch64 native/container evidence is recorded in `docs/platforms.md`; no macOS cross link/run test | Native evidence only; cross build unvalidated |
| `riscv64-unknown-linux-gnu` | `rv64` | QBE backend reported locally; no target toolchain/runtime validation here | Mapping only |
| `x86_64-unknown-linux-musl` | `amd64_sysv` | No musl sysroot or runtime test | Unvalidated |
| `aarch64-unknown-linux-musl` | `arm64` | No musl sysroot or runtime test | Unvalidated |
| `x86_64-w64-mingw32` | `amd64_win` | Docker cross-build produced x86_64 PE compiler/QBE and COFF runtime; Wine 9 in an amd64 Docker container ran the compiler, compiled a Vitte sample, ran QBE, linked with MinGW-w64 and ran the sample under Wine | Wine compatibility smoke; not native Windows validation |
| `x86_64-unknown-freebsd` | `amd64_sysv` | Driver mapping exists; no cross sysroot/link/run test | Unvalidated for cross builds |
| `aarch64-unknown-freebsd` | `arm64` | Driver mapping exists; no cross sysroot/link/run test | Unvalidated for cross builds |
| Other registered BSD targets | QBE mapping | No target SDK/sysroot integration or cross execution evidence | Mapped only or unavailable; unvalidated |

Platform-specific native test history is maintained separately in
[`docs/platforms.md`](docs/platforms.md). Do not infer cross support from its
native/container rows.

## ABI, runtime, and standard library limits

The supported sample exercises internal QBE calls and runtime string
comparison. It does not establish a full ABI implementation for System V
AMD64, Microsoft x64, AAPCS64, Apple ARM64, RISC-V, or each BSD ABI. Structures,
arrays, variadic C calls, callbacks, symbol decoration, thread-local storage,
and all native libraries need dedicated differential tests against C on each
target.

The hosted runtime is C and currently relies on host/POSIX facilities. Its
macOS execution was exercised in the smoke fixture. Linux glibc/musl,
FreeBSD-specific SDKs, Windows UCRT/MSVCRT, and freestanding runtimes are not
selected by target metadata. The standard library likewise does not yet select
target-specific implementations or report unavailable modules by target.
Pointer-sized types, structure layout, endianness conversions, and C type
aliases must be audited for each target before certification.

## Toolchains, SDKs, and sysroots

The macOS path uses the installed Apple Clang, Apple assembler/linker, and
macOS SDK. The SDK is not downloaded or redistributed. `--sdk`/`--sysroot`
checks that the directory exists and passes it to Clang; it does not currently
verify SDK version, target architecture, ABI, or license metadata before the
compiler runs.

No target manager, target package download, versioned target manifest, sysroot
installer, or SDK acquisition workflow has been implemented. The MinGW-w64
cross-build is pinned to QBE 1.3 and verifies the upstream QBE archive hash.
Wine verifies x64 PE execution and a Vitte compile/link/run smoke, but does not
validate Windows itself, the native installer lifecycle, or host imports on a
Windows installation. Linux cross-GCC, musl, FreeBSD, QEMU, and remote target
workflows remain unvalidated. `--cc` accepts one executable path, not inline
shell flags. `--linker` is intentionally rejected rather than ignored.

## Other host-to-target combinations

| Build/host | Requested target | Result |
| --- | --- | --- |
| macOS ARM64 | macOS ARM64 | Native smoke test passed |
| macOS ARM64 | macOS x86_64 | Cross-build and Rosetta smoke test passed |
| macOS ARM64 | Linux ARM64 / x86_64 | Not implemented: matching Linux sysroot, C runtime, and linker integration absent |
| macOS ARM64 | Windows x86_64 | Docker + MinGW-w64 build and Wine x64 compile/run smoke passed; native Windows and installer lifecycle remain unvalidated |
| macOS ARM64 | FreeBSD x86_64 | Not implemented: matching FreeBSD sysroot and runtime integration absent |
| Linux x86_64 or ARM64 | other Linux, Windows, macOS, BSD | No explicit target triple pipeline; unvalidated |
| Windows | Windows or non-Windows | The POSIX shell driver is not a native Windows compiler host |
| FreeBSD | other targets | Host mapping exists; no cross toolchain integration or validation |

## Remaining work before broader support

- Replace the CLI-local registry with compiler/driver-owned, versioned target
  metadata and validate triples instead of maintaining a manually curated
  table.
- Add target-specific toolchain discovery, structured linker selection,
  sysroot/SDK validation, and compatible runtime selection.
- Define and differentially test each supported ABI, including C FFI,
  aggregates, variadics, callbacks, symbol names, and alignment.
- Port or gate standard-library modules that depend on POSIX, libc, threads,
  networking, or dynamic loading.
- Add reproducible ELF/PE-COFF/Mach-O inspection, link, execution, emulator,
  and native-runner jobs. No Windows, Linux-cross, or BSD-cross CI evidence is
  claimed here.
- Define target-aware cache keys, artifact directories, package metadata,
  debugger behavior, and installer target components.
- Validate all relevant source tests and workload classes on native hardware
  or appropriate virtual machines before declaring a target supported.

## Files changed for this implementation

- `scripts/vitte`: explicit Darwin target parsing, Clang/SDK argument wrapper,
  target-aware Mach-O handling, host-architecture `run` guard, and fail-closed
  behavior for unsupported triples and linker overrides.
- `scripts/vitte_cli.py`: target metadata, `target host`, and registry output.
- `src/gen.c`: pass `String` aggregate addresses to the runtime comparison
  function to match its C ABI.
- `tests/cli/run`: macOS ARM64 to x86_64 cross-build regression and target CLI
  smoke checks.
- `installer/windows/docker/`: reproducible macOS ARM64 to Windows x86_64
  cross-build using MinGW-w64 and a SHA-256-pinned QBE 1.3 source archive;
  builds a Vitte sample and links its PE executable.
- `installer/windows/portable/hello.vit`, `vitte.ps1`, `vitte.cmd`: minimal
  Windows sample and experimental x64 compile wrapper. They have not run on
  Windows.
- `CLI_SYSTEM.md`, `README.md`, `docs/platforms.md`: commands, evidence, and
  limits.
- `CROSS_COMPILATION_SYSTEM.md`: this audit, status matrix, and remaining work.
