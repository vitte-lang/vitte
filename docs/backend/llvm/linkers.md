---
title: LLVM link drivers and linkers
description: Select LLD, GNU ld, gold, mold, or Apple ld and pass native link inputs safely.
permalink: /backend/llvm/linkers/
section: Implementation
section_url: /compiler/
---

# Link drivers and native linkers

`vittec` performs executable and shared-library links through a compiler
driver. The driver compiles the hosted C runtime and selects the platform
linker; Vitte passes each option as a separate process argument and does not
construct a shell command.

## Selection

The default is `--linker=auto`. It checks for the LLD executable used by the
target (`ld.lld`, `ld64.lld`, or `wasm-ld`) and asks the selected compiler
driver to use LLD when present. Otherwise, the compiler driver uses its
configured system linker. ThinLTO requires LLD. If LLD is unavailable for a
ThinLTO build, or an explicitly requested linker is missing, `vittec` reports
the required tool by name.

```sh
vittec build main.vit --linker=auto --emit=exe -o build/main
vittec build main.vit --linker=lld --emit=exe -o build/main-lld
vittec build main.vit --linker=gnu --emit=exe -o build/main-bfd
vittec build main.vit --linker=gold --emit=exe -o build/main-gold
vittec build main.vit --linker=mold --emit=exe -o build/main-mold
vittec build main.vit --linker=apple --emit=exe -o build/main-apple
```

`gnu` is GNU ld in BFD mode. These named choices are forwarded through the
compiler driver using its `-fuse-ld` option. They require a driver that supports
that option. Apple ld is selected through the macOS compiler driver and needs
the matching SDK. `--linker=PATH` remains available for selecting a compiler
driver such as `/opt/llvm/bin/clang`; when a driver path is given, automatic
LLD detection still applies. `VITTE_LINKER` provides the same selection when
the option is omitted. `VITTE_CC`, `CC`, and `CLANG` continue to select the
driver.

The `x86_64-pc-windows-msvc` triple can produce COFF objects. Linking a PE
executable or DLL is not implemented yet: it needs `clang-cl` or the MSVC
driver, a Windows SDK, and the MSVC CRT. `--linker=msvc` returns an explicit
unsupported diagnostic. `lld-link` availability by itself does not provide
those inputs.

## Libraries, paths, and executable options

Use `--link-file`, `-L`, and `-l` to add native objects/sources, library search
directories, and system or user libraries. These inputs follow generated
objects on the link command so static library order is retained. `-e NAME`
exports a Vitte procedure under its C symbol name. Static-library output uses
`LLVM_AR`, `AR`, `llvm-ar`, or `ar`; it does not perform a system link.

```sh
vittec build main.vit --emit=exe \
  --link-file native/helper.o -L "native libs" -l helper \
  -l m --rpath '$ORIGIN/../lib' --pie -o build/main

vittec build library.vit --emit=sharedlib -e public_api -o build/libvitte.so
```

`--rpath=DIR` adds a runtime search path for ELF and Mach-O outputs. It is
rejected for PE/COFF and WebAssembly targets. `--pie` and `--no-pie` apply only
to executable output; platform-specific support is reported by the selected
driver/linker. Shared-library output uses the platform's shared-library mode.
Stack protector, ELF RELRO/NX, and C runtime Fortify options are documented in
the [executable hardening guide]({{ '/backend/llvm/hardening/' | relative_url }}).
Generated-program sanitizer link flags and runtime requirements are described
in the [sanitizer guide]({{ '/backend/llvm/sanitizers/' | relative_url }}).

## Long link commands and safety

When a link has at least 1,024 arguments or needs at least 48 KiB of argument
text, `vittec` writes a private temporary response file and invokes the driver
with `@file`. It quotes each argument and removes the file after the child
process finishes. Temporary response files are created with restrictive
permissions on POSIX systems. The process call still uses `posix_spawn` or
`_spawnvp`; no user input is interpreted as shell syntax.

## Validation and limits

`make llvm-link-check` exercises automatic and explicit LLD selection, user
library paths, `-l m`, RPATH with a path containing spaces, PIE/no-PIE output,
response-file quoting with a long argument list, and a missing-driver error.
The observed end-to-end linker is LLVM/Clang/LLD 23.1.8 on macOS ARM64. GNU
ld, gold, and mold are discoverable and selectable through a compatible driver,
but have not been exercised in this worktree. Cross-link support and system
runtime compatibility remain separate from this linker selection layer; see
the [cross compilation guide]({{ '/backend/llvm/cross-compilation/' | relative_url }}).
