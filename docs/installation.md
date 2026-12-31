---
title: Installation & Package Managers
description: Supported source installation and the current package migration status for Vitte.
permalink: /installation/
section: Learn
section_url: /getting-started/
---

# Installation & Package Managers

The compiler in this checkout uses LLVM as its native code generation backend.
It requires LLVM 23.1.8 or newer for a source build. Several package recipes
live in separate repositories and still describe the former QBE backend; those
recipes and their published artifacts are not validated for this compiler.
See the [package status and LLVM strategy]({{ '/installation/packaging/' | relative_url }})
before using a package-manager installation.

## Current installation status

| Method | Status |
| --- | --- |
| Linux source installer | Development install path is present. It requires LLVM 23.1.8 or newer; full release qualification is blocked by current LLVM backend test failures. |
| macOS source installer | Development install path is present. It requires LLVM 23.1.8 or newer; full release qualification is blocked by current LLVM backend test failures. |
| Debian and Ubuntu APT | External Debian recipe still uses QBE and its stable suite is not validated for the LLVM backend. |
| Homebrew | External formula still depends on QBE. |
| MacPorts | External overlay still defines a QBE port and depends on it. |
| RPM, Fedora, openSUSE, Arch, Gentoo, FreeBSD Ports, Chocolatey | No Vitte package recipe is present in this checkout. |
| Windows installer | Native Windows capability is false; package builders fail closed without validated payload evidence. |
| macOS `.pkg` | A Universal 2 builder exists. It needs both LLVM architecture toolchains and a passing full project suite; see [packaging details]({{ '/installation/packaging/' | relative_url }}). |

No package from this migration has been published. The signed APT repository,
Homebrew tap, and MacPorts overlay are separate repositories; this checkout
does not change or publish them.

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
