---
title: Vitte via MacPorts
description: Install the current MacPorts overlay and understand the LLVM candidate status.
permalink: /installation/macports/
section: Installation & Package Managers
section_url: /installation/
---

# Vitte via MacPorts

## Published overlay source

The [Vitte MacPorts overlay](https://github.com/vitte-lang/macports-vitte)
is maintained by the Vitte project but is not part of the official
`macports-ports` catalogue. Its public `main` Portfile pins the QBE-based
`1.0_12.2026_3` compiler. It builds for the host architecture and does not
produce a Universal 2 binary.

Install MacPorts from the [official MacPorts download page](https://www.macports.org/install.php),
then add the overlay as a local source:

```sh
sudo port selfupdate
git clone https://github.com/vitte-lang/macports-vitte.git
cd macports-vitte
portindex
./scripts/setup.sh
sudo ./scripts/setup.sh --apply
port search vitte
port info vitte
sudo port install vitte
vitte --version
vitte doctor
```

The setup script adds the checkout as a local `[nosync]` source ahead of the
default sources. `port selfupdate` does not update that Git checkout. To update
the overlay, follow its documented Git update procedure, regenerate the index,
and then run `sudo port upgrade vitte`. Remove Vitte with
`sudo port uninstall vitte`. The legacy `vitte-qbe` dependency may remain if
another installed port uses it.

## LLVM candidate status

A local Portfile candidate pins Vitte `2.1_01.2026`, replaces the QBE
dependency with MacPorts `llvm-23`, and requires LLVM 23.1.8 or newer. The
MacPorts port-index version recorded in the candidate audit is 23.1.6, below
that requirement, so the candidate cannot pass its own pre-build version
check there yet. It has not been validated or published. The public overlay's
QBE CI results do not validate the LLVM candidate.

For the current LLVM source checkout, see the
[source installation guide]({{ '/installation/' | relative_url }}). Check the
[overlay maintenance record](https://github.com/vitte-lang/macports-vitte/blob/main/docs/maintenance.md)
for current per-runner evidence and candidate blockers.
