---
title: Changelog
description: Release history recorded by the Vitte compiler repository and its package registry.
permalink: /changelog/
section: Project
section_url: /releases/
---

# Changelog

This page records versioned compiler and package changes that are present in release history. Repository-level source changes are summarized in the root [CHANGELOG.md](https://github.com/vitte-lang/vitte/blob/main/CHANGELOG.md); compiler release assets and package records are also listed on the [release page]({{ '/releases/' | relative_url }}).

## 2026-12-28 · Vitte 1.0_12.2026_4 (APT package 1.0+202612.4-1)

Package installation now moves staged package trees across filesystem boundaries. This fixes `vitte install` when the system temporary directory and project directory are mounted on different filesystems, and applies to registry and manual-archive installs.

The project-test API also discovers top-level zero-argument `test_*` procedures as separate cases and runs each procedure as the selected native entry point through a generated C launcher. The separate APT repository lists this source version for Debian and Ubuntu on AMD64 and ARM64, but its package README says its binary bundles QBE 1.3. That package is not validated as a distribution of the LLVM-only compiler described by this checkout.

## 2026-12-23 · Vitte 1.0_12.2026_3

The source tree for target version `1.0_12.2026_3` includes bounded nested type shapes and root import-use and collision facts in `vittec --editor-json`, and extends `vittec --editor-query LINE CHARACTER` with source field identities, checked call/member/index result types, and resolved references across loaded module units. The separately maintained Vitte VS Code language server consumes these results for hover, definition/declaration, chained member completion, references and compiler-resolved field rename; this compiler change provides its API and does not modify the extension repository. It removes only resolved unused imports, sorts only import groups without name collisions, and verifies a unique add-import candidate with a semantic query. The CLI project-test API discovers executable `.vit` files in `test/` and `tests/`, runs stable test IDs, and returns versioned JSON results with source locations; the separate repository-suite command remains available in source checkouts. Debug builds emit `vitte.source-map` version 1 sidecars with compiler source IDs and Vitte line/column locations; the hosted runtime can emit structured failure records to the separately maintained, opt-in VS Code DAP adapter. The adapter integration is not modified by this compiler change, and `vitte_assert` and `vitte_core_abort` records have no source location. Stale subprocess requests are canceled. Vitte currently has no overloaded procedure declarations or generic procedure instantiation. Each uncached editor query still performs a full semantic pass, and its reference set is not a workspace-wide graph of every importer. Installer version readers accept the numeric iteration suffix while mapping native package metadata to the calendar base version. Package compatibility accepts an equal or newer iteration of the same calendar release.

Follow-up hardening for this target bounds project-test discovery and reports filesystem errors without aborting the whole scan. Test output capture and runtime failure-event serialization are protected against concurrent writes. Semantic references now account for imported symbol identity and type uses, constant references retain their declaration locations, and aggregate field locations and cursor ranges use the compiler's source identities and end-exclusive range convention. On Windows, test process-tree termination resolves `taskkill` through the system directory and runs it without a shell. The debugger integration test terminates its LLDB target after the source-breakpoint check and includes captured output when a command times out.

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
