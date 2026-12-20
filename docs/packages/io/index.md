---
title: IO package
description: Source audit and technical reference for the 20 Vitte IO modules; no registry release is published.
permalink: /packages/io/
section: Packages
section_url: /packages/
---

# IO

**Source manifest version:** `0.1.0` · **Release status:** no official registry release · **License:** GPL-3.0-only

IO contains 20 `.vitl` modules for descriptor operations, streams, buffers, text, binary data, formatting, and terminal functionality. The source manifest depends on Core `^1.0.0`. The package does not have a published archive, release digest, signature, or installable registry version in the current official registry. Do not treat `vitte install io` as available there.

## Validation and source state

The current compiler check passes for **20 of 20 modules**, and both package tests pass on the current macOS ARM64 checkout. This validates the source tree against this compiler/toolchain run; it does not certify other operating systems or architectures, nor does it create a registry release.

`buffered_writer.vitl` is present. `BufferedWriter` tracks its descriptor, pending byte count, and lifecycle state while the caller owns the backing byte slice. The `buffered_writer` package test checks writes and flushes through an OS pipe. Use the generated module list below and the full manual for exact declarations and behavior.

## Modules

{% assign io = site.data.package-docs | where: 'name', 'io' | first %}
{% for module in io.modules %}
- `{{ module }}`
{% endfor %}

## Installation

`io` has no official archive in the live package registry. The multi-package syntax `vitte install core io math` is implemented, but this request cannot currently resolve `io` or `math` from the official registry because neither has a published release. A source checkout can import package modules through `VITTE_PATH`, subject to compiler validation.

## Complete documentation

Read the complete [IO technical manual]({{ '/packages/io/documentation.txt' | relative_url }}). It is copied byte-for-byte from `package/io/documentation.txt`; the generated symbol search indexes {{ io.symbolCount }} entries. The source version history is recorded in `package/io/CHANGELOG.txt` and currently marks `0.1.0` as unreleased.
