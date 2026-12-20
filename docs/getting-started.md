---
title: Getting started
description: Install the available Vitte build, compile a first program, and understand the source layout.
permalink: /getting-started/
section: Learn
section_url: /getting-started/
---

# Getting started

This guide takes you from the published compiler artifact or a source checkout to a checked and running `.vit` program. Native execution requires more than the Vitte compiler: the driver also needs a compatible QBE executable and a host C toolchain.

## 1. Choose an installation route

The release page currently exposes a single pre-release binary artifact for macOS ARM64. Other platform release assets are not published in the current GitHub release. On those systems, use the [source installation instructions]({{ '/installation/' | relative_url }}) and inspect the [compatibility matrix]({{ '/compatibility/' | relative_url }}) before treating a build as supported.

Download metadata and SHA-256 are listed on [Downloads]({{ '/downloads/' | relative_url }}). The published macOS package contains the native compiler toolchain installation; package releases are separate registry artifacts.

## 2. Check the installation

```sh
vitte --version
vitte doctor
```

`doctor` checks locally discoverable compiler, QBE, C compiler, runtime, package roots, and a temporary compile/run. A successful result describes the host where it ran; it does not certify another operating system or architecture.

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
