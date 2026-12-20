---
title: Core package
description: Vitte Core 1.0.0, its signed source archive, 24 modules, and complete generated technical manual.
permalink: /packages/core/
section: Packages
section_url: /packages/
---

# Core

**Release:** `1.0.0` · **Compiler compatibility:** `1.0_12.2026` · **License:** GPL-3.0-only

Core is the foundational source package for Vitte. Its 24 `.vitl` modules cover types, memory, allocation, numeric helpers, arrays, pointers, comparison, and related primitives. The release archive contains source and package metadata; consumers compile imported modules with their program rather than linking a precompiled Core library.

## Published release

The official registry contains one Core version, `1.0.0`. The release manifest declares macOS AArch64 as its platform and architecture, no package dependencies, and a source-only archive. The package checks in this repository validate all 24 modules individually. That result does not certify Core on every OS or architecture.

| Field | Published value |
| --- | --- |
| Version | `1.0.0` |
| Release history | Initial signed release, 2026-12-20 |
| Download | [core-1.0.0.tar.gz]({{ '/registry/releases/core-1.0.0.tar.gz' | relative_url }}) |
| SHA-256 | `2c318069440547bba013fc533b28fb136747072c9a3aefe56cbccaa3109ba9f6` |
| Detached signature | [Signature metadata]({{ '/registry/releases/core-1.0.0.tar.gz.sig.json' | relative_url }}) |
| Signing key | `9da65b67fd67a49061edb55590a0cb87e709f23ee2c95640af2ebfd8dfc9c26d` |
| Compiler version | `1.0_12.2026` (not SemVer) |
| Declared release platform | macOS AArch64 |

## Installation

Inside a Vitte project with a compiler compatible with this release:

```sh
vitte install core
```

The package manager resolves the official static registry, verifies the archive SHA-256 and trusted Core signature, records the dependency in `vitte.toml` and `vitte.lock`, and installs source below `.vitte/packages/`. Manual unsigned Core archives are refused by the package manager.

## Modules

The source manifest declares no package dependencies. The module list is generated from the source directory:

{% assign core = site.data.package-docs | where: 'name', 'core' | first %}
{% for module in core.modules %}
- `{{ module }}`
{% endfor %}

## Complete documentation

The full technical reference is available as [plain-text UTF-8]({{ '/packages/core/documentation.txt' | relative_url }}). It preserves the package manual, including module descriptions, declarations, contracts, examples, compatibility notes, and its symbol/field index. The generated site search index contains {{ core.symbolCount }} records from that manual.

The source manual lives at `package/core/documentation.txt`; the site copy is synchronized byte-for-byte by `scripts/generate_site_docs.py`. See the [package registry protocol]({{ '/registry/' | relative_url }}) for release metadata and the [memory reference]({{ '/language/memory/' | relative_url }}) for language-level pointer limits.
