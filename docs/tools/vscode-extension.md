---
title: Vitte Language Support for Visual Studio Code
description: Compiler integration, bundled TypeScript language server, capability evidence, and platform limits.
permalink: /tools/vscode-extension/
section: Tools
section_url: /tools/
---

# Vitte Language Support for Visual Studio Code

The VS Code extension is maintained separately in the
[VitteLangVsCode repository](https://github.com/vitte-lang/VitteLangVsCode).
Its source and test harness are not part of this compiler checkout. The
separate repository records package identity `vitte-lang.vitte-lang`;
distribution status and shipped VSIX versions must be verified from that
repository's release evidence.

The VSIX bundles an extension client and a TypeScript language server. It
delegates compiler checks and project tasks to a separately installed Vitte
toolchain. The compiler does not provide the whole editor experience: the
extension uses compiler queries where available and a bounded source index for
some providers and fallback cases. The native C `vitte-lsp` is an alternative
compiler-backed server; it does not replace every bundled extension provider.

## Compiler integration

The compiler evidence version recorded by the extension capability matrix is
`1.0_12.2026_4`. That compiler exposes `--editor-json` snapshots,
`--editor-query` cursor queries, and import-use facts. The extension probes
whether the selected compiler supports optional interfaces before using them.
For valid source, compiler queries can provide resolved identifiers and
fields, references in the root source's loaded modules, callable and
expression result types, and checked field rename locations. Each uncached
query still performs a full semantic pass; parser and type-checker state is
not incrementally reused. Incomplete or invalid text can fall back to bounded
source-derived behavior.

## Capability evidence and limits

The extension repository owns the versioned
[capability matrix](https://github.com/vitte-lang/VitteLangVsCode/blob/main/server/src/capability-matrix.json)
and the [language-server guide](https://github.com/vitte-lang/VitteLangVsCode/blob/main/docs/language-server.md).
The matrix marks each capability implemented, partial, planned, or unavailable
and includes its scope and test evidence. Several providers are deliberately
partial: workspace symbols and reverse references use bounded source scans;
rename refuses ambiguous or stale edits; compiler-backed semantic results are
available only when the selected compiler can check the source. Use **Vitte:
Show Capabilities** in the extension for the exact shipped feature scope.

The native compiler server documents its own feature set in
[Language Server]({{ '/tools/lsp/' | relative_url }}). It supports document
synchronization, diagnostics, hover, completion, navigation, references,
rename, formatting, and other listed document requests from per-version
semantic snapshots. It does not index all closed workspace files or implement
every feature available in the separate VS Code extension.

The extension's source-level tests, packaged VSIX smoke, platform matrix, and
performance gates live in the separate repository's
[testing guide](https://github.com/vitte-lang/VitteLangVsCode/blob/main/docs/testing.md).
This compiler repository's CI cannot claim those tests ran unless it consumes
that repository's recorded CI evidence. Native DAP remains opt-in and
platform-limited; see [debugging]({{ '/debugging/' | relative_url }}).
