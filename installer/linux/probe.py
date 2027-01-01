#!/usr/bin/env python3
"""Measure LLVM object emission only; this does not certify Linux installers."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TARGETS = {
    "i386": "i386-linux-gnu", "i486": "i486-linux-gnu",
    "i586": "i586-linux-gnu", "i686": "i686-linux-gnu",
    "amd64": "x86_64-linux-gnu", "armv5": "armv5-linux-gnueabi",
    "armv6": "armv6-linux-gnueabi", "armv6hf": "armv6-linux-gnueabihf",
    "armv7": "armv7-linux-gnueabi", "armv7hf": "armv7-linux-gnueabihf",
    "arm64": "aarch64-linux-gnu", "riscv32": "riscv32-linux-gnu",
    "riscv64": "riscv64-linux-gnu", "powerpc": "powerpc-linux-gnu",
    "powerpc64": "powerpc64-linux-gnu", "powerpc64le": "powerpc64le-linux-gnu",
    "mips": "mips-linux-gnu", "mipsel": "mipsel-linux-gnu",
    "mips64": "mips64-linux-gnuabi64", "mips64el": "mips64el-linux-gnuabi64",
    "sparc": "sparc-linux-gnu", "sparc64": "sparcv9-linux-gnu",
    "s390x": "s390x-linux-gnu", "loongarch32": "loongarch32-linux-gnu",
    "loongarch64": "loongarch64-linux-gnu",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", type=Path, default=ROOT / ".bin/vittec")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    version = (ROOT / "VERSION").read_text().strip()
    results = []
    with tempfile.TemporaryDirectory(prefix="vitte-object-probe-") as tmp:
        source = Path(tmp) / "probe.vit"
        source.write_text("proc answer() -> i32\n    return 0\n")
        for name, triple in TARGETS.items():
            obj = Path(tmp) / (name + ".o")
            entry = {"architecture": name, "triple": triple, "scope": "object-only"}
            try:
                proc = subprocess.run(
                    [str(args.compiler.resolve()), "build", str(source), "--emit=obj",
                     "--target=" + triple, "-o", str(obj)],
                    capture_output=True, text=True, timeout=30)
                entry["exit_code"] = proc.returncode
                entry["diagnostic"] = (proc.stderr or proc.stdout)[-2000:].replace(tmp, "<tmp>")
                header = obj.read_bytes()[:20] if obj.exists() else b""
                if proc.returncode == 0 and len(header) == 20 and header[:4] == b"\x7fELF" and header[5] in (1, 2):
                    entry.update(status="elf-emitted", elf_class=header[4],
                                 byte_order="little" if header[5] == 1 else "big",
                                 machine=struct.unpack(("<" if header[5] == 1 else ">") + "H", header[18:20])[0])
                else:
                    entry["status"] = "failed"
            except (OSError, subprocess.TimeoutExpired) as error:
                entry.update(status="failed", diagnostic=str(error))
            results.append(entry)
    report = json.dumps({"vitte_version": version, "scope": "LLVM object emission only; no linking or runtime validation",
                         "results": results}, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(report)
    else:
        print(report, end="")


if __name__ == "__main__":
    main()
