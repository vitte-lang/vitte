#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Compute a stable SHA-256 digest for build inputs and configuration values."""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path


def add_blob(hasher, value: bytes) -> None:
    hasher.update(len(value).to_bytes(8, "big"))
    hasher.update(value)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--tree", action="append", default=[], type=Path)
    parser.add_argument("--file", action="append", default=[], type=Path)
    parser.add_argument("--suffix", action="append", default=[])
    parser.add_argument("--value", action="append", default=[])
    arguments = parser.parse_args()
    root = arguments.root.resolve()

    files: dict[str, Path] = {}
    for relative_root in arguments.tree:
        tree_root = (root / relative_root).resolve()
        if not tree_root.is_dir():
            parser.error(f"input tree is not a directory: {relative_root}")
        for path in tree_root.rglob("*"):
            if not path.is_file():
                continue
            if arguments.suffix and path.suffix not in arguments.suffix:
                continue
            files[path.relative_to(root).as_posix()] = path
    for relative_file in arguments.file:
        path = root / relative_file
        if not path.is_file():
            parser.error(f"input file is missing: {relative_file}")
        files[path.relative_to(root).as_posix()] = path

    hasher = hashlib.sha256()
    add_blob(hasher, b"VITTE-BUILD-FINGERPRINT-v1")
    for value in arguments.value:
        add_blob(hasher, value.encode("utf-8", errors="surrogateescape"))
    for name in sorted(files):
        add_blob(hasher, name.encode("utf-8", errors="surrogateescape"))
        add_blob(hasher, files[name].read_bytes())
    print(hasher.hexdigest())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
