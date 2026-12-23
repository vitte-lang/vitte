---
title: Vitte via MacPorts
description: Install and maintain Vitte using the project-maintained MacPorts overlay.
permalink: /installation/macports/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via MacPorts

The [Vitte MacPorts overlay](https://github.com/vitte-lang/macports-vitte) is
maintained by the Vitte project and is not part of the official
`macports-ports` catalogue. It builds Vitte from a pinned upstream source
snapshot and provides the QBE backend as a separate port.

## Requirements and supported hosts

- A native MacPorts installation on macOS, plus Apple's Command Line Tools.
- Git and Python 3 to maintain the overlay checkout.
- Native Apple Silicon (`arm64`) or Intel (`x86_64`). The port does not build
  Universal 2 binaries or claim support for other architectures.
- MacPorts dependencies: `vitte-qbe`, Python 3.13, and OpenSSL. Native Vitte
  programs also use the host C compiler, assembler, and linker.

The Portfile pins compiler source version `1.0_12.2026_3` at commit
`5aef2301e69faefe4c10c630d25e0092db7232e2`. The current CI run passed the
native install and compiler checks on macOS 15 ARM64 and Intel runners; this
does not validate other macOS releases.

## Add the overlay and install

Install MacPorts from its [official download page](https://www.macports.org/install.php),
then clone and index the overlay:

```sh
sudo port selfupdate
git clone https://github.com/vitte-lang/macports-vitte.git
cd macports-vitte
portindex
./scripts/setup.sh
sudo ./scripts/setup.sh --apply
port search vitte
port info vitte
```

The setup script adds the local checkout as a `[nosync]` `file://` source ahead
of the default MacPorts sources. Review its preview before applying it. For a
nonstandard MacPorts prefix, pass `--prefix /absolute/path` to both setup
commands.

Install and verify:

```sh
sudo port install vitte
vitte --version
vittec -v
vitte doctor
```

The overlay installs the compiler, CLI, package-manager helpers, runtime
sources, manuals, and shell completions. It does not install Core, IO, Math,
JSON, or editor integrations; language packages are managed separately per
project.

## Update and uninstall

The overlay uses a local Git checkout, so `port selfupdate` does not update
that checkout. Update its clean `main` branch and regenerate the index before
upgrading the port:

```sh
cd macports-vitte
./scripts/update.sh
sudo port upgrade vitte
```

Remove Vitte with:

```sh
sudo port uninstall vitte
```

MacPorts may retain dependencies that other ports still need. After removing
dependent ports, `sudo port uninstall vitte-qbe` removes the separate QBE
dependency if it is no longer needed. Project files, packages, and registry
caches are not removed by uninstalling the port.

## Troubleshooting

- If `port search vitte` cannot find the port, confirm the overlay setup
  completed, then run `portindex` inside the cloned repository and repeat the
  setup preview.
- If Python is not selected, use
  `sudo port select --set python3 python313`; the port does not change the
  user's existing Python selection automatically.
- If `vitte doctor` reports missing QBE or a C toolchain, check that the
  dependency is installed and that Apple's Command Line Tools are selected.
- `./scripts/update.sh` requires a clean `main` branch and uses
  `git pull --ff-only`; preserve local edits before updating.

See the overlay's [README](https://github.com/vitte-lang/macports-vitte) and
[maintenance guide](https://github.com/vitte-lang/macports-vitte/blob/main/docs/maintenance.md)
for current procedures and validation evidence.
