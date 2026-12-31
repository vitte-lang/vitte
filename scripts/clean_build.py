#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Remove untracked files from build output directories without touching Git files."""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import subprocess
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--path", action="append", default=[], required=True)
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()

    root = args.root.resolve()
    try:
        tracked_result = subprocess.run(
            ["git", "-C", str(root), "ls-files", "--cached", "-z"],
            check=False, capture_output=True,
        )
    except OSError as error:
        print(f"clean: cannot inspect tracked files: {error}", file=sys.stderr)
        return 2
    if tracked_result.returncode:
        detail = tracked_result.stderr.decode("utf-8", "replace").strip()
        print(f"clean: cannot inspect tracked files: {detail}", file=sys.stderr)
        return 2
    tracked = {
        item.decode("utf-8", "surrogateescape")
        for item in tracked_result.stdout.split(b"\0") if item
    }

    removed = 0
    retained = 0
    for raw_path in args.path:
        candidate = Path(raw_path)
        if not candidate.is_absolute():
            candidate = root / candidate
        if candidate.is_symlink():
            print(f"clean: refusing symlinked output directory: {candidate}", file=sys.stderr)
            return 2
        target = candidate.resolve()
        try:
            relative_root = target.relative_to(root)
        except ValueError:
            print(f"clean: output directory must stay inside the checkout: {target}", file=sys.stderr)
            return 2
        if not relative_root.parts:
            print("clean: refusing to clean the repository root", file=sys.stderr)
            return 2
        if relative_root.parts[0] not in {".cache", ".bin"}:
            print(
                f"clean: refusing non-build output directory: {target}; "
                "only top-level .cache and .bin paths are managed",
                file=sys.stderr,
            )
            return 2
        if not target.exists():
            continue
        if not target.is_dir():
            print(f"clean: output path is not a directory: {target}", file=sys.stderr)
            return 2

        for directory, children, files in os.walk(target, topdown=True, followlinks=False):
            directory_path = Path(directory)
            for name in list(children):
                path = directory_path / name
                if path.is_symlink():
                    children.remove(name)
                    files.append(name)
            for name in files:
                path = directory_path / name
                relative = path.relative_to(root).as_posix()
                if relative in tracked:
                    retained += 1
                    continue
                print(f"clean: remove {relative}")
                if not args.dry_run:
                    path.unlink(missing_ok=True)
                removed += 1

        if not args.dry_run:
            for directory, children, _files in os.walk(target, topdown=False, followlinks=False):
                path = Path(directory)
                for name in children:
                    child = path / name
                    if child.is_symlink():
                        child.unlink(missing_ok=True)
                if path != target or not any(path.iterdir()):
                    try:
                        path.rmdir()
                    except OSError:
                        pass

    suffix = " (dry run)" if args.dry_run else ""
    print(f"clean: removed {removed} untracked file(s), retained {retained} tracked file(s){suffix}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
