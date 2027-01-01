# Vitte

A minimalist native compiler for the Vitte programming language.

**Source checkout version: `2.1_01.2026`.** The separate signed APT repository
lists an older package (`1.0+202612.4-1`); its package README says it bundles
QBE 1.3. It is not a validated distribution of this LLVM-only source tree.
The public GitHub release page still lists the older
`Experimental_Version` pre-release. The supported syntax and known gaps below
describe the current implementation; they are not a claim of full EBNF
conformance or production stability. See
[`docs/installation/packaging.md`](docs/installation/packaging.md).

Originally derived from Harec, the Hare reference compiler, with its own
grammar, syntax and language semantics.

`vittec` is a C11 compiler for the Vitte syntax described in
[`syntax/grammar.ebnf`](syntax/grammar.ebnf). Native code generation uses the
LLVM C API. The lexer and parser accept Vitte syntax only; unsupported LLVM
lowering produces an explicit diagnostic.

## Technical documentation

The website source lives in [`docs/`](docs/); its technical entry points are:

- [Architecture and compilation phases](docs/architecture/compilation-pipeline.md)
- [Compiler guides and build model](docs/compiler/guides.md)
- [HIR, MIR, and LLVM IR](docs/ir/index.md)
- [C ABI and runtime contract](docs/abi/index.md)
- [Targets and cross-compilation limits](docs/targets/index.md)
- [Optimization and debugging](docs/optimization/index.md) and
  [debugging](docs/debugging/index.md)
- [JIT and incremental compilation](docs/jit/index.md)
- [Self-hosting bootstrap stages](docs/bootstrap/stages.md) and
  [proposed Vitte-to-LLVM FFI](docs/backend/llvm/vitte-bindings.md)
- [LSP protocol and security](docs/protocol/index.md) and
  [security](docs/security/index.md)
- [Benchmarks, packaging, and bootstrap](docs/benchmarks/index.md),
  [packaging](docs/packaging/index.md), and [bootstrap](docs/bootstrap/index.md)

