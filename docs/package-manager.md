---
title: Package manager
description: Project-local SemVer resolution, package archives, lockfiles, integrity validation, and registry commands.
permalink: /package-manager/
section: Packages
section_url: /packages/
---

# Package manager

Package management is integrated into the `vitte` command, with the resolution and archive logic implemented in a Python standard-library helper. It works with project-local Vitte library packages and a static registry. Package installation does not execute downloaded source.

## Project files and installation scope

- `vitte.toml` declares direct regular and development dependencies.
- `vitte.lock` records exact versions, archive sources, digests, compiler compatibility, and dependency edges.
- `.vitte/packages/` contains installed module source.
- `.vitte/installed.json` records installed paths and file hashes.

There is no global or system-wide package installation scope in the current manager. The compiler driver adds the project package directory to its module search path.

## Version selection

Package versions use SemVer 2.0.0, independently of the compiler version. Supported constraints include exact versions, caret (`^1.2.3`), tilde (`~1.2.3`), and comma-separated comparisons (`>=1.0.0,<2.0.0`). The resolver chooses the highest compatible release, resolves required transitive dependencies, and refuses version conflicts and dependency cycles. Optional and platform-conditioned dependency selection are not implemented.

`update NAME` may advance the named package within its constraint. `update` without a name updates direct dependencies; `upgrade` is an alias. `fetch --locked` refuses to create or alter the lock file. Locked and offline flows use pinned releases and cached bytes rather than silently switching release sources.

## Installation and verification

`install` and `add` accept one or more `NAME[@CONSTRAINT]` arguments. The manager stages a multi-name request atomically and rolls back manifest and installed state if resolution fails. Archives are SHA-256 checked before extraction. Extraction rejects unsafe paths, links, special files, duplicates, and configured size/count violations. Releases from the official registry also require trusted Ed25519 verification.

`verify NAME` checks installed file hashes and locked release integrity. `repair NAME` fetches the exact locked release, preserves edited or untracked content under `.vitte/orphaned-packages/`, and restores managed files. Removal deletes only unchanged managed files and preserves modified/untracked content.

## Registry configuration

The official registry root is `https://vitte-lang.org`; its JSON v1 index is `/api/v1/packages/index.json`. `VITTE_REGISTRY` can override the default. `vitte registry add NAME SOURCE --default` configures another registry, while local static directories can be used for testing and publication staging. The reserved name `official` cannot be redirected.

## Published packages today

The live index contains Core `1.0.0`, IO `0.1.0`, JSON `0.1.1`, and Math `0.1.0`. Core, IO, and Math have signed source archives compatible with compiler `1.0_12.2026`; IO and Math depend on Core `^1.0.0`. Core declares macOS AArch64. IO and Math leave their platform and architecture arrays empty, so their manifests do not publish target support declarations. JSON is an external record whose metadata reports compatibility with Vitte `0.1.1`. A registry release entry establishes package availability, not end-to-end compiler, runtime, or OS support.

## Package authoring

`vitte package init NAME` scaffolds a library manifest. `validate`, `check`, `build`, and `test` validate manifest and modules, create a deterministic source archive, and run executable `.vit` tests. `vitte package publish --registry PATH` updates a local registry source; it does not deploy or upload to a public service. See [`PACKAGE_MANAGER.md`](https://github.com/vitte-lang/vitte/blob/main/PACKAGE_MANAGER.md) for wire formats, lock semantics, cache paths, and security limits.
