---
title: About Vitte
description: Project goals, source-of-truth files, and the current development state of Vitte.
permalink: /about/
section: Project
section_url: /about/
---

# About Vitte

Vitte is a systems-oriented native language project. This repository contains its compiler, POSIX command driver, C hosted runtime, QBE integration, source libraries, package tooling, tests, installation scripts, and editor integrations. The language and the surrounding tools are evolving together, so this site states the exact checkout version and labels gaps where evidence is incomplete.

## Project structure

| Area | Source of truth | Role |
| --- | --- | --- |
| Language grammar | `syntax/grammar.ebnf`, `syntax/keywords.txt` | Tokens and productions accepted by the current C frontend |
| Compiler frontend | `src/lex.c`, `src/parse.c`, `src/check.c` | Lexing, parsing, and semantic checks |
| Intermediate language and backend | `src/gen*.c`, `src/qbe.c` | Lowering source constructs to QBE IL and invoking QBE |
| Hosted runtime | `rt/vitte.c`, `rt/vitte_io.c`, `rt/vitte.h` | Native support routines and foreign-call boundary |
| Command line | `scripts/vitte`, `scripts/vitte_cli.py` | POSIX driver and project/tool commands |
| Package manager | `scripts/vitte_packages.py`, `PACKAGE_MANAGER.md` | Static-registry resolution, locked source archives, integrity checks |
| Standard package sources | `package/` | `.vitl` modules, manifests, tests, and generated technical manuals |

The repository is the authoritative place to inspect implementation behavior. A keyword in the reserved-word file does not by itself mean that the language implements the feature named by that word.

## Design and current scope

The active syntax favors readable four-space indentation. The compiler parses source, checks types and operations, emits QBE IL, and relies on a host C compiler, assembler, and linker for a native executable. The language has procedures, structures with limited type parameters, fixed-size arrays, pointer types, explicit local/global binding mutability, calls, operators, conditions, and loops.

The compiler does not yet provide generic procedures, enum or `match` syntax, qualified names, explicit conversion expressions, a borrow checker, garbage collection, or a full cross-platform ABI layer. See the [language reference]({{ '/language/reference/' | relative_url }}) and [known compatibility limits]({{ '/compatibility/' | relative_url }}).

## Components and versions

The compiler version recorded in this checkout is `{{ site.vitte_version }}`. Package releases use their own SemVer versions. The [release page]({{ '/releases/' | relative_url }}) lists the compiler pre-release and the published package release that can be verified from repository metadata.

The repository contains Vitte tools and editors, but they are separate products. The site distinguishes the compiler CLI from Vittesh (not present in this checkout), Shoebill Editor, and VFD-E. The latter tools do not inherit compiler versioning unless a source file explicitly reports it.

## Governance and contributions

Source, issues, and pull requests are hosted in the [Vitte repository](https://github.com/vitte-lang/vitte). The current repository does not publish a separate language governance document or a compiler roadmap. Use the issue tracker for proposals and report reproducible behavior with the exact compiler version, platform, command, and source input.
