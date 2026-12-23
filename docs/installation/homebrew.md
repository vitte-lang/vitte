---
title: Vitte via Homebrew
description: Install, update, and remove Vitte with the official Homebrew tap.
permalink: /installation/homebrew/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via Homebrew

The [Vitte Homebrew tap](https://github.com/vitte-lang/homebrew-vitte) builds
the compiler from a pinned upstream source archive for the native Homebrew
host. It does not install the macOS `.pkg` or reuse a binary built for another
machine.

## Requirements and supported hosts

The formula declares native builds for:

- macOS Apple Silicon (`arm64`) and Intel (`x86_64`).
- Linux (`aarch64` and `x86_64`).

The formula depends on Homebrew `qbe`, `python@3.14`, and `openssl@4`. Building
and running native programs also requires a working host C compiler, assembler,
and linker. macOS users may need Xcode Command Line Tools; Linux users need
their distribution's build tools.

The current formula pins source commit
`5aef2301e69faefe4c10c630d25e0092db7232e2`, with formula version
`1.0_12.2026` and revision 3. The compiler reports this as
`1.0_12.2026_3`. The current source/formula CI run passed on all four declared
native hosts. There are no bottles published for this source revision; the
formula builds from source.

## Install

```sh
brew tap vitte-lang/vitte
brew trust vitte-lang/vitte
brew install vitte
vitte --version
vittec --version
vitte doctor
```

`brew trust vitte-lang/vitte` trusts every current and future formula, cask,
and external command in this tap. Review the tap's contents and Homebrew's
[tap trust guide](https://docs.brew.sh/Tap-Trust) before enabling it.

The formula installs the compiler and command-line package manager, runtime
files, documentation, and shell completions. It does not bundle Core, IO,
Math, JSON, or editor extensions. Install project packages separately with
the Vitte package manager.

## Update

Refresh Homebrew's metadata and upgrade Vitte:

```sh
brew update
brew upgrade vitte
```

The tap's release workflow validates formula builds, test suites, native
executable format, and package-manager smoke tests before publishing bottle
metadata. A target without a published bottle is built from source.

## Uninstall

```sh
brew uninstall vitte
brew untap vitte-lang/vitte
```

Uninstall removes the Homebrew keg and links. It does not remove projects,
project-local packages, registry caches, or a separately installed copy under
another prefix.

## Troubleshooting

- Check the current formula and target validation in the tap's
  [compatibility record](https://github.com/vitte-lang/homebrew-vitte/blob/main/docs/compatibility.md).
- If a bottle is unavailable for the host, Homebrew builds the formula from
  source; ensure its declared dependencies and native build tools are present.
- If package verification reports the wrong Python or OpenSSL, check the
  Homebrew `python@3.14` and `openssl@4` dependencies and the formula wrapper's
  PATH selection.
- If a shell does not find `vitte`, run `brew info vitte` and verify that the
  Homebrew prefix is on `PATH`.

See the tap's [README](https://github.com/vitte-lang/homebrew-vitte),
[build instructions](https://github.com/vitte-lang/homebrew-vitte/blob/main/docs/building.md),
and [troubleshooting guide](https://github.com/vitte-lang/homebrew-vitte/blob/main/docs/troubleshooting.md).