The Jekyll source for [`vitte-lang.org`](https://vitte-lang.org/) lives in
this repository's `docs/` directory. Release notes and contributor
instructions are maintained in [`CHANGELOG.md`](CHANGELOG.md) and
[`CONTRIBUTING.md`](CONTRIBUTING.md).

## Vitte Beginner Video Course

**Vitte Programming for Beginners — Lesson 1: Your First Program** is an
approximately 30-minute English lesson for absolute beginners. The recording
uses only a terminal, Nano, and the Vitte command line. It includes local
English narration and selectable English subtitles. The lesson covers compiler
installation checks, a first `.vit` program, constants and mutable values,
primitive types, arithmetic, comparisons, conditions, and `while` loops.

[![Watch Vitte Programming for Beginners — Lesson 1](courses/beginner/lesson-01/assets/thumbnail.png)](courses/beginner/lesson-01/video/lesson-01.mp4)

- [Watch the generated MP4](courses/beginner/lesson-01/video/lesson-01.mp4) (not uploaded to YouTube)
- Subtitles: [English SRT](courses/beginner/lesson-01/subtitles/lesson-01.en.srt) · [English WebVTT](courses/beginner/lesson-01/subtitles/lesson-01.en.vtt)
- [Source examples and expected output](courses/beginner/lesson-01/examples/)
- [Ten exercises](courses/beginner/lesson-01/exercises/README.md) · [solutions](courses/beginner/lesson-01/solutions/)
- [Course README and regeneration commands](courses/beginner/lesson-01/README.md)
- [Official Vitte installation guide](https://vitte-lang.org/installation/)

The lesson's source examples and exercise solutions are validated with the
current checkout compiler. The local recording was tested on macOS arm64; the
course does not claim that its native executions were tested on Linux or
Windows.

## Vitte Advanced Math — Lesson 1

A 2 h 29 min English workshop builds a real Kepler-equation calculator in Vitte.
It covers checked arithmetic, floating-point tolerances, roots, trigonometry,
exponentials, logarithms, convergence, and residual checks. The code is typed
progressively in a real VHS terminal capture, then checked and run with the
repository compiler. English SRT and WebVTT subtitles are available; the
captioned MP4 carries a selectable subtitle track. Narration uses the local
macOS Samantha speech synthesizer, not a human voice recording.

[![Preview Vitte Advanced Math — Lesson 1](courses/advanced-math/lesson-01/video/thumbnail.png)](courses/advanced-math/lesson-01/video/vitte-advanced-math-preview.gif)

- [Animated preview](courses/advanced-math/lesson-01/video/vitte-advanced-math-preview.gif)
- [English SRT](courses/advanced-math/lesson-01/video/lesson-01.en.srt) · [English WebVTT](courses/advanced-math/lesson-01/video/lesson-01.en.vtt)
- [Full narration and regeneration instructions](courses/advanced-math/lesson-01/README.md)

The 2:29:20 MP4 and selectable-caption MP4 are generated locally as
`courses/advanced-math/lesson-01/video/lesson-01.mp4` and
`lesson-01-captioned.mp4`. They are excluded from Git to keep the repository
small. No public video host has been selected, so the README links only to
the small in-repository preview and subtitle files.

## License

GNU General Public License v3.0 only, with applicable Vitte Core supplemental
terms. See [`COPYING`](COPYING) and [`LICENSE`](LICENSE).

## Installer tests

Run the installer unit tests (no installation performed):

```sh
make installer-test
```

Run the full install/verify/uninstall integration cycle (builds the compiler
with the selected local LLVM toolchain):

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
uninstall manifest verification, and — on macOS — host architecture detection,
Mach-O artifact checks, universal Swift binary production, and target toolchain
selection.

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
deterministic fuzz-smoke suites, then runs LLVM/native tests. It continues
after suite failures and writes text, Markdown, JSON,
JUnit XML, HTML and per-suite logs under `.cache/test-reports/`. Use
`make native-check` for only the runtime and native execution checks. A
successful `make check` only verifies the host and toolchain used for that run;
see [`TESTING_INFRASTRUCTURE.md`](TESTING_INFRASTRUCTURE.md) for the current
matrix, commands and known failures.

LLVM is now the only native code-generation backend. GNU Make is the complete
build and installation interface; CMake is a supported developer route for
building `vittec` only. Both use a locally installed LLVM toolchain and the
same `scripts/llvm_toolchain.py` validation. CMake can use Ninja as its
generator; Ninja does not introduce a separate build definition. LLVM
selection variables and build scope are documented in
[`docs/build-system.md`](docs/build-system.md).
`make llvm-check`, `make llvm-native-check`, `make llvm-abi-check`,
`make llvm-debug-check`, and `make llvm-incremental-check` exercise the current
backend slice. It covers scalar values, calls, mutable scalar locals, branches,
range and `while` loops with `break`/`continue`, casts, LLVM IR verification,
object emission, and the six optimization levels. Initialized scalar globals
are covered. Aggregates, uninitialized globals, array iteration, broad runtime
coverage, and most cross-target system links remain unsupported. Such programs
receive a diagnostic instead of falling back to another backend. See the
[LLVM backend status](docs/backend/llvm/migration-status.md) for the exact
boundary and distribution requirements.

`make` also builds `.bin/vitte-lsp`; `vittec serve --stdio` and
`vitte lsp --stdio` start the persistent native C Language Server. It handles
document synchronization, compiler diagnostics, formatting and semantic
queries without loading LLVM. Opening or changing a document runs one compiler
analysis and stores its snapshot; hover and navigation query that snapshot
without another compiler process. See
[`LSP_SYSTEM.md`](LSP_SYSTEM.md) for protocol details and platform limits.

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
vitte check hello.vit
vitte emit-ir -o hello.ssa hello.vit
vitte build -o hello hello.vit
vitte run hello.vit
```

Native commands need the compiler's LLVM runtime dependency and a host C
toolchain. The `--link-file` option can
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
by the build driver even when LLVM contains a matching code-generation target.
For example:

```sh
vitte build main.vit -o main
```

On a macOS ARM64 host, the resulting Mach-O can be run with Rosetta when it is
installed. `--sdk DIR` and `--sysroot DIR` pass a macOS SDK root to Clang.
`--cc PATH` selects a Clang-compatible compiler. `--linker` is currently
rejected because the validated Apple Clang path selects its linker from the
SDK. `VITTE_TARGET` selects the host architecture; it does not configure a
complete cross toolchain.

LLVM selects target object formats and section directives. The driver
recognizes Linux, macOS, FreeBSD, NetBSD, OpenBSD, and DragonFly host systems;
the current checked target link path is narrower and does not establish full
runtime support. See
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
available by their simple names, and module definitions are included in the
checked compilation unit.

The repository contains source modules for `core`, `io`, `math`, `string`,
`mem`, `array`, `fs`, `os`, and `time`. The compiler installer does not bundle
these modules; packages with a published registry release can be added with
`vitte install`. Implemented procedures, standalone examples, native
interfaces, and grammar-driven limitations are listed in [`STDLIB.md`](STDLIB.md).
Run `make check` to compile and execute the available frontend and LLVM suites.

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

The backend emits verified LLVM IR and native objects for its supported slice.
The hosted C runtime provides output, string and
filesystem helpers, process and clock primitives, memory helpers, dynamic
allocation helpers, and runtime failure reporting. Native execution depends
on a working LLVM host target and host C toolchain.

See [`docs/language/grammar.md`](docs/language/grammar.md) and
[`docs/compiler.md`](docs/compiler.md) for the grammar and implementation
boundaries. `./.bin/vittec -v` prints the compiler
version; source archives without Git metadata use `2.1_01.2026`.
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
