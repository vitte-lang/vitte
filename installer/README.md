# Vitte installation

This directory contains the supported source-tree installers for Vitte Core.
The scripts use the repository Makefile and the real CLI commands: vitte check,
vitte emit-ir, vitte build and vitte run.

Linux and macOS payloads include `vitte-lsp`, `vitte-fmt`, the LSP and formatter
documentation, and editor configuration resources. The native C server
provides full document synchronization, compiler-backed diagnostics, and
full-document formatting. Windows has no native formatter or LSP executable
because these implementations use POSIX process APIs.

The public release label comes from `VERSION`. This checkout uses
`1.0_12.2026`. macOS Installer and Windows Installer metadata require a
numeric three-part version, so their package databases use `1.12.2026`; user-
facing names and Vitte manifests retain `1.0_12.2026`.

## Platform status

Status means: **tested** is a complete install, `make check`, independent verify,
and uninstall on that exact system/image and version; **partial** means
only the shared package-manager path was exercised elsewhere, or the exact
image did not complete its native test; **untested** means no successful
container or VM run is available; **incompatible** means this installer cannot
provide a complete native installation on that platform/architecture. A status
for one release or architecture does not certify every release or machine in
that distribution.

| Distribution / family | Manager | Evidence | Status |
| --- | --- | --- | --- |
| Debian 13 (trixie) | APT | AArch64 container: fresh install, `make check`, independent verify, transactional reinstall and safe uninstall passed in this run | Tested |
| Debian 12 | APT | AArch64 container: install, `make check`, verify, uninstall; QBE source fallback built and manifest-owned | Tested |
| Ubuntu 24.04.5 (AArch64) | APT | Fresh install with `--skip-tests`, Core/stdlib smoke checks, independent verify, and uninstall passed; QBE source fallback built. Full suite: 18 passed, 3 failed on missing IO module procedures | Partial |
| Linux Mint, Zorin OS, Pop!_OS, Kali Linux | APT | APT path tested on Debian 12 and Ubuntu 24.04; these exact distributions/releases remain untested | Partial |
| Fedora 43 | DNF | AArch64 container: install, `make check`, verify, uninstall; repository QBE used | Tested |
| RHEL, Rocky Linux, AlmaLinux | DNF/YUM | DNF path tested on Fedora 43 only; these exact distributions/releases not tested | Partial |
| Legacy RHEL and CentOS releases | YUM | YUM commands and package mapping implemented; no end-to-end run | Untested |
| Arch Linux ARM | Pacman | AArch64 community image: install, `make check`, verify, uninstall | Tested |
| Arch Linux x86_64 | Pacman | Package setup/QBE succeeded in an emulated container; native test process exited 139 under nested emulation | Partial |
| Manjaro, EndeavourOS | Pacman | Pacman path exercised on Arch Linux ARM; these distributions not tested | Partial |
| openSUSE Tumbleweed | Zypper | AArch64 container: install, `make check`, verify, uninstall | Tested |
| openSUSE Leap | Zypper | Shared Zypper path tested on Tumbleweed only | Partial |
| Alpine Linux 3.22 | APK, musl | AArch64 container: install, `make check`, verify, uninstall | Tested |
| Gentoo | Portage | Package mapping and `emerge` path implemented; not tested | Untested |
| Void Linux | XBPS | Package mapping and `xbps-install` path implemented; not tested | Untested |
| NixOS | Nix | User-profile package path implemented; not tested | Untested |
| Solus | Eopkg | Package mapping and `eopkg` path implemented; not tested | Untested |
| Slackware | Slackpkg | Package mapping and `slackpkg` path implemented; not tested | Untested |
| Linux AArch64 | — | Full install, `make check`, independent verify and uninstall passed in six listed containers | Tested |
| Linux x86_64 | — | Arch package setup/QBE passed in an emulated container; native test process exited 139 under nested emulation | Partial |
| Linux RISC-V 64 | — | `rv64` QBE target mapped; no native Linux install, runtime or linker run | Partial |
| Linux 32-bit, ARMv7, PowerPC, s390x, other targets | — | No supported native QBE target in this installer | Incompatible |
| macOS Apple Silicon ARM64 | — | Native build and install exercised on the current host | Tested |
| macOS Intel x86_64 | — | Native install logic configured; no Intel host run | Partial |
| Windows 10/11/Server, AMD64/ARM64 | — | Detection and explicit unsupported result | Incompatible |

