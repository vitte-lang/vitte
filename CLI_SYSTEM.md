# Vitte CLI system

## Architecture

The public `vitte` command is the POSIX shell driver in `scripts/vitte`. It
uses LLVM for native object generation and the host C toolchain for final
linking. The Python standard-library helper in `scripts/vitte_cli.py` handles
project scaffolding, test-runner delegation, tool discovery, and the safe
artifact manifest. `make install` installs the helper beside the runtime under
`PREFIX/lib/vitte/cli/`.

Normal standalone `build` and `run` do not require Python. The driver keeps
source path arguments NUL-delimited while using the host `xargs -0`, and passes
application arguments directly to the generated executable. Project manifest
operations and management commands require Python 3.10 or later; the helper
uses only the Python standard library. LLVM is required to build the compiler;
the current backend does not yet lower every valid Vitte program.

## Command inventory

| Command | Current behavior | Status and limits |
| --- | --- | --- |
| `new NAME [--lib]` | Creates a binary or library scaffold in `./NAME`. | Implemented; refuses an existing destination. |
| `init [NAME] [--lib]` | Adds missing scaffold files to the current directory. | Implemented; existing paths are preserved. |
| `build [SOURCE ...]` | Compiles source files; with no source, reads `build.entry` from `vitte.toml`. `-g1` adds source-line and procedure-name DWARF. | Implemented; higher DWARF levels are rejected because local/type locations are not yet emitted. |
| `build --link-file PATH`, `-L DIR`, `-l NAME` | Adds native object/library inputs and library search paths after generated code and the Vitte runtime. | Implemented for host linker inputs; library order is preserved. No `pkg-config` integration yet. |
| `build --export NAME --static-lib` / `--shared-lib` | Builds a static archive or shared library and exports selected Vitte procedures using their source names as C symbols. | Implemented for explicit source files on the current host; requires at least one `--export`. Generated archives include the hosted runtime objects. |
| `run [SOURCE ...] [-- ARGS ...]` | Builds into a temporary executable, runs it, and returns its status. | Implemented; program arguments are passed as separate process arguments. |
| `check [SOURCE ...]` | Runs the compiler semantic check; with no source, reads `build.entry`. | Implemented. `check --all` checks discovered `.vit` and `.vitl` files. |
| `test [runner options]` | Delegates to `tests/infrastructure/run.py`. | Implemented in a source checkout; installed distributions do not include test suites. |
| `bench` | Runs the existing fixed C runtime I/O microbenchmark. | Implemented only for that benchmark; no filters or iteration controls. |
| `lint [SOURCE ...]` | Runs compiler checks on source files or discovered project sources. | Limited to compiler diagnostics; no separate style, ownership, or unused-code lints. |
| `fmt [OPTIONS] [FILE|DIRECTORY ...]` | Delegates to the native C `vitte-fmt` executable. With no path, scans the current directory recursively. | Implemented for parser-valid `.vit`/`.vitl` on POSIX hosts where the binary is built. See `FORMATTER_SYSTEM.md`; range and on-type formatting are not provided. |
| `clean [--release] [--dry-run]` | Removes only build outputs listed in `.vitte/artifacts.json`. | Implemented; refuses unsafe paths and symlinks. `--release` only selects recorded paths containing a `release` component. |
| `info [--compiler|--runtime|--packages|--backend] [--format=json]` | Reports detected compiler and LLVM toolchain paths, host, versions, and LLVM targets built into the selected installation. | Implemented when `llvm-config` is discoverable; the compiler itself can also be run without `llvm-config` after installation. |
| `doctor [--verbose] [--format=json]` | Checks compiler, LLVM toolchain discovery, C compiler, runtime, packages, driver lookup, a temporary compile/run, and optional debugger frontend/backend availability. | Backend smoke build is limited to the currently supported lowering slice; debugger checks are optional. |
| `explain CODE` | Delegates to `vittec explain`. | Uses only diagnostic codes known to the compiler. |
| `target host` | Reports the detected host triple, architecture, ABI family, and object format. | Host detection does not certify target support; Linux libc detection is best-effort. |
| `target list|info [TARGET] [--installed]` | Lists registered target triples; `--installed` filters by target backends built into the local LLVM installation. | Backend availability does not establish a matching system linker, sysroot, runtime, or execution support. |
| `build --target TRIPLE [--cc PATH] [--sdk DIR|--sysroot DIR]` | Selects a target for LLVM object generation, runtime compilation, and linking. | The explicit linked target path is accepted only from an Apple Silicon macOS host and only for Darwin triples. Other LLVM triples may emit objects only where tested. Cross-architecture `run` is rejected. |
| `env [VARIABLE] [--format=json]` | Prints a curated list of Vitte-specific variables, never the full environment. | Implemented; see variable notes below. |
| `completion bash|zsh|fish|powershell` | Emits subcommand-name completions from the CLI command list. | Implemented for command names only; no option, file, target, or package completion. |
| `emit-ir` | Emits verified LLVM IR; the name remains for CLI compatibility. | Implemented for the backend's current lowering slice. |
| `lsp` | Starts the installed native C Language Server over stdin/stdout; accepts `--stdio`, `--help`, and `--version`. | Implements persistent semantic queries, diagnostics, formatting, completion, navigation, references, rename, symbols, and type information from cached per-version snapshots. See `LSP_SYSTEM.md`. |
| `debug [--backend auto|gdb|lldb] PROGRAM` | Launches a native debugger for an executable; a `.vit` source is built temporarily with `-g1`. | Source-line and procedure-name DWARF verified on macOS ARM64 and Debian 13 ARM64; Vitte variables and type locations are not yet emitted. Other targets remain unvalidated; see `DEBUGGER_SYSTEM.md`. |
| `debug --dap` | Starts the installed LLDB DAP adapter on standard input and output for a DAP client. | DAP launch, source breakpoint, stop, and procedure stack frame tested on macOS ARM64. The adapter is external; GDB DAP and Vitte local-variable metadata are unavailable. |
| `add` / `install` | Resolves, verifies, and installs an external package into `.vitte/packages/`. | Implemented for the official static TSV and the documented local/JSON registry protocol. No downloaded package script is executed. |
| `download` / `search` | Downloads a checksum-pinned archive or searches registry metadata. | Implemented; the public TSV currently exposes limited metadata, so absent author/category/license fields are not fabricated. |
| `package info|versions|dependencies|docs` | Shows information published by the configured registry. | Implemented; unavailable metadata is omitted. |
| `remove`, `update`, `fetch`, `tree`, `outdated` | Manages direct and transitive dependencies recorded in `vitte.lock`. | Implemented for static registry releases and version constraints; see `PACKAGE_MANAGER.md` for lock, offline and legacy TSV limits. |
| `package init|validate|pack`, `publish --dry-run` | Creates, validates, archives, and prepares a package submission. | Implemented for library packages with SemVer and `.vitl` module sources. `publish` does not post to a server; the official registry has no direct publication API. |
| `cache clean` | Removes the Vitte package metadata/download cache. | Implemented; project-installed packages are not removed. |

