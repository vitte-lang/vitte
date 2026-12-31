---
title: Packaging and LLVM dependencies
description: Current package coverage and the runtime and redistribution rules for LLVM.
permalink: /installation/packaging/
section: Installation & Package Managers
section_url: /installation/
---

# Packaging and LLVM dependencies

This page distinguishes package recipes that are present and validated from
targets that still need a port. A package recipe is not a compatibility claim;
native build, install, update, uninstall, and generated-program checks are
required for each target.

## LLVM dependency model

Vitte builds its compiler against LLVM 23.1.8 or newer. A compiler build needs
the LLVM development headers, `llvm-config`, and the components validated by
`scripts/llvm_toolchain.py`. ORC LLJIT is optional. `LLVM_LINK_MODE=shared` is
the default, so a distributed compiler needs a compatible LLVM shared runtime
at compiler start-up. The source installer checks for that runtime through the
selected local LLVM installation; it does not fetch LLVM by default.

`LLVM_LINK_MODE=static` is available only when the selected LLVM installation
provides its static component libraries and all their system dependencies.
Static linkage can make a compiler package larger and does not remove the need
to document bundled third-party code. It is an opt-in packaging choice, not a
portable default.

Programs emitted by Vitte are linked through the host C toolchain. They do not
need LLVM to run. The LLVM dependency belongs to `vittec` and other compiler
tools that load LLVM, not to ordinary generated executables. `libvitte` itself
does not link LLVM.

## Platform status and package strategy

| Target | Recipe status in this checkout | LLVM strategy for a future package |
| --- | --- | --- |
| Debian and Ubuntu APT | The Debian recipe is in the separate `vitte-lang/apt-vitte` repository. Its checked-in recipe still names QBE, so it is not compatible with this LLVM backend. No package was rebuilt or published here. | Build with a matching `llvm-23-dev` toolchain. Depend on the matching `libllvm23` runtime, or a provider's equivalent, when linking shared. Do not copy LLVM into a `.deb` when the repository can resolve the runtime dependency. |
| RPM, Fedora, openSUSE | No Vitte RPM spec is present. | Build with the matching LLVM development package. Add a runtime dependency on the exact shared-library ABI package, commonly an LLVM `libs` package. Keep LLVM as an external system dependency. |
| Arch Linux | No `PKGBUILD` is present. | Build with `llvm` development files and depend on the same repository's LLVM runtime package. Let pacman own LLVM updates. |
| Gentoo | No ebuild is present. | Depend on a system LLVM slot that satisfies the minimum version, with the C/C++ toolchain and Python build tools. Keep the LLVM slot and shared runtime aligned. |
| Homebrew | The formula is in the separate `vitte-lang/homebrew-vitte` tap and still depends on QBE. It needs a source-pin and LLVM migration before use with this backend. | Depend on Homebrew `llvm` as a build and runtime dependency. Build a native bottle per supported macOS or Linux architecture; do not bundle a second LLVM copy in a formula keg. |
| MacPorts | The overlay is in the separate `vitte-lang/macports-vitte` repository and still defines `vitte-qbe`. It needs a source-pin and LLVM migration before use with this backend. | Use MacPorts' versioned LLVM port for headers and shared runtime. Build per host architecture and declare that port as both build and runtime dependency. |
| Chocolatey and Windows installers | The Windows capability manifest currently says native Windows support is unavailable. Packaging scripts fail closed unless a validated Windows payload is supplied. | Do not publish a package until a Windows-hosted LLVM build, DLL loading, COFF, system linker, and native execution suite pass. Then either declare a compatible LLVM runtime dependency or bundle the required DLLs with their notices. |
| FreeBSD Ports | No Vitte port is present and the native installer does not support FreeBSD. | First validate the FreeBSD host compiler, LLVM shared-library ABI, linker, runtime, and generated program execution. Then use the system LLVM package and declare its runtime dependency. |
| Linux standalone archive | No independently qualified Linux compiler archive is present. | Prefer a system LLVM runtime dependency in a distro archive. A self-contained archive needs a compatible LLVM shared library and complete transitive dependency closure, plus a recorded glibc/musl baseline. |
| macOS installer package | A Universal 2 builder exists, but it requires matching arm64 and x86_64 LLVM toolchains, Rosetta, a passing full project suite, and production signing/notarization for public distribution. The full suite currently fails in the LLVM migration slice. | The builder links shared LLVM and embeds both architecture-specific LLVM dylibs and their non-system dylib closure. It uses Homebrew's installed formula inventory to include bundled dependency license texts, and fails if it cannot identify a dependency or find its license. Both slices still need release validation. |

The source installer's package-manager mappings are best-effort dependency
setup for Linux and macOS source builds. They are not substitutes for
distribution recipes. In particular, adding an LLVM package name to that
helper does not establish an RPM, Arch, Gentoo, FreeBSD, or Chocolatey package.

## Redistribution and notices

Keep the license files that ship with each payload. The current install payload
includes the Vitte supplemental license, the root `COPYING` text, and the
runtime's `rt/COPYING` text alongside its source-file SPDX markers. A binary
package that embeds LLVM must also include the LLVM
license and must not remove upstream copyright notices. LLVM's current license
is Apache 2.0 with LLVM exceptions ([LLVM Developer Policy](https://llvm.org/docs/DeveloperPolicy.html)); check the exact LLVM release's `LICENSE.TXT`
and component notices before packaging. The macOS builder preserves the LLVM
license and copies the license files found in each Homebrew formula whose dylib
it bundles. Review the generated `THIRD-PARTY-NOTICES.txt` and per-architecture
license directories before a release.

One source-license discrepancy remains unresolved: `rt/COPYING` contains MPL
2.0, while `rt/vitte.c`, `rt/vitte_io.c`, and `rt/vitte.h` declare
`GPL-3.0-or-later` in their SPDX headers. The root compiler license page also
describes GPLv3 with supplemental Vitte terms. Package metadata and the
runtime's controlling license need maintainer review before any production
package can be cleared. The macOS production builder and release workflow now
fail closed unless `VITTE_LICENSE_AUDIT_CONFIRMED=1` and the separate explicit
GitHub release authorization are both set after that review.

For system-LLVM packages, reference the distro-provided LLVM runtime package
instead of copying its libraries. This keeps the LLVM and system-library
licenses with the package manager that supplies them. A release must retain
the Vitte sources or the source-offer information required by the license
terms of the specific distributed files. This page is a packaging checklist,
not a substitute for review of the source tree's file-level license headers
and each bundled dependency's license.

## Publication boundary

No package from this migration has been uploaded to APT, Homebrew, MacPorts,
Chocolatey, a distro repository, or a release. The macOS release workflow has
an explicit `authorize_github_release` input that defaults to false. External
publication requires an affirmative dispatch input and the normal signing and
validation prerequisites.
