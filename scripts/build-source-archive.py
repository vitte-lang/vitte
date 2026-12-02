#!/usr/bin/env python3
"""Build the deterministic source bundle attached to a Vitte release."""

from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import subprocess
import sys
from pathlib import Path

from verify_source_archive import validate_source_archive


def build_archive(out: Path, version: str, source_date_epoch: int) -> Path:
    root = Path(__file__).resolve().parents[1]
    declared_version = (root / "VERSION").read_text(encoding="utf-8").strip()
    if version != declared_version:
        raise ValueError(
            f"requested {version}, source tree is {declared_version}"
        )
    if source_date_epoch < 0:
        raise ValueError("source date epoch must be nonnegative")

    out.mkdir(parents=True, exist_ok=True)
    name = f"vitte-{version}-source.tar.gz"
    artifact = out / name
    process = subprocess.Popen(
        [
            "git", "archive", "--format=tar", "--worktree-attributes",
            f"--prefix=vitte-{version}/", "HEAD",
        ],
        cwd=root,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    assert process.stdout is not None
    assert process.stderr is not None
    try:
        with artifact.open("wb") as output:
            with gzip.GzipFile(
                filename="", mode="wb", fileobj=output,
                compresslevel=9, mtime=source_date_epoch,
            ) as zipped:
                while True:
                    chunk = process.stdout.read(1024 * 1024)
                    if not chunk:
                        break
                    zipped.write(chunk)
        stderr = process.stderr.read().decode("utf-8", errors="replace")
        status = process.wait()
        if status != 0:
            raise RuntimeError(stderr.strip() or f"git archive exited with {status}")
    except BaseException:
        process.kill()
        process.wait()
        artifact.unlink(missing_ok=True)
        raise
    finally:
        process.stdout.close()
        process.stderr.close()

    digest = hashlib.sha256(artifact.read_bytes()).hexdigest()
    manifest = {
        "schema": "org.vitte.source-archive.v1",
        "name": name,
        "version": version,
        "os": "source",
        "arch": "any",
        "sha256": digest,
        "contents": [
            "bootstrap-seed",
            "compiler-sources",
            "documentation",
            "license",
            "build-system",
            "runtime-and-modules",
        ],
    }
    Path(f"{artifact}.sha256").write_text(
        f"{digest}  {name}\n", encoding="utf-8"
    )
    Path(f"{artifact}.MANIFEST.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    validate_source_archive(artifact, version)
    return artifact


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--version", required=True)
    parser.add_argument("--source-date-epoch", required=True, type=int)
    args = parser.parse_args()
    try:
        artifact = build_archive(args.out, args.version, args.source_date_epoch)
    except (OSError, RuntimeError, ValueError, subprocess.SubprocessError) as error:
        print(f"[source-archive-builder][error] {error}", file=sys.stderr)
        return 1
    print(f"[source-archive-builder] wrote {artifact}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
