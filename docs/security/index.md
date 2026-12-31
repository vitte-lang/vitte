---
title: Compiler and generated-code security
description: Memory ownership, LLVM undefined behavior, executable hardening, and sanitizer boundaries.
permalink: /security/
section: Implementation
section_url: /compiler/
---

# Security

Security claims are tied to the source contract and the tested target
toolchain. The compiler does not claim that arbitrary pointer use is safe, and
LLVM target availability does not establish an executable hardening feature.

## Source and runtime memory

The hosted runtime uses explicit C allocation ownership; it has no mandatory
garbage collector or borrow checker. Raw pointer lifetimes and address
validity remain caller responsibilities. Consult the [memory language guide]({{
  '/language/memory/' | relative_url }}) and [runtime ABI]({{
  '/runtime/' | relative_url }}).

## LLVM semantic promises

The current backend does not add `nsw`, `nuw`, `inbounds` GEP, fast-math, or
aliasing attributes as assumptions. The safety guide describes signed
overflow, division, shifts, poison, `undef`, and invalid memory behavior for
the currently lowered operations: [Generated-code safety]({{
  '/backend/llvm/safety/' | relative_url }}).

## Native hardening and sanitizers

PIE, RELRO, non-executable stack, stack protection, fortification, CFI, CET,
and ARM branch protection depend on the target compiler, linker, OS, and
hardware. See [hardening availability]({{
  '/backend/llvm/hardening/' | relative_url }}). Sanitizers distinguish
`vittec` instrumentation from generated-program instrumentation. A sanitizer
runtime startup probe is not proof that all dependent libraries are
instrumented; see [sanitizers]({{ '/backend/llvm/sanitizers/' | relative_url }}).

The hosted sanitizer CI currently covers AddressSanitizer, UBSan, LeakSanitizer,
and ThreadSanitizer on Linux. MemorySanitizer needs an instrumented LLVM and is
not treated as a meaningful hosted compiler run with ordinary system LLVM
packages.
