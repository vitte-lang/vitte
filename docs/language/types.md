---
title: Type system
description: Primitive widths, inference, arrays, pointers, conversions, and current type-checking limits.
permalink: /language/types/
section: Language
section_url: /language/reference/
---

# Type system

Vitte uses static types checked before QBE generation. The compiler recognizes the same 64-bit target model for its configured QBE architectures `x86_64`, `aarch64`, and `riscv64`; a target mapping is not a portability certification. Detailed implementation notes are maintained in `TYPE_SYSTEM.md` in the repository.

## Primitive types

| Type | Width on recognized targets | Notes |
| --- | ---: | --- |
| `Bool` | 8-bit storage | Boolean values; output accepts them. |
| `i8`, `i16`, `i32`, `i64` | 8, 16, 32, 64 bits | Signed integer types. |
| `u8`, `u16`, `u32`, `u64` | 8, 16, 32, 64 bits | Unsigned integer types. |
| `int`, `uint` | 32 bits | Fixed width; neither is pointer-sized. |
| `rune` | 32 bits | Distinct scalar-like type; arbitrary stored values are not automatically validated as Unicode scalars. |
| `size`, `uintptr` | 64 bits | Unsigned size/address representations on recognized targets. |
| `f32`, `f64` | 32, 64 bits | IEEE 754 binary32 and binary64 representations. |
| `String` | 24 bytes internally | Pointer, length, and capacity representation; general C aggregate ABI compatibility is not promised. |
| `Unit` | no value | Result type of a procedure without an explicit return annotation. |

There is no `isize`, `usize`, or separate `Char` type. `Bool` is capitalized. Lowercase `bool` is a reserved token and is not the primitive type spelling.

## Inference and assignment

Initialized `const` and `mut` declarations can infer their type from the initializer. Nonempty array literals infer both element type and fixed length. An empty array requires explicit type information. An uninitialized mutable declaration requires a type annotation.

Integer literal inference uses a flexible value checked against its destination. Without a narrower context, it selects a signed type when possible (`i32`, then `i64`) and can use `u64` for larger positive values. Floating-point literals default to `f64`. Literal ranges are checked; a value outside the supported integer range is rejected.

Implicit conversion is deliberately limited. Signed integers do not silently become unsigned or the reverse. Fixed-width integers widen only to a compatible wider type of the same sign, and `f32` widens to `f64`. Use `value as Type` for an explicit numeric cast. The checker also accepts `null as *T` and `null as *const T` to give a null pointer an explicit type. A cast does not check whether a numeric value fits the destination; truncation and out-of-range floating-point conversion follow the generated target operation and are not a checked-conversion API.

```vit
proc main()
    const wide: i64 = 42 as i64
    const byte: u8 = 258 as u8
    const empty: *i32 = null as *i32
    println(wide)
    println(byte)
    println(empty == null)
```

## Arrays and slices

`T[N]` is a fixed-size array; `T[]` is the grammar's slice type spelling. Fixed arrays are aggregate values and are passed or returned by value. Fixed-array indexing has compiler-generated bounds checks. The expression grammar does not define a slice constructor or range slicing; available slice operations depend on concrete library procedures.

## Pointers

`*T` is a non-nullable writable pointer type. `*const T` is a read-only pointer. A suffix `?` makes a pointer nullable: `*T?` or `*const T?`. Nullable pointers cannot be directly dereferenced or indexed until the program has a non-null value accepted by the type checker. The compiler emits a runtime null check for non-null pointer dereferences and supported pointer indexing.

Pointer checks cannot prove allocation bounds, mapping, provenance, lifetime, or whether the address was freed. See [Memory management]({{ '/language/memory/' | relative_url }}) for the caller obligations.

## Structures and generic forms

`struct Name` may declare fields with their types. The syntax permits one structure type parameter, for example `struct Box<T>`. The checker substitutes the argument in that structure's field types. Fields can be read and assigned with `value.field`, including through a non-null pointer. It does not implement generic procedures, multiple type parameters, generic constant parameters, trait constraints, a full monomorphization system, or structure literal construction.

## Comparisons and arithmetic

Arithmetic is checked for compatible numeric types. Mixed signedness is not silently reconciled. Numeric comparisons return `Bool`; equality is supported for compatible types such as strings. `and`, `or`, and `not` are Boolean operations. Integer division by zero and the signed-minimum divided by `-1` case are rejected in constant evaluation; full runtime overflow policy is not a language-wide guarantee.

## Display and foreign ABI

`printn` and `println` accept strings, booleans, runes, supported integer types, `size`, `uintptr`, `f32`, and `f64`. They do not automatically print arrays, pointers, or structures. Rune output uses UTF-8 conversion in the runtime; invalid scalar values can result in a runtime error that the output statement does not return to the Vitte caller. Float formatting follows the C `%g` behavior and active C locale.

Scalar representations are defined by the current compiler targets. Aggregate C ABI compatibility is target-dependent and not generalized by the language type system. For C interfaces, verify each concrete signature and platform.
