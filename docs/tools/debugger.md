---
title: Vitte debugger
description: Native debugger launch, DWARF scope, DAP delegation, dependencies, and tested platforms.
permalink: /tools/debugger/
section: Tools
section_url: /tools/
---

# Vitte debugger

`vitte debug` and `vitte-dbg` launch an installed native GDB or LLDB. The frontend does not install a debugger. When given a `.vit` file, the driver builds a temporary executable with the available source-line debug level; when given an executable, it opens that binary directly.

## Debug information

With `-g1`, the compiler emits source line tables and procedure names. Verified LLDB runs on macOS ARM64 and GDB runs in a Debian 13 ARM64 container resolved source locations, stopped at line breakpoints, and showed procedure stack frames. The generated data does not include Vitte variable or type locations. Vitte locals, parameters, values, expression evaluation, and Vitte `setVariable` support are unavailable. `-g2` and `-g3` are rejected.

## Launch examples

```sh
vitte build -g1 main.vit
vitte debug ./build/program
vitte debug --backend lldb ./build/program
vitte debug ./main.vit -- "argument with spaces"
vitte debug --dap
```

The DAP frontend delegates its stdio stream to an installed `lldb-dap` or legacy `lldb-vscode`. GDB DAP is not provided. The tested DAP path verified initialization, launch, a source breakpoint, and a procedure stack frame on macOS ARM64. It is not a Vitte-specific DAP implementation.

## Limits

Debug builds write a versioned `.vitte-map.json` beside the executable. It records compiler source IDs, source paths, procedure symbols, and the Vitte line/column locations lowered into LLVM debug information. The platform DWARF line table remains authoritative for mapping native program counters to source locations; the map resolves module paths for DAP breakpoints and runtime reports. A source build can set breakpoints in imported `.vitl` files when its sidecar map is available.

When a debuggee exits through a compiler-generated runtime failure with source metadata, the hosted runtime emits an opt-in structured record when `VITTE_DEBUG_EVENTS=1`. The separately maintained VS Code DAP adapter enables this only for its debuggee and emits a standard DAP `output` event with source, line, column, and versioned error data. Direct calls to `vitte_assert` and `vitte_core_abort` have no source metadata, so their records do not identify a source location. The adapter does not promise resumable execution after an abort or signal; its integration is not changed by this compiler update.

The native debugger's own controls for registers, memory, disassembly, and native backtraces remain debugger features; this does not add Vitte source-level variable metadata. Attach, remote debugging, core-file integration, Vitte watchpoints, and a standard `package/debug` library are not implemented as Vitte features. DAP integration remains experimental and is not declared supported on a platform until its native CI scenario passes there. Current local platform evidence is listed in the compatibility matrix.

See [`DEBUGGER_SYSTEM.md`](https://github.com/vitte-lang/vitte/blob/main/DEBUGGER_SYSTEM.md) for the DWARF pipeline, tests, and exact DAP limits.
