---
title: Changelog
description: Release history recorded by the Vitte compiler repository and its package registry.
permalink: /changelog/
section: Project
section_url: /releases/
---

# Changelog

This page records versioned changes that are present in release or package history. It does not turn untagged source work into a release note. The compiler repository has no separate root changelog file; compiler release notes are kept on its GitHub Release page.

## 2026-12-20 · Core 1.0.0

The initial signed official Core package release added a source-only manifest, deterministic archive, SHA-256 digest, Ed25519 signature, registry metadata, and API reference. Compatibility was checked by the official macOS AArch64 release workflow.

## IO 0.1.0 and Math 0.1.0

The official registry lists signed source archives for IO and Math. Both manifests require Core `^1.0.0` and record compiler compatibility `1.0_12.2026`. Their platform and architecture arrays are empty, so the registry does not publish a support matrix for either package. IO records 20 source modules and Math records 53; release entries are distinct from the repository's module and package-test results.

## 2026-12-18 · Vitte compiler 1.0_12.2026 pre-release

The GitHub repository published tag `Experimental_Version` with one macOS ARM64 installer asset. The release page is the source for its notes; the installer payload and digest are audited on [Downloads]({{ '/downloads/' | relative_url }}).

## 2026-10-27 · JSON package 0.1.1

The external registry record lists the `v0.1.1` package and archive. Its metadata reports Vitte compatibility `0.1.1`; this changelog does not treat it as verified against the current compiler version.

## Source versions without release entries

This section does not currently list another standard package release. A package manifest or staged archive should not be treated as published until the official index points to its immutable version manifest and archive.

No separate release history is recorded for Vittesh, Shoebill Editor, or VFD-E in the currently inspected project records. Vittesh's README version badge and the editor source display strings are not release assets.
