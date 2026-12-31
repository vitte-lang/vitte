---
title: Developer tools
description: Current Vitte command-line, language server, formatter, debugger, shell, and editor projects.
permalink: /tools/
section: Tools
section_url: /tools/
---

# Developer tools

This page separates the compiler command line from independent tools. A source folder or project description does not imply a published installer, supported platform, or complete feature set.

| Component | Role | Version evidence | Distribution state |
| --- | --- | --- | --- |
| Vitte compiler and CLI | Check, build, run, manage packages, and diagnose programs | Source compiler `{{ site.vitte_version }}` | Current public GitHub asset is the older QBE pre-release; the external APT package also bundles QBE. Neither is the LLVM-only compiler from this checkout. |
| `vitte-lsp` | Persistent C Language Server over stdio | Built with this compiler checkout | Compiler-backed diagnostics, formatting, semantic snapshots and the document requests listed on the [LSP page]({{ '/tools/lsp/' | relative_url }}). |
| [`vittec --editor-json`]({{ '/tools/compiler-editor-api/' | relative_url }}) | Batch semantic snapshot | Current compiler checkout | Emits checked scopes, symbols, signatures, aggregate member shapes, visibility, source locations, and resolved import-use and collision facts. |
| [`libvitte`]({{ '/libvitte/' | relative_url }}) | Versioned C API | Static archive and POSIX shared library | Reusable contexts and source sessions for semantic analysis, compilation, cancellation, and diagnostics. |
| [`vittec --editor-query LINE CHARACTER`]({{ '/tools/compiler-editor-api/' | relative_url }}) | One-position semantic query | Current compiler checkout | Resolves the identifier at a cursor position and returns known references; the compiler still performs a full semantic pass per uncached request. |
| [Vitte Language Support for Visual Studio Code]({{ '/tools/vscode-extension/' | relative_url }}) | Independent VS Code client and bundled TypeScript language server | See the extension repository's versioned capability matrix | Editor support is source-derived for several requests; only tested capabilities are advertised. |
| `vitte-fmt` | Native `.vit` / `.vitl` formatter | Built with this compiler checkout | Included in source builds and Linux/macOS installer paths. |
| Vitte debugger frontend | Launch host debugger and a DAP adapter | Built with this compiler checkout | LLDB/GDB availability and platform support vary. |
| [Vittesh]({{ '/tools/vittesh/' | relative_url }}) | Independent shell project in a separate repository | README badge says `0.1.0`; no release asset/tag found in the repository | Grammar is draft; lexer, parser, runtime and command execution are planned. |
| [Shoebill Editor]({{ '/tools/shoebill/' | relative_url }}) | Separate GUI editor source project in this repository | Source version string mirrors `1.0_12.2026`; no independent release record | No separate installer or release asset found. |
| [VFD-E]({{ '/tools/vfd-e/' | relative_url }}) | Native terminal editor prototype | Source version string mirrors `1.0_12.2026`; no independent release record | macOS Apple Silicon build verified; no published installer. |

## Language server

`vitte-lsp --stdio` implements the LSP lifecycle and a documented set of
document requests, including hover, completion, signature help, navigation,
references, rename, symbols, semantic tokens, inlay hints, and formatting.
It stores the semantic snapshot for an open document version, so semantic
queries do not start a compiler process per request. A document open or edit
still runs a full semantic analysis; closed workspace files are not indexed
exhaustively. The server does not advertise workspace symbols, implementations,
code actions, code lens, or call/type hierarchy. See the
[language server page]({{ '/tools/lsp/' | relative_url }}) for capability,
cancellation, and platform limits.

## Formatter and debugger

The native formatter accepts parser-valid source and operates on files or directories. Through LSP, it provides full-document, range, and newline-triggered on-type formatting under the limits listed on its protocol page. The debugger frontend uses available host debugger tools; current LLVM debug metadata covers lines and selected scalar parameters/locals, not complete source-level values. See [Formatter]({{ '/tools/formatter/' | relative_url }}), [Language server]({{ '/tools/lsp/' | relative_url }}), and [Debugger]({{ '/tools/debugger/' | relative_url }}).

## Editor integrations

The compiler repository includes support material for Vim/Neovim, Emacs, Geany, Nano, Tree-sitter, and VSCodium. Visual Studio Code has a separate extension with its own client and language server; read the [Vitte Language Support guide]({{ '/tools/vscode-extension/' | relative_url }}) for its compiler boundary and tested feature scope. Browse the [editor integration source tree](https://github.com/vitte-lang/vitte/tree/main/editors) for client-specific setup.
