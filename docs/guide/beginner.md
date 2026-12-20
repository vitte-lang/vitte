---
title: Beginner guide
description: Learn Vitte procedures, typed values, bindings, expressions, and indentation-based control flow.
permalink: /guide/beginner/
section: Learn
section_url: /getting-started/
---

# Beginner guide

This first course introduces the source forms that a small Vitte program uses every day. Each example is a complete program and uses the compiler's current indentation-based syntax.

## Procedure and program entry

A procedure begins with `proc`, a name, and a parameter list. A body begins on the next line, indented by four spaces. `main` is the conventional entry point used by the command driver. A procedure with no result annotation returns `Unit`.

```vit
proc main()
    println("A Vitte program starts here.")
```

`println` accepts one expression and appends a line feed. `printn` accepts one expression and writes without a trailing line feed. Neither is a variadic formatting function.

## Bindings and values

Use `const` for a binding that cannot be assigned again. Use `mut` when the binding will be reassigned. An initializer supplies the type when no annotation is present. An uninitialized mutable binding needs an explicit type.

```vit
proc main()
    const greeting: String = "hello"
    mut visits: i32 = 0
    visits += 1
    println(greeting)
    println(visits)
```

Common types include `Bool`, `i32`, `i64`, `u32`, `f64`, `String`, and `Unit`. A small integer literal defaults to `i32` when representable and otherwise to `i64`. A floating-point literal defaults to `f64`.

## Expressions and calls

Arithmetic uses `+`, `-`, `*`, `/`, and `%`. Comparisons include `==`, `!=`, `<`, `<=`, `>`, and `>=`. Boolean expressions use the words `and`, `or`, and `not`. A procedure call uses parentheses.

```vit
proc double(value: i32) -> i32
    return value * 2

proc main()
    const answer = double(21)
    println(answer)
```

Value-returning procedures declare their result type with `->`. Vitte does not infer a procedure's return type. Explicit numeric conversions use `value as Type`; a cast does not check range or preserve a value that the destination cannot represent.

```vit
proc main()
    const count: i64 = 42 as i64
    const narrowed: u8 = 258 as u8
    println(count)
    println(narrowed)
```

## Branches and loops

An `if` statement may have `elif` branches and one `else` block. `while` repeats while its Boolean condition remains true. A range `for` loop binds one value at a time.

```vit
proc main()
    mut score = 0
    for value in 1..5
        score += value
    if score == 10
        println("The range was accumulated.")
    else
        println("Check the loop body.")
```

The source grammar requires exactly four spaces for each indentation level. Tabs are accepted as horizontal whitespace by the lexer, but they are not a substitute for the documented block indentation and can make visual nesting ambiguous. The formatter uses the project's Vitte formatting rules.

## Practice

1. Change the `double` procedure to return the input multiplied by three.
2. Add an `elif` branch to classify a score as below, equal to, or above ten.
3. Write a `while` loop that increments a mutable counter until it reaches five.

Check one file at a time with `vitte check path/to/file.vit`. When the compiler reports a type or grammar error, read the first diagnostic and inspect the exact line and indentation before changing unrelated code.
