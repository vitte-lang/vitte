# Vitte debugger system

## LLVM debug information

The LLVM backend uses LLVM's DIBuilder C API to attach compile units, source
files, subprograms, lexical scopes, parameters, local-variable descriptions,
and source locations to LLVM IR. LLVM emits the platform debug format selected
by the target. The current line and procedure information path is tested with
LLVM 23.1.8 on macOS ARM64; coverage for optimized variable locations and other
object formats is incomplete.

The old assembly post-processor that inferred function boundaries from a
backend-specific text format has been removed. The compiler must emit source
locations at lowering time and let LLVM preserve them through code generation.

## Debugger frontend

`vitte-dbg` discovers GDB and LLDB, supports explicit backend selection, and
forwards arguments without invoking a shell. DAP mode delegates to an installed
LLDB DAP adapter. The frontend does not install a debugger or implement a
second DAP protocol stack.

`vitte debug PROGRAM` opens an existing executable. `vitte debug FILE.vit`
builds a temporary executable with debug information and starts the selected
native debugger. The DAP adapter and native debugger remain separate from the
compiler backend.

## Validation boundary

The LLVM debug checks exercise a small scalar/branch program and inspect the
emitted object debug information. They do not prove accurate optimized local
variable locations across all types or targets. Full variable and type support
requires correct LLVM debug types and storage locations for each Vitte type.
