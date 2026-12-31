# Vitte Core

Vitte Core is the foundational source package for the Vitte language. It
contains the standard library modules for primitive types, numeric operations,
memory, allocators, pointers, collections, algorithms, and result handling.

The package is distributed as portable `.vitl` sources. No precompiled object
files are required: the compiler resolves imported modules and compiles them
with the consuming program. The package also includes `documentation.txt`,
which is the exhaustive module and symbol reference.

The package is licensed under GPL-3.0-only. The license text is included in
`COPYING`.

## Compatibility

The first package release targets Vitte compiler version `1.0_12.2026`. The
package contains no platform-specific binary artifact. Its tested release gate
is currently macOS AArch64; other compiler targets must pass the package test
workflow before they are listed as supported.

## Validation

From this directory, run:

    vitte package check
    vitte package test
    vitte package build

Frontend package checks import every Core module. Runtime coverage is provided
separately by the C runtime suite and Vitte integration examples. The current
LLVM backend does not yet lower Vitte pointer values, so pointer, allocation,
memory, and atomic source APIs are not all executable through LLVM AOT. A
successful frontend check is not a native ABI check.
