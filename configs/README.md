# Host build configurations

The Makefile requires GNU Make. It uses GNU conditionals and functions, so the
`.POSIX` mode and BSD Make are not supported. The system GNU Make 3.81 shipped
on some macOS releases is sufficient for the current recipes; Homebrew `gmake`
is also supported.

Select the configuration for the system that will run `vittec`:

```sh
cp configs/linux.mk config.mk
make
```

The host build requires LLVM 23.1.8 or newer with the Core, Analysis, Passes,
BitWriter, ORC JIT, and host target components. `scripts/llvm_toolchain.py`
selects a compatible local `llvm-config` from `LLVM_CONFIG`, `LLVM_DIR`,
`CMAKE_PREFIX_PATH`, standard LLVM prefixes, or `PATH`. It never downloads
LLVM. `LLVM_LINK_MODE=shared` is the default; set it to `static` when the
selected LLVM installation provides static libraries.

`ARCH` changes the default target embedded in `vittec`; it does not cross-build
the C compiler. `vitte build --target=TRIPLE` configures LLVM code generation,
while `.bin/vitte` also needs a target-capable C linker, SDK or sysroot, and
runtime for a linked executable. The currently validated driver cross-build
path is macOS ARM64 to macOS x86_64. LLVM listing a target backend does not
prove that a Vitte ABI, runtime, linker, or executable has been validated for
that platform.

The native installer supports Linux x86_64, AArch64, and RISC-V 64 when a
compatible LLVM installation and C toolchain are available. Other operating
systems and architectures still require native CI or hardware validation.
Windows does not yet have a validated native compiler package or runtime.

GNU Make is the full build, install, and test interface. CMake is kept as a
developer route for `vittec` and uses the same LLVM selector and API probe. See
[`docs/build-system.md`](../docs/build-system.md) for CMake, Ninja, profiles,
sanitizers, and toolchain details.
