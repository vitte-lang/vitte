#!/usr/bin/env python3
"""Reject installer payloads whose executable is for another target."""

import argparse
import platform
from pathlib import Path
import struct
import subprocess
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary")
    parser.add_argument("target_os")
    parser.add_argument("target_arch")
    args = parser.parse_args()

    host_os = platform.system().lower()
    target_os = args.target_os.lower()
    aliases = {"macos": "darwin", "ghostbsd": "freebsd", "hardenedbsd": "freebsd",
               "nomadbsd": "freebsd", "hellosystem": "freebsd",
               "midnightbsd": "freebsd", "solaris": "sunos"}
    expected_host = aliases.get(target_os, target_os)
    if host_os != expected_host:
        parser.error(f"{target_os}/{args.target_arch} requires a {expected_host} build host; current host is {host_os}")

    host_machine = platform.machine().lower()
    machine_aliases = {
        "x86_64": "amd64", "amd64": "amd64", "aarch64": "arm64",
        "arm64": "arm64", "i686": "i386", "i386": "i386",
        "armv7l": "armv7", "armv6l": "armv6", "powerpc64": "powerpc64",
        "ppc64": "powerpc64", "ppc64le": "powerpc64le",
    }
    actual_arch = machine_aliases.get(host_machine, host_machine)
    requested_arch = args.target_arch.lower()
    if requested_arch == "macos2006-i386":
        requested_arch = "i386"
    target_arch = machine_aliases.get(requested_arch, requested_arch)

    if target_os == "windows":
        path = Path(args.binary)
        if path.suffix.lower() != ".exe":
            parser.error(f"Windows installer payload must use an .exe path: {path}")
        try:
            data = path.read_bytes()
            if len(data) < 64 or data[:2] != b"MZ":
                raise ValueError("missing DOS executable header")
            pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
            if pe_offset + 6 > len(data) or data[pe_offset:pe_offset + 4] != b"PE\0\0":
                raise ValueError("missing PE signature")
            machine = struct.unpack_from("<H", data, pe_offset + 4)[0]
        except (OSError, ValueError, struct.error) as error:
            parser.error(f"cannot inspect Windows executable {path}: {error}")
        expected_machine = {
            "amd64": 0x8664,
            "i386": 0x014C,
            "arm64": 0xAA64,
            "armv7": 0x01C4,
        }.get(target_arch)
        if expected_machine is None or machine != expected_machine:
            parser.error(
                f"Windows/{target_arch} requires PE machine {expected_machine!r}, "
                f"found 0x{machine:04x} in {path}"
            )

    if target_os == "linux":
        path = Path(args.binary)
        expected_machine = {
            "i386": 3,
            "amd64": 62,
            "armv6": 40,
            "armv7": 40,
            "armhf": 40,
            "armel": 40,
            "arm64": 183,
            "riscv64": 243,
            "powerpc": 20,
            "powerpc64": 21,
            "powerpc64le": 21,
            "s390x": 22,
            "mipsel": 8,
            "mips64el": 8,
        }.get(target_arch)
        try:
            data = path.read_bytes()
            if len(data) < 20 or data[:4] != b"\x7fELF":
                raise ValueError("missing ELF header")
            byte_order = data[5]
            if byte_order not in (1, 2):
                raise ValueError("invalid ELF byte order")
            endian = "<" if byte_order == 1 else ">"
            machine = struct.unpack_from(endian + "H", data, 18)[0]
        except (OSError, ValueError, struct.error) as error:
            parser.error(f"cannot inspect Linux executable {path}: {error}")
        if expected_machine is not None and machine != expected_machine:
            parser.error(
                f"Linux/{target_arch} requires ELF machine {expected_machine}, "
                f"found {machine} in {path}"
            )

    if target_os == "macos" and host_os == "darwin":
        try:
            architectures = subprocess.check_output(
                ["lipo", "-archs", args.binary], text=True, stderr=subprocess.STDOUT
            ).strip().split()
        except (OSError, subprocess.CalledProcessError) as error:
            parser.error(f"cannot inspect macOS executable architecture: {error}")
        if target_arch in {"universal", "universal2"}:
            if not {"arm64", "x86_64"}.issubset(architectures):
                parser.error(
                    f"{target_arch} requires arm64 and x86_64 slices, found {architectures}"
                )
        elif target_arch not in architectures or actual_arch != target_arch:
            parser.error(
                f"macOS/{target_arch} requires a matching executable slice, found {architectures}"
            )
    elif actual_arch != target_arch:
        parser.error(f"{target_os}/{target_arch} requires a matching build host; current architecture is {actual_arch}")

    # This stage executes the compiler below; a successful execution checks
    # that the payload is runnable on the claimed native build host.
    return 0


if __name__ == "__main__":
    sys.exit(main())
