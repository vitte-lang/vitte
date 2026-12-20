---
title: Language reference
description: Current Vitte declarations, expressions, types, operators, control flow, and implementation limits.
permalink: /language/reference/
section: Language
section_url: /language/reference/
---

# Language reference

This reference describes the current C frontend grammar in `syntax/grammar.ebnf`, checked against `syntax/keywords.txt`. It documents the source forms the compiler recognizes and calls out semantic or backend gaps separately. The [grammar page]({{ '/language/grammar/' | relative_url }}) gives the compact production outline; this page explains how to use it.

## Source files and layout

Vitte program and test files use `.vit`. Library modules use `.vitl`. Source blocks are delimited by indentation: increase indentation by exactly four spaces to open a block and return to a previous level to close it. Do not write a colon or braces after a procedure, condition, or loop header. Simple statements end at a logical newline; semicolons are not statement terminators.

Newlines inside parentheses and square brackets are suppressed, so a call or array expression may continue across physical lines. A line beginning with `#` is a comment except for the `#import` directive. Identifiers are case-sensitive and use ASCII letters or underscore first, followed by letters, underscores, or digits; keywords cannot be used as identifiers.

## Imports and declarations

An import names a module path between angle brackets:

```vit
#import <core/boolean>
proc main()
    println(bool_not(false))
```

Imports are compile-time module lookup. They do not create a qualified namespace in expressions. There is no import alias syntax.

Top-level forms are procedure declarations, structure declarations, external procedure declarations, import declarations, and global `const` or `mut` bindings. A procedure has typed parameters and an optional result type. If the result annotation is omitted, its result is `Unit`; Vitte does not infer a procedure result type.

```vit
proc add(left: i32, right: i32) -> i32
    return left + right

extern proc vitte_runtime_write(fd: i32, bytes: *const u8, count: size) -> i32
```

`extern proc` declares an implementation provided outside the Vitte body. The compiler does not verify the native implementation's ownership or ABI contract.

## Bindings and types

An initialized local or global binding can omit its annotation when the initializer determines one type. `const` cannot be reassigned. `mut` permits assignments, including the supported compound assignments. An uninitialized `mut` must state its type. Reading a value before initialization is not a defined default-value operation.

Primitive names include `Bool`, `i8`, `i16`, `i32`, `i64`, `int`, `u8`, `u16`, `u32`, `u64`, `uint`, `uintptr`, `rune`, `size`, `f32`, `f64`, `String`, and `Unit`. The current target model is 64-bit for the three recognized QBE architectures; `int` and `uint` remain 32-bit while `size` and `uintptr` are 64-bit there.

Array suffixes use `[N]` for a fixed-size array and `[]` for the slice type form. Array literals infer element type and length when nonempty. An empty literal requires a type context. Arrays are represented and passed by value. `[]` in the grammar does not imply a built-in slice-construction expression or a complete safe slice library.

Structure declarations accept zero or one type parameter:

```vit
struct Cell<T>
    value: T

proc main()
    println(0)
```

The semantic implementation substitutes one parameter in structure fields. Structure literal construction is not implemented, but declared fields can be read or assigned with postfix field selection:

```vit
struct Point
    x: i32
    y: i32

proc main()
    mut point: Point
    point.x = 20
    point.y = 22
    const total: i64 = point.x as i64 + point.y as i64
    println(total)
```

Generic procedures are not implemented. Do not infer a general generic programming system from the structure form alone.

## Expressions and operators

Expressions include integer, floating-point, string, Boolean, and `null` literals; identifiers; parenthesized expressions; array expressions; procedure calls; indexing; structure field selection; explicit casts; unary operators; and binary operators.

Precedence from low to high is:

1. `or`
2. `and`
3. `==`, `!=`, `<`, `<=`, `>`, `>=`
4. `+`, `-`
5. `*`, `/`, `%`
6. unary `+`, `-`, `not`, address-of `&` / `&mut`, and dereference `*`
7. calls, indexing, and field selection
8. explicit `as` casts

Assignments are statements: `=`, `+=`, `-=`, `*=`, `/=`, and `%=`. There are no source bitwise, shift, exponentiation, or general pointer-arithmetic operators. `and` and `or` require Boolean operands. Numeric compatibility and overflow behavior are described in the [type reference]({{ '/language/types/' | relative_url }}).

## Control flow and output

`if` supports `elif` and `else`; `while` repeats on a Boolean expression; `for name in first..limit` iterates a range; `break` and `continue` control the current loop. Their blocks use the same four-space indentation rule.

The built-in output statements are `printn(expression)` and `println(expression)`. Each accepts exactly one displayable expression. `printn` emits no trailing line feed; `println` emits LF. They are not format-string functions. The package IO procedures `print`, `eprint`, and `eprintln` are library declarations, not language keywords.

## Literals

Integer literals accept decimal, binary `0b`, octal `0o`, and hexadecimal `0x` digits, with either case for base prefixes. They do not accept underscore separators or type suffixes. A value that fits defaults to `i32`, then `i64`, and a positive value outside signed 64-bit range can infer as `u64`; values outside the supported range are rejected.

Decimal floating-point literals accept a fractional part, an exponent, or both. For example, `1.5`, `1.5e10`, and `2e3` are valid lexical forms. Unannotated floating-point literals infer as `f64`. Hexadecimal floating-point literals are not accepted.

Strings are quoted UTF-8 text. Supported escapes are `\"`, `\\`, `\n`, `\r`, `\t`, and `\0`. There is no multiline string literal. `rune` is a 32-bit type, but there is no character-literal token; `Bool` is capitalized and distinct from the reserved lowercase spelling `bool`.

## Current non-features

The reserved-word list also includes names such as `enum`, `match`, `fn`, `let`, `use`, `type`, `union`, `defer`, and `yield`. Their presence in `syntax/keywords.txt` reserves the spelling; it does not add a grammar production. The language currently has no enum declaration, `match`, generic procedure, postfix error-propagation `?`, visibility keyword, qualified call syntax, or import alias. `as` is implemented for explicit numeric casts and null-to-pointer typing; the type checker rejects casts between unsupported type categories.

The compiler implementation can contain AST or backend machinery not reachable from this grammar. Such internals are not source-language features unless the lexer/parser and semantic pipeline accept them.
