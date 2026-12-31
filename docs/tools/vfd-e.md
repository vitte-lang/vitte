---
title: VFD-E terminal editor
description: Verified behavior, source build, POSIX dependency boundary, and platform evidence for VFD-E.
permalink: /tools/vfd-e/
section: Tools
section_url: /tools/
---

# VFD-E

VFD-E is a native terminal editor prototype. Its document model, cursor operations, command handling, and screen layout are written in Vitte. A small POSIX C bridge supplies terminal mode, keyboard input, process arguments, and filesystem calls. It is an independent editor project, not part of the compiler executable.

## Version and distribution

The source contains the display string `VFD Editor 1.0_12.2026`. It mirrors the compiler checkout version and is not an independent SemVer release. No official VFD-E installer or downloadable release asset is present in the inspected repository.

## Build and run

The host build requires Vitte, LLVM 23.1.8 or newer, Make, and a native C compiler. Its source may use language features that the current LLVM backend does not yet lower:

```sh
./vfd-editor/build.sh
./vfd-editor/build/bin/vfd-e [--readonly] [--line N] [FILE]
```

The build is verified on macOS Apple Silicon. The POSIX terminal bridge is not a Windows implementation, and other operating systems and architectures are not certified by the available test evidence.

## Implemented behavior

The editor can open a regular file or start with a named new file, edit a fixed gap buffer, move and delete text, preserve basic UTF-8 sequences, and save through an adjacent temporary file followed by `fsync` and atomic rename. It refuses final-component symlinks, oversized files above 1 MiB, non-terminal interactive use, and detected external file changes. The buffer has a fixed 1 MiB capacity per document. A new unnamed document has no Save As flow.

The current CLI recognizes `--help`, `--version`, `--readonly`, `--line N`, `--no-config`, `--no-lsp`, and `--`. `--theme` and `--config` report that they are unimplemented; unknown options are rejected.

## Tests and dependencies

Run the project suite with `./vfd-editor/tests/run.sh`. The test script exercises the buffer, command-line errors, terminal rejection, and PTY editing when optional `expect` is installed. `expect` is not required for normal build or use. Details and a verification list are in [`VFD_EDITOR.md`](https://github.com/vitte-lang/vitte/blob/main/VFD_EDITOR.md).
