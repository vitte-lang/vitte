#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Compile-only reproducibility check for LLVM AOT artifacts."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import tempfile
from pathlib import Path


def run(command: list[str], env: dict[str, str]) -> None:
    subprocess.run(command, check=True, env=env)


def files_digest(root: Path) -> dict[str, str]:
    return {
        path.relative_to(root).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
        for path in sorted(root.rglob("*"))
        if path.is_file()
    }


def archive_has_zero_metadata(path: Path) -> bool:
    data = path.read_bytes()
    if not data.startswith(b"!<arch>\n"):
        return False
    offset = 8
    while offset < len(data):
        header = data[offset:offset + 60]
        if len(header) != 60 or header[58:60] != b"`\n":
            return False
        try:
            timestamp = int(header[16:28].strip() or b"0")
            owner = int(header[28:34].strip() or b"0")
            group = int(header[34:40].strip() or b"0")
            size = int(header[48:58].strip() or b"0")
        except ValueError:
            return False
        if timestamp != 0 or owner != 0 or group != 0:
            return False
        offset += 60 + size + (size & 1)
    return offset == len(data)


def compare_repeat(
    compiler: Path,
    source: Path,
    triple: str,
    directory: Path,
    artifact_name: str,
    options: list[str],
    check_dsym: bool = False,
    same_output_path: bool = False,
) -> None:
    outputs: list[Path] = []
    output_bytes: list[bytes] = []
    bundle_digests: list[dict[str, str]] = []
    build_names = ("same-path", "same-path") if same_output_path else ("clean-a", "clean-b")
    environment = dict(os.environ, VITTE_CACHE_MAX_DISK_BYTES="0")
    for build_name in build_names:
        output_directory = directory / f"{artifact_name}.{build_name}"
        output_directory.mkdir(parents=True, exist_ok=True)
        output = output_directory / artifact_name
        command = [
            str(compiler),
            "build",
            str(source),
            f"--target={triple}",
            *options,
            "-o",
            str(output),
        ]
        run(command, environment)
        outputs.append(output)
        output_bytes.append(output.read_bytes())
        bundle = Path(f"{output}.dSYM")
        if check_dsym and "apple-" in triple and not bundle.is_dir():
            raise SystemExit(f"debug-symbol bundle missing for {artifact_name}")
        if check_dsym and bundle.is_dir():
            bundle_digests.append(files_digest(bundle))
    if artifact_name.endswith(".a") and not all(
        archive_has_zero_metadata(output) for output in outputs
    ):
        raise SystemExit(f"reproducibility failed: {artifact_name} has timestamp or owner metadata")
    if output_bytes[0] != output_bytes[1]:
        scope = "same-path clean builds" if same_output_path else "clean output directories"
        raise SystemExit(f"reproducibility failed across {scope}: {artifact_name}")
    if bundle_digests and bundle_digests[0] != bundle_digests[1]:
        raise SystemExit(
            f"reproducibility failed for the debug-symbol bundle: {artifact_name}.dSYM"
        )
    scope = "same-path clean builds" if same_output_path else "clean output directories"
    print(f"reproducible across {scope}: {artifact_name}")
    if bundle_digests:
        print(f"reproducible across {scope}: {artifact_name}.dSYM")


def compare_diagnostics(compiler: Path, repository: Path, directory: Path) -> None:
    source = repository / "tests" / "vitte" / "negative" / "unknown_name.vit"
    environment = dict(
        os.environ,
        LC_ALL="C",
        NO_COLOR="1",
        VITTE_ROOT=str(repository),
        VITTE_PATH=str(repository / "package"),
    )
    command = [
        str(compiler),
        "--diagnostic-format=json",
        "--check",
        "-M",
        str(repository),
        str(source),
    ]
    first = subprocess.run(command, cwd=repository, env=environment,
                           capture_output=True, check=False)
    second = subprocess.run(command, cwd=directory, env=environment,
                            capture_output=True, check=False)
    if (first.returncode == 0 or first.returncode != second.returncode
            or first.stdout != second.stdout or first.stderr != second.stderr):
        raise SystemExit("diagnostic output changed across identical inputs and working directories")
    try:
        payload = json.loads(first.stderr)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise SystemExit(f"diagnostic reproducibility probe did not emit valid JSON: {error}")
    if payload.get("schemaVersion") != 1 or not payload.get("diagnostics"):
        raise SystemExit("diagnostic reproducibility probe returned an unexpected JSON schema")
    print("reproducible JSON diagnostics across working directories")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--compiler", required=True, type=Path)
    parser.add_argument("--llvm-config", required=True)
    parser.add_argument("--make-archive", type=Path)
    arguments = parser.parse_args()
    compiler = arguments.compiler.resolve()
    repository = Path(__file__).resolve().parents[2]
    source = repository / "tests" / "llvm" / "debug.vit"
    triple = subprocess.check_output(
        [arguments.llvm_config, "--host-target"], text=True
    ).strip()
    if arguments.make_archive:
        if not archive_has_zero_metadata(arguments.make_archive):
            raise SystemExit(
                f"reproducibility failed: Make archive metadata is not deterministic: "
                f"{arguments.make_archive}"
            )
        print(f"deterministic Make archive metadata: {arguments.make_archive}")
    with tempfile.TemporaryDirectory(prefix="vitte-llvm-repro-") as temporary:
        directory = Path(temporary)
        compare_repeat(compiler, source, triple, directory, "native.o", ["--emit=obj"])
        compare_repeat(
            compiler, source, triple, directory, "libnative.a", ["--emit=staticlib"]
        )
        shared_suffix = ".dylib" if triple.endswith("darwin") or "apple-" in triple else ".so"
        compare_repeat(
            compiler,
            source,
            triple,
            directory,
            f"libnative{shared_suffix}",
            ["-g", "-O0", "--emit=sharedlib"],
            check_dsym=True,
            same_output_path=True,
        )
        compare_repeat(
            compiler,
            source,
            triple,
            directory,
            "native-program",
            ["-g", "-O0", "--emit=exe"],
            check_dsym=True,
            same_output_path=True,
        )
        compare_diagnostics(compiler, repository, directory)
    print("LLVM AOT reproducibility: object, archive, linked-output, and diagnostic "
          "comparisons completed; "
          "linked outputs were rebuilt with persistent caches disabled; no output was executed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
