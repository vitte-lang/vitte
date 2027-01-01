# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
"""Join terminal scenes, narration, selectable subtitles, and the thumbnail."""

from __future__ import annotations

import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile


LESSON = pathlib.Path(os.environ["VITTE_LESSON_DIR"]).resolve()
REPO = pathlib.Path(os.environ["VITTE_REPO_ROOT"]).resolve()
VIDEO_DIR = LESSON / "video"
TIMELINE = json.loads((LESSON / "timeline.json").read_text(encoding="utf-8"))


def require(program: str) -> str:
    value = shutil.which(program)
    if not value:
        raise RuntimeError(f"required program not found: {program}")
    return value


def ffmpeg_render(ffmpeg: str, scenes: list[pathlib.Path], build: pathlib.Path) -> pathlib.Path:
    audio = LESSON / "audio" / "narration.wav"
    subtitles = LESSON / "subtitles" / "lesson-01.en.srt"
    if not audio.is_file() or not subtitles.is_file():
        raise RuntimeError("narration.wav and the SRT file must exist before rendering")
    output = build / "lesson-01.mp4"
    args = [ffmpeg, "-hide_banner", "-v", "warning", "-y"]
    for scene in scenes:
        args.extend(["-i", str(scene)])
    audio_index = len(scenes)
    args.extend(["-i", str(audio), "-i", str(subtitles)])
    filters: list[str] = []
    for index, segment in enumerate(TIMELINE["segments"]):
        seconds = float(segment["duration"])
        filters.append(
            f"[{index}:v]fps=30,scale=1920:1080:force_original_aspect_ratio=decrease,"
            f"pad=1920:1080:(ow-iw)/2:(oh-ih)/2,setsar=1,"
            f"tpad=stop_mode=clone:stop_duration={seconds:.3f},"
            f"trim=duration={seconds:.3f},setpts=PTS-STARTPTS[v{index}]"
        )
    video_inputs = "".join(f"[v{index}]" for index in range(len(scenes)))
    filters.append(
        f"{video_inputs}concat=n={len(scenes)}:v=1:a=0[vout]"
    )
    args.extend(
        [
            "-filter_complex", ";".join(filters),
            "-map", "[vout]",
            "-map", f"{audio_index}:a:0",
            "-map", f"{audio_index + 1}:s:0",
            "-t", str(TIMELINE["targetDurationSeconds"]),
            "-r", str(TIMELINE["recording"]["fps"]),
            "-fps_mode", "cfr",
            "-c:v", "libx264", "-preset", os.environ.get("VITTE_VIDEO_PRESET", "medium"),
            "-crf", os.environ.get("VITTE_VIDEO_CRF", "21"),
            "-pix_fmt", "yuv420p", "-profile:v", "high", "-level:v", "4.1",
            "-c:a", "aac", "-b:a", "128k",
            "-c:s", "mov_text", "-metadata:s:s:0", "language=eng",
            "-metadata", "title=Vitte Programming for Beginners — Lesson 1",
            "-metadata", "comment=Terminal-only Vitte programming lesson",
            "-movflags", "+faststart", str(output),
        ]
    )
    subprocess.run(args, check=True)
    return output


def render_thumbnail(_ffmpeg: str) -> pathlib.Path:
    logo = REPO / "docs" / "assets" / "images" / "vitte-logo.png"
    output = LESSON / "assets" / "thumbnail.png"
    if not logo.is_file():
        raise RuntimeError(f"official repository logo is missing: {logo}")
    magick = require("magick")
    font_candidates = [
        pathlib.Path("/System/Library/Fonts/Supplemental/Arial Bold.ttf"),
        pathlib.Path("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"),
        pathlib.Path("C:/Windows/Fonts/arialbd.ttf"),
    ]
    font = next((path for path in font_candidates if path.is_file()), None)
    if font is None:
        raise RuntimeError("Arial Bold or DejaVu Sans Bold is needed for the thumbnail")
    output.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(
        [
            magick, "-size", "1280x720", "xc:#0B1220",
            "-fill", "#45E0C0", "-draw", "rectangle 0,0 1280,14",
            "-draw", "rectangle 0,706 1280,720",
            "-fill", "black", "-draw", "rectangle 48,166 358,554",
            "-font", str(font), "-fill", "white", "-pointsize", "54",
            "-annotate", "+410+270", "VITTE PROGRAMMING",
            "-fill", "#45E0C0", "-pointsize", "64",
            "-annotate", "+410+380", "LESSON 1",
            "-fill", "white", "-pointsize", "44",
            "-annotate", "+410+468", "YOUR FIRST PROGRAM",
            "-fill", "#C8D1E0", "-pointsize", "26",
            "-annotate", "+410+530", "TERMINAL-ONLY BEGINNER COURSE",
            "-fill", "#45E0C0", "-pointsize", "30",
            "-annotate", "+410+600", "vitte-lang.org",
            "(", str(logo), "-resize", "290x290!", ")",
            "-geometry", "+58+215", "-composite", str(output),
        ],
        check=True,
    )
    return output


def main() -> int:
    ffmpeg = require("ffmpeg")
    pointer = VIDEO_DIR / ".last-build"
    if not pointer.is_file():
        raise RuntimeError("terminal scenes are missing; run scripts/record-terminal.sh first")
    capture_root = pathlib.Path(pointer.read_text(encoding="utf-8").strip())
    scenes = [
        capture_root / "scenes" / f"scene-{index:02}.mp4"
        for index in range(1, len(TIMELINE["segments"]) + 1)
    ]
    missing = [scene for scene in scenes if not scene.is_file()]
    if missing:
        raise RuntimeError("missing terminal recordings: " + ", ".join(map(str, missing)))
    with tempfile.TemporaryDirectory(prefix="lesson-render-", dir=VIDEO_DIR) as temporary:
        output = ffmpeg_render(ffmpeg, scenes, pathlib.Path(temporary))
        destination = VIDEO_DIR / "lesson-01.mp4"
        os.replace(output, destination)
    thumbnail = render_thumbnail(ffmpeg)
    marker = capture_root / ".vitte-course-capture"
    if (
        capture_root.parent == pathlib.Path("/tmp")
        and capture_root.name.startswith("vitte-lesson-capture-")
        and marker.is_file()
        and marker.read_text(encoding="utf-8") == "vitte lesson 1 temporary capture\n"
    ):
        pointer.unlink(missing_ok=True)
        shutil.rmtree(capture_root, ignore_errors=True)
    size_mb = (VIDEO_DIR / "lesson-01.mp4").stat().st_size / (1024 * 1024)
    print(f"Video: {VIDEO_DIR / 'lesson-01.mp4'} ({size_mb:.1f} MiB)")
    print(f"Thumbnail: {thumbnail}")
    print("The MP4 contains selectable English subtitles and AAC narration.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"render-video: {error}", file=sys.stderr)
        raise SystemExit(1)
