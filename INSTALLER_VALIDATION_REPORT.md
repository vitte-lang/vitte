# Installer validation report

## Scope and verdict

This report covers the FreeBSD, APT, Homebrew, and MacPorts installer candidates for amd64/x86_64 and arm64/aarch64. The tested source snapshot is Vitte `2.1_01.2026`, commit `9c3ab876b095b710a59a7a247bed53c97434e56f`.

This is validation evidence, not a support announcement. No package was published, no public signed repository was created, and no FreeBSD `pkg` signature was produced or verified.

## Results

| Installer / target | Result | Evidence and limits |
| --- | --- | --- |
| APT / amd64 | Build, tests, local install, compile/run, and removal passed under Docker x86_64 emulation. | Ubuntu 22.04 `linux/amd64`; build metadata correctly records `nativeArchitectureBuild: false`. All 22 suites passed. This is not native amd64-host validation and did not test a signed APT repository. |
| APT / arm64 | Build, tests, local install, compile/run, and removal passed in a native ARM64 Docker environment. | Ubuntu 22.04; build metadata records `nativeArchitectureBuild: true`. All 22 suites passed. This did not test a signed APT repository. |
| Linux source installer / amd64 | Install, staged/live verification, compiler smoke, compile/run, and uninstall passed under Docker x86_64 emulation. | Ubuntu 22.04, LLVM 23.1.9, current working tree. The installer explicitly skipped the full project suite; `llvm-native-check` passed. This is not native amd64-host validation or package-format validation. |
| Linux source installer / arm64 | Install, staged/live verification, compiler smoke, compile/run, and uninstall passed in Docker ARM64. | Ubuntu 22.04, LLVM 23.1.9, current working tree on an ARM64 Docker host. The installer explicitly skipped the full project suite; `llvm-native-check` passed. This does not validate other Linux architectures or package formats. |
| Homebrew / macOS arm64 | The pinned source built natively, all 22 suites passed, and a smoke program printed `macos-arm64-vitte-ok`; the compiler was Mach-O arm64. Formula style passed. | LLVM 23.1.8, Python 3.14, and Homebrew OpenSSL 4 were used. The formula itself was not installed, upgraded, tested with `brew test`, or uninstalled, to avoid modifying the existing Homebrew installation and its older Vitte package. |
| Homebrew / macOS amd64 | Not validated. | No native Intel macOS runner or Intel Homebrew installation was available. Rosetta availability alone is not install-level amd64 evidence. |
| Homebrew / Linux amd64 and arm64 | Not validated. | The formula supports Linux, but no Linux Homebrew installation matrix was run. |
| MacPorts / arm64 | Setup-script regression tests passed; the pinned upstream archive checksums were verified. | MacPorts `port` and `portindex` are unavailable. No Portfile lint, build, destroot, install, execution, or uninstall was run. A native source build using Homebrew LLVM is not MacPorts package validation. |
| MacPorts / amd64 | Not validated. | No Intel macOS runner or MacPorts installation was available. |
| FreeBSD / amd64 and arm64 | Native package validation not run. | FreeBSD `pkg` and Poudriere are unavailable. The packaging repository's `make check` passed in Debian Docker, which validates scripts/static checks only—not FreeBSD builds, installs, execution, removal, Poudriere, or signatures. |

## APT artifacts

Both packages were built from the same immutable source commit with LLVM 23.1.9. The amd64 build used explicit Docker emulation; the arm64 build was native to the Docker host.

| Architecture | SHA-256 | Package |
| --- | --- | --- |
| amd64 (emulated) | `e274db1c02139a52a90e449e84ad0968e0af74e3e1731adfafd9a0f215b7084c` | [vitte_2.1+202601-1_amd64.deb](../apt-vitte/artifacts/validation-9c3/amd64/vitte_2.1+202601-1_amd64.deb) |
| arm64 (native Docker) | `8af83cd77ad33e62a97912cdae46224911b62ad21300cd255b5ecc9b8c9c9a85` | [vitte_2.1+202601-1_arm64.deb](../apt-vitte/artifacts/validation-9c3/arm64/vitte_2.1+202601-1_arm64.deb) |

Build commands:

```sh
../apt-vitte/scripts/docker-build-deb.sh \
  --source-ref 9c3ab876b095b710a59a7a247bed53c97434e56f \
  --source-repo ../vitte --arch amd64 --allow-emulation \
  --output ../apt-vitte/artifacts/validation-9c3/amd64

../apt-vitte/scripts/docker-build-deb.sh \
  --source-ref 9c3ab876b095b710a59a7a247bed53c97434e56f \
  --source-repo ../vitte --arch arm64 \
  --output ../apt-vitte/artifacts/validation-9c3/arm64
```

Lintian completed with two non-fatal warnings: the initial-upload changelog does not close bugs, and Standards-Version 4.7.4 is newer than the lintian database's 4.6.0.1 knowledge.

## Source and packaging checks

- Homebrew and MacPorts both pin the same 28,795,079-byte GitHub source archive. Verified SHA-256: `28183f85e61b3fd691542b8e3d8b5f1daa194949140f698d773a9a7596376c95`; verified RIPEMD-160: `5b46be8a5fd5ec60e56cf77bb133f63ceb65f2d1`.
- Homebrew `brew style` reported no offenses. The exact candidate formula was not validated through an isolated Homebrew install/audit; the installed tap formula is older, and the live install/upgrade/uninstall workflow was intentionally not run.
- MacPorts setup tests passed for source ordering, paths containing spaces, preservation of existing configuration, and idempotence.
- The APT Docker wrapper now passes the requested `--platform` to `docker build` as well as `docker pull` and `docker create`. This fixed the cross-architecture image selection needed for amd64 emulation on the ARM64 host; the amd64 build completed after the change.
- The Linux source-installer smoke exposed and fixed three LLVM driver portability issues: shared-library links now compile runtime C sources as PIC; archive-tool discovery skips missing executables before invoking `posix_spawnp` (glibc may otherwise report a missing tool as child exit 127); and a missing explicit link driver is diagnosed before spawning. The full `llvm-native-check` then passed in Ubuntu 22.04 Docker.
- The installer shell/unit suite passed 23 checks on macOS ARM64 after these changes. Both Linux Docker runs used `--skip-tests`; they do not supersede the separate 21/22 full integration-suite result, whose remaining failure is the local Core changelog state described in the session.

## Release blockers

1. **FreeBSD candidate is stale.** Its port still pins Vitte `1.0_12.2026_3`, source commit `36a0470df426c839be6ea84b3c3306a521e30b48`, and QBE. It is not the LLVM-backed `2.1_01.2026` candidate validated for APT and source-built on macOS arm64.
2. **Runtime licensing is unresolved.** `rt/vitte.c`, `rt/vitte_io.c`, and `rt/vitte.h` declare `GPL-3.0-only AND LicenseRef-VFPL-1.0`, while `rt/COPYING` contains GPL-3.0 text. The package metadata and port declarations do not resolve this discrepancy; obtain authoritative licensing clarification before distribution.
3. **FreeBSD Ports review is outstanding.** No Ports maintainer review, native FreeBSD matrix, Poudriere run, install/remove test, or `pkg` signing/verification was performed.
4. **Installer/repository signing is outstanding.** The APT checks used local unsigned `.deb` files; no public signed APT or FreeBSD package repository exists from this work.
5. **Intel/macOS and MacPorts package evidence is outstanding.** Homebrew amd64 and MacPorts build/install/uninstall checks require suitable native environments.

Do not announce support for any unvalidated platform/architecture combination or treat these local artifacts as release packages.
