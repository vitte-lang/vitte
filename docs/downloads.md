---
title: Downloads
description: Real compiler release assets, verified size and digest, prerequisites, and package payload notes.
permalink: /downloads/
section: Project
section_url: /downloads/
---

# Downloads

The current compiler pre-release has one downloadable compiler installer. No Linux, Windows, FreeBSD, or Solaris compiler installer is attached to that release. Formats supported by source scripts are not published downloads.

## Current compiler asset

| Field | Value |
| --- | --- |
| Version | `1.0_12.2026` |
| Release | [`Experimental_version` pre-release](https://github.com/vitte-lang/vitte/releases/tag/Experimental_Version) |
| Platform | macOS ARM64 |
| Format | Apple Installer `.pkg` |
| Size | 1,549,652 bytes (about 1.48 MiB) |
| Published | 2026-12-18 18:12 UTC |
| SHA-256 | `ef8b6eccbb240f62f66a48bd458855e396950e5e059795e066722be2ecb60893` |
| Detached signature | None listed for this installer asset |
| Download | [Vitte-Core-1.0_12.2026-macOS_ARM64.pkg](https://github.com/vitte-lang/vitte/releases/download/Experimental_Version/Vitte-Core-1.0_12.2026-macOS_ARM64.pkg) |

The digest is GitHub's published release-asset digest and was confirmed against the downloaded 1,549,652-byte file during this site audit. To check a copy locally:

```sh
shasum -a 256 Vitte-Core-1.0_12.2026-macOS_ARM64.pkg
```

Open the `.pkg` with macOS Installer. QBE and Xcode Command Line Tools remain external requirements for native builds. The package builder documents these prerequisites in `installer/macos/package.sh`.

## MacPorts source installation

Vitte also maintains a separate [MacPorts overlay](https://github.com/vitte-lang/macports-vitte). It builds from a pinned Vitte source snapshot and the QBE backend through MacPorts; it is not a downloadable installer or a port in the official `macports-ports` catalogue. The overlay currently declares native ARM64 and Intel builds and does not claim Universal 2 support. See [Installation]({{ '/installation/' | relative_url }}) for setup and update commands.

## Payload audit

The release artifact was inspected with Apple's package tools. Its component BOM contains 579 paths. Besides the compiler, CLI, package helper, and runtime, the payload includes `vitte-dbg`, `vitte-fmt`, and `vitte-lsp`; standard-library source directories for Core, IO, Math and other modules; and bundled documentation and examples. It does not include Shoebill Editor, VFD-E, or Vittesh executables.

This actual payload does **not** meet the lean-installer requirement in this site's brief, which asks for compiler/CLI/package-manager/runtime essentials and excludes Core, IO, Math, other library modules, and separate developer tools. The currently published artifact is documented as shipped; this page does not claim that it already satisfies that packaging requirement. The installer asset is not replaced by a documentation change.

## Separate package downloads

Package archives are independent of compiler installers. Core `1.0.0`, IO `0.1.0`, and Math `0.1.0` have signed source archives in the Vitte static registry; JSON `0.1.1` points to an external GitHub release. IO and Math leave platform and architecture declarations empty and depend on Core, whose manifest declares macOS AArch64. These are source releases, not precompiled packages or compiler installers. Use the [registry catalogue]({{ '/registry/' | relative_url }}) for manifests, digests, and archive links.

Shoebill Editor, VFD-E, and Vittesh have no separate downloadable release asset verified by this site audit. Their source build or repository status is documented on the [Developer tools]({{ '/tools/' | relative_url }}) pages.
