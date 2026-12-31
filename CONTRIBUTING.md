# Contributing to Vitte

Vitte is developed in the public
[`vitte-lang/vitte` repository](https://github.com/vitte-lang/vitte). The
compiler and website source are both in this checkout. See the local
[contribution page](docs/contributing.md) for the project overview and release
gates.

## Build the compiler

Install a host C/C++ toolchain, Python 3, GNU Make, and LLVM 23.1.8 or newer.
Choose the checked-in host configuration before building:

```sh
# macOS
cp configs/macos.mk config.mk

# Linux: use this instead of the macOS configuration
# cp configs/linux.mk config.mk

make LLVM_CONFIG=/path/to/llvm-config .bin/vittec
```

Make is the complete build and test interface. CMake/Ninja is a developer
build route for `vittec`; it is not the full install or test interface. See
[`docs/build-system.md`](docs/build-system.md) and
[`docs/backend/llvm/migration-status.md`](docs/backend/llvm/migration-status.md)
for toolchain selection and current backend limits.

## Run focused checks

Use the smallest relevant checks first, then run `make check` when the host
toolchain supports the complete suite:

```sh
make llvm-native-check LLVM_CONFIG=/path/to/llvm-config
make llvm-abi-check LLVM_CONFIG=/path/to/llvm-config
make semantic-index-check
make incremental-check
make check
```

`make check` returns nonzero when a build or registered suite fails and writes
reports to `.cache/test-reports/`. The LLVM migration does not yet lower every
valid language construct, and the complete library/compiler suite is not
currently a clean pass. Keep those failures visible in a change report; do not
change expected results just to obtain a green run.

## Change compiler behavior

- Treat [`syntax/grammar.ebnf`](syntax/grammar.ebnf) as the language grammar.
  An editor recovery path must not silently add grammar productions.
- Keep semantic checking independent of LLVM. Backend-supported syntax and
  unsupported lowering are separate facts; unsupported lowering must produce
  a diagnostic rather than fabricated code.
- Preserve the current runtime and public standard-library modules unless an
  incompatibility is demonstrated by a test or the documented ABI.
- Add a focused regression fixture when fixing a reproducible defect. Include
  the expected output or diagnostic and explain the source-level contract.
- Do not claim a target, sanitizer, optimizer option, protocol capability, or
  package is supported from compilation alone. Record linker, runtime, and
  execution evidence where relevant.

## Update the website

Technical site pages are authored under `docs/`. Reuse their existing
canonical guides instead of copying a second, conflicting description into a
new section. The site's package manuals and symbol index are generated from
the package source:

```sh
python3 scripts/generate_site_docs.py
```

Update `CHANGELOG.md` for repository changes and the release page only when
release or package metadata in this checkout supports the claim. Root
`README.md` and `docs/` pages must distinguish implemented behavior from
proposals and unvalidated platform paths.

## Report a change

For a bug or proposal, include the exact command, compiler version, host and
target, relevant source fixture, expected result, observed result, and the
focused test output. CI definitions are in
[`.github/workflows/`](.github/workflows/); release workflows are gated and
must not be treated as permission to publish an external package.
