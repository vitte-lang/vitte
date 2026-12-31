#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Run the simple, intermediate, and advanced examples in package manuals."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
PACKAGES = ("core", "io", "math")


def examples_from_manual(package: str) -> list[tuple[str, str, str]]:
    manual = ROOT / "package" / package / "documentation.txt"
    text = manual.read_text(encoding="utf-8")
    section_start = text.find("PRACTICAL EXAMPLES")
    section_end = text.find("ALPHABETICAL SYMBOL INDEX", section_start)
    if section_start < 0 or section_end < 0:
        raise ValueError(f"{manual}: practical-example section or alphabetical index is missing")
    lines = text[section_start:section_end].splitlines()
    found: list[tuple[str, str, str]] = []
    index = 0
    while index < len(lines):
        heading = lines[index].strip()
        level = next((name for name in ("Simple", "Intermediate", "Advanced")
                      if heading.startswith(name) and heading.endswith(":")), None)
        if level is None:
            index += 1
            continue
        index += 1
        if index >= len(lines) or not lines[index].startswith("EXPECTED STDOUT (JSON): "):
            raise ValueError(f"{manual}: {level} example has no JSON expected-stdout declaration")
        expected = json.loads(lines[index].partition(": ")[2])
        if not isinstance(expected, str):
            raise ValueError(f"{manual}: {level} example expected stdout must be a JSON string")
        index += 1
        source_lines: list[str] = []
        while index < len(lines) and lines[index].startswith("    "):
            source_lines.append(lines[index][4:])
            index += 1
        source = "\n".join(source_lines).strip() + "\n"
        if not source.strip():
            raise ValueError(f"{manual}: {level} example has no source")
        found.append((level, source, expected))
    if [level for level, _, _ in found] != ["Simple", "Intermediate", "Advanced"]:
        raise ValueError(f"{manual}: expected exactly one simple, intermediate, and advanced example")
    return found


def validate(package: str, level: str, source: str, expected_stdout: str) -> str | None:
    environment = os.environ.copy()
    environment.update({
        "VITTE_ROOT": str(ROOT),
        "VITTE_PATH": str(ROOT / "package"),
        "VITTEC": str(ROOT / ".bin" / "vittec"),
    })
    environment["PATH"] = str(ROOT / "scripts") + os.pathsep + environment.get("PATH", os.defpath)
    with tempfile.TemporaryDirectory(prefix="vitte-package-doc-") as temporary:
        source_path = Path(temporary) / "example.vit"
        source_path.write_text(source, encoding="utf-8")
        try:
            result = subprocess.run(
                ["vitte", "run", "example.vit"],
                cwd=temporary,
                env=environment,
                text=True,
                capture_output=True,
                shell=False,
                timeout=30,
            )
        except subprocess.TimeoutExpired:
            return f"{package} {level} example exceeded the 30-second execution limit"
    if result.returncode:
        detail = (result.stdout + result.stderr).strip().replace("\n", " | ")
        return f"{package} {level} example failed with exit status {result.returncode}: {detail}"
    actual = result.stdout.replace("\r\n", "\n")
    if actual != expected_stdout:
        return f"{package} {level} example stdout mismatch: expected {expected_stdout!r}, received {actual!r}"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package", choices=PACKAGES, help="validate one package (default: all)")
    args = parser.parse_args()
    selected = (args.package,) if args.package else PACKAGES
    failures: list[str] = []
    checked = 0
    for package in selected:
        for level, source, expected in examples_from_manual(package):
            checked += 1
            error = validate(package, level, source, expected)
            if error:
                failures.append(error)
            else:
                print(f"{package} {level.lower()} example: passed")
    for failure in failures:
        print(f"FAIL: {failure}")
    print(f"Package documentation examples validated: {checked - len(failures)}/{checked}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
