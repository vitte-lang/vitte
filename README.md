# Vitte Core

A minimalist native compiler for the Vitte programming language.

**Next source version: 1.0_12.2026_2 (unreleased).** The published
`1.0_12.2026` build remains a pre-release. The supported
syntax and known gaps below describe the current implementation; they are not a
claim of full EBNF conformance or production stability.

Originally derived from Harec, the Hare reference compiler, with its own
grammar, syntax and language semantics.

`vittec` is a C11 compiler for the Vitte syntax described in
[`syntax/grammar.ebnf`](syntax/grammar.ebnf). It reuses the existing compiler
infrastructure and QBE backend. The lexer and parser accept Vitte syntax only.

## License

GNU General Public License v3.0 only, with applicable Vitte Core supplemental
terms. See [`COPYING`](COPYING) and [`LICENSE`](LICENSE).

## Installer tests

Run the installer unit tests (no installation performed, QBE recommended):

```sh
make installer-test
```

Run the full install/verify/uninstall integration cycle (requires QBE, builds
the full toolchain):

```sh
make installer-test-integration
```

Diagnose the macOS installation environment (macOS only, read-only):

```sh
make diagnose-macos
```

`make installer-test` covers bash syntax validation for all installer scripts,
help/version interfaces, HTML and XML validation of the macOS Installer
resources, version comparison logic, manifest path validation, transactional
deployment and rollback, symlinked-prefix rejection, PATH setup idempotency,
uninstall manifest verification, and — on macOS — arch-specific checks: QBE
`arm64_apple`/`amd64_apple` code generation, Mach-O section rewriting
correctness, universal Swift binary production, `vitte_detect_host` arch
normalisation, and cross-build QBE target selection.

## Build, test, and install

Select the platform configuration, then build and run the test suite:

```sh
# macOS
cp configs/macos.mk config.mk
# Linux: use `cp configs/linux.mk config.mk` instead
make
make check
```

The compiler is written to `.bin/vittec`; `.bin/vitte` provides project
scaffolding, `build`, `run`, `check`, test and diagnostic commands, plus
`emit-ir`. The complete implemented command inventory and current limits are
in [`CLI_SYSTEM.md`](CLI_SYSTEM.md). `make check` builds the test binaries,
runs the runtime, lexer, parser, semantic, compiler, editor-tooling and
deterministic fuzz-smoke suites, then runs QBE/native tests when QBE is
available. It continues after suite failures and writes text, Markdown, JSON,
JUnit XML, HTML and per-suite logs under `.cache/test-reports/`. Use
`make native-check` for only the runtime, QBE, and native execution checks. A
successful `make check` only verifies the host and toolchain used for that run;
see [`TESTING_INFRASTRUCTURE.md`](TESTING_INFRASTRUCTURE.md) for the current
matrix, commands and known failures.

`make` also builds `.bin/vitte-lsp`; `vitte lsp --stdio` starts the native C
Language Server. Its current feature set is full document synchronization and
diagnostics from the real compiler. It does not yet advertise completion,
hover, navigation, refactoring, formatting, or indexing. See
[`LSP_SYSTEM.md`](LSP_SYSTEM.md) for tested behavior and platform limits.

```sh
vitte --help
vitte new hello
cd hello
vitte check
vitte build
vitte run -- argument1 "argument with spaces"
```

Standalone source files continue to work without a project manifest:

```sh
.bin/vitte check hello.vit
.bin/vitte emit-ir -o hello.ssa hello.vit
.bin/vitte build -o hello hello.vit
.bin/vitte run hello.vit
```

Native commands need QBE and a host C toolchain. The `--link-file` option can
add one C source or object file to a native build, for example to provide an
`extern proc` implementation. `make runtime` separately compiles the hosted C
runtime object.

To install a local copy without administrator privileges, use a prefix in
your home directory:

```sh
make PREFIX="$HOME/.local" BINDIR="$HOME/.local/bin" install
```

Ensure `$HOME/.local/bin` is on `PATH`. Installation places the compiler,
driver, language server, formatter and debugger frontend in `BINDIR`; it places
the hosted runtime, package manager and editor resources under
`PREFIX/lib/vitte` and `PREFIX/share/vitte`. Package source modules are not
bundled. Install a package available from the registry with `vitte install
<name>`. To remove the compiler installation, run `make` with the same
`PREFIX` and `BINDIR`, followed by `uninstall`. `make clean` removes build
outputs from the source tree.

## Compile a program

Use `--target TRIPLE` to request an explicit target. The validated cross-build
path currently covers macOS ARM64 to macOS x86_64; other triples are rejected
by the build driver even when QBE exposes a matching backend name. For example:

```sh
vitte build main.vit --target x86_64-apple-darwin -o build/main-x86_64
```

On a macOS ARM64 host, the resulting Mach-O can be run with Rosetta when it is
installed. `--sdk DIR` and `--sysroot DIR` pass a macOS SDK root to Clang.
`--cc PATH` selects a Clang-compatible compiler. `--linker` is currently
rejected because the validated Apple Clang path selects its linker from the
SDK. `VITTE_TARGET` and `VITTE_QBE_TARGET` remain low-level backend overrides;
they do not configure a complete cross toolchain.

