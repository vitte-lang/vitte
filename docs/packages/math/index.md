---
title: Math source audit
description: Source-tree inventory and technical notes for the published Vitte Math package.
permalink: /packages/math/source-audit/
section: Packages
section_url: /packages/
---

# Math source audit

**Source version:** `0.1.0` · **Registry release:** `0.1.0` · **License:** GPL-3.0-only

The official registry publishes Math as a signed source archive. Its manifest declares Core `^1.0.0` as a dependency and records 53 source modules. It is not a precompiled library. The registry manifest leaves its platform and architecture lists empty, so it does not publish a platform support matrix.

## Source inventory

The checkout contains 53 `.vitl` modules covering arithmetic, approximation, algebra, geometry, numerical analysis, statistics, and transforms.

{% assign math = site.data.package-docs | where: 'name', 'math' | first %}
{% for module in math.modules %}
- `{{ module }}`
{% endfor %}

The list describes files in this checkout. It is not a module-by-module test report or a claim that every operation is portable across architectures.

## Installation and compilation

Install the published source release with `vitte install math`. The package manager verifies and extracts the source archive; the consuming compiler then compiles imported modules. For example, the source tree contains the `arithmetic` module at `#import <math/arithmetic>`.

## Complete documentation

Read the complete [Math technical manual]({{ '/packages/math/documentation.txt' | relative_url }}). The generated index contains {{ math.symbolCount }} symbol records. Release metadata and integrity information are available from the [official Math package page]({{ '/packages/math/' | relative_url }}).
