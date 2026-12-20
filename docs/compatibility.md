---
title: Compatibility
description: Evidence-based compiler, runtime, installer, and platform status for named Vitte targets.
permalink: /compatibility/
section: Project
section_url: /compatibility/
---

# Compatibility

This matrix separates target mappings, build evidence, executable tests, and installer availability. A QBE target name or platform configuration alone is not proof of support. Status is based on the results recorded in this checkout and the package artifact currently published.

| Platform | Status | Evidence and limits |
| --- | --- | --- |
| macOS ARM64 | **Experimental** | Native compiler/install work and host smoke programs are recorded. The current full `make check` is not clean: Core numeric/arithmetic and package suites fail in the current checkout. The only published compiler installer targets macOS ARM64. |
| macOS x86_64 | **Experimental** | Cross-built on Apple Silicon, inspected as x86_64 Mach-O, and a smoke program ran under Rosetta. No native Intel host run is recorded. |
| Linux x86_64 | **Experimental** | Arch package setup and QBE selection succeeded in an emulated container; the native test process exited 139 under nested emulation. This is not a native-host pass. |
| Linux AArch64 | **Experimental** | Installer, checks, verification, and uninstall passed in several AArch64 containers, including Debian, Fedora, Arch Linux ARM, openSUSE, and Alpine. Runs were hosted under Apple Silicon emulation; the latest runtime notes also record Linux QBE executable-generation gaps. |
| Linux i386 | **Unsupported** | The compiler target model and tested QBE configurations are 64-bit; no 32-bit Linux target is configured or validated. |
| Windows x86_64 | **Unsupported** | There is no complete native Windows driver/runtime/link pipeline. A Windows CRT branch and QBE name do not establish end-to-end support. |
| FreeBSD | **Untested** | A platform configuration and target mappings exist, but no complete build/runtime test is recorded for the requested platform. |
| Solaris | **Unsupported** | No Solaris configuration, native driver/runtime, or test evidence was found in the repository. |

## Additional configured targets

Linux RISC-V 64 has a QBE `rv64` mapping and local assembly-emission evidence, but no native installation, runtime, or linker test. NetBSD and OpenBSD configurations exist for listed x86_64/AArch64 targets; DragonFly has an x86_64 configuration. The repository's CI manifests and configuration are not equivalent to a passing run on each release platform.

## Toolchain and installer scope

Native builds depend on QBE, a compatible C compiler, assembler, linker, and the hosted runtime. The explicit `--target` path currently accepts validated Darwin triples from Apple Silicon macOS. It does not configure a general cross toolchain.

The current compiler release has one macOS ARM64 `.pkg` asset. No Linux, FreeBSD, Windows, i386, or Solaris compiler download is published in the inspected release. The source installer scripts being present does not create an official binary download. See [Downloads]({{ '/downloads/' | relative_url }}) and the detailed [build platform notes](https://github.com/vitte-lang/vitte/blob/main/docs/platforms.md).

## Evidence discipline

“Supported” should require a full install, build, compiler test, runtime/linker check, independent verification, and uninstall on the claimed platform. The current records do not meet that bar without qualification for the named rows, so this matrix uses Experimental, Untested, or Unsupported rather than promoting target mappings to support claims.