The Linux containers above ran on an Apple Silicon host. Debian, Fedora,
Arch Linux ARM, openSUSE, and Alpine were exercised as AArch64 containers;
the Arch x86_64 result is limited by nested emulation. No Linux x86_64 or RISC-V
64 native machine/VM result is available. The tested Alpine image is the only
musl evidence; do not infer musl compatibility for other distributions from it.

The native scripts/vitte driver uses POSIX host tools and a POSIX C runtime.
The current compiler does not provide a complete native Windows driver/runtime,
even though QBE itself lists an AMD64 Windows output target. The PowerShell
installer never launches WSL, changes execution policy, installs shared
dependencies, or reports a native installation as successful without a
validated payload. See
[`windows/README.md`](windows/README.md) for the platform matrix, backend blockers,
PowerShell test suite, packaging inputs, and WSL2 distinction.

No minimum macOS release is declared here: a usable Xcode Command Line Tools
installation, compiler, assembler, linker and supported QBE target are required.
macOS ARM64 was exercised on the current host; Linux AArch64 was exercised in
the containers listed above. Linux x86_64, RISC-V 64 and macOS Intel remain
without an end-to-end host run.

## Requirements

A source checkout, Bash, Make, Python 3, a C compiler, assembler, linker,
SHA-256 utility, and QBE are required. Python 3 runs the CLI and test runner.
Linux dependency helpers recognize APT, DNF, YUM,
Pacman, Zypper, APK, Portage, XBPS, Nix, Eopkg, and Slackpkg. They also install
the shell tools used by the installer (`coreutils`, `grep`, `sed`, `findutils`,
and `gawk`). macOS requires Xcode Command Line Tools; install them with
xcode-select --install if absent. Homebrew is used for QBE only if its formula
metadata matches the pinned QBE 1.3 checksum. Otherwise QBE is built from the
official HTTPS source archive after SHA-256 verification.

The pinned source archive and checksum are recorded in common/qbe.json. Linux
tries the distribution's `qbe` package first (Portage: `sys-devel/qbe`; Nix:
`nixpkgs#qbe`), then checks that the binary can emit the selected host target.
When that package is unavailable or incompatible, the installer builds the
SHA-256-pinned QBE source archive and installs the executable under
`<prefix>/libexec/vitte/qbe`, where Vitte's manifest can safely own it. The
installer does not clone an unpinned Git branch. A repository QBE package is a
system dependency and is deliberately left in place during Vitte removal.

Linux package names are mapped by manager. The current mappings are:

| Manager | Compiler/build tools | Installer and archive tools | QBE package |
| --- | --- | --- | --- |
| APT | `build-essential`, `binutils`, `make`, `python3` | `ca-certificates`, `curl`, `xz-utils`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| DNF / YUM | `gcc`, `make`, `binutils`, `python3` | `ca-certificates`, `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| Pacman | `base-devel`, `binutils`, `python` | `ca-certificates`, `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| Zypper | `gcc`, `make`, `binutils`, `python3` | `ca-certificates`, `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| APK | `build-base`, `binutils`, `make`, `python3` | `ca-certificates`, `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| Portage | `sys-devel/gcc`, `sys-devel/binutils`, `dev-build/make`, `dev-lang/python` | `net-misc/curl`, `app-arch/xz-utils`, `app-arch/tar`, `sys-apps/coreutils`, `sys-apps/grep`, `sys-apps/sed`, `sys-apps/findutils`, `sys-apps/gawk` | `sys-devel/qbe` |
| XBPS | `base-devel`, `gcc`, `binutils`, `make`, `python3` | `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| Nix | `nixpkgs#gcc`, `nixpkgs#gnumake`, `nixpkgs#binutils`, `nixpkgs#python3` | `nixpkgs#curl`, `nixpkgs#xz`, `nixpkgs#gnutar`, `nixpkgs#coreutils`, `nixpkgs#gnugrep`, `nixpkgs#gnused`, `nixpkgs#findutils`, `nixpkgs#gawk` | `nixpkgs#qbe` |
| Eopkg | `system.devel`, `binutils`, `python3` | `ca-certs`, `curl`, `xz`, `tar`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |
| Slackpkg | `gcc`, `gcc-g++`, `make`, `binutils`, `python3` | `curl`, `xz`, `tar`, `ca-certificates`, `coreutils`, `grep`, `sed`, `findutils`, `gawk` | `qbe` |

