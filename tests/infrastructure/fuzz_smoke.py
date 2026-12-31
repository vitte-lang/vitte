#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Deterministic, bounded lexer/parser smoke fuzzing; generated programs never run."""

import argparse
import random
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory


TOKENS = [
    "proc", "main", "const", "mut", "if", "else", "while", "for", "return",
    "true", "false", "null", "i8", "i32", "i64", "u64", "f64", "String",
    "=", "+", "-", "*", "/", "==", "!=", "&&", "||", "->", ":", ",",
    "(", ")", "[", "]", "#", "@", "\"text\\n\"", "\t", "é", "λ", "🙂",
]


def generate(rng: random.Random, index: int) -> str:
    kind = index % 5
    if kind == 0:
        return "proc main()\n    " + " ".join(rng.choices(TOKENS, k=rng.randint(1, 80))) + "\n"
    if kind == 1:
        depth = rng.randint(1, 64)
        return "proc main()\n    const result = " + "(" * depth + "1" + ")" * rng.randint(0, depth) + "\n"
    if kind == 2:
        identifier = "v" + "x" * rng.randint(1, 1024)
        return f"proc main()\n    const {identifier}: i32 = {rng.randrange(-2**31, 2**31)}\n"
    if kind == 3:
        parts = ["proc main()", "    const values = [1, 2, 3]", "    if true"]
        parts.extend("        " + " " * rng.randrange(0, 5) + rng.choice(TOKENS) for _ in range(rng.randrange(1, 12)))
        return "\n".join(parts) + ("" if rng.randrange(2) else "\n")
    raw = "".join(rng.choices(TOKENS, k=rng.randint(1, 120)))
    return f'proc main()\n    const value = "{raw}"\n'


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("--seed", type=int, default=20261217)
    parser.add_argument("--cases", type=int, default=48)
    parser.add_argument("--timeout", type=float, default=5.0)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    root = args.root.resolve()
    compiler = args.compiler.resolve()
    rng = random.Random(args.seed)
    failures = root / ".cache/test-reports/fuzz-failures"
    failures.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="vitte-fuzz-") as temporary:
        directory = Path(temporary)
        for index in range(args.cases):
            source = generate(rng, index)
            fixture = directory / f"case-{index:04d}.vit"
            fixture.write_text(source, encoding="utf-8")
            try:
                result = subprocess.run(
                    [str(compiler), "--check", str(fixture)],
                    cwd=root,
                    stdin=subprocess.DEVNULL,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    timeout=args.timeout,
                    check=False,
                )
            except subprocess.TimeoutExpired:
                status, detail = "TIMEOUT", f"over {args.timeout:g}s"
            except OSError as error:
                status, detail = "ERROR", str(error)
            else:
                if result.returncode < 0 or 128 < result.returncode <= 192:
                    status, detail = "CRASH", f"signal/exit {result.returncode}"
                elif result.returncode == 255:
                    status, detail = "CRASH", "compiler returned fatal status 255"
                else:
                    continue
            repro = failures / f"seed-{args.seed}-case-{index:04d}.vit"
            repro.write_text(source, encoding="utf-8")
            print(f"{status}: seed={args.seed} case={index} ({detail}); reproducer={repro}")
            return 1
    print(f"Fuzz smoke passed: {args.cases} inputs, seed={args.seed}; no generated program executed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
