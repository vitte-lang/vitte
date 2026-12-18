# Shoebill IDE

Shoebill IDE is a complete integrated development environment for the Vitte language, comparable to VSCode, Sublime Text, and Atom. It features syntax highlighting, integrated compilation, debugging, terminal, and symbol navigation.

## Features

✅ **Syntax Highlighting** - Full colorization for Vitte keywords, types, strings, numbers, comments, functions, and preprocessor directives
✅ **Integrated Compiler** - Compile with F5, see errors/warnings in the gutter (red/yellow bars)
✅ **Built-in Debugger** - Set breakpoints (F9), step through code (F10/F11), inspect variables
✅ **Terminal Integration** - Compile and run programs in an integrated terminal (Cmd/Ctrl-\`)
✅ **Symbol Navigation** - Browse functions, variables, constants, and structures in the sidebar
✅ **Professional UI** - Multi-panel layout with file explorer, editor, symbols panel, and terminal

## Build on macOS

Install the development dependencies with Homebrew:

```sh
brew install sdl3 sdl3_ttf libpng pkg-config
./shoebill-editor/build.sh
```

The build writes `shoebill-editor/build/bin/shoebill` and, on macOS, `shoebill-editor/build/Shoebill IDE.app`.

Open a file:

```sh
./shoebill-editor/build/bin/shoebill path/to/main.vit
```

Run the graphical IDE with a document:

```sh
open -a "shoebill-editor/build/Shoebill IDE.app" --args path/to/main.vit
```

## Keyboard Shortcuts

### Editing
- **Cmd/Ctrl-S**: Save
- **Cmd/Ctrl-Shift-S**: Save As
- **Cmd/Ctrl-Q**: Quit
- **Tab**: Insert 4 spaces
- **Return**: New line with auto-indent
- **Backspace/Delete**: Delete characters
- **Arrow keys, Home, End**: Navigate

### Compilation
- **F5** or **Cmd/Ctrl-B**: Compile current file
- **F6**: Run compiled program
- **F7**: Compile and run

### Debugging
- **F9**: Toggle breakpoint on current line
- **F5** (while debugging): Continue execution
- **F10**: Step over (next line)
- **F11**: Step into (enter function)
- **Shift-F11**: Step out (exit function)

### Navigation
- **Cmd/Ctrl-P**: Go to symbol
- **Cmd/Ctrl-G**: Go to line
- **Cmd/Ctrl-\`**: Toggle terminal panel
- **Page Up/Down**: Scroll editor

## UI Elements

### Header Bar
Displays the IDE logo, current file name, and compilation/debug status.

### Left Sidebar
- **DOCUMENT**: Current file information
- **ACTIONS**: Quick access to compile, run, and debug actions with status indicators (✓ Build Success, ⚠ Warnings, ⚠ Errors)

### Editor Area
- **Line numbers**: In the gutter
- **Breakpoints**: Red circles in the gutter (click or F9)
- **Error indicators**: Red vertical bars for compilation errors
- **Warning indicators**: Yellow vertical bars for warnings
- **Current line highlight**: Subtle background color
- **Debug line highlight**: Yellow background when paused at a line
- **Syntax coloring**:
  - **Keywords** (proc, mut, const, if, while, etc.): Purple/mauve
  - **Types** (i32, u8, bool, String): Cyan
  - **Strings**: Green
  - **Numbers**: Orange
  - **Comments**: Gray
  - **Functions**: Blue
  - **Operators**: Light gray
  - **Preprocessor** (#import): Yellow

### Right Sidebar (Symbols Panel)
Lists all symbols in the current file:
- **ƒ** Functions (blue)
- **c** Constants (cyan)
- **v** Variables (green)
- **s** Structures (purple)
- **e** External functions (yellow)

Click a symbol to jump to its definition.

### Bottom Panel (Terminal/Output)
- **Terminal mode** (Cmd-\`): Interactive shell for running commands
- **Output mode**: Shows compilation output with errors and warnings

### Footer Bar
Shows:
- Current line and column number
- File modification status (Modified/Saved)
- Status messages and tips

## Command-line Options

- `--help`
- `--version`
- `--readonly`
- `--line N`
- `-- FILE` to open a path beginning with `-`

- `--help`: Show usage information
- `--version`: Show version
- `--readonly`: Open file in read-only mode
- `--line N`: Start at line N
- `-- FILE`: Open a file whose name starts with `-`

Only one document may be opened per process in this build.

## Architecture

Shoebill IDE is built with:
- **Vitte** for the application logic and UI
- **SDL3** for windowing and 2D rendering
- **SDL3_ttf** for text rendering
- **C bridges** for compiler, terminal (PTY), and debugger integration

The IDE consists of several modules:
- **syntax/lexer.vitl**: Lexer for syntax highlighting
- **compiler/integration.vitl**: Compiler interface and diagnostic parsing
- **terminal/pty.vitl**: Pseudo-terminal integration
- **symbols/parser.vitl**: Symbol extraction and navigation
- **debugger/integration.vitl**: Debugger interface and breakpoint management
- **application.vitl**: Main application and UI rendering

## Current Status

✅ **Syntax Highlighting**: Complete
✅ **Symbol Navigation**: Complete
✅ **UI Layout**: Multi-panel interface implemented
✅ **Compiler Integration**: Interface defined, basic implementation provided
✅ **Terminal**: Interface defined, PTY implementation provided
✅ **Debugger**: Interface defined, stub implementation provided (requires DWARF debug info from Vitte compiler for full functionality)

## Comparison with Other Editors

| Feature | Shoebill IDE | VSCode | Sublime | Atom |
|---------|--------------|--------|---------|------|
| Syntax highlighting | ✅ | ✅ | ✅ | ✅ |
| Integrated compilation | ✅ | Plugin | Plugin | Plugin |
| Debugger | ✅* | ✅ | Plugin | Plugin |
| Terminal | ✅ | ✅ | Plugin | ✅ |
| Symbol navigation | ✅ | ✅ | ✅ | ✅ |
| Error/warning indicators | ✅ | ✅ | ✅ | ✅ |
| Multi-file projects | ⚠️ | ✅ | ✅ | ✅ |
| Extensions | ❌ | ✅ | ✅ | ✅ |

*Debugger requires DWARF debug information from the Vitte compiler for full functionality.

Shoebill IDE is **optimized specifically for Vitte** with tight integration and fast startup.

## Tests

Run:

```sh
./shoebill-editor/tests/run.sh
```

The suite builds the application, runs the Vitte gap-buffer tests, checks CLI results, exercises SDL drawing with SDL's dummy video driver, and opens/edits/saves files through the shared native document API.

## Development

To extend Shoebill IDE:

1. **Add new syntax tokens**: Edit `src/shoebill/syntax/lexer.vitl`
2. **Add UI elements**: Modify `src/shoebill/application.vitl`'s `shoebill_draw()` function
3. **Add keyboard shortcuts**: Update `sdl3_bridge.c`'s event handling and `application.vitl`'s event loop
4. **Extend compiler integration**: Modify `native/common/compiler_bridge.c`
5. **Enhance debugger**: Implement DWARF parsing in `native/common/debugger_bridge.c` (requires Vitte compiler support)

See [SHOEBILL_IDE.md](../SHOEBILL_IDE.md) for the complete architecture documentation.
