# LLVM targets and cross-compilation status

## Architecture

Vitte delegates target code generation to LLVM's TargetMachine. `--target`
selects a target triple, and LLVM can emit a target object without a host
linker. A target triple or a successful object emission does not establish a
usable cross-compiled executable.

The compilation layers are distinct:

1. LLVM target backend and object generation.
2. Target ABI, relocation model, and object format.
3. Sysroot and target runtime availability.
4. Target linker and system libraries.
5. Execution on native hardware or a stated emulator.

## Evidence currently available

LLVM 23.1.8 is the only version validated in this checkout. Local focused tests
verify the host Mach-O object and a Linux x86_64 ELF object from the macOS ARM64
host. Those checks do not link or run the Linux output. The Windows target is
not a supported product target: no Windows-hosted compiler, runtime, PE/COFF
link path, or native execution test has passed.

The target inventory is implementation evidence only. LLVM may include more
architectures than this compiler, its runtime, and its driver can support.
The current native install scripts are scoped to Linux and macOS. The Windows
cross-build and Wine installer experiments were disabled after removing the
previous backend.

## Toolchain selection

Use `LLVM_CONFIG` or `LLVM_DIR` to select one local LLVM installation. The
`llvm-config` helper checks version, required components, host target, and
available target backends. It does not configure a target sysroot, C runtime,
SDK, system libraries, or cross linker. Missing link dependencies produce a
compiler diagnostic rather than a host-link fallback.

```sh
LLVM_CONFIG=/path/to/llvm-config make .bin/vittec
.bin/vittec --target=x86_64-unknown-linux-gnu --emit=obj -o module.o main.vit
```

## Matrix to build next

For each target, record separately: LLVM backend present, object format emitted,
linker available, runtime available, generated program executed, and host where
that execution took place. Do not combine these into a single “supported” flag.
