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

`vittec --editor-json SOURCE...` performs the compiler's normal semantic check and writes a JSON snapshot of the resolved scopes and symbols to standard output. The versioned schema includes scope ancestry, symbol names and visibility, resolved types, function parameter and result types, struct/union members, source locations, known size/alignment, and root import resolution, semantic use, and name-collision facts. `vittec --editor-query LINE CHARACTER SOURCE` resolves a symbol at one zero-based compiler position and returns its known reference locations. Both modes require a successful full semantic pass. The query accepts one source file, and `--editor-source-path PATH` supplies import context when the source comes from stdin. `vittec --source-map-output PATH SOURCE...` writes schema `vitte.source-map` version 1 with compiler source IDs, source paths, generated procedure names, and Vitte line/column locations for each procedure. Native program counters still resolve through the platform DWARF line table. See the [editor API reference]({{ '/tools/compiler-editor-api/' | relative_url }}) for editor column units and response schemas.

## Projects and compilation

| Command | Purpose and limits |
| --- | --- |
| `vitte new NAME [--lib]` | Create a binary or library project. Existing destinations are refused. |
| `vitte init [NAME] [--lib]` | Add missing scaffold files to a directory. |
| `vitte check [SOURCE ...]` | Check explicit source files or the manifest entry; `--all` checks discovered project sources. |
| `vitte build [SOURCE ...]` | Produce a native program from source files or the project entry. Native build needs QBE and a host C toolchain. |
| `vitte run [SOURCE ...] [-- ARGS ...]` | Build and run a temporary executable, forwarding application arguments after `--`. |
| `vitte test --discover [--format json]` | Discover `test_*()` procedures in `.vit` files under `test/` and `tests/`; files without those procedures remain file-level cases. |
| `vitte test --run TEST_ID [--format json] [--timeout SECONDS]` | Run one test from the discovery snapshot and report its state, duration, output and source location. |
| `vitte test [OPTIONS]` | With no project discovery/run option, delegate to the source-checkout repository test runner. Installed distributions do not contain that repository suite. |
| `vitte bench` | Run the existing fixed C runtime I/O microbenchmark. It is not a general benchmark framework. |
| `vitte emit-ir [OPTIONS]` | Emit QBE intermediate language. |
| `vitte fmt [OPTIONS] [PATH ...]` | Format parser-valid `.vit` and `.vitl` files with the native formatter. Range and on-type formatting are not provided. |
| `vitte lint [SOURCE ...]` | Run compiler semantic diagnostics; it is not a separate style or ownership checker. |
| `vitte clean [--release] [--dry-run]` | Remove only build outputs recorded in `.vitte/artifacts.json`. |

## Project test discovery and execution

Project tests are `.vit` sources placed directly in a directory named `test` or `tests`. Discovery searches the workspace tree for those directories, but does not descend into a test directory; nested fixtures and helper sources are therefore not advertised as tests. Each top-level procedure named `test_*` with no parameters and no result (or an explicit `Unit` result) is an individual test case. Vitte compiles that procedure as the executable entry point, so `core_assert` failures fail that case. Files without eligible `test_*` procedures remain one file-level test and run their `main` procedure. A package-local `vitte.toml` selects the package root and adds its module root and installed package store to `VITTE_PATH`.

```sh
vitte test --discover --format json
vitte test --run tests/smoke.vit --format json
```

Discovery returns schema `vitte.test-discovery` version 1 with a `complete` flag and root-relative `id`, `fileId`, display `name`, file `uri`, and `location` for each test. Procedure cases also include `entry`; their IDs use `relative/file.vit#test_name`. The location points to the procedure declaration, or to `proc main()` for a file-level case when the source index can find it. Lines and characters are zero-based. Discovery stops with an incomplete result if its traversal bounds are reached; editor clients must discard incomplete inventories.

Execution returns schema `vitte.test-results` version 1. Each result includes `id`, `state` (`passed`, `failed`, or `errored`), `startedAt`, `durationMs`, `exitCode`, `message`, the source `location`, and bounded combined program/compiler output. A nonzero program exit is `failed`; an execution timeout or inability to start the CLI is `errored`. `--timeout` defaults to `VITTE_TEST_TIMEOUT` or 60 seconds and is capped at one hour. Repeating `--run ID` runs multiple discovered cases. Unknown IDs are reported as structured errors. If discovery is incomplete, execution fails closed and runs no tests.

```json
{
  "schema": "vitte.test-results",
  "schemaVersion": 1,
  "root": "file:///work/project",
  "results": [
    {
      "id": "tests/smoke.vit",
      "name": "smoke",
      "uri": "file:///work/project/tests/smoke.vit",
      "location": { "uri": "file:///work/project/tests/smoke.vit", "line": 2, "character": 0 },
      "state": "passed",
      "startedAt": "2026-12-22T12:00:00.000+00:00",
      "durationMs": 18,
      "exitCode": 0,
      "message": "",
      "output": { "text": "", "truncated": false }
    }
  ]
}
```

The contract discovers explicitly named zero-argument `test_*` procedures and file-level `main` cases. It does not collect coverage, isolate test state, or infer assertion locations from arbitrary runtime failures. `vitte test` without `--discover` or `--run` retains the source-checkout repository suite runner.

Build options include `-g0`, `-g1`, `--target TRIPLE`, `--cc PATH`, `--sysroot DIR`, `--sdk DIR`, `--link-file PATH`, `-L DIR`, `-l NAME`, `--export NAME`, `--static-lib`, and `--shared-lib`. Source-level and local-variable debug metadata are not both available; `-g1` emits source-line and procedure-name DWARF and writes `<output>.vitte-map.json`. The driver stages the map until the native link succeeds. Explicit target builds are limited to the validated Darwin path from Apple Silicon macOS.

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
