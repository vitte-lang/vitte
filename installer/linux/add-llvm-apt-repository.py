#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Add a signed apt.llvm.org repository for a supported LLVM major version."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import urllib.request

KEY_URL = "https://apt.llvm.org/llvm-snapshot.gpg.key"
KEY_FINGERPRINT = "6084F3CF814B57C1CF12EFD515CF4D18AF4F7421"
SUPPORTED_CODENAMES = {
    "bookworm", "trixie", "forky", "jammy", "noble", "plucky", "resolute",
}


def run(*args: str, capture: bool = False) -> str:
    result = subprocess.run(args, check=False, text=True, capture_output=capture)
    if result.returncode:
        detail = (result.stderr or result.stdout or "").strip()
        raise RuntimeError(f"{args[0]} failed: {detail}")
    return result.stdout.strip() if capture else ""


def os_release() -> dict[str, str]:
    values: dict[str, str] = {}
    for line in Path("/etc/os-release").read_text(encoding="utf-8").splitlines():
        if "=" not in line or line.startswith("#"):
            continue
        key, value = line.split("=", 1)
        values[key] = value.strip().strip('"').strip("'")
    return values


def main() -> int:
    try:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--major", type=int, choices=(22, 23), default=23,
                            help="LLVM major release to add (default: 23)")
        args = parser.parse_args()
        release = os_release()
        distro = release.get("ID", "").lower()
        codename = release.get("VERSION_CODENAME", "").lower()
        if distro not in {"debian", "ubuntu"} or codename not in SUPPORTED_CODENAMES:
            raise RuntimeError(
                f"apt.llvm.org LLVM setup is not configured for {distro}/{codename}; "
                "install a supported LLVM toolchain manually and set LLVM_CONFIG"
            )
        if os.geteuid() != 0:
            raise RuntimeError("run this helper through sudo to write apt repository configuration")
        with tempfile.TemporaryDirectory(prefix="vitte-llvm-apt-") as temporary:
            work = Path(temporary)
            key_file = work / "llvm-snapshot.gpg.key"
            with urllib.request.urlopen(KEY_URL, timeout=30) as response:
                key_file.write_bytes(response.read())
            fingerprint = run(
                "gpg", "--show-keys", "--with-colons", str(key_file), capture=True
            )
            fingerprints = [
                line.split(":")[9]
                for line in fingerprint.splitlines()
                if line.startswith("fpr:") and len(line.split(":")) > 9
            ]
            if KEY_FINGERPRINT not in fingerprints:
                raise RuntimeError("downloaded LLVM apt signing key has an unexpected fingerprint")
            keyring = work / "apt.llvm.org.gpg"
            run("gpg", "--dearmor", "--output", str(keyring), str(key_file))
            keyring_destination = Path("/usr/share/keyrings/apt.llvm.org.gpg")
            keyring_destination.parent.mkdir(parents=True, exist_ok=True)
            keyring_destination.write_bytes(keyring.read_bytes())
            keyring_destination.chmod(0o644)
            repository = (
                f"deb [signed-by={keyring_destination}] https://apt.llvm.org/{codename}/ "
                f"llvm-toolchain-{codename}-{args.major} main\n"
            )
            Path(f"/etc/apt/sources.list.d/vitte-llvm-{args.major}.list").write_text(
                repository, encoding="ascii"
            )
        run("apt-get", "update")
        print(f"Configured the signed LLVM {args.major} apt repository for {distro}/{codename}.")
        return 0
    except (OSError, RuntimeError) as error:
        print(f"LLVM apt repository setup failed: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
