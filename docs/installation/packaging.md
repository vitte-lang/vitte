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
| Debian and Ubuntu APT | Public stable `1.0_12.2026_4` is available for amd64 and arm64 and still uses QBE. A local `2.1_01.2026` LLVM candidate is unpublished. See the [APT page]({{ '/installation/apt/' | relative_url }}). | Build with LLVM 23.1.8 or newer and depend on the matching LLVM runtime ABI package when linking shared. Keep system LLVM under the distribution package manager. |
| RPM / Fedora | The `2.1_01.2026` LLVM RPM candidate passed build and install smoke checks on Fedora 45 x86_64 and aarch64. Publication is disabled; no public key or repository endpoint is configured. No claim is made for other RPM distributions. See the [RPM page]({{ '/installation/rpm/' | relative_url }}). | Build with `llvm-devel` and declare the matching shared runtime package, currently `llvm-libs`, as a dependency. Do not bundle system LLVM in the RPM. |
| Arch Linux | No `PKGBUILD` is present. | Build with `llvm` development files and depend on the same repository's LLVM runtime package. Let pacman own LLVM updates. |
| Gentoo | No ebuild is present. | Depend on a system LLVM slot that satisfies the minimum version, with the C/C++ toolchain and Python build tools. Keep the LLVM slot and shared runtime aligned. |
| Homebrew | The public tap formula is still QBE-based `1.0_12.2026_3`. A local formula candidate pins the LLVM source but is not published and its four-host validation is pending. See the [Homebrew page]({{ '/installation/homebrew/' | relative_url }}). | Depend on Homebrew `llvm@23` at 23.1.8 or newer for build and runtime. Build and validate a native bottle per declared macOS or Linux architecture; do not bundle a second LLVM copy in the keg. |
| MacPorts | The public overlay still installs QBE-based `1.0_12.2026_3`. A local `2.1_01.2026` LLVM candidate requires 23.1.8; the audited MacPorts port index provided 23.1.6, so the candidate's pre-build check blocks it. See the [MacPorts page]({{ '/installation/macports/' | relative_url }}). | Use MacPorts `llvm-23` only when its `llvm-config` is at least 23.1.8; keep that same LLVM runtime as a declared dependency and build per host architecture. |
| Chocolatey and Windows installers | The Windows capability manifest currently says native Windows support is unavailable. Packaging scripts fail closed unless a validated Windows payload is supplied. | Do not publish a package until a Windows-hosted LLVM build, DLL loading, COFF, system linker, and native execution suite pass. Then either declare a compatible LLVM runtime dependency or bundle the required DLLs with their notices. |
| FreeBSD Ports | An out-of-tree QBE port candidate exists for the older `1.0_12.2026_3` source. Native FreeBSD build/install tests have not been run, and there is no public signed `pkg` repository. The LLVM candidate is not ported. See the [FreeBSD page]({{ '/installation/freebsd/' | relative_url }}). | First validate the compiler, LLVM shared-library ABI, linker, runtime, and generated executable on native FreeBSD. Then declare the system LLVM runtime dependency. |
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

No `2.1_01.2026` LLVM package from this migration has been uploaded to APT,
Homebrew, MacPorts, an RPM repository, or a compiler release. The separate APT
stable suite still publishes the earlier QBE compiler. RPM Fedora 45 CI
validation is candidate evidence only; publication remains disabled. The
macOS release workflow has
an explicit `authorize_github_release` input that defaults to false. External
publication requires an affirmative dispatch input and the normal signing and
validation prerequisites.
