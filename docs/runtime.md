---
title: Hosted runtime
description: Runtime services, native linking requirements, and platform-specific limits.
permalink: /runtime/
section: Implementation
section_url: /compiler/
---

# Hosted runtime

Native Vitte programs link against a hosted C runtime in `rt/vitte.c` and `rt/vitte.h`. Descriptor I/O is separated into `rt/vitte_io.c`. The runtime supplies services used by generated programs and imported `.vitl` modules; it is not a garbage collector, virtual machine, or bare-metal startup layer.

## Runtime responsibilities

The checked-in implementation includes string and typed output, comparison and search helpers, filesystem metadata, process and clock calls, memory helpers, runtime failure reporting, raw descriptor I/O, and OS-level routines used by the source libraries. POSIX descriptor operations and pipes are implemented. The I/O C layer also contains a Windows CRT branch, but that branch has not been validated as a complete Windows Vitte toolchain.

## Linking

`vitte build` emits QBE output, assembles the target output, compiles or selects runtime objects, and links through the host C toolchain. `--cc PATH` selects a C compiler. `--link-file PATH` adds one C source or object file; `-L DIR` and `-l NAME` pass native library search inputs on validated host paths.

The runtime ABI is platform-specific. QBE target names alone do not prove that the runtime, assembler, linker, C ABI, and OS interfaces work together. Cross-compilation currently has a validated macOS ARM64 to macOS x86_64 path with smoke-level coverage.

## Memory and errors

The runtime allocator uses the host C allocation family. Vitte's explicit checked allocation APIs return status values and write owners through caller-provided pointers. Null checks cannot validate arbitrary addresses, allocation length, object lifetime, or ownership. Runtime failure paths can terminate a program; output instructions do not expose every native I/O error as a Vitte return value.

For native debugging, the hosted runtime writes a tab-delimited, percent-encoded `VITTE_RUNTIME_ERROR` record to standard error only when `VITTE_DEBUG_EVENTS=1`. The record carries a schema version, source path, one-based source line and column when available, a stable failure code, and a message. Direct calls to `vitte_assert` and `vitte_core_abort` have no source metadata, so their records do not provide a source location. The separately maintained experimental VS Code DAP adapter enables this setting for its debuggee and converts source-located records into DAP output events; this compiler change does not modify that adapter. Runtime failure paths still terminate or abort the program; the record does not make them resumable.

## Support boundary

Runtime C tests and package checks have been exercised on specific hosts listed in [Compatibility]({{ '/compatibility/' | relative_url }}). The latest notes record successful runtime testing on macOS ARM64 and Debian GNU/Linux AArch64 containers, while Linux QBE executable generation was not verified in the latest container run. Windows runtime code is unvalidated. Bare-metal startup and system-call runtimes are not implemented.
