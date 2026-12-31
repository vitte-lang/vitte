---
title: Targets and platform support
description: Distinguish LLVM target availability from tested Vitte objects, links, runtimes, and execution.
permalink: /targets/
section: Implementation
section_url: /compiler/
---

# Targets and platform support

LLVM can contain code-generation backends for targets that Vitte cannot yet
link or run. A target name alone is not a support claim.

## Evidence layers

1. LLVM recognizes the requested target triple.
2. Vitte emits an object with the correct container and data layout.
3. A compatible native linker, SDK, and system libraries produce an artifact.
4. The Vitte runtime and C ABI match that target.
5. The artifact runs on the target or on a documented emulator.
6. The installer and package dependencies are validated there.

The [compatibility matrix]({{ '/compatibility/' | relative_url }}) records
these layers independently. Current supported LLVM baseline and compiler-host
evidence are in [LLVM migration status]({{
  '/backend/llvm/migration-status/' | relative_url }}).

## Host and cross-target boundary

The current local end-to-end native execution evidence is macOS ARM64 with
LLVM 23.1.8. The extended CI declares Linux x86_64/ARM64 and macOS ARM64/x86_64
build jobs, but a declared job is not a completed support record. Native
Windows compiler support and FreeBSD runner coverage are not established.

Some Linux, Windows, BSD, WASI, and other objects can be emitted by the local
LLVM target registry. This does not provide their system linkers, runtimes,
SDKs, standard-library compatibility, or execution evidence.

See [cross-compilation guide]({{ '/cross-compilation/' | relative_url }}),
[hardening availability]({{ '/backend/llvm/hardening/' | relative_url }}),
and [packaging status]({{ '/packaging/' | relative_url }}).
