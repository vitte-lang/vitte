---
title: Advanced guide
description: Understand raw pointer types, aliasing responsibilities, foreign calls, and compiler boundaries.
permalink: /guide/advanced/
section: Learn
section_url: /getting-started/
---

# Advanced guide

Vitte exposes pointers and native interfaces, but does not impose a Rust-style borrow checker. This guide treats those capabilities as explicit low-level contracts.

## Pointer types and address-of

The type `*T` is a non-nullable pointer to writable `T`. `*const T` is a read-only pointer view. A question mark on a pointer type makes that pointer nullable, for example `*i32?`; the suffix does not apply to ordinary values or expressions.

`&value` takes an address with a read-only view. `&mut value` takes an address that can be used to mutate the value through the pointer. The following complete program increments a local through a pointer:

```vit
proc increment(value: *i32)
    *value += 1

proc main()
    mut number = 41
    increment(&mut number)
    println(number)
```

The compiler checks null before pointer dereference and checks integer overflow during pointer indexing. It cannot determine whether a non-null address is mapped, whether an allocation is large enough, whether aliases remain valid, or whether the storage has already been freed. The caller must uphold these conditions.

## Allocation and memory

Vitte has no garbage collector, automatic destructor, ownership checker, or general lifetime analysis. Stack storage is used for fixed-size local arrays and local aggregates. Native heap operations are implemented by the hosted C runtime and exposed through package APIs with explicit status codes and owner pointers.

Use the [memory reference]({{ '/language/memory/' | relative_url }}) for storage duration, alignment, byte counts, pointer validation, and concrete package APIs. A raw pointer's type does not carry its allocation size. Do not treat successful null checking as proof of memory safety.

## Structures and type parameters

Structure declarations can have zero or one type parameter. The type checker substitutes that one parameter in structure fields. Generic procedures, multiple structure parameters, trait bounds, `where` constraints, and generic constant parameters are not implemented. The current expression grammar also has no general structure-construction or field-selection expression, so a structure declaration does not imply a complete ergonomic record API.

## Foreign procedures

`extern proc` declares a function supplied by a native link input or runtime. Its ABI, pointer validity, ownership, and thread-safety obligations are not proved by the Vitte type checker. The driver supports linking a C source/object input with `--link-file PATH`, and native libraries with `-L` and `-l` on the validated host path.

## A safe working method

1. Keep the allocation owner in one clearly named mutable binding.
2. Check every status result before reading or writing through an output pointer.
3. Keep byte counts and element counts distinct.
4. Release storage with the matching allocation family.
5. Invalidate aliases after reallocation or release.
6. Validate native calls on each platform whose ABI you intend to support.

These are caller responsibilities. The language does not mechanically enforce them.
