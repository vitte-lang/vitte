---
title: Downloads
description: Real compiler release assets, verified size and digest, prerequisites, and package payload notes.
permalink: /downloads/
section: Project
section_url: /downloads/
---

# Downloads

The recorded macOS installer is a historical artifact from the former QBE backend. It is not a package for the LLVM-only compiler candidate in this checkout. No Linux, Windows, FreeBSD, or Solaris compiler installer is attached to that release. Formats supported by source scripts are not automatically published downloads.

The signed [Debian/Ubuntu APT repository](https://github.com/vitte-lang/apt-vitte) currently publishes `1.0_12.2026_4` for amd64 and arm64. That package uses QBE 1.3; it is not the unpublished LLVM candidate `2.1_01.2026`.

## Package-manager status

APT is the only one of these channels with a public signed stable repository,
and its current package is the earlier QBE compiler. The FreeBSD port is an
out-of-tree QBE candidate with no public `pkg` repository and no native FreeBSD
validation. An RPM candidate passed Fedora 45 x86_64 and aarch64 build/install
smoke checks, but publication is disabled. The public Homebrew and MacPorts
recipes still point to the QBE compiler; their LLVM candidates are not
published. See the [installation status table]({{ '/installation/' | relative_url }})
and the individual [APT]({{ '/installation/apt/' | relative_url }}),
[FreeBSD]({{ '/installation/freebsd/' | relative_url }}),
[RPM]({{ '/installation/rpm/' | relative_url }}),
[Homebrew]({{ '/installation/homebrew/' | relative_url }}), and
[MacPorts]({{ '/installation/macports/' | relative_url }}) pages.

## Historical compiler asset (QBE backend)

This asset predates the LLVM backend migration. It is listed to identify the
existing release artifact and its payload; it is not current installation
guidance and is not being replaced or republished by this change.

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

The recorded package bundles QBE and was built for the previous compiler
pipeline. Do not use it as an LLVM compiler installer. A future LLVM macOS
package must carry its matching LLVM runtime libraries and dependency notices.

## Payload audit

The historical release artifact was inspected with Apple's package tools. Its component BOM contains 579 paths. Besides the compiler, CLI, package helper, and runtime, the payload includes `vitte-dbg`, `vitte-fmt`, and `vitte-lsp`; standard-library source directories for Core, IO, Math and other modules; and bundled documentation and examples. It does not include Shoebill Editor, VFD-E, or Vittesh executables.

This actual payload does **not** meet the lean-installer requirement in this site's brief, which asks for compiler/CLI/package-manager/runtime essentials and excludes Core, IO, Math, other library modules, and separate developer tools. The currently published artifact is documented as shipped; this page does not claim that it already satisfies that packaging requirement. The installer asset is not replaced by a documentation change.

## Separate package downloads

Package archives are independent of compiler installers. Core `1.0.0`, IO `0.1.0`, and Math `0.1.0` have signed source archives in the Vitte static registry; JSON `0.1.1` points to an external GitHub release. IO and Math leave platform and architecture declarations empty and depend on Core, whose manifest declares macOS AArch64. These are source releases, not precompiled packages or compiler installers. Use the [registry catalogue]({{ '/registry/' | relative_url }}) for manifests, digests, and archive links.

Shoebill Editor, VFD-E, and Vittesh have no separate downloadable release asset verified by this site audit. Their source build or repository status is documented on the [Developer tools]({{ '/tools/' | relative_url }}) pages.
