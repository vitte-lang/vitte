#!/usr/bin/env python3
"""Run deterministic compiler fuzz harnesses inside resource bounds."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys
import time

try:
    import resource
except ImportError:  # Windows harnesses are bounded by fixed input/iteration caps.
    resource = None  # type: ignore[assignment]


MAX_ITERATIONS = 100_000
MAX_SECONDS = 3_600
MAX_MEMORY_MIB = 4_096


def memory_limit(memory_mib: int):
    # macOS rejects RLIMIT_AS changes. Harness input caps and timeouts still apply.
    if resource is None or sys.platform == "darwin" or not hasattr(resource, "RLIMIT_AS"):
        return None
    memory_bytes = memory_mib * 1024 * 1024

    def apply_limit() -> None:
        _, hard_limit = resource.getrlimit(resource.RLIMIT_AS)
        if hard_limit != resource.RLIM_INFINITY:
            memory_bytes_limited = min(memory_bytes, hard_limit)
        else:
            memory_bytes_limited = memory_bytes
        resource.setrlimit(
            resource.RLIMIT_AS,
            (memory_bytes_limited, memory_bytes_limited),
        )
        if hasattr(resource, "RLIMIT_CORE"):
            resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

    return apply_limit


def run_harnesses(args: argparse.Namespace) -> None:
    started = time.monotonic()
    environment = os.environ.copy()
    environment["VITTE_FUZZ_ITERATIONS"] = str(args.iterations)
    limit = memory_limit(args.memory_mib)

    for raw_path in args.harnesses:
        executable = Path(raw_path).resolve()
        if not executable.is_file() or not os.access(executable, os.X_OK):
            raise RuntimeError(f"fuzz harness is missing or not executable: {executable}")
        remaining = args.seconds - (time.monotonic() - started)
        if remaining <= 0:
            raise TimeoutError(
                f"fuzz budget of {args.seconds}s expired before {executable.name}"
            )

        memory_description = (
            f"data-segment<={args.memory_mib}MiB"
            if limit is not None
            else "fixed per-harness input/allocation caps"
        )
        print(
            f"[fuzz] {executable.name}: iterations={args.iterations}, "
            f"input caps are enforced by the harness, memory={memory_description}, "
            f"remaining={remaining:.1f}s",
            flush=True,
        )
        command = [str(executable)]
        try:
            result = subprocess.run(
                command,
                env=environment,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                timeout=remaining,
                check=False,
                preexec_fn=limit,
            )
        except subprocess.TimeoutExpired as error:
            stdout = error.stdout or b""
            stderr = error.stderr or b""
            raise TimeoutError(
                f"fuzz harness exceeded the shared {args.seconds}s budget: "
                f"{executable.name}\n"
                f"stdout:\n{stdout[-8192:].decode('utf-8', errors='replace')}\n"
                f"stderr:\n{stderr[-8192:].decode('utf-8', errors='replace')}"
            ) from error

        if result.returncode != 0:
            raise RuntimeError(
                f"fuzz harness failed: {executable.name} (exit {result.returncode})\n"
                f"stdout:\n{result.stdout[-8192:].decode('utf-8', errors='replace')}\n"
                f"stderr:\n{result.stderr[-8192:].decode('utf-8', errors='replace')}"
            )

    elapsed = time.monotonic() - started
    if elapsed > args.seconds:
        raise TimeoutError(
            f"fuzz run used {elapsed:.1f}s, over the {args.seconds}s budget"
        )
    print(
        f"[fuzz] passed {len(args.harnesses)} deterministic harnesses in "
        f"{elapsed:.1f}s (max {args.seconds}s, {args.iterations} iterations each)"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--iterations", type=int, default=1_000)
    parser.add_argument("--memory-mib", type=int, default=512)
    parser.add_argument("harnesses", nargs="+")
    args = parser.parse_args()
    if not 1 <= args.seconds <= MAX_SECONDS:
        parser.error(f"--seconds must be in the range 1..{MAX_SECONDS}")
    if not 1 <= args.iterations <= MAX_ITERATIONS:
        parser.error(f"--iterations must be in the range 1..{MAX_ITERATIONS}")
    if not 64 <= args.memory_mib <= MAX_MEMORY_MIB:
        parser.error(f"--memory-mib must be in the range 64..{MAX_MEMORY_MIB}")
    if resource is None and os.name == "posix":
        parser.error("this Python runtime cannot apply the POSIX data-segment memory limit")
    try:
        run_harnesses(args)
    except (OSError, RuntimeError, TimeoutError) as error:
        print(f"[fuzz][error] {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
