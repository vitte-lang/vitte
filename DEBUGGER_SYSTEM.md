# Vitte debugger system

## Audited architecture

Vitte is a C compiler whose current native pipeline is `vittec` → QBE IL →
QBE assembly → the host C toolchain and linker. Source locations are stored in
the existing expression locations (`file`, `lineno`, `colno`). The QBE
emitter writes `dbgfile` records and `dbgloc` operations; the QBE binary tested
on the development host translates these into assembler `.file` and `.loc`
directives.

QBE does not emit a compilation unit or procedure DIEs. The new C assembly
augmenter in `debugger/dwarf/line_info.c` adds a minimal DWARF 4 compilation
unit and procedure address ranges based on the actual assembler symbols and
function end markers. The host assembler uses the existing `.file`/`.loc`
directives to create the line table. On macOS, the build keeps its object files
through `dsymutil` and writes the result beside the executable as `.dSYM`.
This gives source-line breakpoints and procedure names on the tested host; it
does not describe Vitte variables, types, or their runtime locations.
The generated CU is DWARF 4. The tested Apple assembler produced a DWARF 5
line-table contribution, which `dwarfdump --verify` accepted.

This behavior was checked against a real generated program on macOS ARM64:

- `vitte emit-ir` emitted `dbgfile` and `dbgloc` for `main` and `add`.
- QBE emitted `.file` and `.loc` directives in the assembly.
- A regular build has no Vitte DWARF; `vitte build -g1` generated a `.dSYM`
  whose CU contains `main` and `add` with actual function address ranges.
- `dwarfdump --verify` reported `No errors.` for the generated bundle.
- LLDB resolved `debug.vit:2`, stopped in `add`, displayed source context, and
  showed the `add` → `main` backtrace.
- LLDB could resolve a machine-symbol breakpoint on `main`, stop the process,
  show the ARM64 instruction, and produce a native backtrace.

The installed QBE command exposes its target list and a `-d` flag for dumping
internal debug information. It does not expose a documented `-g` switch in its
help output, and its generated assembly is not itself a complete DWARF unit.
The installed executable did not report a version. No QBE capabilities beyond
the observed behavior are claimed here.

The ELF branch was subsequently built and exercised in a disposable Debian 13
ARM64 container with QBE 1.2-3 and GCC 14.2. A Vitte executable ran there,
GNU `readelf` decoded its generated compilation unit, line table, and `main`
procedure DIE, and GNU GDB resolved `debugger-smoke.vit:2`, stopped in `add`,
and displayed the `add` → `main` backtrace. This validates the limited ELF
debug-info path for that Debian ARM64 environment; it is not evidence for
Linux x86_64, other distributions, or other ELF linkers/debuggers.

## Implemented frontend

`debugger/main.c` builds the `vitte-dbg` C executable. It discovers installed
GDB and LLDB executables from `PATH`, prefers LLDB on macOS and GDB on other
hosts, supports explicit backend selection, and forwards the program and its
arguments with `execv` without invoking a shell. `--list-backends`, `--help`,
and `--version` are supported. The frontend does not download or install a
debugger.

`vitte-dbg --dap` and `vitte debug --dap` start an installed `lldb-dap` (or
legacy `lldb-vscode`) adapter and pass its DAP stream directly through stdin and
stdout. The adapter is searched in `PATH`; on macOS, the active Xcode and
Command Line Tools locations are also checked. `--backend gdb --dap` is
rejected because this integration does not provide GDB's own DAP server.
Arbitrary DAP requests, events, and capabilities remain LLDB's responsibility;
Vitte does not implement a second DAP protocol stack in this executable.

On the current macOS ARM64 host, the official LLDB DAP adapter completed a real
initialize/disconnect exchange. An integration test also launched a compiled
Vitte binary, resolved a source breakpoint in `add`, stopped for that
breakpoint, and returned the `add` frame through `stackTrace`. This establishes
the tested DAP path for line breakpoints and procedure frames; it does not add
the missing Vitte type and variable DIEs. Locals, parameters, Vitte values,
`evaluate`, and Vitte `setVariable` support remain unavailable until the
compiler emits truthful type and location data.

`vitte debug PROGRAM` opens an existing native executable in the selected
backend. `vitte debug FILE.vit` builds a temporary native executable, starts
the backend, and removes that temporary directory when the backend exits.
The source build uses `-g1`. Program arguments for a `.vit` target follow `--`.
The command prints that source lines and procedure names are available while
local variables and Vitte type metadata are not.

