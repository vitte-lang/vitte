# Lesson 1 technical audit

Audit performed against the checked-out repository on 2026-12-31, before
writing the lesson examples. No `AGENTS.md` file applies in this checkout.

## Compiler and project facts

- Compiler version from `./.bin/vitte --version`: `vittec 2.1_01.2026`.
- Source files use `.vit`; the package library also uses `.vitl`.
- `syntax/grammar.ebnf` describes the active C frontend implemented by
  `src/lex.c` and `src/parse.c`. It specifies four-space indentation, no
  colon before an indented block, and `#` line comments. `#import <...>` is
  the import form.
- Semantic checking is in `src/check.c`; the evaluator used by the
  compatibility and test paths is in `src/eval.c`.
- Native code generation is LLVM-only in this source tree. `src/main.c`
  selects `src/llvm_backend.c`; the README and
  `docs/backend/llvm/migration-status.md` state that unsupported backend
  constructs receive diagnostics instead of falling back to QBE. LLVM
  coverage remains a subset of the full language.
- The hosted runtime is in `rt/`; standard-library packages are in
  `package/`. `println` and `printn` are frontend output forms and do not
  require an import in the simple lesson programs.
- The project driver supports `vitte --version`, `vitte --help`, `vitte
  check`, `vitte build`, and `vitte run`. The local checked-out driver is
  `.bin/vitte`; a separate executable elsewhere on `PATH` may be a different
  compiler installation.
- Existing validation includes `tests/`, `tests/conformance/`, and the
  education corpus scripts under `scripts/`. Existing course material lives
  in `docs/cours/`; this lesson is an English, terminal-first companion.

## Syntax checked before examples

| Feature | Parser / grammar fact | Lesson treatment |
| --- | --- | --- |
| `proc`, `return` | Procedure bodies are indentation-delimited; an omitted result type is `Unit`. | Use a parameterless `proc main()` and one small typed helper. |
| `const`, `mut` | `const` bindings are immutable; `mut` bindings can be assigned. An initialized declaration can infer its type. | Use explicit types where they help explain the example. |
| `if`, `elif`, `else` | Conditions are expressions; each branch has an indented body. | Teach `if` and `else`; show `elif` only if a compiled example needs it. |
| `while`, `for`, `break`, `continue` | All are in the grammar. `for name in lower..upper` is the range form. | Demonstrate a finite `while` loop. Do not equate grammar acceptance with backend support without compilation. |
| `println`, `printn` | Each accepts one expression; `println` appends LF and `printn` does not. Semantic checking controls which values are printable. | Prefer `println` for visible, line-oriented expected output. |
| Primitive type spelling | The grammar spells `Bool` and `String` with capitals. It also recognizes integer, floating-point, pointer-sized, rune, and unit types. | Examples will use only primitive types accepted by the current checker/backend probes. |
| Expressions | Arithmetic: `+ - * / %`; comparisons: `== != < <= > >=`; logical: `and or not`; assignment includes `= += -= *= /= %=`. | Explain the five arithmetic operators and common comparisons. |
| Source layout | Four spaces define an indentation level; statements end at line breaks; semicolons and braces are not required. | All published snippets use four spaces and `.vit`. |

## Scope and known discrepancy

The EBNF records syntax, not semantic or LLVM support. A construct can parse
and still be rejected by type checking or native lowering. In particular,
the lesson will not claim that every listed primitive type or control-flow
construct has identical backend support. Each program and expected output
will be validated with the local compiler before the lesson is finalized.

`println` is the supported spelling shown in the grammar; there is no
`print_line` form in this frontend. `printn` is also present, but its name
should not be inferred from another language: it prints without a newline.

## Evidence sources

- `VERSION`, `README.md`, `CLI_SYSTEM.md`
- `syntax/grammar.ebnf`, `syntax/keywords.txt`
- `src/lex.c`, `src/parse.c`, `src/check.c`, `src/eval.c`, `src/main.c`
- `src/llvm_backend.c`, `rt/`, `package/`
- `docs/backend/llvm/migration-status.md`, `tests/`, `tests/conformance/`
