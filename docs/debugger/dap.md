# Debug Adapter Protocol

## Backend used

`vitte-dbg --dap` starts an LLDB DAP executable that is already installed. The
C launcher forwards the adapter's standard input and output unchanged, so
`Content-Length` framing, DAP requests, events, and capabilities are handled by
LLDB. It does not install LLDB, create a network listener, or implement another
DAP server. `vitte debug --dap` is the equivalent CLI entry point.

The executable lookup checks `PATH` for `lldb-dap`, `lldb-vscode`, and common
versioned `lldb-dap` names. On macOS, it also checks the active `DEVELOPER_DIR`,
the standard Xcode toolchain, and the Command Line Tools path. GDB DAP is not
currently supported; `--backend gdb --dap` returns an explicit error.

## Build and launch

Build the native executable before starting a DAP client:

```sh
vitte build -g1 main.vit
vitte debug --dap
```

Configure a DAP-capable editor or client to start `vitte-dbg --dap` as a
stdio adapter, and set its launch request's `program` to the built executable.
The adapter command does not accept a source file as its target; source
compilation is a separate `vitte build -g1` step. Native DAP arguments, if
provided directly to `vitte-dbg`, are forwarded to LLDB DAP.

The repository's VS Code extension currently has a separate TypeScript DAP
adapter. This C launcher has not replaced or consolidated that path, so the
terminal adapter and the extension adapter must not be presented as one
implementation or one validated feature set yet.

The data currently emitted by Vitte supports source-line locations and
procedure frames on the validated macOS ARM64 toolchain. The compiler does not
yet emit Vitte local-variable, parameter, global, or type DIEs with real
storage locations. LLDB DAP therefore cannot provide reliable Vitte locals,
watch expressions, or Vitte expression evaluation. A verified breakpoint or
frame must not be interpreted as evidence that variable inspection works.

## Validation

`tests/debugger/run.py` performs the following when LLDB DAP is installed:

- Exchanges DAP `initialize` and `disconnect` messages with the real adapter.
- On the validated macOS host, launches a compiled Vitte program.
- Verifies a source breakpoint in `add`, observes a breakpoint stop, and
  requests `stackTrace` to confirm that the top frame is `add`.

These checks do not validate other LLDB versions, Linux, Windows, other
architectures, or every DAP request. Unsupported functions remain those of
the installed LLDB DAP implementation, and Vitte-specific debug information
remains limited by the emitted DWARF.