The backend's own command language provides its own supported controls,
registers, memory inspection, disassembly, and native stack facilities. This
frontend does not translate or reimplement those features and does not claim
that they expose Vitte source variables. The user must install GDB or LLDB
separately.

## Versioned Vitte source maps and runtime failures

`vittec --source-map-output PATH SOURCE...` writes schema
`vitte.source-map` version 1 after successful semantic analysis and code
generation. The `sources` array maps compiler source IDs to their full source
paths. Each procedure entry identifies its source ID and lists the Vitte
line/column locations emitted as QBE `dbgloc` records. The driver requests this
map for `vitte build -g1`, stages it with the other temporary build files, and
moves it to `<output>.vitte-map.json` only after a successful native link.
DWARF remains authoritative for native program-counter to source-line mapping;
the sidecar preserves canonical module paths for DAP lookup, including
imported `.vitl` sources.

The hosted runtime writes a tab-delimited, percent-encoded
`VITTE_RUNTIME_ERROR` record to stderr only when `VITTE_DEBUG_EVENTS=1`.
It carries the schema version, source path, one-based line and column, stable
failure code, and message. The experimental TypeScript DAP adapter enables
that environment variable only for its debuggee and emits a standard DAP
`output` event with `source`, `line`, `column`, and a `data` object using
`vitte.runtime-error` schema version 1. Runtime failures that call `exit()` or
raise a signal remain terminal; the event reports their location and does not
make execution resumable.

The new source-map and runtime-event integration test exercises imported-module
breakpoints and a bounds failure through the TypeScript DAP adapter. The
current interactive host is macOS ARM64, outside the adapter's Linux x86_64
candidate support gate. A diagnostic-only test override can execute these
scenarios there, but it does not establish support. Native DAP remains
unadvertised until its exact compiler and adapter revisions pass on each
platform claimed by the project.

## Current command examples

```sh
make
vitte-dbg --list-backends
vitte build -g1 main.vit
vitte debug ./build/program
vitte debug --backend lldb ./build/program
vitte debug ./main.vit -- 'argument with spaces'
vitte debug --dap
```

For DAP, build the executable first with `vitte build -g1`; then configure a
DAP-capable client to launch `vitte-dbg --dap` over stdio. The launch request
must name the resulting executable. `vitte debug --dap` is the adapter process
entry point, not a command that selects a target itself.

In LLDB, source breakpoints can use `breakpoint set --file main.vit --line 12`.
Machine-symbol breakpoints, disassembly, native stack, registers, and memory
commands remain the native debugger's own features. Locals, arguments, Vitte
types, variable watchpoints, and Vitte expressions are not currently
available.

`-g`, `--debug`, and `-g1` select the implemented line-and-procedure level;
`-g0` disables it. `-g2` and `-g3` are rejected until Vitte type and variable
locations can be emitted. Optimization controls are not implemented for the
QBE backend. In debug builds, the hosted C runtime is compiled with `-g`.

## Components and non-implemented phases

| Area | Actual state |
| --- | --- |
| Source locations in AST/IR | Existing file, line, and column locations; QBE `dbgfile`/`dbgloc` emitted. |
| DWARF | Minimal DWARF 4 CU and procedure DIEs plus assembler line table; no Vitte type/variable DIEs or location expressions. |
| GDB / LLDB | Native debugger process launch; actual Vitte source-line debugging verified with LLDB on the current host. |
| Native symbol and instruction debugging | Verified locally with LLDB on a generated macOS ARM64 program. |
| Source line breakpoints | Verified with LLDB on macOS ARM64 and GDB in Debian 13 ARM64 container, both using `-g1`; other platforms remain unvalidated. |
| Locals, arguments, globals and Vitte types | Not emitted and not inspectable as Vitte values. |
| Expressions and variable mutation | Not implemented by Vitte. |
| DAP | The C launcher delegates stdio to installed LLDB DAP. On macOS ARM64, initialize/disconnect, Vitte launch, source breakpoint verification, breakpoint stop, and `stackTrace` frame `add` passed. This launcher has no Vitte-specific protocol layer. |
| VS Code and other editor adapters | The repository's VS Code extension already contains a separate TypeScript DAP adapter; it was not switched to this C launcher or validated in this phase. The two paths therefore remain distinct and need a later consolidation decision. Other editor adapters were not validated. |
| Threads, watchpoints, attach, cores, remote and crash reports | Not implemented by Vitte. Native backend capabilities are not presented as Vitte integration. |
| Standard `package/debug` | Not implemented. |
| Installers and website | `make install` and the shared Linux/macOS payload include `vitte-dbg`; the macOS package signing list includes it. A status page is prepared at `/tools/debugger/`; no package artifact was built, Windows has no native frontend payload, and the site was not deployed. |

