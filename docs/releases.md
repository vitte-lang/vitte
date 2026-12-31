---
title: Releases
description: Current Vitte compiler and package release records, dates, assets, and compatibility metadata.
permalink: /releases/
section: Project
section_url: /releases/
---

# Releases

## Compiler

The root `VERSION` file is **`2.1_01.2026`**. No public release artifact for this source version is recorded here. The separate [signed APT repository](https://github.com/vitte-lang/apt-vitte) lists the older package `1.0+202612.4-1` for Debian and Ubuntu on AMD64 and ARM64, but its README says the package bundles QBE 1.3. It is not a validated distribution of the LLVM-only source in this checkout. The public [GitHub release page](https://github.com/vitte-lang/vitte/releases) still lists the older `Experimental_Version` pre-release, whose macOS ARM64 artifact predates this backend. The compiler version format is not SemVer; a version string alone does not establish backend or platform compatibility.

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