`doc`, `config`, `watch`, `repl`, `uninstall`, and `upgrade` remain
unimplemented. Configuration files, compiler profiles, incremental
compilation, and a compilation cache are also not implemented. `cache clean`
refers only to the separate package download/metadata cache.

## Usage

```sh
vitte --help
vitte --version
vitte new hello
cd hello
vitte check
vitte build
vitte run -- 'argument with spaces' 'é-雪'
vitte test --filter cli
vitte test --format junit
vitte bench
vitte fmt src/
vitte fmt --check --all
cat main.vit | vitte fmt --stdin --path main.vit
vitte doctor --verbose
vitte build -g1 src/main.vit
vitte debug ./build/hello
vitte explain E0401
vitte target host
vitte target list --installed
vitte target info x86_64-apple-darwin
vitte build src/main.vit --target x86_64-apple-darwin -o build/main-x86_64
vitte env --format=json
```

`--diagnostic-format`, `--color`, and `--max-errors` are passed to the
compiler. Supported diagnostic formats are `text`, `simple`, `json`, `jsonl`,
and `sarif`. `--color` controls compiler diagnostics; the shell driver's own
status messages are not colorized. `NO_COLOR` is respected by the compiler's
diagnostic renderer. Global options can precede the command or appear after
it before source arguments.

