---
title: Shoebill Editor
description: Repository-backed status and build information for the Shoebill graphical editor project.
permalink: /tools/shoebill/
section: Tools
section_url: /tools/
---

# Shoebill Editor

Shoebill Editor is a separate graphical editor project under [`shoebill-editor/`](https://github.com/vitte-lang/vitte/tree/main/shoebill-editor). The tree contains Vitte source, a native C integration layer, build scripts, tests, and an SDL-based application. It is not part of the compiler command line.

## Version and release evidence

The application's Vitte source defines the display string `Shoebill Editor 1.0_12.2026`. The `shoebill-editor/VERSION` file and several adjacent documentation files in the current checkout are empty; the display string is not evidence of an independent SemVer release. No separate downloadable Shoebill release asset or package is published in the compiler's current GitHub release.

## Build from source

The repository README describes building on macOS with SDL3, SDL3_ttf, libpng, pkg-config, and the Vitte compiler toolchain:

```sh
brew install sdl3 sdl3_ttf libpng pkg-config
./shoebill-editor/build.sh
```

This is a source build instruction, not a published installer. The legacy Shoebill README contains broad feature claims; this site does not use them as release or cross-platform guarantees. Consult the current source, build script, and tests for implementation details. No independent platform matrix was found in the non-empty project documentation files.

## Distribution

Shoebill has no separately verified installer, download, digest, signing record, or release history in this checkout. It is intentionally documented independently from compiler downloads and is not included in the observed compiler package payload as a product binary.
