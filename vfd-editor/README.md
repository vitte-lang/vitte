# VFD Editor

VFD Editor is a native terminal editor prototype. Its document model, cursor
operations, command handling, and screen layout are written in Vitte. A small
POSIX C bridge provides terminal mode, keyboard bytes, process arguments, and
file system calls that the current Vitte runtime does not expose.

## Build

From the repository root:

```sh
./vfd-editor/build.sh
```

The build requires the Vitte compiler, LLVM, Make, and a native C compiler. It
produces `vfd-editor/build/bin/vfd-e` for the host. This build has been verified
on macOS Apple Silicon; other operating systems and architectures are not yet
certified.

## Run

```sh
./vfd-editor/build/bin/vfd-e [--readonly] [--line N] [FILE]
```

Press `Ctrl-S` to save and `Ctrl-Q` to quit. When there are unsaved changes,
press `Ctrl-Q` once to see a warning and again to discard them. A named file is
saved atomically. If VFD detects an external change made after opening, it
refuses to overwrite that file.

## Tests

```sh
./vfd-editor/tests/run.sh
```

The test runner exercises the Vitte gap buffer, CLI errors, non-terminal
rejection, and interactive editing through `expect` when it is installed.
Expect is optional for building and running VFD Editor.

See [`../VFD_EDITOR.md`](../VFD_EDITOR.md) for the audited architecture,
verified behavior, compatibility, and remaining work.
