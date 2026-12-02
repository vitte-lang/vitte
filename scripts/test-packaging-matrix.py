#!/usr/bin/env python3
"""Validate package target inventory, aliases, and builder lookup behavior."""

from __future__ import annotations

import hashlib
import io
import json
import os
import subprocess
import sys
import tarfile
import tempfile
from pathlib import Path

from verify_release_installer_inventory import (
    METADATA_FILES,
    integration_artifact,
    required_artifacts,
    source_archive_artifact,
    validate_release_inventory,
)
from verify_source_archive import REQUIRED_CONTENTS, REQUIRED_MEMBERS


ROOT = Path(__file__).resolve().parents[1]
MATRIX = ROOT / "scripts" / "package-matrix.sh"
BUILDER = ROOT / "scripts" / "build-all-installers.sh"
TARGET_VERIFIER = ROOT / "scripts" / "verify-installer-target.py"


def run(*command: str) -> str:
    result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True, timeout=30)
    if result.returncode != 0:
        raise AssertionError(
            f"command failed ({result.returncode}): {command!r}\n"
            f"stdout={result.stdout!r}\nstderr={result.stderr!r}"
        )
    return result.stdout


def script_path(path: Path) -> str:
    if os.name != "nt":
        return str(path)
    result = subprocess.run(
        ["cygpath", "-u", str(path)], text=True, capture_output=True, timeout=10
    )
    if result.returncode != 0:
        raise AssertionError(f"cygpath failed for {path}: {result.stderr}")
    return result.stdout.strip()


def test_target_guard() -> None:
    host = sys.platform
    if host.startswith("darwin"):
        claimed_os, wrong_os = "macos", "linux"
    elif host.startswith("linux"):
        claimed_os, wrong_os = "linux", "macos"
    else:
        claimed_os, wrong_os = "windows", "linux"
    binary = ROOT / "VERSION"
    result = subprocess.run(
        [sys.executable, str(TARGET_VERIFIER), str(binary), wrong_os, "amd64"],
        cwd=ROOT, text=True, capture_output=True, timeout=10,
    )
    if result.returncode == 0 or "requires a" not in result.stderr:
        raise AssertionError("installer target guard accepted a foreign platform")


def test_package_tree_prunes_generated_files() -> None:
    with tempfile.TemporaryDirectory(prefix="vitte-package-copy-") as temporary:
        root = Path(temporary)
        source = root / "source"
        destination = root / "destination"
        for relative in (
            "editors/tree-sitter/.build/out/Parser.bundle",
            "editors/tree-sitter/target/release/libparser.a",
            "editors/tree-sitter/build/generated.c",
            "editors/tree-sitter/node_modules/generated.js",
            "editors/tree-sitter/.github/workflows/build.yml",
            "docs/reference/support.html",
        ):
            path = source / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("fixture\n", encoding="utf-8")
        common = ROOT / "scripts" / "common.sh"
        run(
            "sh", "-c",
            '. "$1"; scripts_build_copy_tree "$2" "$3"',
            "sh", script_path(common), script_path(source), script_path(destination),
        )
        for relative in (
            "editors/tree-sitter/.build",
            "editors/tree-sitter/target",
            "editors/tree-sitter/build",
            "editors/tree-sitter/node_modules",
            "editors/tree-sitter/.github",
        ):
            if (destination / relative).exists():
                raise AssertionError(f"generated package path was copied: {relative}")
        if not (destination / "docs/reference/support.html").is_file():
            raise AssertionError("package copy omitted a source documentation file")


