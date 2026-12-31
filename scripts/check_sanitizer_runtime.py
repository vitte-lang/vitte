#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Probe sanitizer compiler runtimes by compiling and starting C/C++ probes."""

from __future__ import annotations

import argparse
import shlex
import subprocess
import tempfile
from pathlib import Path


def probe(compiler: str, language: str, sanitizer: str, root: Path) -> str | None:
    source = root / f"probe.{language}"
    program = root / f"probe-{language}"
    source.write_text(
        "#include <stdlib.h>\n"
        "int main(void) { int *p = (int *)malloc(sizeof(int)); "
        "if (!p) return 2; *p = 17; int result = *p; free(p); "
        "return result == 17 ? 0 : 1; }\n",
        encoding="utf-8",
    )
    compiler_path = Path(compiler).expanduser()
    compiler_command = [str(compiler_path)] if compiler_path.is_file() else shlex.split(compiler)
    command = [*compiler_command, f"-fsanitize={sanitizer}",
        str(source), "-o", str(program)]
    built = subprocess.run(command, capture_output=True, text=True, check=False)
    if built.returncode:
        return f"{language} runtime link failed:\n{built.stderr.strip()}"
    ran = subprocess.run([str(program)], capture_output=True, text=True, check=False)
    if ran.returncode:
        details = ran.stderr.strip() or ran.stdout.strip() or f"exit {ran.returncode}"
        return f"{language} runtime startup failed:\n{details}"
    return None


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", required=True)
    parser.add_argument("--cxx", required=True)
    parser.add_argument("--sanitizer", required=True,
        choices=("address", "undefined", "leak", "thread", "memory"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="vitte-sanitizer-probe-") as temporary:
        root = Path(temporary)
        failures = [failure for compiler, language in
            ((args.cc, "c"), (args.cxx, "c++"))
            if (failure := probe(compiler, language, args.sanitizer, root))]
    if failures:
        print(f"sanitizer runtime '{args.sanitizer}' is unavailable or failed its startup probe")
        for failure in failures:
            print(failure)
        return 1
    print(f"sanitizer runtime '{args.sanitizer}' linked and started for C and C++")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
