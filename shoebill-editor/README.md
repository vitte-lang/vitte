# Shoebill Editor

Shoebill Editor is the native graphical editor prototype in the Vitte repository. Its current build is an early, single-document editor that uses the VFD Editor gap buffer and SDL3 for a native window and 2D rendering.

## Build on macOS

Install the development dependencies with Homebrew:

```sh
brew install sdl3 sdl3_ttf libpng pkg-config
./shoebill-editor/build.sh
```

The build writes `shoebill-editor/build/bin/shoebill` and, on macOS, `shoebill-editor/build/Shoebill Editor.app`. The `.app` bundle currently references SDL3, SDL3_ttf and libpng from the build machine; it is not a self-contained download.

Open a file:

```sh
./shoebill-editor/build/bin/shoebill path/to/main.vit
```

Run the graphical bundle with a document:

```sh
open -a "shoebill-editor/build/Shoebill Editor.app" --args path/to/main.vit
```

## Implemented command-line options

- `--help`
- `--version`
- `--readonly`
- `--line N`
- `-- FILE` to open a path beginning with `-`

Only one document may be opened by a process. `.` is not an implemented workspace-opening command. Options such as `--diff`, `--safe-mode`, `--new-window` and `--reuse-window` are not implemented.

## Current editing keys

- Left/right/up/down, Home, End: move the cursor.
- Backspace/Delete: delete text.
- Return: insert a newline and copy the current line's leading indentation.
- Tab: insert four spaces.
- `Cmd+S` / `Ctrl+S`: atomic save.
- `Cmd+Shift+S` / `Ctrl+Shift+S`: enter a new path in the in-window Save As prompt, then press Return.
- `Cmd+Q` / `Ctrl+Q`: quit; a second quit confirms discarding unsaved changes.

The Save As prompt is keyboard-only. There is no native file picker, selection, clipboard integration, undo/redo, syntax highlighting, or multi-window support yet.

## Tests

Run:

```sh
./shoebill-editor/tests/run.sh
```

The suite builds the application, runs the Vitte gap-buffer tests, checks CLI results, exercises SDL drawing with SDL's dummy video driver, and opens/edits/saves files through the shared native document API. A real macOS window and a manual keyboard edit/save were also checked on the current Apple Silicon Mac; see [`../SHOEBILL_EDITOR.md`](../SHOEBILL_EDITOR.md) for the recorded compatibility and limitations.
