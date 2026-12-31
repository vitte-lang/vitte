---
title: Compatibility
description: Evidence-based compiler, runtime, installer, and platform status for named Vitte targets.
permalink: /compatibility/
section: Project
section_url: /compatibility/
---

# Compatibility

This matrix separates LLVM target availability, object generation, linking,
execution, runtime coverage, and installer availability. A target triple or
LLVM backend name alone is not proof of platform support.

## Architecture capability matrix

The object column records actual `--emit=obj` attempts against the local
LLVM 23.1.8 installation. “Backend available” means the backend appears in
that installation's target registry. A passed object build is not evidence
that a system linker, Vitte runtime, standard library, or executable works on
the target.

| Architecture | LLVM backend | Vitte object emission | Target link | Runtime / standard library | Execution | Official Vitte support |
| --- | --- | --- | --- | --- | --- | --- |
| i386 / i686 | Available | Passed for Linux triples | Not validated | Not validated | Not validated | Not claimed |
| x86_64 | Available | Passed for Linux ELF and Windows COFF triples | Not validated for Linux/Windows | Not validated for Linux/Windows | Not validated for Linux/Windows | Not claimed for Linux/Windows; see host row below |
| ARMv6 | Available | Passed for Linux hard-float triple | Not validated | Not validated | Not validated | Not claimed |
| ARMv7 | Available | Passed for Linux hard-float triple | Not validated | Not validated | Not validated | Not claimed |
| AArch64 | Available | Passed for Linux triple | Not validated for Linux | Not validated for Linux | Not validated for Linux | Not claimed for Linux |
| RISC-V 32 | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| RISC-V 64 | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| PowerPC 32 | Available | **Blocked**: frontend `size`/`uintptr` are 8 bytes while target pointers are 4 | Not attempted | Not validated | Not validated | Not claimed |
| PowerPC 64 | Available | Passed for Linux big- and little-endian triples | Not validated | Not validated | Not validated | Not claimed |
| MIPS 32 | Available | **Blocked**: frontend `size`/`uintptr` are 8 bytes while target pointers are 4 | Not attempted | Not validated | Not validated | Not claimed |
| MIPS 64 | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| SPARC 32 | Available | **Blocked**: frontend `size`/`uintptr` are 8 bytes while target pointers are 4 | Not attempted | Not validated | Not validated | Not claimed |
| SPARC V9 / 64 | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| System Z (`s390x`) | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| LoongArch 64 | Available | Passed for Linux triple | Not validated | Not validated | Not validated | Not claimed |
| WebAssembly 32 | Available | Passed for WASI triple | Not validated | Not validated | Not validated | Not claimed |
| WebAssembly 64 | Available | Passed for WASI triple | Not validated | Not validated | Not validated | Not claimed |

The local end-to-end host row is macOS ARM64: object generation, native
linking, and execution pass for the focused compiler fixtures. It remains
experimental because the full standard-library suite is not passing. The
matrix check is `make llvm-target-matrix-check`; cross-link/runtime validation
is still outstanding for every listed architecture. `make llvm-native-check`
also exercises a host Mach-O executable, a static archive, and a shared
library; the target matrix emits ELF, COFF, and WebAssembly objects. A Windows
PE executable and cross-target shared libraries have not been linked here.

## Operating-system and ABI matrix

The following triples were also emitted as objects on the local LLVM 23.1.8
installation. This verifies target lowering and object format only. It does
not provide the target SDK, startup objects, system libraries, linker, Vitte
runtime, or standard library. The local macOS ARM64 host is the sole row with
native linking and execution evidence.

