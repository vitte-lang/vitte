# Platform notes for Lesson 1

The recorded shell is Bash on macOS. These commands are equivalent examples;
they do not imply that this course was executed on every platform.

| Task | macOS / Linux shell | Windows PowerShell |
| --- | --- | --- |
| Show the current folder | `pwd` | `Get-Location` |
| List files | `ls` | `Get-ChildItem` |
| Change folders | `cd name` | `Set-Location name` |
| Create a folder | `mkdir name` | `New-Item -ItemType Directory name` |
| Clear the terminal | `clear` | `Clear-Host` |
| Find Vitte | `command -v vitte` | `Get-Command vitte` |
| Check a file | `vitte check main.vit` | `vitte check main.vit` |
| Run a file | `vitte run main.vit` | `vitte run main.vit` |

Vitte source uses the `.vit` extension on all platforms. Native output names,
available LLVM targets, runtime libraries, and linkers depend on the selected
toolchain; consult the [compatibility guide](../../../../docs/compatibility.md)
before treating an object-format target as a runnable platform. The course
examples were compiled and run on macOS arm64 only.
