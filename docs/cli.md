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

`vittec profile [NAME]` prints the effective hardware profile. Use
`--hardware-profile=NAME` on a compilation or set `VITTE_HARDWARE_PROFILE` to
apply a preset for memory budgets, caches, indexing, optimization, and
incremental module concurrency. Use `--stats-json PATH` for a local,
versioned per-invocation compiler statistics file. `VITTE_PROFILE_METRICS=1`
also prints phase durations to standard error. The persistent LSP exposes
session counters with `vitte/statistics`. See the
[observability guide]({{ '/observability/' | relative_url }}) for schemas and
measurement limits, and the [hardware profile reference]({{ '/compiler/hardware-profiles/' | relative_url }})
for profile limits.

`vittec --editor-json SOURCE...` performs the compiler's normal semantic check and writes a JSON snapshot of the resolved scopes and symbols to standard output. The versioned schema includes scope ancestry, symbol names and visibility, resolved types, function parameter and result types, struct/union members, source locations, known size/alignment, and root import resolution, semantic use, and name-collision facts. `vittec --editor-query LINE CHARACTER SOURCE` resolves a symbol at one zero-based compiler position and returns its known reference locations. Both modes require a successful full semantic pass. The query accepts one source file, and `--editor-source-path PATH` supplies import context when the source comes from stdin. LLVM debug line tables are emitted with `-g1` or `-g`. The older JSON source-map sidecar is not produced by the LLVM backend yet. See the [editor API reference]({{ '/tools/compiler-editor-api/' | relative_url }}) for editor column units and response schemas.

## Direct compiler commands

`vittec` is the compiler and backend interface. The `vitte` driver owns project workflows and delegates to it where appropriate. Existing option forms remain supported; these command forms are additive aliases:

| Command | Behavior and output |
| --- | --- |
| `vittec build SOURCE [OPTIONS]` | Compile source to the selected artifact; defaults to a native executable in LLVM builds. `--emit=FORMAT` selects an artifact. |
| `vittec check SOURCE...` | Alias for `--check`; runs frontend validation without code generation. |
| `vittec inspect SOURCE...` | Alias for `--editor-json`; writes the `vitte.semantic-analysis` JSON snapshot after a successful semantic pass. |
| `vittec dump-symbols SOURCE...` | Alias for `inspect`; symbol data is part of the same semantic snapshot. |
| `vittec dump-llvm-ir SOURCE...` | Alias for `--emit-llvm-ir`; writes verified textual LLVM IR. Requires an LLVM-enabled build. |
| `vittec jit SOURCE` | Execute one host-target program with LLVM ORC LLJIT when that feature is built and available. |
| `vittec serve --stdio` | Start the persistent JSON-RPC 2.0 semantic server. It does not invoke LLVM for semantic requests. |
| `vittec version [--format=text|json]` | Print the compiler version. JSON uses `vitte.version`, schema version 1. |
| `vittec capabilities [--format=json|text]` | Report commands and build features. JSON is the default and uses `vitte.compiler-capabilities`, schema version 1. |
| `vittec targets` | Alias for `--list-targets`; plain text from the installed LLVM target registry. Requires LLVM. |
| `vittec target-info TRIPLE` | Alias for `--target-info=TRIPLE`; plain text describing LLVM backend and ABI layout facts. Requires LLVM. |
| `vittec cache status|clean [--format=text|json] CACHE-DIRECTORY` | Inspect or clean the persistent incremental cache. Existing text output is the default. JSON schemas are `vitte.cache-status` and `vitte.cache-clean`, version 1. |
| `vittec explain CODE` | Explain a compiler diagnostic code. |

Project execution and test orchestration stay in `vitte run` and `vitte test`; the project driver also provides `vitte bench` and `vitte doctor`. `vittec repl` is not implemented because the frontend has no persistent interactive session API. Token, AST, HIR, MIR, CFG, and dependency dump commands are not exposed by the current compiler. `capabilities` reports these distinctions, including whether LLVM and ORC were enabled in the installed build. A target listed by LLVM does not certify that a linker, SDK, runtime, or standard library is configured for it.

The JSON command envelopes are newline-terminated UTF-8 JSON objects. `vitte.compiler-capabilities` has `compiler`, `llvmBackend`, `jit`, `observability`, `buildProfiles`, `commands`, `driverOnlyCommands`, `unavailableCompilerCommands`, and `unavailableOptions` fields. `observability` reports the compiler statistics option and schema plus the semantic server statistics method and schema. `commands` reports compiler subcommands and feature availability; `buildProfiles` reports whether LLVM profiles are available and identifies the unsupported coverage profile. `unavailableOptions` lists proposed modes the compiler rejects explicitly. `vitte.version` has `compiler` and `version`. Cache status has `directory`, `entryCount`, `diskUsageBytes`, `diskLimitBytes`, and `memoryLimitBytes`; cache clean has `directory` and `cleaned`. Diagnostics are written to standard error and can be selected independently with `--diagnostic-format text|simple|json|jsonl|sarif`. Plain LLVM IR and target inspection output are not JSON.

Direct `vittec` exit statuses are:

| Status | Meaning |
| ---: | --- |
| `0` | Command completed successfully. |
| `1` | Invalid command/options, unsupported requested operation, or unsupported target configuration. |
| `2` | Lexical diagnostics. |
| `3` | Syntax/parser diagnostics. |
| `4` | Semantic/check diagnostics. |
| `255` | Internal, I/O, or backend failure. |

The `vitte` project driver returns zero for success and nonzero for command failure. `vitte run` returns the launched program's status; `vitte test --run` also reports each case's program status in the versioned result JSON. Shells may display statuses above 128 differently when a process is terminated by a signal.

