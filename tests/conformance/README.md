# Vitte language conformance corpus

`corpus.json` maps the active language specification to the repository's
existing positive, negative, execution, ABI, and regression fixtures. The
source grammar is `syntax/grammar.ebnf`; `syntax/keywords.txt` is the lexical
keyword inventory. The language reference, type, and memory pages define the
documented semantic guarantees and known boundaries used by this corpus.

Run the inventory audit and all mapped suites with:

```sh
make conformance-check
```

The target runs the general test harness, native execution and ABI tests,
LLVM target and operating-system emission matrices, LLVM verifier cases, and
the differential checks. The manifest auditor rejects missing specification
files, empty fixture patterns, missing Make targets, and categories with no
mapped cases. Existing expected exit codes, diagnostics, output files, and
reference results remain owned by their original test runners.

Coverage includes valid and invalid source, lexical and syntactic forms,
semantic resolution, static types and conversions, numeric behavior, runtime
execution, pointers and arrays, structures and generics, C ABI, alignment,
diagnostics, target emission, cache and optimization differentials, and
minimized fuzz regressions.

The mapping aims to cover each currently specified language area. A finite
corpus cannot enumerate every program or prove all behavior. The manifest
distinguishes fixtures replayed by the listed suites from fuzz inputs retained
for campaigns. Replaying the fuzz corpus requires a working libFuzzer runtime;
the host toolchain may not provide one. The grammar file explicitly
distinguishes syntax from semantics, and the documentation marks unsupported
constructs and target-dependent behavior. Cross-target object emission is
compile-only evidence; it does not claim that generated programs ran on every
listed architecture. Features documented as unsupported are covered by
rejection tests where applicable, not treated as accepted language behavior.
