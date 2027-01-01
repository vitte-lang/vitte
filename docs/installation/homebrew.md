---
title: Vitte via Homebrew
description: Install the published Homebrew formula and distinguish it from the LLVM candidate.
permalink: /installation/homebrew/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via Homebrew

## Published tap formula

The public [Vitte Homebrew tap](https://github.com/vitte-lang/homebrew-vitte)
currently pins the legacy `1.0_12.2026_3` source and depends on QBE. It builds
from source for Homebrew hosts; it is not the LLVM compiler candidate
`2.1_01.2026`.

To install the currently published formula:

```sh
brew tap vitte-lang/vitte
brew trust vitte-lang/vitte
brew install vitte
vitte --version
vitte doctor
```

This installs the QBE-based formula. Update and uninstall it with:

```sh
brew update
brew upgrade vitte
brew uninstall vitte
```

The tap supports native macOS ARM64 and Intel x86_64 builds, plus Linux
AArch64 and x86_64 formula builds. A Homebrew build host is not a blanket
compatibility claim for every macOS or Linux distribution version; check the
tap's [compatibility record](https://github.com/vitte-lang/homebrew-vitte/blob/main/docs/compatibility.md)
for the exact source revision and runner evidence.

## LLVM candidate status

A local formula candidate pins Vitte `2.1_01.2026` and LLVM 23. It is not in
the published tap formula and its four-host validation is pending. Do not
assume that `brew install vitte` installs this candidate or that the previous
QBE formula's CI results validate it. The candidate must pass the source build,
compiler suite, native executable, registry, and formula install tests on each
declared Homebrew runner before a release or bottle is advertised.

For the current LLVM source checkout, use the
[source installation guide]({{ '/installation/' | relative_url }}). The
compiler needs LLVM 23.1.8 or newer at build time and the compatible LLVM
shared runtime when it starts.
