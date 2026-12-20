---
title: Math package
description: Source audit and technical reference for the 53 Vitte Math modules; no registry release is published.
permalink: /packages/math/
section: Packages
section_url: /packages/
---

# Math

**Source manifest version:** `0.1.0` · **Release status:** no official registry release · **License:** GPL-3.0-only

Math contains 53 `.vitl` modules for arithmetic, approximation, algebra, geometry, numerical analysis, statistics, and transforms. Its source manifest depends on Core `^1.0.0`. The official registry does not currently list a Math archive, so this source version is not an installable published release.

## Validation and source state

The current compiler check passes for **53 of 53 modules**, and the Math package test passes on the current macOS ARM64 checkout. These results validate this source tree against this compiler/toolchain run; they do not certify other operating systems or architectures, and they do not create an official registry release.

## Modules

{% assign math = site.data.package-docs | where: 'name', 'math' | first %}
{% for module in math.modules %}
- `{{ module }}`
{% endfor %}

## Installation

There is no official `math` release in the current registry. Although the CLI accepts `vitte install core io math` as a multi-package request, it cannot install Math from the official registry while no compatible release exists. In a source checkout, module lookup can use the repository's `package/` tree through `VITTE_PATH`; each module still needs to pass the compiler's checks.

## Complete documentation

Read the complete [Math technical manual]({{ '/packages/math/documentation.txt' | relative_url }}). The generated site index contains {{ math.symbolCount }} records from its source manual. The source version history marks `0.1.0` as unreleased in `package/math/CHANGELOG.txt`.
