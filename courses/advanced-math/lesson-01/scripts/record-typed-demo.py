#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Record the real Kepler source being typed and run in a VHS terminal."""

from __future__ import annotations

import shutil
import subprocess
import tempfile
from pathlib import Path


LESSON = Path(__file__).resolve().parents[1]
REPOSITORY = LESSON.parents[2]
SOURCE = LESSON / "project/vitte-advanced-math/src/main.vit"
OUTPUT = LESSON / "video/kepler-code-along.mp4"
LIVE_SOURCE = Path("/tmp/vitte-kepler-live.vit")


def main() -> int:
    for binary in ("vhs", "ffmpeg", "ffprobe"):
        if shutil.which(binary) is None:
            raise SystemExit(f"Required recording tool not found: {binary}")
    compiler = REPOSITORY / ".bin/vitte"
    if not compiler.is_file():
        raise SystemExit(f"Repository compiler is missing: {compiler}")
    if not SOURCE.is_file():
        raise SystemExit(f"Kepler source is missing: {SOURCE}")

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    lines = [
        f'Output "{OUTPUT}"',
        'Set Shell "bash"',
        "Set Width 1920",
        "Set Height 1080",
        "Set Framerate 30",
        "Set FontFamily Menlo",
        "Set FontSize 24",
        "Set LineHeight 1.25",
        "Set Padding 44",
        'Set Theme "Dracula"',
        'Set WindowBar "Colorful"',
        "Set TypingSpeed 80ms",
        "Set PlaybackSpeed 1",
        "Require bash",
        "Require ffprobe",
        "Sleep 1s",
    ]
    commands = [
        "clear",
        "./.bin/vitte --version",
        "echo Vitte Kepler code along",
        f"cat > {LIVE_SOURCE} <<VITTE",
    ]
    lines.extend(f"Type '{command}'\nEnter" for command in commands)
    for source_line in SOURCE.read_text(encoding="utf-8").splitlines():
        if "'" in source_line:
            raise SystemExit("Source contains a single quote that needs a VHS tape escape")
        lines.append(f"Type '{source_line}'")
        lines.append("Enter")
    check_command = (
        'VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte check '
        + str(LIVE_SOURCE)
    )
    run_command = (
        'VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte run '
        + str(LIVE_SOURCE)
    )
    bad_example = (
        'VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte check '
        + "courses/advanced-math/lesson-01/examples/debugging/wrong-type.vit"
    )
    fixed_example = (
        'VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte check '
        + "courses/advanced-math/lesson-01/examples/debugging/wrong-type-fixed.vit"
    )
    lines.extend(
        [
            "Type 'VITTE'",
            "Enter",
            "Sleep 1s",
            f"Type '{check_command}'",
            "Enter",
            "Sleep 2s",
            f"Type '{run_command}'",
            "Enter",
            "Sleep 2s",
            "Type 'echo One deliberate type error, reading the compiler diagnostic'",
            "Enter",
            "Sleep 1s",
            f"Type '{bad_example}'",
            "Enter",
            "Sleep 3s",
            "Type 'echo Correcting the argument to the expected f64 type'",
            "Enter",
            "Sleep 1s",
            f"Type '{fixed_example}'",
            "Enter",
            "Sleep 5s",
        ]
    )

    with tempfile.NamedTemporaryFile(
        mode="w", encoding="utf-8", suffix=".tape", delete=False
    ) as tape_file:
        tape_path = Path(tape_file.name)
        tape_file.write("\n".join(lines) + "\n")
    try:
        subprocess.run(["vhs", str(tape_path)], cwd=REPOSITORY, check=True)
    finally:
        tape_path.unlink(missing_ok=True)

    normalized = OUTPUT.with_name("kepler-code-along-30fps.mp4")
    subprocess.run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-i",
            str(OUTPUT),
            "-vf",
            "fps=30,format=yuv420p",
            "-fps_mode",
            "cfr",
            "-r",
            "30",
            "-an",
            "-c:v",
            "libx264",
            "-preset",
            "veryfast",
            "-crf",
            "20",
            str(normalized),
        ],
        check=True,
    )
    normalized.replace(OUTPUT)

    probe = subprocess.run(
        [
            "ffprobe",
            "-v",
            "error",
            "-show_entries",
            "format=duration",
            "-of",
            "default=noprint_wrappers=1:nokey=1",
            str(OUTPUT),
        ],
        check=True,
        text=True,
        capture_output=True,
    )
    print(f"Recorded real Vitte source typing: {OUTPUT}")
    print(f"Actual terminal clip duration: {float(probe.stdout.strip()):.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
