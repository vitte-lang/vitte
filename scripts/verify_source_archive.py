#!/usr/bin/env python3
"""Verify the source archive shipped with a Vitte release."""

from __future__ import annotations

import hashlib
import json
import sys
import tarfile
from pathlib import Path


REQUIRED_MEMBERS = {
    "LICENSE",
    "README.md",
    "VERSION",
    "Makefile",
    "steelconf",
    "grammar/vitte.ebnf",
    "src/bootstrap/main.c",
    "scripts/uninstall-macos-installation.sh",
    "src/compiler/api/api.vitte",
    "src/runtime/runtime.vit",
    "docs/reference/support.html",
    "docs/guides/installation-depannage.html",
    "src/docs/compiler_0.1.1_audit.md",
    "modules/core/package.toml",
}
REQUIRED_CONTENTS = {
    "bootstrap-seed",
    "compiler-sources",
    "documentation",
    "license",
    "build-system",
    "runtime-and-modules",
}


def validate_source_archive(artifact: Path, version: str) -> None:
    if not artifact.is_file() or artifact.stat().st_size == 0:
        raise ValueError(f"missing or empty source archive: {artifact}")

    manifest_path = Path(str(artifact) + ".MANIFEST.json")
    checksum_path = Path(str(artifact) + ".sha256")
    for path in (manifest_path, checksum_path):
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f"missing or empty source archive metadata: {path}")

    digest = hashlib.sha256(artifact.read_bytes()).hexdigest()
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    expected = {
        "schema": "org.vitte.source-archive.v1",
        "name": artifact.name,
        "version": version,
        "os": "source",
        "arch": "any",
        "sha256": digest,
    }
    for key, value in expected.items():
        if manifest.get(key) != value:
            raise ValueError(
                f"{manifest_path.name}: {key}={manifest.get(key)!r}, expected {value!r}"
            )
    contents = manifest.get("contents")
    if not isinstance(contents, list) or not REQUIRED_CONTENTS.issubset(contents):
        raise ValueError(f"{manifest_path.name}: source archive contents are incomplete")

    checksum = checksum_path.read_text(encoding="utf-8").split()
    if checksum != [digest, artifact.name]:
        raise ValueError(f"{checksum_path.name}: checksum does not match artifact")

    prefix = f"vitte-{version}/"
    with tarfile.open(artifact, "r:gz") as archive:
        archive_members = archive.getmembers()
        files = {
            member.name[len(prefix):]
            for member in archive_members
            if member.isfile() and member.name.startswith(prefix)
        }
        members = [member.name for member in archive_members]
        version_file = archive.extractfile(f"{prefix}VERSION")
        if version_file is None or version_file.read().decode("utf-8").strip() != version:
            raise ValueError(f"{artifact.name}: bundled VERSION does not match {version}")
    missing = sorted(REQUIRED_MEMBERS - files)
    if missing:
        raise ValueError(
            f"{artifact.name}: source archive is missing {', '.join(missing)}"
        )
    generated = sorted(
        name for name in members
        if any(part in {".build", "target", "node_modules", "__pycache__", "offline-site"}
               for part in Path(name).parts)
    )
    if generated:
        raise ValueError(
            f"{artifact.name}: source archive includes generated paths, e.g. {generated[0]}"
        )


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} ARCHIVE VERSION", file=sys.stderr)
        return 2
    artifact = Path(sys.argv[1])
    version = sys.argv[2]
    try:
        validate_source_archive(artifact, version)
    except (OSError, json.JSONDecodeError, tarfile.TarError, ValueError) as error:
        print(f"[source-archive-verifier][error] {error}", file=sys.stderr)
        return 1
    print(f"Source archive passed: {artifact.name} ({version})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
