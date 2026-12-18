# Host build configurations

Select the configuration for the system that will run `vittec`:

```sh
cp configs/linux.mk config.mk
make
```

Available host configurations are `linux.mk`, `macos.mk`, `freebsd.mk`,
`netbsd.mk`, `openbsd.mk`, and `dragonfly.mk`. The files set toolchain defaults
and a default target architecture. Override `ARCH` on the `make` command line
when the compiler should default to another architecture, for example:

```sh
make ARCH=aarch64
make ARCH=riscv64
```

`ARCH` changes the default target embedded in `vittec`; it does not cross-build
the C compiler. For native Vitte program builds, `.bin/vitte` detects the host
OS and architecture. For cross builds, set `VITTE_TARGET` and
`VITTE_QBE_TARGET`, and set `CC` to the target C toolchain. Current QBE target
names include `amd64_sysv`, `amd64_apple`, `arm64`, `arm64_apple`, and `rv64`.

The driver has native target mappings for macOS, Linux, FreeBSD, NetBSD,
OpenBSD, and DragonFly BSD. QBE and a host C toolchain must be installed. The
native mappings have only been exercised on the host recorded in
[`../docs/platforms.md`](../docs/platforms.md); the other OS/architecture pairs
still need CI or native hardware validation. Windows is not configured: the
driver and compiler host build still use POSIX facilities, and the QBE Windows
ABI target alone does not provide a complete Windows toolchain/runtime path.
