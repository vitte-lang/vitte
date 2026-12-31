# Vitte compiler diagnostics

## Scope implemented

Compiler errors from the lexer, parser, semantic checker, and selected driver
paths use the shared renderer in `src/diagnostic.c`. Diagnostic templates map
to stable codes by phase and category; the final prose and code are separate
fields. New error templates must keep their category mapping in
`code_for()` synchronized with the catalogue and this document.

The compiler emits one severity today: `error`. Lexer and parser failures stop
at the first error; semantic analysis can retain multiple errors. Warnings,
warning configuration, and `--warnings-as-errors` are not available. The
implementation preserves the existing C frontend and LLVM backend.

Supported compiler options:

| Option | Values | Behavior |
| --- | --- | --- |
| `--diagnostic-format` | `text`, `simple`, `json`, `jsonl`, `sarif` | Select stderr representation. |
| `--color` | `auto`, `always`, `never` | Select text color. |
| `--max-errors` | Positive integer | Retain at most this many compiler errors and report the suppressed count. |
| `explain CODE` | A known diagnostic code | Print a short English explanation. |

`VITTEC_DIAGNOSTIC_FORMAT`, `VITTEC_COLOR`, and `VITTEC_MAX_ERRORS` provide
environment defaults. `NO_COLOR` disables automatic color. An explicit
`--color` option takes precedence. The `vitte` shell driver accepts these
options immediately after the command name and before command-specific
arguments; `vitte explain E0501` delegates to the compiler.

`json` emits one JSON object with a `diagnostics` array. `jsonl` emits one JSON
object per line. `sarif` emits SARIF 2.1.0 results and rules. JSON ranges
currently identify the start point only; they do not claim a token-width end
position. `simple` emits one location and code per line. `text` includes a
source line and caret when the input is a regular file.

Imported files receive stable source-table indexes during module loading, so
their diagnostics retain the imported path after returning to the importer.

Example text output:

```text
error[E0501]: Unknown object 'missing_value'
 --> main.vit:2:12

2 |     return missing_value
  |            ^
```

The corresponding JSON entry carries code `E0501`, severity `error`, category
`semantic`, the source path, and 1-based line and column values.

## Code catalogue

| Code | Meaning |
| --- | --- |
| E0001 | Internal compiler error (reserved; not all internal failures use the renderer). |
| E0002 | Diagnostic limit reached; additional errors were suppressed. |
| E0101 | Invalid UTF-8 input. |
| E0102 | Unsupported source character. |
| E0103 | Unterminated string literal. |
| E0104 | Invalid string escape. |
| E0105 | Numeric literal out of range. |
| E0106 | Indentation or dedentation violation. |
| E0107 | Invalid or unterminated import path. |
| E0108 | Invalid numeric digits, suffix, or exponent. |
| E0199 | Other lexer error. |
| E0201 | Unexpected parser token / expected-token mismatch. |
| E0202 | Unexpected indentation in a syntactic block. |
| E0299 | Other parser error. |
| E0300 | Semantic error without a more specific current category. |
| E0401 | Type incompatibility, invalid assignment, or invalid return type. |
| E0501 | Unknown object or type. |
| E0502 | Duplicate declaration. |
| E0701 | Nullable pointer dereference/index constraint. |
| E0702 | Write through a read-only pointer. |
| E0801 | Module or package resolution error. |
| E1400 | Other compiler driver error. |
| E1401 | Input path could not be opened. |
| E1402 | Output path could not be opened. |
| E1403 | Unsupported compiler target. |
| E1404 | Module contains no declarations. |
| E1405 | Compiler output could not be written. |

Codes E0101, E0001, and some catalogue entries are reserved or mapped for
future errors; a code being documented does not imply every corresponding
failure path currently exists.

## Verification

`tests/diagnostics/run` exercises real lexer, parser, type, pointer, import,
semantic, and driver errors; checks imported-file paths and source positions;
parses JSON/JSONL/SARIF using Python's JSON parser; verifies color controls and
`--max-errors`; and runs both compiler and driver `explain` commands. `make
check` invokes this suite after the parser tests.

The diagnostic changes were built with the repository's strict C11 warning
flags on macOS arm64. The format-specific suite is run separately and as part
of `make check`; the overall suite currently has an unrelated blocker in
`package/core/numeric.vitl`, documented in `MEMORY_SYSTEM.md`.

In the latest `make check`, runtime, lexer, parser, and diagnostic suites passed
before the semantic-positive run stopped on eight existing errors in
`package/core/numeric.vitl` (two `never`-flow diagnostics and six rejected
integer-to-`f64` initializers). The later Vitte, CLI, native/LLVM, stdlib, and
memory execution stages were therefore not reached by that command. The
focused memory Vitte test was run separately and passed. No Linux, Windows, or
other-architecture compiler build was performed for this diagnostics change.
No before/after performance benchmark was measured, so no slowdown claim is
made.

## Remaining limitations

- Warnings, lint levels, fix-it suggestions, secondary labels, and parser
  recovery are not implemented. Current parser and lexer errors terminate at
  the first error; semantic checking can collect several errors.
- There is no language server protocol endpoint, editor transport, or
  localization layer.
- Location spans are point locations. The source renderer and SARIF columns
  use the compiler's current column counter; UTF-16 offsets and terminal cell
  widths for combining/wide Unicode characters are not computed.
- The JSON schema is Vitte's current lightweight diagnostic schema rather than
  a published, versioned external schema. The SARIF output is structurally
  validated as JSON but has not yet been run through a SARIF validator.
- The code mapping is phase/template-category based. It is not yet a typed
  diagnostic catalogue with compile-time-enforced code identifiers, so every
  new error template needs a mapping and an explicit regression test.
- Some low-level allocation, command-line usage, and operating-system failures
  still use legacy direct stderr paths. Thus machine-readable output is
  guaranteed only for paths routed through the shared diagnostic subsystem.
- `explain` text is currently English only and concise; no remediation hints
  are supplied for every code.
