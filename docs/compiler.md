---
title: Compiler architecture
description: Follow Vitte source through its C frontend, semantic analysis, QBE generation, and native linking.
permalink: /compiler/
section: Implementation
section_url: /compiler/
---

# Compiler architecture

The Vitte compiler is implemented in C. Its current frontend reads the indentation-based Vitte grammar; it is not a Rust or LLVM frontend. Native code generation uses QBE intermediate language and the host C toolchain.

## Compilation path

1. The source loader reads `.vit` files and imported `.vitl` modules.
2. The lexer in `src/lex.c` produces tokens, including indentation and line-boundary tokens.
3. The parser in `src/parse.c` constructs the syntax tree for productions in `syntax/grammar.ebnf`.
4. Semantic checking in `src/check.c` resolves names and checks types, operations, calls, and pointer qualifiers.
5. Code generation in `src/gen*.c` lowers accepted source forms to the compiler's internal representation and QBE IL.
6. `src/qbe.c` selects and invokes QBE for assembly emission.
7. The `vitte` driver compiles the hosted C runtime with the host compiler and links the native executable.

The exact file boundaries can change with compiler development. The [source tree](https://github.com/vitte-lang/vitte/tree/main/src), [grammar](https://github.com/vitte-lang/vitte/blob/main/syntax/grammar.ebnf), and tests are the implementation references.

## Frontend contract

The current grammar has significant indentation with exactly four spaces per increased block level. The parser accepts procedures and external procedures, imports, globals, structures with zero or one type parameter, bindings, assignment, return, output, conditionals, loops, calls, indexing, arrays, operators, and pointer forms.

Parsing does not imply full support in the rest of the pipeline. For example, reserved keywords do not create syntax productions. The grammar also has no generic procedures, enum declarations, field-selection expressions, explicit casts, or qualified identifiers. Read the [language reference]({{ '/language/reference/' | relative_url }}) before relying on a form.

## Diagnostics and outputs

`vitte check` runs source checks without creating a linked native program. `vitte build` invokes the QBE and native toolchain path; `vitte emit-ir` exposes QBE IL. Diagnostics can be printed as text, simple text, JSON, JSONL, or SARIF with the driver's documented global option.

Vitte also has a direct C interoperability boundary through `extern proc`, explicit linker inputs, and selected procedure exports. This is host-ABI-sensitive and is documented separately in [Native C interoperability]({{ '/compiler/interop/' | relative_url }}).

## Build and test

From a source checkout, select `configs/macos.mk` or `configs/linux.mk`, then run `make` and `make check`. A full-suite result is tied to the host, QBE, C compiler, runtime, and package sources used. A failure in a standard package is not evidence that the compiler itself has no frontend or that an untested platform works.

## Known gaps

Generic procedures, explicit cast expressions, enum/match syntax, general aggregate construction, module-qualified identifiers, import aliases, a language-wide ownership/lifetime system, incremental compilation, and a compiler cache are absent. Some AST or backend structures inherited from the compiler base are not reachable through Vitte's grammar. The current driver does not provide a complete Windows-native pipeline.
