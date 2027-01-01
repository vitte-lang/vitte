# Vitte installer validation — 2.1_01.2026

This is validation evidence, not a platform-support announcement. No public signed package repository was created.

## New Linux source-installer evidence

| Target | Environment | Result | Limits |
| --- | --- | --- | --- |
| amd64/x86_64 | Ubuntu 22.04 Docker, emulated on the ARM64 host; LLVM 23.1.9 | Installer, staged/live verification, `llvm-native-check`, installed compiler version, compile/run, and uninstall passed. | Full project tests were skipped. This is not native amd64-host or package-format validation. |
| arm64/aarch64 | Ubuntu 22.04 ARM64 Docker on the ARM64 host; LLVM 23.1.9 | Installer, staged/live verification, `llvm-native-check`, installed compiler version, compile/run, and uninstall passed. | Full project tests were skipped. This does not qualify other architectures or package formats. |

The installer unit suite passed 23 checks on macOS ARM64. The previous full integration suite remains 21/22; its outstanding failure is the local Core changelog state, which was preserved.

## Fixes made during Linux validation

- Shared-library links now compile runtime C sources with `-fPIC` on non-Windows targets.
- Static archive creation checks that each candidate tool is executable before calling `posix_spawnp`, allowing fallback to system `ar` when `llvm-ar` is absent from `PATH`.
- An explicitly requested but unavailable link driver now produces the expected startup diagnostic before spawning.

## Still unvalidated or blocked

- Linux architectures beyond amd64 and arm64, including 32-bit x86, ARM variants, RISC-V, PowerPC, MIPS, SPARC, s390x, and LoongArch; musl and hard/soft-float combinations.
- Native FreeBSD build/install/remove, Poudriere, Ports review, and `pkg` signature verification.
- Native Intel macOS, MacPorts package install lifecycle, Windows-native validation, Solaris, and illumos.
- Runtime license inconsistency and public signing/repository setup.

See the [detailed installer validation report](../../../INSTALLER_VALIDATION_REPORT.md) for prior APT, Homebrew, MacPorts, and FreeBSD evidence and release blockers.
