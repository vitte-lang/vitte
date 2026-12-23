---
title: Vitte via APT
description: Current APT repository status, tested package targets, and safe next steps.
permalink: /installation/apt/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via APT

> **APT installation is not available yet.** The Vitte `.deb` packages and a
> temporary signed repository pass CI, but no public APT archive has been
> published. GitHub Pages deployment and the production archive-signing key
> and independently published fingerprint are not configured. Do not add a
> guessed source or trust the temporary CI key.

The source packaging is maintained in
[vitte-lang/apt-vitte](https://github.com/vitte-lang/apt-vitte). Its public
README and deployment guide remain the source of truth for publication status.
The planned default endpoint is
`https://vitte-lang.github.io/apt-vitte`; `https://apt.vitte-lang.org` is an
optional custom domain and currently does not resolve.

## CI-tested systems and architectures

The packaging workflow builds native `amd64` and `arm64` packages. Its clean
container lifecycle matrix currently covers:

- Debian 12 and Debian 13 on amd64 and arm64.
- Ubuntu 22.04, 24.04, and 26.04 on amd64 and arm64.
- Kali rolling on amd64 and arm64.
- Linux Mint 22.1 on amd64.

These are package CI targets, not a claim that a public repository or package
is currently installable. The package repository makes no i386 or ARM32
compatibility claim. In the latest successful CI run, native package builds,
temporary signature validation, and all listed clean-container lifecycle jobs
passed.

The intended package name is `vitte`. The current `main` source version being
packaged is `1.0_12.2026_3`. The only upstream release is the published
prerelease tag `Experimental_Version`, whose embedded `VERSION` is
`1.0_12.2026`; it can only be published to the `testing` suite. No stable
release or public APT package is available.

## Why installation commands are withheld

APT needs a reachable repository, the production archive key and its
independently published fingerprint, and a Deb822 source configured with
`Signed-By`. Those production artifacts are not available yet. The repository's
CI-generated signing key is ephemeral and must not be used by users.

Consequently, do not run `sudo apt install vitte` expecting it to work, and do
not use `apt-key`, `trusted=yes`, `allow-unauthenticated`, or disabled
signature checks. After publication, the APT repository will provide a
bootstrap script that requires the independently verified full fingerprint,
checks the downloaded key, detects `amd64` or `arm64`, configures a Deb822
source with `Signed-By`, and confirms that APT has an installable candidate.
Do not run it until the stable endpoint and production fingerprint are
announced.

## Check repository availability

These read-only checks can be used after maintainers announce publication:

```sh
curl --fail --show-error --head https://vitte-lang.github.io/apt-vitte/dists/stable/InRelease
apt-cache policy vitte
```

Until the signed stable suite is live, a missing DNS/HTTPS endpoint and an
empty `apt-cache policy vitte` result are expected. Do not work around them by
disabling APT authentication.

## Planned package lifecycle

After the signed stable suite is published, use the repository's bootstrap
script with the fingerprint published separately on an official Vitte channel.
The script installs the `vitte-archive-keyring` package and configures a Deb822
source restricted with `Signed-By`. The package lifecycle will then be
`apt update`, `apt install vitte`, `apt upgrade vitte`, `apt remove vitte`, and
`apt purge vitte`. These commands are not an active installation recipe until
the signed stable repository is available.

See [APT repository status](https://github.com/vitte-lang/apt-vitte#current-status),
[deployment prerequisites](https://github.com/vitte-lang/apt-vitte/blob/main/DEPLOYMENT.md),
and [key handling](https://github.com/vitte-lang/apt-vitte/blob/main/SECURITY.md).
