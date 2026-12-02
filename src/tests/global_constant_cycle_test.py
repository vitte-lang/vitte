#!/usr/bin/env python3
"""Require both shipped compilers to reject a global constant cycle cleanly."""

from __future__ import annotations

import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / "src/tests/global_constant_cycle.vit"
EXPECTED_CODE = "E1504"


def verify(compiler: Path) -> None:
    if not compiler.is_file():
        raise AssertionError(f"compiler executable is missing: {compiler}")
    executable_suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory(prefix="vitte-constant-cycle-") as directory:
        output = Path(directory) / f"must-not-exist{executable_suffix}"
        command = [
            str(compiler),
            "compile",
            str(FIXTURE),
            "--quiet",
            "--no-color",
            "-o",
            str(output),
        ]
        try:
            result = subprocess.run(
                command,
                cwd=ROOT,
                capture_output=True,
                text=True,
                encoding="utf-8",
                errors="replace",
                check=False,
                timeout=15,
            )
        except subprocess.TimeoutExpired as error:
            raise AssertionError(
                f"constant-cycle rejection timed out: {shlex.join(command)}"
            ) from error

        diagnostic = result.stdout + result.stderr
        if result.returncode != 1:
            raise AssertionError(
                f"expected a source-error exit (1), got {result.returncode}: "
                f"{shlex.join(command)}\nstdout:\n{result.stdout}\nstderr:\n{result.stderr}"
            )
        if EXPECTED_CODE not in diagnostic:
            raise AssertionError(
                f"expected {EXPECTED_CODE} for a constant cycle: "
                f"{shlex.join(command)}\n{diagnostic}"
            )
        if output.exists():
            raise AssertionError(
                f"invalid constant-cycle program produced an executable: {output}"
            )
        sanitizer_markers = (
            "AddressSanitizer",
            "LeakSanitizer",
            "UndefinedBehaviorSanitizer",
            "runtime error:",
        )
        if any(marker in diagnostic for marker in sanitizer_markers):
            raise AssertionError(
                f"sanitizer output appeared while rejecting invalid source:\n{diagnostic}"
            )
    print(f"[constant-cycle] {compiler.name}: clean E1504 rejection")


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print("usage: global_constant_cycle_test.py NATIVE SEED", file=sys.stderr)
        return 2
    try:
        verify(Path(argv[1]).resolve())
        verify(Path(argv[2]).resolve())
    except (OSError, AssertionError) as error:
        print(f"[constant-cycle][error] {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
