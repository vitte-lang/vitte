# tree-sitter-vitte

Tree-sitter grammar, external indentation scanner, and highlight queries for
the syntax currently implemented by Vitte. Source files use `.vit` and modules
use `.vitl`. The grammar follows significant indentation and the lexical forms
in `syntax/grammar.ebnf`; it does not parse the old brace-delimited dialect.

## Generate and test

```sh
npm ci
npm run generate
npm test
```

The scanner emits logical newlines and indentation tokens, enforces four-space
indentation outside expressions, suppresses newlines inside parentheses and
brackets, and handles dedents at end of file. Tree-sitter is an editor parser;
`vitte check` remains the authoritative syntax and semantic validator.

The current host verification covers the C library, Rust, Go, Swift and Node
bindings, in addition to the grammar corpus. The Python extension was not built
because `setuptools` is unavailable in this environment. Build the Node addon
before running its smoke test:

```sh
npx node-gyp rebuild
npm run test:node
```
