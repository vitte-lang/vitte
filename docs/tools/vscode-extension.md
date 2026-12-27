---
title: Vitte Language Support for Visual Studio Code
description: Official language support for Vitte, featuring advanced IntelliSense, semantic highlighting, compiler integration, diagnostics, formatting and documentation.
permalink: /tools/vscode-extension/
section: Tools
section_url: /tools/
---

# Vitte Language Support for Visual Studio Code

The official Visual Studio Code extension is maintained in the [VitteLangVsCode repository](https://github.com/vitte-lang/VitteLangVsCode). Its package identity is `vitte-lang.vitte-lang`; the official site is [vitte-lang.org](https://vitte-lang.org).

The existing published Marketplace item is [`VitteStudio.vitte-studio`](https://marketplace.visualstudio.com/items?itemName=VitteStudio.vitte-studio). The new package identity is a separate Marketplace item and does not automatically update existing installations; keep the existing listing available until a deliberate migration release is published. Until the new item is claimed and published, install a verified VSIX built from source:

```sh
code --install-extension dist/vitte-lang-<version>.vsix
```

Install the Vitte compiler separately. The extension does not bundle `vitte`, `vittec`, QBE, or the Core, IO, and Math packages. Those components are selected from the host toolchain and installed packages.

## Compiler setup

The extension searches for the Vitte CLI from the active workspace and system toolchain. Set `vitte.compiler.path` to an explicit executable when automatic discovery selects the wrong compiler. `vitte.toolchain.root` can point to an installation prefix containing `bin/vitte`. Use the same compiler release for command-line builds and editor diagnostics.

The extension reads the nearest compiler-supported `vitte.toml` for project scope. Additional module roots can be configured with `vitte.modulePaths`; task processes receive these roots through `VITTE_MODULE_PATH`. Only settings recognized by the active CLI affect compilation.

## Language support

The extension targets the compiler's current `.vit` and `.vitl` syntax. Its TextMate grammar, keyword facts, reserved words, primitive types, import completion and compiler package names are checked or generated from the Vitte checkout. Current imports use `#import <path>`, comments start with `#`, and code blocks use indentation.

The editor provides syntax and semantic highlighting, snippets, bounded completion with compiler-backed inferred member completion for checkable snapshots, signature help, hover, document and workspace symbols, definition and reference navigation, symbol rename, inlay hints for supported cases, CodeLens, folding, selection ranges, document links, compiler diagnostics, and explicit formatting. The **Vitte: Show Capabilities** command displays the feature evidence and limitations shipped with the extension.

Compiler diagnostics come from the selected Vitte CLI and include structured codes and source ranges when that compiler version supports the extension's JSON diagnostics contract. Unsaved buffers are checked from temporary source snapshots; the original file is not overwritten.

## Compiler boundary and limits

The compiler is the source of truth for parsing, type checking and semantic diagnostics. `vittec --editor-json SOURCE...` exposes a versioned, whole-input snapshot of resolved scopes, symbols, types, function signatures, aggregate members, visibility and source locations. The extension consumes this snapshot for member completion when the current source can be checked, including compiler-inferred local aggregate types. It does not provide cursor-position queries, reference results or incremental updates. Invalid or incomplete input falls back to the bounded source index, and navigation, hover and other features remain source-derived where not documented otherwise.

Member completion is offered for resolved direct aggregate receiver types, including some local types inferred by the compiler snapshot. It does not infer through pointer, array or slice receiver types or substitute generic field types. Imported declarations are read from source modules found under the configured roots; the extension does not use a fabricated catalogue of package APIs. File moves update matching `#import` paths only when a unique project mapping can be established.

The extension does not claim compiler-grade workspace inference, automatic import organization, general fix-all edits or a supported bundled debugger. Test Explorer exposes top-level zero-argument `test_*` procedures as separate cases when the CLI provides the structured discovery API; files without those procedures remain file-level `main` cases. The native `vitte-lsp` is a separate C server and currently provides compiler-backed diagnostics and formatting; it does not supply the TypeScript extension's broader editor features. Platform support remains limited to the rows with recorded validation evidence in the extension repository.

See the extension's [language-server documentation](https://github.com/vitte-lang/VitteLangVsCode/blob/main/docs/language-server.md), [capability matrix](https://github.com/vitte-lang/VitteLangVsCode/blob/main/server/src/capability-matrix.json), and [testing guide](https://github.com/vitte-lang/VitteLangVsCode/blob/main/docs/testing.md) for the current, versioned scope.