## Projects and compilation

| Command | Purpose and limits |
| --- | --- |
| `vitte new NAME [--lib]` | Create a binary or library project. Existing destinations are refused. |
| `vitte init [NAME] [--lib]` | Add missing scaffold files to a directory. |
| `vitte check [SOURCE ...]` | Check explicit source files or the manifest entry; `--all` checks discovered project sources. |
| `vitte build [SOURCE ...]` | Produce a native program from source files or the project entry. Native build needs the LLVM-enabled compiler and a host C toolchain. |
| `vitte run [SOURCE ...] [-- ARGS ...]` | Build and run a temporary executable, forwarding application arguments after `--`. |
| `vitte test --discover [--format json]` | Discover `test_*()` procedures in `.vit` files under `test/` and `tests/`; files without those procedures remain file-level cases. |
| `vitte test --run TEST_ID [--format json] [--timeout SECONDS]` | Run one test from the discovery snapshot and report its state, duration, output and source location. |
| `vitte test [OPTIONS]` | With no project discovery/run option, delegate to the source-checkout repository test runner. Installed distributions do not contain that repository suite. |
| `vitte bench` | Run the fixed C runtime I/O microbenchmark. |
| `vitte bench compiler industrial [OPTIONS]` | From a source checkout, collect compiler phase, CPU/RSS, artifact, incremental, execution, and persistent LSP measurements with raw samples and P50/P95/P99. |
| `vitte emit-ir [OPTIONS]` | Emit verified LLVM IR for the currently supported lowering slice. |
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

`vittec` artifact options include `--emit=llvm-ir`, `--emit=llvm-bc`, `--emit=asm`, `--emit=obj`, `--emit=exe`, `--emit=staticlib`, and `--emit=sharedlib`. Object container format follows the selected LLVM target; the format name is not a separate switch. Executables and shared libraries need a compatible target link driver and runtime. LTO and PGO workflows and their current linker limits are documented in the [LLVM LTO and PGO guide]({{ '/backend/llvm/lto-pgo/' | relative_url }}).

The direct `vittec` build options include `--stats-json PATH`, `--build-profile=debug|release|release-size|release-min-size|release-lto|release-pgo|sanitize`, `--target TRIPLE`, `--cpu NAME`, `--features LIST`, `--abi NAME`, `--relocation-model MODEL`, `--code-model MODEL`, `--linker NAME|DRIVER`, `--runtime DIR`, `--sysroot DIR`, `--sdk DIR`, `--link-file PATH`, `-L DIR`, `-l NAME`, `--rpath DIR`, `--pie`, and `--no-pie`. `coverage` is explicitly unavailable until LLVM source and branch coverage mapping is implemented. Named-profile defaults and compatibility rules are in the [LLVM build profile reference]({{ '/backend/llvm/build-profiles/' | relative_url }}). It also accepts `--stack-protector=strong|all`, `--relro=partial|full`, `--nx-stack`, and `--fortify=2` where the backend and target link toolchain support them. `--sanitize=leak|thread|memory` applies the documented generated-program instrumentation where supported; AddressSanitizer and UndefinedBehaviorSanitizer are available for compiler-self builds but not for generated Vitte code. See the [hardening guide]({{ '/backend/llvm/hardening/' | relative_url }}) and [sanitizer guide]({{ '/backend/llvm/sanitizers/' | relative_url }}) for platform limits. Linker selection and its limits are in the [LLVM linker guide]({{ '/backend/llvm/linkers/' | relative_url }}). The `vitte build` project driver accepts the named linker choices plus `--target`, `--cc`, `--sysroot`, `--sdk`, `--link-file`, `-L`, `-l`, `--export`, `--static-lib`, and `--shared-lib`; its target link support is narrower than direct object emission. Use `--cc` for a compiler-driver path in the project driver. `-g1` emits source-line and procedure-name DWARF; `-g` also emits the currently supported scalar variable metadata. The LLVM path does not currently produce the older JSON source-map sidecar. Explicit target object generation is checked across the triples listed in the [LLVM cross compilation guide]({{ '/backend/llvm/cross-compilation/' | relative_url }}); only the macOS ARM64 host link path has end-to-end execution evidence. A target entry alone does not establish a cross linker, SDK, runtime, or standard library.

`--freestanding`, `--no-stdlib`, `--no-runtime`, `--linker-script`, and `--entry` are not currently supported and return a clear CLI error. `-e` exports a procedure under a C symbol; `-m` selects the hosted entry called by the generated wrapper. Neither controls the linker's entry address. LLVM IR/object emission does not link the hosted runtime, but it may contain unresolved runtime calls and does not establish a working bare-metal executable. See the [freestanding feasibility report]({{ '/backend/llvm/freestanding/' | relative_url }}) before treating an object or registered target as kernel or firmware support.

## Diagnostics and environment

Global options include `--diagnostic-format text|simple|json|jsonl|sarif`, `--color auto|always|never`, and `--max-errors N`. `vitte explain CODE` shows help for a diagnostic known to the compiler. `vitte env [NAME]` prints selected Vitte variables rather than dumping the complete process environment.

Other implemented tools include `vitte version`, `vitte info`, `vitte doctor [--verbose]`, `vitte target host|list|info`, `vitte completion SHELL`, `vitte debug`, and `vitte lsp --stdio`. Target mappings are not complete platform support. The persistent LSP provides document synchronization, compiler-backed diagnostics, formatting, hover, completion, signature help, navigation, references, rename, symbols, and semantic tokens. It answers semantic requests from a cached snapshot for each open document version. See the [LSP protocol and limits]({{ '/tools/lsp/' | relative_url }}).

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