These are package-manager inputs in the implementation, not a claim that every
configured name exists in every release's enabled repositories. The QBE source
fallback covers a missing or wrong-target QBE package, but does not replace a
missing compiler, linker, repository, mirror, or distribution configuration.
Portage needs a configured profile and package repository; Slackpkg needs an
enabled mirror that matches the installed Slackware release. Nix installation
uses the invoking user's profile, requires a working Nix installation and
flakes support, and does not edit the declarative NixOS system configuration.
The Nix profile packages are not removed by Vitte uninstall. Gentoo, Void,
NixOS, Solus, Slackware, old YUM systems, and untested APT/DNF/Zypper releases
remain unverified until their own container or VM runs pass.

## Install on Linux or macOS

From the repository root:

    installer/linux/install.sh --user
    installer/macos/install.sh --user

Linux provides an optional GUI using a dialog program already installed on
the host:

    installer/linux/install.sh --gui
    installer/linux/uninstall.sh --gui

The front end supports Zenity or KDialog and fails with CLI instructions when
there is no display or neither program is available. It never installs a GUI
toolkit or editor. The dialog offers user/system scope and a custom user prefix,
and displays the release, distribution, architecture, destination and payload
summary before starting the CLI installer. Zenity streams installer output to
a pulsing progress dialog; KDialog currently displays the result after the
operation and keeps a log. The GUI does not yet offer per-editor component
selection or an exact dependency/download-size plan.

The Linux GUI uninstaller detects manifest-tracked installs in `~/.local`,
`/usr/local` and `/opt/vitte`, lets the user choose one, shows its version and
estimated prefix size, and confirms before removal. It does not yet discover
legacy installations without a manifest or remove editor configurations that
were not installed through a Vitte-owned manifest.

The default is a system installation at /usr/local; it uses sudo only for the
final install or dependencies. --user selects $HOME/.local. A custom absolute
prefix is supported:

    installer/macos/install.sh --prefix "$HOME/Applications/Vitte"

The installer compiles and runs the complete existing make check suite,
stages the compiler/runtime/standard library, discovers every .vitl module,
copies documentation, examples, syntax data and text editor integrations,
generates SHA-256 ownership records, and verifies the staged compiler with QBE,
the core and math modules, runtime and native linker before deploying.

For a system install, privilege is limited to installing dependencies and
copying files. --yes authorizes non-interactive actions; for sudo, it requires
credentials already cached (sudo -n). Interactive installs ask before
privileged dependency or deployment operations.

## Options

- --help, --version: show installer help or current project version.
- --prefix DIR: install under a custom absolute prefix.
- --user, --system: choose $HOME/.local or /usr/local.
- --yes: authorize dependency installation and non-interactive sudo -n.
- --dry-run: report planned actions without building or installing.
- --offline: prohibit network/package-manager access; a missing QBE must be
  provided as QBE_ARCHIVE=/path/to/qbe-1.3.tar.xz and match the pinned hash.
- --no-deps: require the complete toolchain to already be available.
- --update: update an existing manifest-tracked install only when the source
  version is newer.
- --force: repair/reinstall the same version or downgrade; it does not bypass
  path safety or invalid-manifest checks.
- --verbose: enable Bash command tracing.
- --configure-path: add the install prefix's `bin` directory to the current
  user's supported shell profile; the default leaves profiles untouched.

