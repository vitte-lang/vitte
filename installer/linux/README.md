# Linux release packaging

Version identity comes from `VERSION`. LLVM is selected separately by the
existing installer via `LLVM_CONFIG` and `scripts/llvm_toolchain.py`
(minimum 23.1.8). Artifacts default to `out/<VERSION>/linux/<architecture>/`.
Native package versions translate `2.1_01.2026` to `2.1.1.2026`.

## Native builds

Run on a matching Linux host or VM with the project build dependencies and
LLVM installed. The existing installer currently accepts x86_64, aarch64 and
riscv64. A matching host does not guarantee that the selected distribution
provides LLVM 23.1.8. No cross-built binary is presented as a native build.

```sh
export LLVM_CONFIG=/path/to/llvm-config
python3 installer/linux/build.py --list
python3 installer/linux/build.py --format tar.gz --format tar.xz
```

The build runs the project test suite and the staged installation verifier.
Use `--skip-full-tests` only for development. It still runs the native LLVM
smoke check and staged verifier. The build log is written beside the outputs.
Use a fresh `--output` directory for another run. No system installation is
performed during staging.

Native formats require their distribution's packaging tools and explicit
runtime dependencies. Determine dependency names from the built binaries
and the target distribution, including LLVM libraries when dynamically
linked, the C toolchain and Python required by the CLI. For example, on a
Debian-family host, after verifying the dependency list:

```sh
python3 installer/linux/build.py --format deb \\
  --dependency python3 --dependency gcc --dependency binutils \\
  --dependency '<actual LLVM runtime package>' --output out/$(cat VERSION)/linux/deb-run
```

The placeholder must be replaced with a real package name. Verify additional
shared-library dependencies with the distribution's package tools. RPM, Arch
and Alpine use `rpmbuild`, `makepkg` and `abuild` respectively. Arch and
Alpine packaging must run as a non-root user. Alpine requires a musl-native
build. Native package architecture is checked against the host package
manager. Each package installs under `/opt/vitte`. Portable archives include
the existing transactional installer; extract and run its `install.sh` as
root on the matching system. The native package manager owns native package
files, so remove them with that manager.

## Architecture scope

The package mapping is a candidate mapping, not a certification of a
particular distribution release. Debian-family, Fedora-family, Arch-family
and Alpine mappings are limited in `package.py`. A package is rejected when
no mapping exists. Raspberry Pi OS ARMv6 and Debian ARM hard-float have
different CPU baselines. Do not relabel an ARMv6 binary as Debian armhf.
Likewise, an x86 ELF header alone cannot establish an i386/i686 CPU baseline.
The existing native installer does not yet validate these legacy targets.
For ARM hard-float packaging specify `--abi hard-float`; for Debian i386
specify `--abi i686` only after verifying the actual baseline.

Ubuntu, Mint and Zorin use the Debian packaging path when their native tools
and architecture are available. RHEL, Rocky and AlmaLinux use the RPM path
on their supported targets. Manjaro uses the Arch path. Gentoo and Nix use
source recipes below. Void, Slackware and other unmapped distributions can
use a matching portable archive. NixOS should use the Nix recipe. No native
package is asserted tested for these distributions.

## LLVM object probes

```sh
python3 installer/linux/probe.py --compiler .bin/vittec \\
  --output out/$(cat VERSION)/linux/reports/llvm-object-probe.json
```

This tests object emission only. It does not test linking, Linux ABI
correctness, execution, installation, or distribution support. In particular,
the frontend currently rejects several 32-bit pointer targets when built
with 64-bit pointers. CPU baselines and float ABI need separate checks on
real targets. Run the full suite, install, compile and execute a program,
and uninstall in a disposable native VM for every release target.

## Gentoo and Nix

Create a source snapshot with the correct top-level directory and host the
exact archive at a URL you control. A Git archive includes committed files
only. Review and commit intended changes before creating a release archive.

```sh
version=$(cat VERSION)
git archive --prefix="vitte-$version/" HEAD | xz > "vitte-$version.tar.xz"
python3 installer/linux/recipes.py --archive "vitte-$version.tar.xz" \\
  --source-url "https://YOUR-HOST/vitte-$version.tar.xz"
```

The generator emits checksummed Gentoo and Nix recipes. Gentoo keywords are
empty pending native validation. The overlay contains the Vitte license.
The Nix recipe requires LLVM 23.1.8 or newer in the selected LLVM 23 package
set. Generate and review `flake.lock`, then build and test each system before
publishing. The generator does not upload the archive.

## Validation

```sh
python3 -m unittest discover -s installer/tests -p 'test_linux*.py' -v
bash -n installer/common/install.sh
```

Unit tests use synthetic ELF fixtures. They validate packaging logic and
archive contents, and cannot certify real native installation.
