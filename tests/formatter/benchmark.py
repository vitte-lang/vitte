#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Reproducible process-level timing for vitte-fmt on selected source files."""

from __future__ import annotations

import argparse
import statistics
import subprocess
import time
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("formatter", type=Path)
    parser.add_argument("--runs", type=int, default=12)
    parser.add_argument(
        "paths",
        nargs="*",
        type=Path,
        default=[Path("package/core/numeric.vitl"), Path("package/core/allocator.vitl")],
    )
    args = parser.parse_args()
    if args.runs < 1:
        parser.error("--runs must be positive")
    formatter = args.formatter.resolve()
    for path in args.paths:
        source = path.resolve()
        samples: list[float] = []
        expected_output: bytes | None = None
        for _ in range(args.runs):
            started = time.perf_counter()
            result = subprocess.run(
                [str(formatter), "--stdout", str(source)],
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                check=False,
            )
            samples.append(time.perf_counter() - started)
            if result.returncode:
                raise SystemExit(result.stderr.decode("utf-8", errors="replace"))
            if expected_output is not None and result.stdout != expected_output:
                raise SystemExit(f"non-deterministic output for {source}")
            expected_output = result.stdout
        size = source.stat().st_size
        median = statistics.median(samples)
        print(
            f"{source}: input={size} B output={len(expected_output or b'')} B "
            f"runs={args.runs} median={median * 1000:.2f} ms "
            f"throughput={size / median / 1024 / 1024:.2f} MiB/s"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
