---
title: Intermediate guide
description: Work with fixed arrays, procedures, imports, module search paths, and package dependencies.
permalink: /guide/intermediate/
section: Learn
section_url: /getting-started/
---

# Intermediate guide

This guide combines procedures and values into small reusable programs. It also distinguishes a Vitte module import from a package-manager dependency.

## Fixed-size arrays

An array type includes a fixed length, written `[N]` after its element type. An array literal infers both its element type and its length. Indexing uses square brackets and the compiler emits bounds checks for fixed arrays.

```vit
proc total_three(values: i32[3]) -> i32
    mut total = 0
    for index in 0..3
        total += values[index]
    return total

proc main()
    const values = [3, 5, 8]
    println(total_three(values))
```

An empty array literal has no element type to infer and therefore requires an explicit type. Array values are passed and returned by value in the current implementation; large arrays can therefore have copying and stack costs that matter to a program.

## Procedure contracts

Parameter types are required. The return annotation is optional only for a procedure that returns `Unit`. Return statements for value-returning procedures use the declared result type.

```vit
proc clamp_low(value: i32, minimum: i32) -> i32
    if value < minimum
        return minimum
    return value

proc main()
    println(clamp_low(-4, 0))
```

The language currently has no generic procedures. A procedure parameter cannot stand for an arbitrary type. Use concrete types and explicit specialized procedures where the current package API provides them.

## Imports and modules

Library source files use the `.vitl` extension. Import a module with a directive such as `#import <core/boolean>`. Imported declarations are available by simple identifier in the importing source. The language does not provide qualified identifiers such as `core::boolean::name`, aliases, or an `export` visibility modifier.

The compiler resolves a direct module path or package directory using the source-relative search and the colon-separated roots in `VITTE_PATH`. The `vitte` driver adds its installed library root. A direct `vittec` invocation needs the search root set explicitly.

## Packages and project dependencies

The package manager resolves SemVer package releases into `.vitte/packages/` for the current project. `vitte.toml` records direct requirements and `vitte.lock` records selected versions and archive digests. The package manager does not compile dependencies into a separate prebuilt library; imported `.vitl` source is compiled with its consumer.

The current CLI accepts several packages in one atomic install command when each release exists in the selected registry:

```sh
vitte install core io math
```

That command succeeds only if every requested version is available and compatible in the selected registry. The local checkout now checks and tests Core, IO, and Math, but only packages published to the official registry can be installed from `vitte-lang.org`. See the [package catalogue]({{ '/packages/' | relative_url }}) for release availability.

## Practice

1. Change `total_three` to accept a fixed array of four `i32` values and visit all four positions.
2. Split one procedure into a `.vitl` module and import it from a `.vit` program.
3. Compare `vitte check` on a standalone file with `vitte check` in a project containing a `vitte.toml` manifest.
