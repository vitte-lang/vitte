---
title: Vitte via APT
description: Install Vitte from its signed APT repository on Debian and Ubuntu.
permalink: /installation/apt/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via APT

Install the signed Vitte APT repository and the compiler with the official
bootstrap script:

```sh
curl -fsSL https://vitte-lang.org/install.sh | sudo bash
```

The script supports Debian and Ubuntu on `amd64` and `arm64`. It verifies the
downloaded archive key against Vitte's published fingerprint, configures the
APT source with `Signed-By`, refreshes the APT package lists, installs the
keyring package and Vitte, then checks that APT has an installable candidate.

The archive-key fingerprint is
`8C7F22510A9D1D6CE6CA3E986BEE4D8922E6CA47`.

The source packaging is maintained in
[vitte-lang/apt-vitte](https://github.com/vitte-lang/apt-vitte). The signed
stable repository is hosted at
`https://vitte-lang.github.io/apt-vitte`.

## CI-tested systems and architectures

The packaging workflow builds native `amd64` and `arm64` packages. Its clean
container lifecycle matrix currently covers:

- Debian 12 and Debian 13 on amd64 and arm64.
- Ubuntu 22.04, 24.04, and 26.04 on amd64 and arm64.
- Kali rolling on amd64 and arm64.
- Linux Mint 22.1 on amd64.

The package repository makes no i386 or ARM32 compatibility claim. Native
package builds, signature validation, and clean-container lifecycle jobs are
covered by CI.

The current package is `vitte` version `1.0+202612.4-1`, built from Vitte
`1.0_12.2026_4`. It includes the fix for `vitte install` when the system
temporary directory and project directory are on different filesystems. The
installer uses the production archive key and refuses to continue if its
fingerprint does not match.

## Check repository availability

Check repository availability and the selected package version with:

```sh
curl --fail --show-error --head https://vitte-lang.github.io/apt-vitte/dists/stable/InRelease
apt-cache policy vitte
```

The repository is signed. Do not work around signature or transport failures
by disabling APT authentication.

## Install or update manually

If the signed repository is already configured, refresh APT's package lists
before installing or upgrading Vitte:

```sh
sudo apt update
apt-cache policy vitte
sudo apt install vitte
```

The current stable candidate is `1.0+202612.4-1`. The `apt-cache policy`
output should list that version under the Vitte repository. Run the same
`sudo apt update` before `sudo apt upgrade vitte` to pick up later releases.

## Troubleshooting a 404 for an older version

If `apt install vitte` tries to download an older version, such as
`1.0+202612.3-1`, and the URL returns `404 Not Found`, the local APT package
lists are stale. Refresh them and check the candidate again:

```sh
sudo apt update
apt-cache policy vitte
sudo apt install vitte
```

The notice that a Linux kernel package is no longer required is separate from
this download error. It does not prevent Vitte from installing; remove orphaned
packages with `sudo apt autoremove` only if you want to.

If `apt update` reports a signature, DNS, or repository error, fix that error
before installing. Do not disable signature verification or use `--allow-unauthenticated`.

## Upgrade and remove

The bootstrap script installs `vitte-archive-keyring` and configures a Deb822
source restricted with `Signed-By`. Remove Vitte with `sudo apt remove vitte`
or purge it with `sudo apt purge vitte`.

See [APT repository status](https://github.com/vitte-lang/apt-vitte#current-status),
[deployment prerequisites](https://github.com/vitte-lang/apt-vitte/blob/main/DEPLOYMENT.md),
and [key handling](https://github.com/vitte-lang/apt-vitte/blob/main/SECURITY.md).
