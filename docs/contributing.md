---
title: Contributing
description: Build, test, document, and propose changes to the Vitte compiler repository.
permalink: /contributing/
section: Project
section_url: /about/
---

# Contributing

Vitte is developed in the public [`vitte-lang/vitte` repository](https://github.com/vitte-lang/vitte). The root [`CONTRIBUTING.md`](https://github.com/vitte-lang/vitte/blob/main/CONTRIBUTING.md) is the contributor workflow source; this page adds the website's package-manual generation and release-evidence notes.

## Prepare a compiler change

Install LLVM 23.1.8 or newer and a host C toolchain, choose the platform configuration, build, and run the focused LLVM test suite:

```sh
cp configs/macos.mk config.mk
make LLVM_CONFIG=/path/to/llvm-config .bin/vittec
make llvm-native-check
```

Use `configs/linux.mk` on Linux. `make check` writes per-suite reports under `.cache/test-reports/` and continues after suite failures. Report the exact exit status and failing suite; the current checkout does not have a clean full `make check` result.

## Validate source packages

Package modules are `.vitl` files. Run the package manager's check and tests for the package under change, then record the compiler version and platform. In this checkout, Core passes 24/24 modules and its package test, IO passes 20/20 modules and two package tests, and Math passes 53/53 modules and its package test on macOS ARM64. The official registry lists signed source releases for Core `1.0.0`, IO `0.1.0`, and Math `0.1.0`; IO and Math leave platform and architecture declarations empty, so the recorded macOS result must not be generalized to other targets.

## Keep documentation synchronized

Run the site manual generator and its drift check:

```sh
python3 scripts/generate_site_docs.py
python3 scripts/generate_site_docs.py --check
```

It copies Core, IO, and Math manuals byte-for-byte into `docs/packages/`, derives package/module information from their manifests, and creates the symbol-search index. Site prose must continue to distinguish declared grammar, compiler-tested behavior, registry availability, and platform evidence.

## Propose a change

For code defects or proposals, open an issue or pull request in the repository. Include a small source file, exact command, compiler version, host/target, expected result, observed result, and relevant test output. Do not describe a grammar keyword or target mapping as implemented support without a working test through the relevant pipeline.
