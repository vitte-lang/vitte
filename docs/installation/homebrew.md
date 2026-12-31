---
title: Vitte via Homebrew
description: Current Homebrew tap status for the LLVM backend.
permalink: /installation/homebrew/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via Homebrew

The Vitte tap is maintained in the separate
[vitte-lang/homebrew-vitte repository](https://github.com/vitte-lang/homebrew-vitte).
The current formula still declares `qbe` as a dependency and describes the
QBE-based compiler source. It has not been migrated to the LLVM backend in
this checkout. Do not treat the tap's existing formula or bottles as a
validated LLVM release.

A future formula should pin an immutable Vitte source revision, depend on the
Homebrew `llvm` formula for headers and the shared runtime, and build natively
for each bottle architecture. It should not bundle LLVM in the formula keg.
Each bottle target needs compiler, native object, host link, runtime, and
generated-program checks.

For a local source build, install LLVM 23.1.8 or newer and the native build
tools, then follow the [source installation instructions]({{ '/installation/' | relative_url }}).
The source installer selects LLVM through `llvm-config` and does not download
LLVM automatically. The complete [packaging strategy]({{ '/installation/packaging/' | relative_url }})
records the current target matrix and runtime dependency rules.
