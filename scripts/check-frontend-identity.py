#!/usr/bin/env python3
"""Check the built native frontend and C17 seed advertise their identities."""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path


EXPECTED_FRONTENDS = (
    ("native frontend", "Vitte command dispatcher"),
    ("C17 bootstrap seed", "C17 bootstrap"),
)


def inspect(binary: Path, label: str, expected_frontend: str, version: str) -> None:
    if not binary.is_file():
        raise ValueError(f"{label} executable is missing: {binary}")

    try:
        result = subprocess.run(
            [str(binary), "--version"],
            check=False,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=15,
        )
    except subprocess.TimeoutExpired as error:
        raise ValueError(f"{label} --version timed out after 15 seconds") from error

    output = result.stdout + result.stderr
    lines = output.splitlines()
    expected_version = f"vitte {version}"
    expected_identity = f"frontend: {expected_frontend}"
    if result.returncode != 0:
        raise ValueError(
            f"{label} --version exited {result.returncode}: {output.strip()}"
        )
    if not lines or lines[0].strip() != expected_version:
        raise ValueError(
            f"{label} reported version {lines[0].strip() if lines else '<empty>'!r}; "
            f"expected {expected_version!r}"
        )
    if expected_identity not in lines:
        raise ValueError(
            f"{label} did not report {expected_identity!r}: {output.strip()}"
        )
    print(f"[frontend-identity] {label}: {expected_version}; {expected_identity}")


def main(argv: list[str]) -> int:
    if len(argv) != 4:
        print(
            "usage: check-frontend-identity.py NATIVE SEED VERSION_FILE",
            file=sys.stderr,
        )
        return 2
    native, seed, version_file = map(Path, argv[1:])
    try:
        version = version_file.read_text(encoding="utf-8").strip()
        if not version:
            raise ValueError(f"version file is empty: {version_file}")
        for binary, (label, frontend) in zip(
            (native, seed), EXPECTED_FRONTENDS, strict=True
        ):
            inspect(binary, label, frontend, version)
    except (OSError, ValueError) as error:
        print(f"[frontend-identity][error] {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