On macOS, the driver maps QBE's generic section directives to Mach-O section
directives before invoking Apple's assembler. Linux and the BSD configurations
use QBE's generic ELF targets and the host C toolchain. The driver recognizes
Linux, macOS, FreeBSD, NetBSD, OpenBSD, and DragonFly on x86_64; macOS,
FreeBSD, NetBSD, and OpenBSD also have AArch64 mappings. Linux has an `rv64`
QBE mapping. Those mappings do not alone establish cross support; see
[`CROSS_COMPILATION_SYSTEM.md`](CROSS_COMPILATION_SYSTEM.md) and
[`docs/platforms.md`](docs/platforms.md).

Programs, examples, and tests use `.vit`; library modules use `.vitl`.
Imports resolve to a direct `.vitl` file, a conventional `mod.vitl` or
same-name file, or a directory package whose immediate `.vitl` modules are
aggregated without an initialization file. In a source checkout,
`#import <core>` loads the public declarations in `package/core/*.vitl`; after
installation, install an available Core package with `vitte install core`.
`#import <core/array>` loads that specific module. Search starts beside the
importing source and continues through the colon-separated roots in
`VITTE_PATH`. The `vitte` driver adds the checkout or installed package root;
direct `vittec` invocations use `VITTE_PATH`. Imported declarations are
available by their simple names, and module definitions are included in QBE.

The repository contains source modules for `core`, `io`, `math`, `string`,
`mem`, `array`, `fs`, `os`, and `time`. The compiler installer does not bundle
these modules; packages with a published registry release can be added with
`vitte install`. Implemented procedures, standalone examples, native
interfaces, and grammar-driven limitations are listed in [`STDLIB.md`](STDLIB.md).
Run `make check` to compile and execute each example when QBE is installed.

## Editor support

Vim/Neovim, Emacs, Geany, Nano and Tree-sitter integrations are maintained in
[`editors/`](editors/README.md). They use `.vit`/`.vitl`, the current reserved
word list, four-space indentation and the `vitte check`, `build`, `run` and
`emit-ir` commands where applicable.

## Implemented syntax

The current frontend supports procedures and external procedure declarations,
struct declarations with zero or one type parameter, global and local
`const`/`mut` bindings, fixed-size arrays, imports, calls, indexing, numeric
and string literals, unary and binary operators, assignments, conditionals,
`while` and range `for` loops, loop control, returns, and typed `printn`/
`println` output for strings, booleans, runes, integer types, and floats.
The IO package also exposes `print`, `eprint` and `eprintln` string procedures
without adding language keywords.
Blocks use significant indentation with four spaces per level; braces no
longer delimit blocks. Newlines inside parentheses and brackets continue the
current logical line.
Uninitialized mutable bindings require an explicit type. `const` bindings
cannot be reassigned. For initialized local and global `const`/`mut`
bindings, the type annotation is optional: the initializer determines the
static type. Array literals infer both their element type and their fixed
length, so `mut values = [1, 2, 3]` has type `i32[3]`. Ordinary integer
literals infer as `i32` when they fit and otherwise as `i64`; floating-point
literals infer as `f64`. Empty arrays need an explicit type because no element
type can be inferred.

Procedure return types are still written explicitly when returning a value.
A procedure without `-> type` has return type `Unit`; this keeps signatures
available before function bodies are checked, including for forward and
recursive calls.

The backend emits QBE IL. The hosted C runtime provides output, string and
filesystem helpers, process and clock primitives, memory helpers, dynamic
allocation helpers, and runtime failure reporting. Native execution depends
on a working QBE target and host C toolchain.

See [`docs/ebnf-coverage.md`](docs/ebnf-coverage.md) for the production-to-code
and test-fixture mapping. `./.bin/vittec -v` prints the compiler
version; source archives without Git metadata use `1.0_12.2026_2`.
See [`docs/platforms.md`](docs/platforms.md) for the measured validation
environment, tested host, memory checks, and platform limitations.

## Known gaps

The frontend implements the subset listed in `syntax/grammar.ebnf`, with
remaining semantic and backend limitations recorded here and in
[`rt/README`](rt/README). Generic structs accept one type
argument and substitute it in field types; recursive by-value generic
instantiations are rejected. Nested procedures and several forms inherited
from the underlying AST/type system remain unsupported. Imports are loaded
from `.vitl` modules; the grammar does not define qualified identifiers or
import aliases. Standard library generics, general pointer-based memory APIs,
file input and stream I/O, environment variable values, process arguments,
and monotonic time are not implemented because the current syntax cannot
represent the required types or lifetimes. See [`STDLIB.md`](STDLIB.md). The hosted native
interfaces are implemented in C under `rt/`; bare-metal startup and
system-call support remain unimplemented. Pointer types are now available,
including nullable and read-only pointers, but generic procedures, owned
`Buffer<T>`, borrow checking, file input, process arguments, environment value
access, and a monotonic clock are still unsupported. Raw pointer lifetimes are
not checked; see [`STDLIB.md`](STDLIB.md) for the concrete core API and
its safety limits.
