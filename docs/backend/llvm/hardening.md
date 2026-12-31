---
title: Executable hardening
description: Supported executable hardening options and target-specific limits.
permalink: /backend/llvm/hardening/
section: Implementation
section_url: /compiler/
---

# Executable hardening

Hardening is a combination of LLVM code generation, the C compiler used for
the hosted runtime, the linker, the target operating system, and the target
libc. An option being accepted by one component does not prove that the final
executable has the requested property. Vitte exposes the subset it can apply
to the generated code and reports target/linker constraints for the rest.

## Available options

| Protection | Vitte option | Current effect | Constraint |
| --- | --- | --- | --- |
| PIE | `--pie` / `--no-pie` | Selects executable mode in the target driver; PIE also selects PIC relocation for generated LLVM code unless overridden. | Executable only. Windows and WebAssembly are rejected. Apple ARM64 cannot request non-PIE. |
| Stack protector | `--stack-protector=strong` / `all` | Adds LLVM `sspstrong` / `sspreq` to generated function definitions and passes the matching `-fstack-protector-*` option to the C compiler for runtime and C link-file sources. | Requires an LLVM target and C compiler/linker runtime that implement the selected guard ABI. |
| RELRO | `--relro=partial` / `full` | Requests ELF `-z relro`; full also requests `-z now`. | ELF links only. The selected linker and dynamic loader must honor the options. Linker defaults remain in effect when omitted. |
| NX stack | `--nx-stack` | Requests ELF `-z noexecstack`. | ELF links only. It applies to the process stack segment, not executable mappings created elsewhere. |
| Fortification | `--fortify=2` | Adds `-O2 -D_FORTIFY_SOURCE=2` to C translation units compiled by the target driver, including the hosted runtime. | ELF C toolchains and libc headers only. It does not instrument LLVM-generated Vitte accesses; unsupported headers/toolchains may reject or ignore the macro. |
| Symbol protection | Existing lowering | Unexported Vitte functions and globals use LLVM internal linkage. `-e NAME` selects a C-visible procedure. | There is no symbol version-script or whole-library visibility policy. Runtime and user C symbols follow the C toolchain/linker. |

Examples:

```sh
vittec build main.vit --emit=exe --pie \
  --stack-protector=strong --relro=full --nx-stack --fortify=2 \
  -o build/main

vittec main.vit --stack-protector=all --emit=llvm-ir -o build/main.ll
```

The second command records the LLVM stack-protector requirement in IR; a later
consumer must use a target backend and runtime that implement it. Fortify is
limited to C sources compiled as part of a link invocation. It has no effect
on standalone LLVM IR, bitcode, assembly, or object output.

## Not exposed as supported

Vitte currently does not offer a CFI, CET, or ARM branch-protection switch.
CFI needs LTO type metadata and indirect-call instrumentation; the current
lowering has no indirect calls. CET and ARM branch protection need
architecture-specific LLVM attributes/module flags and matching ELF or Mach-O
notes. Passing only a C compiler flag would protect the C runtime but leave
generated Vitte functions outside that protection.

Sanitizer support is split between `vittec` and Vitte programs. See the
[sanitizer guide]({{ '/backend/llvm/sanitizers/' | relative_url }}) for the exact coverage and runtime checks.
Generated ASan and UBSan are not exposed because this LLVM C backend does not
yet instrument all generated operations for those sanitizers. TSan and Linux
MSan have verified LLVM instrumentation; LSan is enabled by the final link.

The target operating system can provide protections that Vitte does not
select directly. Darwin uses its Mach-O and process policies; Windows DEP,
CFG, and CET depend on executable metadata, SDK, loader, and system settings.
Those platform mechanisms are not implied by `--nx-stack`, which is ELF-only.

## Verification

`make llvm-hardening-check` checks LLVM stack-protector attributes, a linked
stack-protected workload, and either ELF hardening output or the expected
non-ELF rejection on the host. A successful link only shows that the selected
driver accepted the options. Inspect final ELF program headers and dynamic
tags with the platform's `readelf` or equivalent, and run the binary on the
target system before claiming a protection is active there.
