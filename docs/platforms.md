# Build platform matrix

This matrix separates build configuration from a successful native test run.
Only the latter counts as platform verification.

| System | Configuration | Driver mapping | Status in this checkout |
| --- | --- | --- | --- |
| Linux x86_64 | `configs/linux.mk` | `amd64_sysv` | Installer package setup passed in an emulated Arch container; native test process failed with status 139 under nested emulation |
| Linux AArch64 | `configs/linux.mk`, `ARCH=aarch64` | `arm64` | Full installer, `make check`, independent verify and uninstall passed in Debian 12, Fedora 43, Arch Linux ARM, openSUSE Tumbleweed, and Alpine 3.22 containers |
| Linux RISC-V 64 | `configs/linux.mk`, `ARCH=riscv64` | `rv64` | QBE target is mapped; assembly emitted locally; native install and runtime/linker not tested |
| macOS x86_64 | `configs/macos.mk`, `ARCH=x86_64` | `amd64_apple` | Cross-built on macOS ARM64, inspected as x86_64 Mach-O, and `tests/vitte/native.vit` executed under Rosetta; smoke coverage only |
| macOS Apple Silicon | `configs/macos.mk` | `arm64_apple` | Host and explicit `--target aarch64-apple-darwin` smoke program built and executed locally; current `make check` is partial and fails in `package/core/numeric.vitl` / `package/core/arithmetic.vitl`; see [`TESTING_INFRASTRUCTURE.md`](../TESTING_INFRASTRUCTURE.md) |
| FreeBSD x86_64/AArch64 | `configs/freebsd.mk` | `amd64_sysv` / `arm64` | Configured; not tested here |
| NetBSD x86_64/AArch64 | `configs/netbsd.mk` | `amd64_sysv` / `arm64` | Configured; not tested here |
| OpenBSD x86_64/AArch64 | `configs/openbsd.mk` | `amd64_sysv` / `arm64` | Configured; not tested here |
| DragonFly BSD x86_64 | `configs/dragonfly.mk` | `amd64_sysv` | Configured; not tested here |
| Windows | — | — | Not supported by the hosted driver/runtime |

The compiler's internal target model also knows `riscv64`; a native build of a
RISC-V executable still needs a matching assembler, C compiler, runtime and
linker. `VITTE_TARGET` and `VITTE_QBE_TARGET` are low-level overrides, not a
complete cross-toolchain configuration. The supported explicit target path is
currently macOS ARM64 to macOS x86_64, with smoke-level evidence only. Changing
`ARCH` while building `vittec` changes its default target only; it does not
cross-compile the compiler itself. See [`CROSS_COMPILATION_SYSTEM.md`](../CROSS_COMPILATION_SYSTEM.md).

The `.builds/` CI manifests cover Alpine Linux, FreeBSD, NetBSD and OpenBSD.
They clone `vitte-lang/vitte-core` and QBE, then run `make check`. The Linux
installer container runs recorded above used the pinned-QBE source fallback on
Debian, and distribution QBE packages on Fedora, Arch Linux ARM, openSUSE, and
Alpine. They ran under Docker on an Apple Silicon host, so the AArch64 results
do not certify x86_64 or RISC-V machines. macOS and Windows are not images in
this SourceHut matrix; DragonFly has a local build configuration but no
SourceHut job here.

The local QBE executable reports these target names: `amd64_sysv`,
`amd64_apple`, `amd64_win`, `arm64`, `arm64_apple`, and `rv64`. A QBE target is
not by itself a complete operating-system port. In particular, the current
driver and compiler host code use POSIX interfaces, and the hosted runtime and
link path have no Windows implementation.

## Sanitizer verification

The local macOS Apple Silicon build was instrumented with Clang
AddressSanitizer and UndefinedBehaviorSanitizer. Low-level C/runtime, lexer,
parser, diagnostics and memory integration suites completed without emitting
sanitizer reports. The full command still returns nonzero because semantic,
language, QBE and standard-library suites hit the current Vitte package errors
listed in [`TESTING_INFRASTRUCTURE.md`](../TESTING_INFRASTRUCTURE.md); this is
not a clean full-suite sanitizer pass. The runner sets `halt_on_error=1` in
`UBSAN_OPTIONS` for each suite.

Reproduce the instrumented run with:

```sh
make clean
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
ASAN_OPTIONS=halt_on_error=1 \
make PLATFORM=macos ARCH=aarch64 CC=clang \
  CFLAGS='-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -Wall -Wextra -Werror -pedantic -Wno-unused-parameter' \
  LDFLAGS='-fsanitize=address,undefined' check
```

The previous `package/core/limits.vitl` sanitizer reproduction passed on this
host, but that does not establish a current full-suite pass. Apple’s sanitizer runtime here
does not support `ASAN_OPTIONS=detect_leaks=1`; LeakSanitizer is therefore not
claimed as verified. This result is limited to the local macOS Apple Silicon
host, not a cross-platform memory-safety certification.

Run `make check` on each target system to verify the compiler, QBE assembler
output, C runtime, system assembler and linker together. For Linux distribution
installer evidence and per-distribution statuses, see the matrix in
[`installer/README.md`](../installer/README.md#platform-status). The container
results provide AArch64 evidence only; all unlisted distribution versions and
architectures remain untested.
