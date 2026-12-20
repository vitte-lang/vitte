---
title: Vitte formatter
description: Native formatter behavior, token-preservation guarantees, commands, and verified platform scope.
permalink: /tools/formatter/
section: Tools
section_url: /tools/
---

# Vitte formatter

`vitte-fmt` is a native C formatter invoked with `vitte fmt`. It uses the compiler's lexer and parser, retains token text and order, formats layout and spacing, then reparses the result. It does not invent an AST-based rewriting language or alter the Vitte grammar.

## Commands

```sh
vitte fmt [OPTIONS] [FILE|DIRECTORY ...]
vitte fmt --check --all
cat main.vit | vitte fmt --stdin --path main.vit
```

Without a path, the formatter recursively scans the current directory while excluding common build, cache, dependency, and generated directories. `--check` reports whether a file would change without writing it. `--diff` prints a unified diff; `--stdout` formats one file to standard output; `--stdin` reads source from standard input and needs `--path` for a useful virtual filename.

## Formatting and safety behavior

The formatter standardizes block indentation to four spaces, operator spacing, import spacing, trailing whitespace, excessive blank lines, and final newlines. It preserves token text, comments, literals, operators, names, and declaration order. It reads and parses a file, computes the result, reparses it, and compares token/layout sequences before an atomic replacement. Syntax-invalid input is left untouched.

Atomic replacement does not preserve every filesystem metadata feature: ACLs, extended attributes, ownership, hard links, and platform-specific metadata are not guaranteed. `--check` and `--diff` never write a file.

## Compatibility and status

The formatter is verified on macOS Apple Silicon in the current repository evidence. The Linux and native Windows paths are not certified by that execution. Editor LSP formatting can return a full-document edit; range and on-type formatting are not provided. See [`FORMATTER_SYSTEM.md`](https://github.com/vitte-lang/vitte/blob/main/FORMATTER_SYSTEM.md).