PATH configuration is opt-in. Pass `--configure-path` to append a marked,
idempotent Vitte block to the detected user's Bash, Zsh, sh, or Fish profile.
The block adds `<prefix>/bin`; its location is recorded in the install manifest
and removed during uninstall. The default install does not modify shell
profiles. When installed non-interactively as root, the target user's home and
shell must be selected correctly by the environment.

## macOS Installer package

Build a standard macOS Installer package for the current Mac architecture:

    installer/macos/pkg/build.sh

Build the complete release kit (installer package, universal graphical
uninstaller, command-line uninstaller, ZIP, compressed DMG, and checksums):

    installer/macos/build-kit.sh

The kit is written to `dist/macos/Vitte-<version>-macOS-<arch>/` with sibling
`.zip`, `.dmg`, and release `.SHA256SUMS` files. Use `--output-dir DIR` to
select another destination. `--skip-tests` is an explicit packaging-only path:
it still builds all tools, runs the Core and standard-library smoke suites,
and verifies the staged installation, but does not claim the full repository
suite passed. Empty `.vitl` placeholders are omitted from installed payloads.
The current source test suite still has missing buffered IO facade procedures,
so this option is required to build a kit from this checkout.

`installer/macos/package.sh` remains available as the compatibility entry
point; both commands call the same native package builder.

The package is written to `pkg/Vitte-Core-<version>-macOS-<arch>.pkg` by
default. It builds and verifies the compiler, then creates a guided Installer
package with welcome, license, prerequisite, and completion pages. It installs
under `/usr/local`, includes the compiler, standard library, examples,
documentation, the `COPYING` and `LICENSE` texts, and a checksum-aware
uninstaller, and does not change shell
configuration. Before installing, it checks the existing manifest and refuses
to overwrite modified or unowned files. QBE and Apple Command Line Tools remain
external requirements.

The package includes a native `Uninstall Vitte.app` under
`/usr/local/share/vitte/`. Its postinstall script creates
`/Applications/Uninstall Vitte.app` as a symlink only when the destination is
free; an existing app or unrelated symlink is preserved. The app scans the
current user's conventional Vitte prefixes, displays the selected version and
manifest file count, confirms removal, and invokes the manifest-aware
uninstaller. It can request administrator authorization for `/usr/local` and
`/opt`. The bundle is compiled for arm64 and x86_64 with a macOS 11 minimum
target. It was cross-compiled on Apple Silicon, but has not been launched on an
Intel Mac or visually checked in both macOS appearances. It removes one
manifest-tracked install at a time; it does not comprehensively inventory or
clean legacy installs, editor extensions/preferences, package receipts,
caches, logs, associations or external PATH changes. The package does not yet
provide editor component selection or install integrations into editor-owned
user directories. On this macOS 26 build host, `pkgbuild` includes AppleDouble
payload records for the OS-added `com.apple.provenance` extended attribute even
after ordinary `._*` sidecar files are removed from the staged tree; the
records are native package metadata, not Vitte source files.

To prepare a package for external distribution, provide a Developer ID
Application identity to sign `vittec` and a Developer ID Installer identity to
sign the package. A saved `notarytool` profile enables notarization and ticket
stapling:

    installer/macos/package.sh \
      --code-signing-identity "Developer ID Application: Example (TEAMID)" \
      --signing-identity "Developer ID Installer: Example (TEAMID)" \
      --notarize-profile vitte-notary

Without signing options, the script still creates a usable local package and
prints a warning that it is unsigned. The package targets the architecture of
the Mac that builds it. To remove an installed package, run
`sudo /usr/local/share/vitte/installer/macos/uninstall.sh --system --yes`.

## Verify

Run the independent check after installation:

    installer/macos/verify.sh --user
    installer/linux/verify.sh --prefix "$HOME/.local"

Verification checks manifest file hashes, compiler version, QBE target code
generation, core/module imports, native compilation, execution, runtime and
linking. A failure returns a nonzero status.

## Update

Use --update for a newer source version. The old manifest is read before
deployment. New files are staged and verified first. During deployment every
replaced file is backed up; a live verification failure restores the old files.
Obsolete files are removed only if their bytes still match the old manifest.
Modified obsolete files are preserved. Files colliding with unowned paths are
preserved unless --force was explicitly supplied.

