---
title: About Vitte
description: The Vitte language, compiler, runtime, and current implementation status.
permalink: /about/
section: Project
section_url: /
---

# About Vitte

Vitte is a systems-oriented native language project. This repository contains
the language compiler, hosted C runtime, standard library sources, package
tooling, tests, installation scripts, and editor integrations. The language and
the surrounding tools are evolving together, so this site states implementation
gaps where evidence is incomplete.

## Compiler implementation

The compiler frontend and semantic analysis are written in C. Native code
generation uses LLVM through its C API; LLVM is the only supported native
backend. The CLI driver uses a host C compiler and system linker to build
programs with the Vitte runtime.

The LLVM lowering currently supports a limited scalar and control-flow slice.
Aggregates, pointers, globals, loops, and parts of the runtime are not fully
lowered. A successful frontend check therefore does not guarantee that every
valid Vitte program can be built natively.

## Language

Vitte uses significant indentation with four spaces per increased block level.
Its grammar, type system, and semantics remain independent of LLVM. Backend
limitations are reported as compiler diagnostics rather than changing the
language rules.

## Build evidence

Build and test results are specific to their compiler version, LLVM version,
host, runtime, and exercised source features. The [compatibility matrix]({{
'/compatibility/' | relative_url }}) separates LLVM backend availability,
artifact generation, linking, execution, and installer status.