## Project manifest schema 1

The generator writes this intentionally small TOML subset:

```toml
schema-version = 1

[package]
name = "hello"
version = "1.0_12.2026"
type = "bin"

[build]
entry = "src/main.vit"
output = "build/debug/bin/hello"
```

`type` is `bin` or `lib`; a binary entry is `.vit`, while a library entry is
`.vitl`. The current driver consumes `build.entry` and `build.output`. A
library project can be checked. Manifest-driven library builds still require
an explicit entry and `--export NAME` with a library output mode. Native
dependency declarations and package-manager integration are not implemented. It does not
consume profile or dependency settings. The `debug` path in generated
output is a directory convention only; the compiler has no CLI release/debug
optimization profiles. `--output` overrides the manifest output for one
build. Outputs outside `build/` are not recorded for `clean`.

`new` only accepts portable ASCII project names matching
`[A-Za-z0-9][A-Za-z0-9_-]{0,62}`. Destination paths may contain spaces and
Unicode. `init` preserves files already present and skips generated paths
whose parents are symlinks.

## Artifact cleanup

After a successful manifest-driven build to a path inside `build/`, the driver
atomically records the relative executable path in
`.vitte/artifacts.json` (schema version 1). `clean` removes only those files.
It refuses absolute paths, `..`, paths outside `build/`, symlinks, and parents
that resolve outside the project. It does not recursively remove `build/`,
source files, user data, or dependencies. `clean --dry-run` prints the exact
files it would remove. `clean --release` removes recorded paths with a
`release` path component and retains the other records.
There is no `clean --all`: the CLI does not own arbitrary or untracked files,
and a compilation cache does not yet exist to include in a broader cleanup.

## Environment variables

| Variable | Behavior |
| --- | --- |
| `VITTE_ROOT` | Runtime/package root. A stale value without a hosted runtime is ignored in favor of the checkout or installed layout. |
| `VITTE_FMT` | Optional path to the native `vitte-fmt` executable used by `vitte fmt`. |
| `VITTE_HOME` | Used as a fallback runtime root when `VITTE_ROOT` is unset. |
| `VITTE_PATH` | Colon-separated module lookup roots; the driver's bundled package root is prepended. |
| `VITTE_PACKAGE_PATH` | Alias copied into `VITTE_PATH` when `VITTE_PATH` is unset. |
| `VITTE_CC` | Selects the host C compiler; takes precedence over `CC`. |
| `VITTE_LLVM_CONFIG`, `LLVM_CONFIG` | Select the local LLVM installation used when building Vitte and reporting toolchain information. |
| `VITTE_TARGET` | Host architecture override used by the command driver; it does not select a complete target triple or sysroot. Prefer `build --target` where supported. |
| `VITTE_COLOR` / `VITTEC_COLOR` | Default diagnostic color preference; `--color` takes precedence. |
| `VITTEC_DIAGNOSTIC_FORMAT` | Compiler diagnostic output: `text`, `simple`, `json`, `jsonl`, or `sarif`. |
| `VITTEC_MAX_ERRORS` | Positive maximum number of compiler diagnostics. |
| `VITTE_TEST_TIMEOUT`, `VITTE_TEST_SEED`, `VITTE_JOBS` | Defaults forwarded to the existing test runner. |
| `VITTE_PROFILE` | Not consumed; profile support is not implemented. |
| `VITTE_CACHE_DIR` | Reported if set but unused; compilation cache is not implemented. |
| `VITTE_CONFIG_DIR` | Reported if set but unused; user configuration is not implemented. |

The current priority for module roots is compiler invocation options, then
`VITTE_PATH` (or its alias), with the driver's bundled package directory
prepended. Project and user configuration layers do not exist yet.

