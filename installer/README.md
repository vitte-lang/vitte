# Vitte installation and distribution

The native compiler now uses LLVM as its only code generation backend. The former external code generator
is not part of the build or a supported compiler path.

See [packaging and LLVM dependencies](../docs/installation/packaging.md) for
the per-platform package status, runtime-linkage policy, and redistribution
requirements. External APT, Homebrew, and MacPorts recipes live in separate
repositories and still need migration before they can distribute this LLVM
backend.

## Platform status

| Platform | Current state | Notes |
| --- | --- | --- |
| Linux | Development source install path present | Requires LLVM 23.1.8 or newer, Make, a C compiler, assembler, linker, and Python 3. Full release qualification is blocked by current LLVM backend test failures. |
| macOS | Development source install path present | Requires LLVM 23.1.8 or newer and Apple Command Line Tools. Full release qualification is blocked by current LLVM backend test failures. |
| macOS Universal 2 package | Builder requires LLVM installations for arm64 and x86_64 | The package bundles architecture-specific LLVM dylibs and their non-system dependency closure. It must be built and verified on Apple Silicon with Rosetta, and the full project suite must pass. |
| Windows | Native install unsupported | The former cross-build and Wine package path is disabled. WSL2 can run the Linux build; it does not produce Windows executables. |
| Other operating systems | Unsupported by the native installer | Do not infer support from LLVM target availability alone. |

The compiler currently supports only a subset of the Vitte language through
LLVM lowering. The installer's smoke checks exercise that subset. They do not
establish full standard-library or language-feature compatibility.

## Install on Linux

From a source checkout:

```sh
bash installer/linux/dependencies.sh --check
bash installer/linux/install.sh --user
```

The dependency check selects an installed `llvm-config` or CMake LLVM package.
It requires LLVM 23.1.8 or newer and does not download LLVM. To select a
particular installation:

```sh
LLVM_CONFIG=/path/to/llvm-config bash installer/linux/dependencies.sh --check
LLVM_CONFIG=/path/to/llvm-config bash installer/linux/install.sh --user
```

Distribution package mappings are best-effort because LLVM package names and
versions vary by release. The installer reports when the configured package
manager cannot provide a compatible LLVM version.

## Install on macOS

Install Apple Command Line Tools and LLVM 23.1.8 or newer, then run:

```sh
xcode-select --install
brew install llvm
bash installer/macos/dependencies.sh --check
bash installer/macos/install.sh --user
```

The system install can be selected with `--system` where supported. The
Universal 2 package builder requires separate local arm64 and x86_64 LLVM
installations (`LLVM_CONFIG_ARM64` and `LLVM_CONFIG_X86_64`) of the same version,
plus Rosetta. It does not fetch LLVM. Package creation was not run on this host
because an x86_64 LLVM installation is not available here.

## Build and verification

A source build needs LLVM development files and `llvm-config`; the default
shared link mode also needs a compatible LLVM shared runtime when `vittec`
starts. The installer does not install LLVM at runtime for you unless you
explicitly request dependency installation:

```sh
make LLVM_CONFIG=/path/to/llvm-config .bin/vittec
make llvm-native-check
```

`llvm-native-check` verifies the current LLVM scalar and control-flow slice.
The complete standard-library test suite still includes features not lowered by
the LLVM backend and therefore does not pass yet. Do not treat a successful
subset check as a release qualification.

`installer/common/dependencies.sh --check` is read-only. Installation can build
and stage a local compiler, but the platform package scripts retain their own
requirements and fail closed when validation evidence is missing.

## Windows

No native Windows package is available. See
[`windows/README.md`](windows/README.md) for the current status and WSL2
instructions. The Windows scripts do not install dependencies or claim native
support.

## Package lifecycle

The Linux and macOS installers record files they own and remove only unchanged
owned files during uninstall. They leave system-wide LLVM, C compilers, and
package-manager dependencies installed. Package publication, signing, and
notarization require their platform-specific release credentials and validation
runs; none of those steps is implied by a local source install.
