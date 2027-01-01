---
title: Vitte on FreeBSD
description: Current FreeBSD Ports and binary package status for Vitte.
permalink: /installation/freebsd/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte on FreeBSD

## Current status

A Vitte-maintained [out-of-tree FreeBSD Ports candidate](https://github.com/vitte-lang/freebsd-vitte)
exists. It pins the older stable compiler `1.0_12.2026_3`, uses QBE 1.3,
and is not the LLVM-based `2.1_01.2026` candidate. The port is not part of
the official `freebsd-ports` tree.

There is no published signed Vitte `pkg` repository. The command
`pkg install vitte` is therefore not available. Do not configure FreeBSD to
use the example repository file or treat the port source as a tested binary
package.

The candidate declares amd64 and aarch64 targets. Its repository defines a
native validation matrix for FreeBSD 14.5, 15.1, and 15.2, but those native
build, stage, install, execution, upgrade, and removal checks have not been
run on native FreeBSD. A macOS source checkout or static metadata check does not
establish FreeBSD compiler support.

## LLVM backend

The FreeBSD candidate has not been migrated to LLVM and does not validate the
current compiler checkout. FreeBSD host configuration files or LLVM target
names are not sufficient evidence for support. The LLVM compiler, runtime,
linker, and generated executable must all be built and exercised on native
FreeBSD before an LLVM package can be advertised.

## Candidate and release evidence

The [FreeBSD repository report](https://github.com/vitte-lang/freebsd-vitte/blob/main/FREEBSD_REPORT.md)
records the exact source pin and remaining blockers. A public package release
still needs successful native FreeBSD validation, a supported signed
repository endpoint and key, and resolution of the package licensing review.
Until then, use the [source installation instructions]({{ '/installation/' | relative_url }})
on a platform whose LLVM build path has been validated, or follow the FreeBSD
repository only for port development and review.