## Diagnostics, formats, and exit status

Compiler diagnostics retain the existing `vittec` status and diagnostic code.
`vitte run` returns the program status; a program terminated by a signal uses
the shell convention `128 + signal`. LLVM lowering and C toolchain failures are returned
by the host tools. Test-runner suite failures return 1 and invalid runner
arguments return 2. `doctor` returns 1 for a failed required check. CLI
argument errors handled by the shell wrapper currently return 1; helper
validation commonly returns 2, and an invalid manifest schema returns 7.
These are current behaviors, not yet a unified versioned exit-code API.
The driver forwards run arguments intact, but the current Vitte runtime does
not expose an argv-reading API to Vitte source programs, so programs cannot
yet consume those values through the standard library.

The test runner writes text, Markdown, JSON, JUnit XML, HTML, and per-suite
logs under `.cache/test-reports/`. Selecting `--format=json` or
`--format=junit` makes stdout contain only that document; progress remains in
the saved reports.

`info --format=json` and `doctor --format=json` emit JSON without status
decorations. `target --format=json` emits registry metadata. The
`x86_64-apple-darwin` record notes a smoke cross-build executed under Rosetta
from macOS ARM64; this is not complete ABI/runtime certification. Other
triples remain unvalidated mappings. `info` reports the LLVM version only when
the selected `llvm-config` can be found.

## Platform compatibility

The shell driver recognizes macOS, Linux, FreeBSD, NetBSD, OpenBSD, and
DragonFly host mappings. The target-triple build path accepts
`aarch64-apple-darwin` and `x86_64-apple-darwin` from an Apple Silicon macOS
host. On this machine, `tests/vitte/native.vit` was built as x86_64 Mach-O, inspected
with `file` and `lipo`, and executed under Rosetta. Explicit native ARM64
selection with the macOS SDK was also built and executed. These are smoke
tests, not complete ABI/runtime certification. Other triples remain study
mappings and `--target` builds for them fail explicitly. Windows is unsupported
by this POSIX driver. See [`CROSS_COMPILATION_SYSTEM.md`](CROSS_COMPILATION_SYSTEM.md)
for the complete evidence matrix and remaining limitations.

## Validation performed

- `sh -n scripts/vitte tests/cli/run` and Python syntax compilation.
- Cross-target CLI regression on macOS ARM64: x86_64 Mach-O output, custom
  Clang/SDK paths and output path containing spaces, architecture inspection,
  and Rosetta execution when available.
- CLI regression suite: help/version, invalid global option, `new`, manifest
  version, manifest-driven `check`, native `build` and `run`, application
  status propagation, safe `clean` including symlink-escape refusal, preserved
  user files, `init --lib`, malformed-manifest status, generated Bash syntax,
  and refusal to overwrite an existing project.
- Native project execution in a temporary directory whose path contains
  spaces; run arguments included spaces and Unicode.
- `vitte doctor --verbose`: all required checks and a native compile/run
  smoke test passed on macOS ARM64.
- Staged `make install` under a temporary `DESTDIR`, then invoked the staged
  `info`, `doctor`, `new`, and `run` commands successfully.
- The latest `make check` result predates the LLVM-only compiler switch and is
  not evidence for the current native backend. Run the LLVM-specific checks
  and record the full suite report before claiming broad conformance.

The fixed I/O benchmark was also run on the checked macOS ARM64 host. It
reports three-round medians for 200,000 bytes, not min/max/mean or a
general-purpose Vitte benchmark. The observed buffered read medians for 256,
1,024, 4,096, 8,192, and 65,536 byte buffers were 2.180, 1.507, 1.478, 1.433,
and 1.415 ms; direct read was 95.870 ms. Buffered write medians for the same
sizes were 4.507, 2.759, 2.631, 2.880, and 2.616 ms; direct write was 134.172
ms. These are one host run and are not portable performance claims. The
benchmark does not yet report min/max/mean or variability.

The recorded host was macOS ARM64 with Apple Clang and the installed Vitte C
runtime. No cross-platform compatibility is inferred from that earlier run.
