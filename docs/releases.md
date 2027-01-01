---
title: Releases
description: Current Vitte compiler and package release records, dates, assets, and compatibility metadata.
permalink: /releases/
section: Project
section_url: /releases/
---

# Releases

## Compiler

The root `VERSION` file is **`2.1_01.2026`**, at source commit `9c3ab876b095b710a59a7a247bed53c97434e56f`. It is a local, unpublished candidate with no compiler release tag or public compiler artifact. The latest official compiler release is [`1.0_12.2026_3`](https://github.com/vitte-lang/vitte/releases/tag/1.0_12.2026_3), published on 2026-12-23. The signed APT repository separately publishes Debian package `1.0+202612.4-1` from QBE-based source snapshot `1.0_12.2026_4`. A separate RPM candidate for `2.1_01.2026` passed Fedora 45 x86_64 and aarch64 build/install checks but is not published. FreeBSD remains an untested out-of-tree QBE port candidate. Public Homebrew and MacPorts recipes still use QBE; their LLVM candidate recipes are not published. None of those package records changes the status of the official compiler release or establishes general platform compatibility. The compiler version format is not SemVer.

Compiler versions use a project-specific format and are not SemVer. Do not compare them as package versions or infer a stable compiler release from the `1.0` prefix.

## Packages in the official Vitte registry

| Package | Version | Recorded date/status | Release evidence |
| --- | ---: | --- | --- |
| Core | `1.0.0` | Initial signed package release, 2026-12-20 | [Static registry manifest]({{ '/api/v1/packages/core/1.0.0/manifest.json' | relative_url }}) and [archive]({{ '/registry/releases/core-1.0.0.tar.gz' | relative_url }}). |
| IO | `0.1.0` | Signed source archive listed in the official index | [Static registry manifest]({{ '/api/v1/packages/io/0.1.0/manifest.json' | relative_url }}) and [archive]({{ '/registry/releases/io-0.1.0.tar.gz' | relative_url }}). Platform and architecture arrays are empty. |
| Math | `0.1.0` | Signed source archive listed in the official index | [Static registry manifest]({{ '/api/v1/packages/math/0.1.0/manifest.json' | relative_url }}) and [archive]({{ '/registry/releases/math-0.1.0.tar.gz' | relative_url }}). Platform and architecture arrays are empty. |
| JSON | `0.1.1` | External registry record dated 2026-10-27 | [External release](https://github.com/Vitte-Foundation/json/releases/tag/v0.1.1); its compatibility metadata refers to Vitte `0.1.1`. |

Each package has its own SemVer sequence. Registry entries are source archive releases; they are not compiler installers.

## Independent tools

Vittesh's separate README has a `0.1.0` badge but no matching GitHub Release/tag or download asset was found. Shoebill and VFD-E embed the compiler checkout version in source strings but have no independent release record in this checkout. See the [tool pages]({{ '/tools/' | relative_url }}) for evidence and status.