| System / environment | Probe triple | LLVM backend / object | Linker and SDK | Runtime / standard library | Execution | Vitte status |
| --- | --- | --- | --- | --- | --- | --- |
| Linux | `x86_64-unknown-linux-gnu` | Available / ELF passed | Not validated on this host | Not validated | Not validated | Unverified |
| macOS | `arm64-apple-macosx` | Available / Mach-O passed | Host linker and SDK used for focused native builds | Host runtime linked; full standard-library suite is not passing | Focused host programs passed | Experimental |
| Windows | `x86_64-pc-windows-msvc` | Available / COFF passed | MSVC/Windows SDK and PE linking not validated | Not validated | Not validated | Unsupported as a complete host toolchain |
| FreeBSD | `x86_64-unknown-freebsd` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| OpenBSD | `x86_64-unknown-openbsd` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| NetBSD | `x86_64-unknown-netbsd` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| DragonFly BSD | `x86_64-unknown-dragonfly` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| Solaris | `x86_64-pc-solaris2.11` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| illumos | `x86_64-unknown-illumos` | Available / ELF passed | Not validated | Not validated | Not validated | Unverified |
| Haiku | `x86_64-unknown-haiku` | Available / ELF passed | Not validated | Not validated | Not validated | Experimental object emission only |
| Android | `aarch64-linux-android` | Available / ELF passed | Android NDK/sysroot and linker not validated | Not validated | Not validated | Experimental object emission only |
| iOS | `aarch64-apple-ios` | Available / Mach-O passed | Xcode SDK and device/simulator link not validated | Not validated | Not validated | Experimental object emission only |
| WASI | `wasm32-unknown-wasi` | Available / WebAssembly object passed | WASI SDK/linker not validated | WASI runtime and library not validated | Not validated | Experimental object emission only |
| Freestanding | `x86_64-unknown-none` | Available / ELF passed | No system linker or startup configuration validated | No freestanding runtime | Not validated | Experimental object emission only |
| Embedded ARM | `armv7-none-eabi` | Available / ELF passed | No board linker script or embedded toolchain validated | No embedded runtime | Not validated | Experimental object emission only |

`make llvm-os-matrix-check` repeats these object-format probes and checks the
ELF, Mach-O, COFF, and WebAssembly magic values. Cross links are deliberately
not attempted without target-specific SDK/runtime configuration. The LLVM
driver's `--target-info` output labels its linker and runtime as unconfigured;
the host link path must not be interpreted as a cross-platform link facility.

`make llvm-cpu-check` validates the LLVM CPU and feature registry on the local
LLVM installation. It covers generic and native modes, a same-architecture
cross triple, a named x86 CPU, and rejection of an unknown CPU, unknown feature,
feature outside the named CPU baseline, and native CPU on another architecture.
It does not execute generated instructions on x86, ARM, or RISC-V hardware and
does not validate cross-link toolchains.

`make llvm-link-check` verifies a local Clang/LLD host link, library search
arguments, RPATH, PIE flags, response-file quoting, and the missing-driver
diagnostic. GNU ld, gold, mold, and MSVC linking have not passed an end-to-end
check here; Windows/MSVC executable and DLL linking is explicitly unavailable.

| Platform | Status | Evidence and limits |
| --- | --- | --- |
| macOS ARM64 | **Experimental** | LLVM 23.1.8 builds the compiler on the current host. Focused scalar/control-flow object and CLI smoke suites pass. The full standard-library suite still fails on unsupported LLVM lowering. |
| macOS x86_64 | **Untested here** | The Universal 2 packager requires a separate x86_64 LLVM toolchain and Rosetta, neither of which was available for end-to-end package validation on this host. |
| Linux x86_64 | **Untested here** | LLVM target support does not establish a successful compiler build, runtime link, or native execution on this platform. |
| Linux AArch64 | **Untested here** | No current LLVM backend build and native runtime validation were performed for this row. |
| Linux i386 | **Unsupported** | No 32-bit data model, runtime, linker, or compiler execution support is implemented. |
| Windows x86_64 | **Unsupported** | No validated Windows-hosted LLVM build, driver, runtime, PE/COFF linker path, or native execution suite exists. The previous experimental cross-build was disabled. |
| FreeBSD | **Untested** | Platform configuration files exist, but no complete LLVM build, runtime, linker, or execution run was performed. |
| Solaris | **Unsupported** | No native driver, runtime, or platform validation is present. |

## Toolchain and installer scope

The current minimum tested LLVM version is 23.1.8. The dependency checker uses
`llvm-config` or a CMake LLVM package and does not download LLVM automatically.
The current native installation checks are scoped to Linux and macOS.

The macOS Universal 2 package builder requires compatible arm64 and x86_64 LLVM
installations of the same version, plus Rosetta. The package was not built or
published from this checkout. No native Windows package is available. See
[Downloads]({{ '/downloads/' | relative_url }}) and
[installation notes]({{ '/installation/' | relative_url }}).

## Evidence discipline

A supported platform needs a full install, compiler build, language tests,
runtime and linker checks, generated-program execution, and package lifecycle
tests on the claimed host. LLVM support for a target is only one part of that
evidence.
