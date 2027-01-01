---
title: Vitte via RPM
description: Fedora RPM candidate status, validated scope, and publication blockers.
permalink: /installation/rpm/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via RPM

## Current status

There is no public Vitte RPM repository and no published `.rpm` or `.src.rpm`
release. Commands such as `dnf install vitte` and `zypper install vitte` are
not available. The [RPM packaging repository](https://github.com/vitte-lang/rpm-vitte)
contains a development candidate; its repository templates are disabled and
are not client configuration files.

## Fedora 45 candidate

The candidate tracks Vitte `2.1_01.2026` at immutable source commit
`9c3ab876b095b710a59a7a247bed53c97434e56f`. It uses LLVM 23.1.8 or newer and
does not package or depend on QBE. Current-head CI built and installed the
candidate in Fedora 45 on x86_64 and aarch64. The install smoke test ran the
compiler checks and built and executed a native Vitte program. These results
apply to the candidate and those Fedora 45 runners only; they do not establish
an official release or support for Fedora 44, RHEL, Rocky Linux, AlmaLinux,
CentOS Stream, Oracle Linux, or openSUSE.

The candidate is not published. It has no verified public RPM signing key or
fingerprint, no production signing environment, and no verified repository
endpoint. Fedora's policy review of the upstream `LicenseRef-VFPL-1.0` term is
also unresolved. Repository metadata keeps signature checks enabled; no
unsigned workaround is supported.

## Build and validation information

The [candidate branch](https://github.com/vitte-lang/rpm-vitte/tree/feat/initial-rpm-repository)
contains its source pin, Fedora 45 target matrix, build scripts, and detailed
[compatibility report](https://github.com/vitte-lang/rpm-vitte/blob/feat/initial-rpm-repository/docs/compatibility.md).
The candidate's current build and install workflow results are
[build run 53113444739](https://github.com/vitte-lang/rpm-vitte/actions/runs/53113444739)
and [install run 53113444700](https://github.com/vitte-lang/rpm-vitte/actions/runs/53113444700).

Package builds and install tests are maintainer workflows. The install test
runs as root in a disposable Fedora 45 container because it installs and
removes packages. Do not run that test against a workstation installation.

When a signed public repository and release are available, this page will
list the exact repository setup, signing-key fingerprint, install, update,
and removal commands. Until then, use the [source installation guide]({{ '/installation/' | relative_url }})
and its current LLVM prerequisites.
