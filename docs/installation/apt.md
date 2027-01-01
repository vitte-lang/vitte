---
title: Vitte via APT
description: Install the published Debian and Ubuntu package and understand its QBE backend status.
permalink: /installation/apt/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via APT

## Published stable package

The signed [Vitte APT repository](https://github.com/vitte-lang/apt-vitte)
publishes Debian package `1.0+202612.4-1`, built from the QBE-based source
snapshot `1.0_12.2026_4`. The repository currently targets Debian and Ubuntu
on `amd64` and `arm64`. It is a real installation path for that stable QBE
compiler; it does not install the current LLVM source candidate `2.1_01.2026`.

Install from the official Vitte bootstrap script:

```sh
curl -fsSL https://vitte-lang.org/install.sh | sudo bash
vitte --version
```

The bootstrap configures the signed repository, verifies the archive key
fingerprint `8C7F22510A9D1D6CE6CA3E986BEE4D8922E6CA47`, installs the keyring and
compiler packages, and checks that APT has a candidate. It uses `Signed-By`;
it does not turn off APT signature checks. If you prefer to inspect the
bootstrap before running it, download [`install.sh`](https://vitte-lang.org/install.sh)
and [`install-apt-repository.sh`](https://github.com/vitte-lang/apt-vitte/blob/main/scripts/install-apt-repository.sh)
first.

To update after a repository release:

```sh
sudo apt update
sudo apt install --only-upgrade vitte
```

For package history, source builds, architecture evidence, and repository
signing details, see the [APT repository README](https://github.com/vitte-lang/apt-vitte#readme).

## LLVM candidate status

The compiler checkout currently identifies itself as `2.1_01.2026` and uses
LLVM. The APT repository has a separate unpublished candidate configuration
for that source, but it is not the signed stable package above. Do not select
a `testing` or `nightly` suite for this candidate unless the APT project has
published and documented it. A package version or a local `.deb` alone is not
evidence of a public, verified installation channel.

The `2.1_01.2026` candidate needs LLVM 23.1.8 or newer at build time and a
matching shared LLVM runtime when the compiler starts. Ordinary native
programs produced by Vitte do not load LLVM. The current published APT package
uses QBE instead. Follow the [source installation guide]({{ '/installation/' | relative_url }})
if you need to build the LLVM checkout locally.

## Package scope

APT installs the compiler driver, compiler, runtime support, package-manager
helpers, manuals, and license notices. Core, IO, Math, JSON, editor programs,
and editor extensions remain separate packages or projects. APT does not
claim compatibility with i386 or 32-bit ARM.