## Platform evidence matrix

| Platform / architecture | Status | Evidence and scope |
| --- | --- | --- |
| macOS / ARM64 | Tested | Apple Clang, QBE, DWARF bundle validation, LLDB source breakpoint/backtrace, and LLDB DAP launch/breakpoint/stack trace. |
| Debian 13 / ARM64 | Tested | GCC, QBE 1.2-3, ELF DWARF read by GNU `readelf`, and GDB source breakpoint/backtrace in a disposable container. |
| Linux / x86_64 | Not tested | No end-to-end compiler, ELF debugger, or DAP run in this work. |
| macOS / x86_64 | Not tested | No Intel Mac was available. |
| Windows / x86, x86_64, ARM64 | Unsupported by this native frontend | It uses POSIX process APIs and the Vitte native pipeline has no validated PE/COFF + PDB debug path. WSL2 is a separate Linux environment and was not tested here. |
| FreeBSD, NetBSD, OpenBSD, DragonFly | Not tested | The shell driver recognizes some ELF targets, but this is not platform validation. |
| Other Linux distributions, libc variants, or architectures | Not tested | No compatibility is inferred from the Debian ARM64 result. |

## Build, installation, and tests

`make` builds `.bin/vitte-dbg`. `make install` installs the frontend in the
configured `BINDIR`; `make uninstall` removes that Vitte-owned executable.
Installing `vitte-dbg` does not install GDB or LLDB.

The `debugger` suite in `tests/debugger/run.py` exercises frontend help,
backend discovery, explicit backend selection, argument preservation (also
for paths with spaces), missing backend errors, DAP option forwarding, the
real LLDB DAP protocol handshake and (when the host is macOS with LLDB DAP)
launch, verified source breakpoint, stop, and `stackTrace` frame. When GDB is
installed, it also builds a Vitte sample and verifies a source-line stop and
backtrace. It checks the CLI's temporary-source-build handoff. The repository
test runner includes the suite and its build dependency.

Latest repository validation on this host: `make all` succeeded, the focused
debugger suite passed, and the complete `make check` finished with 16 suites
passing and 4 failing. The failures were `semantic`, `compiler-language`,
`qbe-native`, and `stdlib`; they report `never`-expression diagnostics and
integer-to-`f64` initializer errors in `package/core/numeric.vitl` and
`package/core/arithmetic.vitl`. The debugger suite passed in that same full
run. The debugger changes do not modify those standard-library sources.

After adding DAP launch coverage, the focused debugger suite passed again on
macOS ARM64, including a real LLDB DAP launch and source breakpoint. The same
focused suite also passed in a disposable Debian 13 ARM64 container with QBE
and GDB installed, including its automated GDB source-breakpoint/backtrace
check. `vitte doctor --verbose` found LLDB DAP through Xcode, and the shared
installer suite passed all 16 checks; its PowerShell parser check was skipped
because `pwsh` is unavailable on the macOS host.

A staged `make install`/`make uninstall` check also passed: it installed and
removed `vitte-dbg` and the debugger documentation under a temporary
`DESTDIR`.

The interactive host is macOS ARM64 with Apple Clang, LLDB, and LLDB DAP. A
separate Debian 13 ARM64 container with GCC, QBE, and GDB validated ELF source
breakpoints and backtraces. Linux x86_64, macOS x86_64, Windows, FreeBSD, other
operating systems, and other architectures are not validated by this work. No
performance benchmark has been run.

## Remaining work

The next compiler-side work is scopes, types, parameters, locals, constants,
and accurate variable locations after QBE register allocation. The current
line augmenter creates procedure DIEs and ranges from actual assembly symbols;
it deliberately does not infer local storage from AST bindings.

After that foundation, separate phases remain for Vitte variable formatting,
debug package APIs, crash reports, attach/core/remote sessions, sanitizer
workflows, platform-specific symbol formats, consolidation with the existing
VS Code DAP adapter, Windows support, release artifacts and checksums, site
deployment, and cross-platform integration tests. The language grammar and
compiler architecture were not changed for this frontend slice.
