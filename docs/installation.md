---
title: Installation & Package Managers
description: Compare the verified Vitte installation methods for MacPorts, APT, Homebrew, and source builds.
permalink: /installation/
section: Learn
section_url: /getting-started/
---

# Installation & Package Managers

The package-manager guides use only commands and targets recorded by their
maintained repositories. **APT packages can be built and tested in CI, but the
public APT repository is not published yet**, so `apt install vitte` is not
currently available. The planned default APT endpoint is the GitHub Pages
project URL; `apt.vitte-lang.org` is an optional custom domain.

## Compare installation methods

| Method | Systems and architectures | Version status | Install |
| --- | --- | --- | --- |
| [MacPorts]({{ '/installation/macports/' | relative_url }}) | macOS ARM64 and Intel x86_64; native builds, no Universal 2 package | Portfile pins `1.0_12.2026_3`; current native CI passed on both architectures | Clone the [Vitte MacPorts overlay](https://github.com/vitte-lang/macports-vitte), then run its setup script |
| [APT]({{ '/installation/apt/' | relative_url }}) | CI builds amd64 and arm64 packages; clean-container tests cover Debian and Ubuntu releases | No public package or repository; GitHub Pages and production signing key are not configured | Not available until the signed repository is published |
| [Homebrew]({{ '/installation/homebrew/' | relative_url }}) | macOS ARM64/x86_64 and Linux ARM64/x86_64; native source builds | Formula `1.0_12.2026`, revision 3; current four-platform CI passed | `brew tap vitte-lang/vitte && brew trust vitte-lang/vitte && brew install vitte` |
| Source | Use a supported host toolchain and the repository's platform configuration | Version follows the checked-out source | See the macOS and Linux build sections below |

### Choose a method

- **macOS Apple Silicon or Intel:** choose Homebrew for a tap-managed install,
  or MacPorts if you already use MacPorts. Both build for the native host.
- **Linux ARM64 or x86_64:** the current Homebrew formula has passing native CI
  for both architectures. The APT packaging workflow also tests Debian and
  Ubuntu images, but no public APT repository is available yet.
- **Debian or Ubuntu users who require APT:** wait for the signed repository
  and independently published fingerprint to be announced. Do not add a
  guessed source or trust an ephemeral CI signing key.
- **Windows or other CPU architectures:** these package-manager repositories
  do not claim support. Check the [platform compatibility record]({{ '/compatibility/' | relative_url }})
  before choosing a source build.

## Dedicated package-manager guides

- [Install with MacPorts]({{ '/installation/macports/' | relative_url }})
- [Install with APT]({{ '/installation/apt/' | relative_url }}) — publication status and supported CI targets
- [Install with Homebrew]({{ '/installation/homebrew/' | relative_url }})

The site search index includes these guides. The website's code blocks provide
copy buttons, the page layout builds a clickable contents list, and the shared
theme supports light and dark modes.

## Published installer

At the time of this site build, the GitHub pre-release contains one compiler installer: `Vitte-Core-1.0_12.2026-macOS_ARM64.pkg`. Its exact byte size, upload date, release URL, and SHA-256 digest are on the [Downloads page]({{ '/downloads/' | relative_url }}). The published file is not a Windows or Linux installer, and no additional platform files are inferred from packaging scripts in the repository.

The artifact is distributed through GitHub Releases. Before installation, compare its SHA-256 digest with the release asset metadata. The asset does not have a separately published detached signature. The package registry's signed Core source archive is a different artifact and does not sign this installer.

After installing, open a new terminal and run:

```sh
vitte --version
vitte doctor
```

The compiler version is `1.0_12.2026`. It is not a SemVer string. Package versions such as Core `1.0.0` are managed independently.

## Install with Homebrew

The [Vitte Homebrew tap](https://github.com/vitte-lang/homebrew-vitte) builds the pinned compiler source for a native Homebrew host. The formula maps macOS ARM64 and x86_64, and Linux AArch64 and x86_64; check the tap's [compatibility record](https://github.com/vitte-lang/homebrew-vitte/blob/main/docs/compatibility.md) for completed validation on each architecture. This is a per-host native build, not a Universal 2 binary, and it is separate from the macOS `.pkg` listed above.

```sh
brew tap vitte-lang/vitte
brew trust vitte-lang/vitte
brew install vitte
vitte --version
```

The formula installs the compiler, CLI, package manager, and required runtime files; it does not bundle Core, IO, Math, or editor software. It depends on Homebrew QBE, Python 3.14, and OpenSSL 4. Native program builds also need the host C compiler, assembler, and linker. The installed compiler includes the batch `vittec --editor-json` semantic snapshot and the one-position `vittec --editor-query LINE CHARACTER` API; see the [editor API reference]({{ '/tools/compiler-editor-api/' | relative_url }}) for schemas, position units and limits.

Homebrew tap trust applies to every current and future formula, cask, and external command in this tap. See [Homebrew's tap trust guide](https://docs.brew.sh/Tap-Trust) for the trust scope and management commands.

## Install with MacPorts

The Vitte project maintains a [MacPorts overlay](https://github.com/vitte-lang/macports-vitte). It is a Vitte-maintained third-party source and is not part of the official `macports-ports` catalogue. MacPorts builds Vitte from its pinned source snapshot for the host architecture; the port does not provide a Universal 2 binary.

After installing MacPorts from the [official MacPorts download page](https://www.macports.org/install.php), clone the overlay and generate its index:

```sh
sudo port selfupdate
git clone https://github.com/vitte-lang/macports-vitte.git
cd macports-vitte
portindex
```

Review the local-source line before enabling it, then register the checkout:

```sh
./scripts/setup.sh
sudo ./scripts/setup.sh --apply
port search vitte
port info vitte
```

The script preserves the existing `sources.conf` entries and puts the local source first. Install Vitte with MacPorts:

```sh
sudo port install vitte
vitte --version
vitte doctor
```

The Vitte port declares native Apple Silicon `arm64` and Intel `x86_64` builds. It depends on the overlay's QBE 1.3 port, Python 3.13, and MacPorts OpenSSL. Apple's Command Line Tools provide the native C compiler, assembler, and linker. If the `python3` command is not already selected, run `sudo port select --set python3 python313`; the port does not change a user's existing Python selection.

The overlay is a local Git source marked `[nosync]`. MacPorts `selfupdate` does not update that Git checkout. To update the overlay and then upgrade Vitte:

```sh
cd macports-vitte
./scripts/update.sh
sudo port upgrade vitte
```

Remove Vitte with `sudo port uninstall vitte`. MacPorts may retain dependencies that other installed ports use. The port does not install Core, IO, Math, JSON, editor applications, or other optional Vitte packages; those remain separate Vitte registry packages. See the overlay's [README](https://github.com/vitte-lang/macports-vitte#readme) for troubleshooting and its current CI results.

## Build from source on macOS

The repository Makefile selects platform configuration explicitly. On macOS, a source build uses Apple Clang and the macOS configuration:

```sh
cp configs/macos.mk config.mk
make
make check
```

The compiler and command driver are built in `.bin/`. Native `build` and `run` need QBE, a working assembler and linker, and the host C compiler. `make check` runs the project suites and reports failures in `.cache/test-reports/`; a nonzero result must be investigated rather than treated as a successful install check.

## Build from source on Linux

```sh
cp configs/linux.mk config.mk
make
make check
```

Use the [platform table]({{ '/compatibility/' | relative_url }}) for evidence by architecture. Linux AArch64 has full installer and test evidence in multiple containers. The x86_64 result is limited by nested emulation and is not equivalent to a native host validation.

## Install to a user-owned prefix

The Makefile supports installation without writing to a system prefix:

```sh
make PREFIX="$HOME/.local" BINDIR="$HOME/.local/bin" install
```

Ensure `$HOME/.local/bin` is on `PATH`. Use the same `PREFIX` and `BINDIR` values for the `uninstall` target. Consult `installer/README.md` in the repository for platform-specific installers, dependency handling, rollback behavior, and the exact tested distribution list.

The compiler installer does not copy package `.vitl` sources into the installation. `vitte install NAME` adds a package with a compatible release from the configured registry. Core `1.0.0`, IO `0.1.0`, and Math `0.1.0` are published source archives; JSON `0.1.1` is also listed. IO and Math declare Core as a dependency and publish no platform or architecture entries of their own. Core declares macOS AArch64. These fields do not establish end-to-end native compatibility on other targets.

## Build prerequisites and package scope

The native pipeline requires a compatible QBE binary and a host C toolchain. The Makefile and source-tree installer can acquire or build QBE on supported paths. Python 3.10 or later is used by project/package management commands and repository test tooling. The package manager is project-local: it places resolved package modules under `.vitte/packages/` and records dependencies in `vitte.toml` and `vitte.lock`.

The Core, IO, and Math releases are not embedded into the compiler download page as separate installer assets. Core is a separately signed registry package; IO and Math are source packages without published releases in the current registry. See the [package catalogue]({{ '/packages/' | relative_url }}).
