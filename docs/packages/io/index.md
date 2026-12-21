---
title: IO source audit
description: Source-tree inventory and technical notes for the published Vitte IO package.
permalink: /packages/io/source-audit/
section: Packages
section_url: /packages/
---

# IO source audit

**Source version:** `0.1.0` · **Registry release:** `0.1.0` · **License:** GPL-3.0-only

The official registry publishes IO as a signed source archive. Its manifest declares Core `^1.0.0` as a dependency and records 20 source modules. It is not a precompiled library. The registry manifest leaves its platform and architecture lists empty, so it does not publish a platform support matrix.

## Source inventory

The checkout contains 20 `.vitl` modules covering descriptor operations, streams, buffers, text, binary data, formatting, and terminal functionality. `buffered_writer.vitl` is present and `BufferedWriter` uses caller-owned backing storage.

{% assign io = site.data.package-docs | where: 'name', 'io' | first %}
{% for module in io.modules %}
- `{{ module }}`
{% endfor %}

The list describes files in this checkout. It is not a module-by-module test report or a claim that every OS-specific operation works on every system.

## Installation and compilation

Install the published source release with `vitte install io`. The package manager verifies and extracts the source archive; the consuming compiler then compiles imported modules. Use an import such as `#import <io/stream>` only when that module exists in the installed release.

## Complete documentation

Read the complete [IO technical manual]({{ '/packages/io/documentation.txt' | relative_url }}). The generated index contains {{ io.symbolCount }} symbol records. Release metadata and integrity information are available from the [official IO package page]({{ '/packages/io/' | relative_url }}).
