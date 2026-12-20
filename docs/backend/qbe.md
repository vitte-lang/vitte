---
title: QBE backend
description: QBE intermediate language generation, target mappings, and native toolchain requirements.
permalink: /backend/qbe/
section: Implementation
section_url: /compiler/
---

# QBE backend

Vitte lowers accepted source constructs to QBE's low-level intermediate language. QBE then produces assembly for a selected target family. A host assembler, C compiler, and linker complete native executable construction. The backend is not LLVM and does not emit a Vitte bytecode format.

## Target names and operating-system support

The local QBE tool can expose names including `amd64_sysv`, `amd64_apple`, `amd64_win`, `arm64`, `arm64_apple`, and `rv64`. Vitte's driver maps some host and target triples to those backend names. Such mapping is only one part of a toolchain; it does not certify the operating system, ABI, runtime, assembler, or linker.

The driver recognizes host mappings for Linux, macOS, FreeBSD, NetBSD, OpenBSD, and DragonFly on listed architectures. The explicit `--target` flow is validated only for Darwin targets launched from Apple Silicon macOS. Other mappings are not represented as fully supported cross-compilation targets. Windows PE/COFF is not a supported complete Vitte target in this checkout.

## Intermediate output

Use `vitte emit-ir` to emit the QBE-level representation for inspection. QBE IL is a backend artifact rather than a stable source-language or package interface. Its shape may change as compiler lowering evolves.

## Native pipeline

The driver must select a QBE output mode, produce assembly, and invoke host tools with matching target assumptions. On macOS, the driver handles QBE section directives for Mach-O. POSIX platform configurations use ELF-oriented output. A target override such as `VITTE_QBE_TARGET` does not configure a complete sysroot, compiler, assembler, runtime, or linker.

## Portability evidence

macOS ARM64 is the primary tested host. macOS x86_64 has been cross-built and smoke-run under Rosetta. Linux AArch64 has package-installer and test evidence in containers, while current Linux x86_64 native evidence is incomplete. Linux RISC-V 64 has a mapped target and local assembly emission but no native install/runtime/linker validation. See [Compatibility]({{ '/compatibility/' | relative_url }}) for statuses and evidence.
