---
title: Vitte examples
description: Complete examples in the current Vitte grammar, checked with the compiler in this checkout.
permalink: /examples/
section: Learn
section_url: /getting-started/
---

# Vitte examples

Each Vitte code block on this page is a complete source file checked with `vitte check` using the compiler and package tree in this checkout. The list is deliberately small; it demonstrates forms with direct evidence instead of presenting untested constructs as examples.

## Beginner: procedures and mutable state

```vit
proc double(value: i32) -> i32
    return value * 2

proc main()
    mut visits = 0
    visits += 1
    println(double(21) + visits)
```

## Intermediate: fixed arrays and ranges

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

## Advanced: mutable pointer parameter

```vit
proc increment(value: *i32)
    *value += 1

proc main()
    mut number = 41
    increment(&mut number)
    println(number)
```

## Compile and run

Save one example as `main.vit` and use:

```sh
vitte check main.vit
vitte run main.vit
```

The site build audit extracts every rendered `language-vit` block and checks it with the local Vitte driver. Text, grammar, JSON, and shell blocks are not passed to the Vitte compiler.