def test_release_inventory() -> None:
    version = "0.1.1"
    artifacts = required_artifacts(version)
    with tempfile.TemporaryDirectory(prefix="vitte-release-inventory-") as temporary:
        out = Path(temporary)
        index_entries = []
        for name, (os_name, arch) in artifacts.items():
            payload = f"fixture installer: {name}\n".encode()
            digest = hashlib.sha256(payload).hexdigest()
            (out / name).write_bytes(payload)
            (out / f"{name}.sha256").write_text(f"{digest}  {name}\n")
            (out / f"{name}.MANIFEST.json").write_text(
                json.dumps(
                    {
                        "name": name,
                        "version": version,
                        "os": os_name,
                        "arch": arch,
                        "sha256": digest,
                        "installed_commands": [
                            "vitte",
                            "vittec",
                            "vitte-bootstrap",
                            "vitte-installer-doctor",
                        ] + (["vitte-uninstall"] if os_name == "macos" else []),
                        "contents": [
                            "compiler",
                            "bootstrap-seed",
                            "runtime",
                            "stdlib",
                            "documentation",
                            "license",
                            "editors",
                            "system-completions",
                        ],
                    }
                )
            )
            index_entries.append(
                {
                    "name": name,
                    "version": version,
                    "os": os_name,
                    "arch": arch,
                    "sha256": digest,
                }
            )
        source_name = source_archive_artifact(version)
        source_path = out / source_name
        prefix = f"vitte-{version}/"
        with tarfile.open(source_path, "w:gz") as archive:
            for path in sorted(REQUIRED_MEMBERS):
                payload = (
                    f"{version}\n" if path == "VERSION" else f"fixture source: {path}\n"
                ).encode()
                member = tarfile.TarInfo(f"{prefix}{path}")
                member.size = len(payload)
                member.mode = 0o644
                archive.addfile(member, io.BytesIO(payload))
        source_digest = hashlib.sha256(source_path.read_bytes()).hexdigest()
        (out / f"{source_name}.sha256").write_text(
            f"{source_digest}  {source_name}\n", encoding="utf-8"
        )
        (out / f"{source_name}.MANIFEST.json").write_text(
            json.dumps(
                {
                    "schema": "org.vitte.source-archive.v1",
                    "name": source_name,
                    "version": version,
                    "os": "source",
                    "arch": "any",
                    "sha256": source_digest,
                    "contents": sorted(REQUIRED_CONTENTS),
                }
            ),
            encoding="utf-8",
        )
        run(
            sys.executable,
            str(ROOT / "scripts" / "build-release-integrations.py"),
            "--out", str(out), "--version", version,
            "--source-date-epoch", "0",
        )
        integration_name = integration_artifact(version)
        integration_manifest = json.loads(
            (out / f"{integration_name}.MANIFEST.json").read_text(encoding="utf-8")
        )
        index_entries.append(integration_manifest)
        (out / "INSTALLERS.json").write_text(
            json.dumps(
                {
                    "schema": "org.vitte.installer-index.v1",
                    "version": version,
                    "artifacts": index_entries,
                }
            )
        )
        for metadata_name in METADATA_FILES - {"INSTALLERS.json"}:
            (out / metadata_name).write_text("fixture metadata\n")

        validate_release_inventory(out, version)

        missing_installer = next(iter(artifacts))
        (out / missing_installer).unlink()
        try:
            validate_release_inventory(out, version)
        except ValueError as error:
            if "missing release files" not in str(error):
                raise AssertionError(f"missing installer was misreported: {error}") from error
        else:
            raise AssertionError("release inventory accepted a missing installer")

        (out / missing_installer).write_bytes(b"restored fixture\n")
        stale = out / "vitte_0.1.0_amd64.deb"
        stale.write_bytes(b"old release installer\n")
        try:
            validate_release_inventory(out, version)
        except ValueError as error:
            if "stale 0.1.0 files" not in str(error):
                raise AssertionError(f"stale installer was misreported: {error}") from error
        else:
            raise AssertionError("release inventory accepted an old 0.1.0 installer")


def test_source_archive_reproducibility() -> None:
    version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    with tempfile.TemporaryDirectory(prefix="vitte-source-archive-") as first_dir, \
         tempfile.TemporaryDirectory(prefix="vitte-source-archive-") as second_dir:
        for out in (Path(first_dir), Path(second_dir)):
            run(
                sys.executable,
                str(ROOT / "scripts" / "build-source-archive.py"),
                "--out", str(out), "--version", version,
                "--source-date-epoch", "0",
            )
            run(
                sys.executable,
                str(ROOT / "scripts" / "verify_source_archive.py"),
                str(out / source_archive_artifact(version)),
                version,
            )
        first = Path(first_dir) / source_archive_artifact(version)
        second = Path(second_dir) / source_archive_artifact(version)
        if first.read_bytes() != second.read_bytes():
            raise AssertionError("source archive output is not reproducible")


def main() -> int:
    test_release_inventory()
    test_source_archive_reproducibility()
    test_package_tree_prunes_generated_files()
    test_target_guard()
    matrix_script = script_path(MATRIX)
    builder_script = script_path(BUILDER)
    matrix = run("sh", matrix_script, "list")
    builder = run("sh", builder_script, "--list-targets")
    if matrix != builder:
        raise AssertionError("build-all-installers target list drifted from package-matrix.sh")

    rows = [tuple(line.split()) for line in matrix.splitlines() if line.strip()]
    if len(rows) < 40:
        raise AssertionError(f"package target inventory unexpectedly small: {len(rows)} rows")
    if any(len(row) != 3 for row in rows):
        raise AssertionError("each package target must contain OS, architecture, and format")
    if len(rows) != len(set(rows)):
        raise AssertionError("package target inventory contains duplicates")

    required = {
        ("linux", "amd64", "deb"),
        ("macos", "arm64", "pkg"),
        ("macos", "arm64", "dmg"),
        ("windows-11", "amd64", "exe"),
    }
    missing = required.difference(rows)
    if missing:
        raise AssertionError(f"representative native packages missing from matrix: {sorted(missing)}")

    for os_name, arch, package_format in rows:
        actual = run("sh", matrix_script, "lookup", os_name, arch, package_format).strip()
        if actual != " ".join((os_name, arch, package_format)):
            raise AssertionError(f"matrix lookup failed for {(os_name, arch, package_format)}: {actual!r}")

    aliases = {
        ("normalize-arch", "x86_64"): "amd64",
        ("normalize-arch", "aarch64"): "arm64",
        ("normalize-os", "Darwin"): "macos",
        ("normalize-os", "Windows"): "windows",
    }
    for (operation, value), expected in aliases.items():
        actual = run("sh", matrix_script, operation, value).strip()
        if actual != expected:
            raise AssertionError(f"{operation} {value!r}: expected {expected!r}, got {actual!r}")

    print(
        f"Package matrix passed: {len(rows)} unique targets, {len(aliases)} aliases, "
        "and the currently gated release installer inventory."
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, subprocess.SubprocessError, AssertionError) as error:
        print(f"[packaging-matrix-test][error] {error}", file=sys.stderr)
        raise SystemExit(1)
