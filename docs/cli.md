---
title: Command line interface
description: Reference for implemented Vitte driver commands, options, behavior, and environment requirements.
permalink: /cli/
section: Implementation
section_url: /compiler/
---

# Command line interface

The public `vitte` command is a POSIX shell driver in `scripts/vitte`. The C compiler executable is `vittec`. A Python standard-library helper supports project scaffolding, package management, test-runner delegation, tool discovery, and artifact tracking. Package/project helper commands require Python 3.10 or later; normal standalone compile and run paths do not require Python. The POSIX shell driver is not a native Windows entry point.

Run `vitte --help` for the installed build's usage summary. The current command set is listed below; command behavior can vary where the host lacks a native tool.

`vittec --editor-json SOURCE...` performs the compiler's normal semantic check and writes a JSON snapshot of the resolved scopes and symbols to standard output. The versioned schema includes scope ancestry, symbol names and visibility, resolved types, function parameter and result types, struct/union members, source locations, and known size/alignment. It is a whole-input snapshot: invalid or incomplete source produces the compiler's ordinary diagnostic and no successful snapshot. It does not expose cursor-position queries, references, or incremental updates.

## Projects and compilation

| Command | Purpose and limits |
| --- | --- |
| `vitte new NAME [--lib]` | Create a binary or library project. Existing destinations are refused. |
| `vitte init [NAME] [--lib]` | Add missing scaffold files to a directory. |
| `vitte check [SOURCE ...]` | Check explicit source files or the manifest entry; `--all` checks discovered project sources. |
| `vitte build [SOURCE ...]` | Produce a native program from source files or the project entry. Native build needs QBE and a host C toolchain. |
| `vitte run [SOURCE ...] [-- ARGS ...]` | Build and run a temporary executable, forwarding application arguments after `--`. |
| `vitte test [OPTIONS]` | Delegate to the source-checkout test runner; installed distributions do not contain the repository suite. |
| `vitte bench` | Run the existing fixed C runtime I/O microbenchmark. It is not a general benchmark framework. |
| `vitte emit-ir [OPTIONS]` | Emit QBE intermediate language. |
| `vitte fmt [OPTIONS] [PATH ...]` | Format parser-valid `.vit` and `.vitl` files with the native formatter. Range and on-type formatting are not provided. |
| `vitte lint [SOURCE ...]` | Run compiler semantic diagnostics; it is not a separate style or ownership checker. |
| `vitte clean [--release] [--dry-run]` | Remove only build outputs recorded in `.vitte/artifacts.json`. |

Build options include `-g0`, `-g1`, `--target TRIPLE`, `--cc PATH`, `--sysroot DIR`, `--sdk DIR`, `--link-file PATH`, `-L DIR`, `-l NAME`, `--export NAME`, `--static-lib`, and `--shared-lib`. Source-level and local-variable debug metadata are not both available; `-g1` currently emits source-line and procedure-name DWARF. Explicit target builds are limited to the validated Darwin path from Apple Silicon macOS.

## Diagnostics and environment

Global options include `--diagnostic-format text|simple|json|jsonl|sarif`, `--color auto|always|never`, and `--max-errors N`. `vitte explain CODE` shows help for a diagnostic known to the compiler. `vitte env [NAME]` prints selected Vitte variables rather than dumping the complete process environment.

Other implemented tools include `vitte version`, `vitte info`, `vitte doctor [--verbose]`, `vitte target host|list|info`, `vitte completion SHELL`, `vitte debug`, and `vitte lsp --stdio`. Target mappings are not complete platform support. The LSP provides document synchronization, compiler-backed diagnostics, and full-document formatting. Completion, hover, navigation, refactoring, range formatting, on-type formatting, and indexing are not advertised by the server.

## Package manager commands

| Command | Behavior |
| --- | --- |
| `vitte add NAME[@CONSTRAINT]...` / `vitte install NAME[@CONSTRAINT]...` | Add one or more project dependencies, resolve compatible releases, verify archives, and update the project manifest and lock. Multi-package installation is atomic. |
| `vitte update [NAME]` / `vitte upgrade [NAME]` | Update a named dependency within its constraint or update all direct dependencies. `upgrade` is an alias of `update`. |
| `vitte remove NAME` / `vitte uninstall NAME` | Remove a direct project dependency and prune packages no longer needed. These are aliases. |
| `vitte fetch [--locked]` | Fetch manifest/lock dependencies; `--locked` refuses to create or alter the lock. |
| `vitte download NAME[@CONSTRAINT]` | Download and verify a release archive. |
| `vitte search [QUERY]` | Search registry metadata. Category, author, license, platform, and JSON filters are supported. |
| `vitte info NAME` | Show package metadata. `vitte info` without a package can report toolchain information. |
| `vitte list`, `vitte tree`, `vitte outdated` | Inspect installed packages, lock graph, or available updates. |
| `vitte verify NAME`, `vitte repair NAME` | Verify installed files and registry integrity or restore the exact locked release. Core releases also require a trusted Ed25519 signature. |
| `vitte registry list|add|remove|update` | Inspect or configure registry sources. The reserved `official` name cannot be redirected. |
| `vitte package init|validate|check|build|test|download|publish` | Work with a Vitte library package. Publication writes a static registry source; it does not post to a hosted API. |
| `vitte cache list|clean` | Inspect or clean Vitte-owned package metadata/archive cache entries. |

Examples of the commands used by the package-manager tests:

```sh
vitte install core
vitte install core io math
vitte update
vitte upgrade
vitte search core
vitte info core
vitte list
vitte outdated
vitte verify core
vitte doctor
```

The multi-package argument form and aliases are implemented and covered by the repository's package-manager integration suite. The live official registry currently lists Core `1.0.0`, IO `0.1.0`, JSON `0.1.1`, and Math `0.1.0`; therefore `vitte install core io math` has release entries for all three requested names. IO and Math depend on Core, and their manifests leave platform/architecture declarations empty. Check the [registry catalogue]({{ '/registry/' | relative_url }}) and validate target support separately.

## Project and package storage

Dependencies are project-local under `.vitte/packages/`. `vitte.toml` holds direct requirements, `vitte.lock` pins resolved versions and archive checksums, and `.vitte/installed.json` records installed-file ownership. Downloaded packages are source archives; their code is not executed by the package manager. Global and system-wide package installation scopes are not exposed.

Remote registry sources require HTTPS. Archive SHA-256 is checked before safe extraction. Official Core is additionally signature-verified against a trusted public key. Optional and platform-conditioned dependencies are not supported by the current resolver.