## Uninstall

    installer/linux/uninstall.sh --user
    installer/macos/uninstall.sh --prefix "$HOME/Applications/Vitte"

Uninstall removes only regular files named in Vitte's manifest whose current
SHA-256 still matches. On Linux, it also removes the marked PATH block if the
installer created one. Modified files and symlinks are preserved; when modified
owned files remain, their manifest is retained so a later uninstall can retry.
It removes empty directories under the prefix, is safe to repeat, and never
removes a system QBE, compiler, package-manager packages, projects, or user
settings. A QBE binary compiled by the installer inside the Vitte prefix is
manifest-owned and is removed with Vitte.
--complete explicitly removes the current user's Vitte configuration/state
directories ($HOME/.config/vitte and $HOME/.local/state/vitte) if present. The
installer currently creates neither directory.

## Windows

    powershell -ExecutionPolicy Bypass -File installer/windows/dependencies.ps1
    powershell -File installer/windows/install.ps1 -Help
    powershell -File installer/windows/verify.ps1

These commands detect the host and report exit code 3 while native Windows
support is unavailable. `verify.ps1 -ManifestOnly` returns 0 only when an
existing install manifest and all its file checksums pass. They do not change
PowerShell's execution policy; -ExecutionPolicy Bypass above is an invocation-scoped
example, not an installer action. Use PowerShell 5.1 or 7. x86, AMD64 and ARM64
are detected. WinGet availability is reported, but packages are not installed
because that would not make the current POSIX driver/runtime native to Windows.

The PowerShell installer and uninstaller default to
%LOCALAPPDATA%\Programs\Vitte; `-System` selects %ProgramFiles%\Vitte and
`-Prefix` selects a custom absolute path. The uninstaller removes only
checksum-matching manifest-owned files and their now-empty parent directories;
unowned files and directories are preserved. `verify.ps1 -ManifestOnly` checks
manifest integrity, while full compiler verification returns code 3 because
this release has no native Windows compiler. The test matrix and pending GitHub
Actions jobs are documented in [`windows/README.md`](windows/README.md).

## Troubleshooting

- Missing Xcode tools: run xcode-select --install, then retry.
- Missing Linux compiler/binutils: run the platform dependency helper
  interactively, or install the corresponding build-tools group yourself.
- Missing QBE: keep network access enabled for the pinned upstream archive, or
  supply a local verified archive using QBE_ARCHIVE.
- --offline with missing non-QBE tools fails instead of contacting a package
  manager.
- Existing non-empty prefix without a Vitte manifest: select an empty prefix,
  inspect the files manually, or explicitly pass --force.
- Permission denied: use --user, or use an interactive system install. In
  CI, pre-authorize sudo -n before passing --yes.
- The source installer writes a transcript to `/tmp/vitte-install-*.log` by
  default. Set `VITTE_INSTALL_LOG=/path/to/install.log` to choose another file.
- An uninstaller warning means a file changed after installation; it is left
  for manual review.
- A Windows exit code of 3 means unsupported, not a transient dependency
  failure. WSL is not native Windows support.

## Tests

Run installer/tests/run.sh from any directory. It performs shell syntax and
CLI checks, and, when invoked with --integration, performs a full staged
install/verify/uninstall in a temporary prefix. Integration tests require the
same native build dependencies as the compiler and do not touch /usr/local.

Editor grammar consistency and tooling tests are separate:

    python3 editors/sync_grammar.py --check
    python3 editors/tests/check.py
    python3 editors/tests/test_tools.py
    npm --prefix editors/tree-sitter test

Installers currently ship editor integration files inside the Vitte prefix;
they do not automatically edit editor preferences or remove unrelated editor
state. Maintained adapters are listed in [`../editors/README.md`](../editors/README.md).
Other requested editors do not yet have maintained adapters. Windows
PowerShell, NSIS and WiX tests require Windows and were not executed on this
macOS host. Windows native compilation remains unsupported by the current
POSIX compiler driver/backend.

