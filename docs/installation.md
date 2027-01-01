---
title: Installation & Package Managers
description: Supported source installation and the current package migration status for Vitte.
permalink: /installation/
section: Learn
section_url: /getting-started/
---

# Installation & Package Managers

The current source checkout is the unpublished compiler candidate
`2.1_01.2026`, which uses LLVM 23.1.8 or newer. Package managers do not all
ship that candidate. The APT, FreeBSD, Homebrew, and MacPorts releases listed
below still use the earlier QBE compiler; RPM has a tested Fedora candidate,
but no public repository or package. Check the per-manager pages before
installing and do not infer LLVM support from a package name alone.

## Current installation status

| Method | Status |
| --- | --- |
| Linux source installer | Development install path is present. It requires LLVM 23.1.8 or newer; full release qualification is blocked by current LLVM backend test failures. |
| macOS source installer | Development install path is present. It requires LLVM 23.1.8 or newer; full release qualification is blocked by current LLVM backend test failures. |
| [Debian and Ubuntu APT]({{ '/installation/apt/' | relative_url }}) | A signed public stable suite installs `1.0_12.2026_4` for amd64 and arm64. It uses QBE, not the LLVM candidate. |
| [FreeBSD Ports]({{ '/installation/freebsd/' | relative_url }}) | An out-of-tree port candidate pins the older QBE compiler. No public `pkg` repository exists and FreeBSD-native build/install tests have not been run. |
| [RPM]({{ '/installation/rpm/' | relative_url }}) | A `2.1_01.2026` LLVM candidate passed Fedora 45 build and install smoke checks on x86_64 and aarch64. Publication is disabled; there is no public repository or install command. |
| [Homebrew]({{ '/installation/homebrew/' | relative_url }}) | The public tap formula is still the QBE-based `1.0_12.2026_3`. A local LLVM 2.1 candidate is not published or validated across its host matrix. |
| [MacPorts]({{ '/installation/macports/' | relative_url }}) | The public overlay still installs the QBE-based `1.0_12.2026_3`. Its local LLVM candidate requires MacPorts LLVM 23.1.8 or newer; current port-index evidence is below that minimum. |
| Arch, Gentoo, Chocolatey | No installable package is published for the current compiler candidate. |
| Windows installer | Native Windows capability is false; package builders fail closed without validated payload evidence. |
| macOS `.pkg` | A Universal 2 builder exists. It needs both LLVM architecture toolchains and a passing full project suite; see [packaging details]({{ '/installation/packaging/' | relative_url }}). |

The APT stable suite is published, but it contains the earlier QBE release.
The LLVM `2.1_01.2026` source is not an official compiler release and has no
public package artifact. Candidate validation and publication status are
separate; see the [packaging matrix]({{ '/installation/packaging/' | relative_url }}).

## Build from source on macOS

Install Apple Command Line Tools and a compatible LLVM development toolchain,
then run:

```sh
xcode-select --install
bash installer/macos/dependencies.sh --check
cp configs/macos.mk config.mk
make
make check
```

To select a particular toolchain, pass its `llvm-config` explicitly:

```sh
LLVM_CONFIG=/path/to/llvm-config make
```

## Build from source on Linux

Install a C compiler, assembler, linker, Make, Python 3, and LLVM 23.1.8 or
newer development files, then run:

```sh
bash installer/linux/dependencies.sh --check
cp configs/linux.mk config.mk
make
make check
```

The source installer can offer to install host dependencies when run with
`--install`; it does not download LLVM itself. Package names vary by
distribution, and installation fails if the selected package source cannot
provide the required LLVM interfaces.

## Install to a user-owned prefix

The Makefile can install into a user-owned directory:

```sh
make PREFIX="$HOME/.local" BINDIR="$HOME/.local/bin" install
```

Add `$HOME/.local/bin` to `PATH`. Use the same `PREFIX` and `BINDIR` values for
the `uninstall` target. The source install includes the compiler, CLI,
language server, formatter, debugger front end, native runtime files, package
manager helpers, and license texts. It does not install LLVM or optional Vitte
registry packages into the prefix.

## Package and runtime scope

The compiler needs LLVM at build time and, with the default shared link mode,
when the compiler process starts. Generated native programs do not load LLVM;
they link against the host C runtime and any explicitly requested external
libraries. `libvitte` does not depend on LLVM.

Vitte packages such as Core, IO, and Math remain separate source packages. The
compiler package does not embed those modules. For package-specific details,
see the [package catalogue]({{ '/packages/' | relative_url }}) and the
[LLVM dependency and redistribution matrix]({{ '/installation/packaging/' | relative_url }}).
