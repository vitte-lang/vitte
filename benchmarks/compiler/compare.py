#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Compare shared measurements while reporting missing provenance explicitly."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any


def load(path: Path) -> dict[str, Any]:
    value = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(value, dict):
        raise ValueError(f"{path} does not contain a JSON object")
    return value


def legacy_cpu(host: dict[str, Any]) -> str | None:
    value = host.get("cpuModel") or host.get("processor")
    return value.strip() if isinstance(value, str) else None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("after", type=Path, help="industrial benchmark JSON")
    parser.add_argument("before", type=Path, nargs="+", help="legacy QBE benchmark JSON files")
    args = parser.parse_args()
    try:
        after = load(args.after)
        after_host = after.get("host", {})
        after_fixture = after.get("fixtures", {}).get("frontend", {})
        after_phase = after.get("phases", {}).get("frontendCheck", {})
        if not after_phase:
            print("No current frontendCheck phase exists", file=sys.stderr)
            return 2
        for before_path in args.before:
            before = load(before_path)
            old_host = before.get("host", {})
            old_fixture = before.get("fixture", {})
            old_phase = before.get("phases", {}).get("frontendCheck", {})
            reasons: list[str] = []
            if old_host.get("system") != after_host.get("system"):
                reasons.append("operating system differs")
            if old_host.get("machine") != after_host.get("machine"):
                reasons.append("machine architecture differs")
            if old_host.get("release") != after_host.get("release"):
                reasons.append("operating-system release differs")
            old_cpu, new_cpu = legacy_cpu(old_host), legacy_cpu(after_host)
            if old_cpu and new_cpu and old_cpu != new_cpu:
                reasons.append(f"CPU model differs ({old_cpu!r} vs {new_cpu!r})")
            old_memory = old_host.get("memoryBytes")
            new_memory = after_host.get("physicalMemoryBytes")
            if old_memory is not None and new_memory is not None and old_memory != new_memory:
                reasons.append("physical memory size differs")
            new_path = after_fixture.get("path")
            if old_fixture.get("path") != new_path:
                reasons.append("frontend fixture path differs")
            if old_fixture.get("bytes") != after_fixture.get("bytes"):
                reasons.append("frontend fixture byte count differs")
            if old_fixture.get("lines") != after_fixture.get("lines"):
                reasons.append("frontend fixture line count differs")
            if not old_phase or "medianSeconds" not in old_phase:
                reasons.append("legacy frontendCheck samples are missing")
            old_mode = str(before.get("mode", "")).lower()
            new_mode = str(after.get("method", {}).get("filesystemCache", "")).lower()
            if "warm" not in old_mode or "warm" not in new_mode:
                reasons.append("filesystem cache state is not matched as warm")
            if before.get("warmupIterations") != after.get("method", {}).get("warmupIterations"):
                reasons.append("warm-up iteration count differs")

            print(f"Before: {before_path}")
            if reasons:
                print("  comparison: unavailable")
                for reason in reasons:
                    print(f"  reason: {reason}")
                continue

            old_value = float(old_phase["medianSeconds"])
            new_value = float(after_phase["p50"])
            change = ((new_value - old_value) / old_value * 100.0) if old_value else None
            old_samples = old_phase.get("samplesSeconds", [])
            old_has_digest = bool(old_fixture.get("sha256"))
            old_has_commands = bool(before.get("commands"))
            provenance = "complete" if old_has_digest and old_has_commands else "incomplete"
            print("  phase: frontendCheck (shared process-level phase)")
            print(f"  before median: {old_value * 1000:.3f} ms "
                  f"({len(old_samples)} stored samples)")
            print(f"  after P50: {new_value * 1000:.3f} ms "
                  f"({after_phase['sampleCount']} measured samples)")
            if change is not None:
                print(f"  observed delta: {change:+.2f}%")
            print(f"  legacy provenance: {provenance}; source digest and exact command "
                  "were not stored in that record")
            print("  scope: no QBE-versus-LLVM backend phase is inferred from this shared frontend phase")
        return 0
    except (OSError, UnicodeError, json.JSONDecodeError, ValueError, TypeError) as error:
        print(f"benchmark comparison: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
