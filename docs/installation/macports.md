---
title: Vitte via MacPorts
description: Current MacPorts overlay status for the LLVM backend.
permalink: /installation/macports/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via MacPorts

The Vitte overlay is maintained in the separate
[vitte-lang/macports-vitte repository](https://github.com/vitte-lang/macports-vitte).
The current overlay still contains a `vitte-qbe` port and its Vitte Portfile
depends on that backend. It has not been migrated to the LLVM backend in this
checkout. Do not treat the overlay's recipes or prior CI results as LLVM
validation.

A future MacPorts port should use a versioned LLVM port for development files
and the shared compiler runtime, build for the native host architecture, and
declare LLVM as both a build and runtime dependency. It should not ship a
private copy of the system LLVM installation.

For a local source build, install Apple Command Line Tools and LLVM 23.1.8 or
newer, then use the [source installation instructions]({{ '/installation/' | relative_url }}).
The source installer selects LLVM through `llvm-config` and does not download
LLVM automatically. The [packaging strategy]({{ '/installation/packaging/' | relative_url }})
lists the remaining platform work and license requirements.
