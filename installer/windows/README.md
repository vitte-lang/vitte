# Windows installer

## Current support status

There is no supported native Windows compiler payload or installer. The
experimental Windows cross-build and Wine checks were disabled when the former
native code generator was removed. Windows packaging scripts fail closed until
a Windows-hosted `vittec` build using LLVM has passed the PE/COFF, runtime,
linker, and native execution checks.

The manifest at `manifest.json` records this status. A compiler target in LLVM
or an object file that happens to be PE/COFF is not enough to claim support.
The Windows driver, filesystem and module paths, runtime ABI, linker behavior,
installer lifecycle, and generated program execution all need native Windows
validation.

## Use Vitte from WSL2

WSL2 is currently the supported way to use Vitte on a Windows machine. It
produces Linux ELF programs inside WSL, not Windows `.exe` files.

```powershell
wsl --list --verbose
```

In an Ubuntu WSL2 shell:

```sh
git clone https://github.com/vitte-lang/vitte-core.git ~/src/vitte-core
cd ~/src/vitte-core
bash installer/linux/install.sh --user
```

The native Linux installer checks for LLVM 23.1.8 or newer and local C build
tools. It does not download LLVM automatically. Set `LLVM_CONFIG` to select a
specific installation when needed.

## Re-enabling Windows packaging

A release candidate needs a Windows-hosted compiler linked against a Windows
LLVM toolchain, LLVM verification and COFF object emission, a complete runtime
and system-linker path, and native tests for generated programs and external C
calls. The same candidate then needs install, update, repair, PATH, and
uninstall tests on Windows. Until that evidence exists, these scripts do not
produce a package.
