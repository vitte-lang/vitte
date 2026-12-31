---
title: Getting started
description: Install the available Vitte build, compile a first program, and understand the source layout.
permalink: /getting-started/
section: Learn
section_url: /getting-started/
---

# Getting started

This guide records the available compiler artifacts and takes you from a source checkout to a checked and running `.vit` program. Native execution requires LLVM 23.1.8 or newer and a host C toolchain. The LLVM backend currently supports only a subset of Vitte.

## 1. Choose an installation route

The public GitHub release page currently exposes the older `Experimental_Version` pre-release, whose macOS ARM64 installer predates the LLVM backend. The separate APT repository lists an older compiler package, but its package README says the binary bundles QBE 1.3. Neither artifact is the LLVM-only compiler documented by this source checkout. Build from source using the [installation instructions]({{ '/installation/' | relative_url }}) and inspect the [compatibility matrix]({{ '/compatibility/' | relative_url }}) before treating a host or target as supported.

The [Downloads]({{ '/downloads/' | relative_url }}) page records the historical macOS artifact and its SHA-256; that installer predates the LLVM backend and is not current installation guidance. Compiler packages and Vitte library packages are separate artifacts.

## 2. Check the installation

```sh
vitte --version
vitte doctor
```

`doctor` checks the compiler, local LLVM toolchain, C compiler, runtime, package roots, and a temporary compile/run. A successful result describes the host where it ran; it does not certify another operating system or architecture.

## 3. Create and run a program

Create `hello.vit`:

```vit
proc main()
    println("Hello from Vitte.")
```

Then:

```sh
vitte check hello.vit
vitte run hello.vit
```

The first command performs compiler checks without linking a native program. The second builds a temporary executable and runs it. Use `vitte build hello.vit -o hello` to retain an executable at a named output path.

## 4. Start a project

The current driver can scaffold a project directory:

```sh
vitte new hello
cd hello
vitte check
vitte build
vitte run
```

Project commands read the `vitte.toml` manifest. The single-file commands also work without a project manifest. `vitte check --all` checks discovered project sources; `vitte test` uses the repository test runner and is intended for a source checkout.

## 5. Find the next topic

Start with the [course catalogue]({{ '/courses/' | relative_url }}). Its HTML lessons are grouped into beginner, intermediate, and advanced sequences, save completion locally, and include exercises and compiler-checked examples. The compact [beginner guide]({{ '/guide/beginner/' | relative_url }}), [intermediate guide]({{ '/guide/intermediate/' | relative_url }}), and [advanced guide]({{ '/guide/advanced/' | relative_url }}) remain useful as quick summaries. Keep the [grammar specification]({{ '/language/grammar/' | relative_url }}) nearby when a particular form is unclear.
