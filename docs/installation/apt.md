---
title: Vitte via APT
description: Current APT packaging status for the LLVM backend.
permalink: /installation/apt/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via APT

The Debian packaging source is maintained in the separate
[vitte-lang/apt-vitte repository](https://github.com/vitte-lang/apt-vitte).
Its checked-in Debian recipe still builds and ships the former QBE backend.
The repository's own status page also says its signed stable suite is not
published. The package recipe and prior release assets are therefore not a
supported installation path for the LLVM backend in this checkout.

Do not add the repository, install its old `.deb` files, or disable APT
signature checks to work around missing or stale package metadata. The
previously documented bootstrap command and package versions were not current
validation evidence and have been removed from this guide.

## LLVM dependency plan

A future Debian or Ubuntu package should build against LLVM 23.1.8 or newer
development packages and declare the corresponding shared LLVM runtime in
`Depends`. It should not bundle a second system LLVM copy. Native builds and
clean install, upgrade, removal, generated-program, and dependency checks must
pass on every declared Debian or Ubuntu release and architecture before
publishing.

Use the [source installation instructions]({{ '/installation/' | relative_url }})
until the external recipe and signed stable repository have been migrated and
validated. See the [full LLVM packaging strategy]({{ '/installation/packaging/' | relative_url }}).
