---
title: Packaging and distribution
description: Existing package workflows, LLVM dependency strategy, release gates, and unvalidated platforms.
permalink: /packaging/
section: Installation & Package Managers
section_url: /installation/
---

# Packaging

The [packaging guide]({{ '/installation/packaging/' | relative_url }}) is the
canonical inventory of package recipes, LLVM runtime dependencies, licenses,
and release limits. A workflow or package manifest does not prove that its
compiler, runtime, installer, or target execution has passed.

## Source install and packages

The complete source install interface is GNU Make (`make install` and
`make uninstall`). CMake is a developer build for `vittec`. Linux and macOS
source installer workflows validate install/verify/update/uninstall paths.
Windows workflows test PowerShell installer behavior but do not validate a
native Windows compiler package.

The compiler's default shared LLVM linkage requires a matching LLVM runtime
on the compiler host. AOT Vitte programs do not load LLVM. Static compiler
linkage is only viable when the selected LLVM development package provides
the needed archives and system libraries. Third-party notices and source
license obligations must accompany any bundled dependency.

## Publication boundary

Release/package workflows are separate from routine CI and remain gated. The
repository does not authorize publishing to external APT, RPM, Arch, Gentoo,
Homebrew, MacPorts, Chocolatey, or FreeBSD repositories. Windows and FreeBSD
native compiler support are not validated. Read the distribution table and
license notes in the [canonical guide]({{
  '/installation/packaging/' | relative_url }}) before treating a recipe as
usable.
