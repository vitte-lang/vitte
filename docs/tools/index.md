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
| Vitte compiler and CLI | Check, build, run, manage packages, and diagnose programs | Compiler `{{ site.vitte_version }}` | One macOS ARM64 installer in the current GitHub pre-release. |
| `vitte-lsp` | C Language Server over stdio | Built with this compiler checkout | Server provides document synchronization, compiler diagnostics and full-document formatting. |
| [`vittec --editor-json`]({{ '/tools/compiler-editor-api/' | relative_url }}) | Batch semantic snapshot | Current compiler checkout | Emits checked scopes, symbols, signatures, aggregate member shapes, visibility, source locations, and resolved import-use and collision facts. |
| [`vittec --editor-query LINE CHARACTER`]({{ '/tools/compiler-editor-api/' | relative_url }}) | One-position semantic query | Current compiler checkout | Resolves the identifier at a cursor position and returns known references; the compiler still performs a full semantic pass per uncached request. |
| [Vitte Language Support for Visual Studio Code]({{ '/tools/vscode-extension/' | relative_url }}) | Independent VS Code client and bundled TypeScript language server | See the extension repository's versioned capability matrix | Editor support is source-derived for several requests; only tested capabilities are advertised. |
| `vitte-fmt` | Native `.vit` / `.vitl` formatter | Built with this compiler checkout | Included in source builds and Linux/macOS installer paths. |
| Vitte debugger frontend | Launch host debugger and a DAP adapter | Built with this compiler checkout | LLDB/GDB availability and platform support vary. |
| [Vittesh]({{ '/tools/vittesh/' | relative_url }}) | Independent shell project in a separate repository | README badge says `0.1.0`; no release asset/tag found in the repository | Grammar is draft; lexer, parser, runtime and command execution are planned. |
| [Shoebill Editor]({{ '/tools/shoebill/' | relative_url }}) | Separate GUI editor source project in this repository | Source version string mirrors `1.0_12.2026`; no independent release record | No separate installer or release asset found. |
| [VFD-E]({{ '/tools/vfd-e/' | relative_url }}) | Native terminal editor prototype | Source version string mirrors `1.0_12.2026`; no independent release record | macOS Apple Silicon build verified; no published installer. |

## Language server

`vitte-lsp --stdio` is implemented in C and uses the compiler to produce diagnostics. It does not currently advertise completion, hover, go-to-definition, refactoring, workspace symbol search, or an index. See the [language server page]({{ '/tools/lsp/' | relative_url }}).

## Formatter and debugger

The native formatter accepts parser-valid source and operates on files or directories. Through LSP, it provides full-document formatting, but not range or on-type formatting. The debugger frontend uses the host's available native debugger, and source-level variables and full type locations are not yet emitted by the compiler. See [Formatter]({{ '/tools/formatter/' | relative_url }}), [Language server]({{ '/tools/lsp/' | relative_url }}), and [Debugger]({{ '/tools/debugger/' | relative_url }}).

## Editor integrations

The compiler repository includes support material for Vim/Neovim, Emacs, Geany, Nano, Tree-sitter, and VSCodium. Visual Studio Code has a separate extension with its own client and language server; read the [Vitte Language Support guide]({{ '/tools/vscode-extension/' | relative_url }}) for its compiler boundary and tested feature scope. Browse the [editor integration source tree](https://github.com/vitte-lang/vitte/tree/main/editors) for client-specific setup.
