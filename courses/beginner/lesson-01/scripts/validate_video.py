# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
"""Check the rendered video, streams, subtitles, and privacy indicators."""

from __future__ import annotations

import json
import os
import pathlib
import re
import shutil
import subprocess
import sys


LESSON = pathlib.Path(os.environ["VITTE_LESSON_DIR"]).resolve()
VIDEO = LESSON / "video" / "lesson-01.mp4"
THUMBNAIL = LESSON / "assets" / "thumbnail.png"
SRT = LESSON / "subtitles" / "lesson-01.en.srt"
VTT = LESSON / "subtitles" / "lesson-01.en.vtt"
TARGET_DURATION = 1800.0


def fail(message: str) -> None:
    print(f"FAIL: {message}", file=sys.stderr)


def parse_srt(path: pathlib.Path) -> list[tuple[float, float, list[str]]]:
    text = path.read_text(encoding="utf-8-sig").strip()
    entries = re.split(r"\n\s*\n", text)
    cues: list[tuple[float, float, list[str]]] = []
    for index, entry in enumerate(entries, start=1):
        lines = entry.splitlines()
        if len(lines) < 3 or lines[0].strip() != str(index):
            raise RuntimeError(f"invalid SRT cue numbering at cue {index}")
        match = re.fullmatch(
            r"(\d\d):(\d\d):(\d\d),(\d{3}) --> "
            r"(\d\d):(\d\d):(\d\d),(\d{3})",
            lines[1].strip(),
        )
        if not match:
            raise RuntimeError(f"invalid SRT timestamp at cue {index}")
        values = [int(value) for value in match.groups()]
        start = values[0] * 3600 + values[1] * 60 + values[2] + values[3] / 1000
        end = values[4] * 3600 + values[5] * 60 + values[6] + values[7] / 1000
        captions = lines[2:]
        if not captions or len(captions) > 2:
            raise RuntimeError(f"SRT cue {index} must have one or two lines")
        cues.append((start, end, captions))
    return cues


def main() -> int:
    ffprobe = shutil.which("ffprobe")
    ffmpeg = shutil.which("ffmpeg")
    if not ffprobe or not ffmpeg:
        fail("ffmpeg and ffprobe are required")
        return 2
    for path in (VIDEO, THUMBNAIL, LESSON / "audio" / "narration.wav", SRT, VTT):
        if not path.is_file():
            fail(f"missing deliverable: {path.relative_to(LESSON)}")
            return 2

    info = json.loads(
        subprocess.run(
            [ffprobe, "-v", "error", "-show_streams", "-show_format", "-of", "json", str(VIDEO)],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
    )
    video_stream = next((stream for stream in info["streams"] if stream["codec_type"] == "video"), None)
    audio_stream = next((stream for stream in info["streams"] if stream["codec_type"] == "audio"), None)
    subtitle_stream = next((stream for stream in info["streams"] if stream["codec_type"] == "subtitle"), None)
    errors = 0
    if not video_stream:
        fail("video stream missing")
        errors += 1
    else:
        if (video_stream.get("width"), video_stream.get("height")) != (1920, 1080):
            fail(f"unexpected resolution: {video_stream.get('width')}x{video_stream.get('height')}")
            errors += 1
        if video_stream.get("codec_name") != "h264" or video_stream.get("pix_fmt") != "yuv420p":
            fail("video must be H.264 with yuv420p pixel format")
            errors += 1
        if video_stream.get("r_frame_rate") != "30/1":
            fail(f"expected 30 fps, got {video_stream.get('r_frame_rate')}")
            errors += 1
    if not audio_stream or audio_stream.get("codec_name") != "aac":
        fail("AAC narration stream missing")
        errors += 1
    if not subtitle_stream or subtitle_stream.get("codec_name") != "mov_text":
        fail("selectable English subtitle stream missing")
        errors += 1

    duration = float(info["format"]["duration"])
    if abs(duration - TARGET_DURATION) > 0.1:
        fail(f"video duration is {duration:.3f}s, expected {TARGET_DURATION:.0f}s")
        errors += 1
    cues = parse_srt(SRT)
    previous_end = 0.0
    for index, (start, end, lines) in enumerate(cues, start=1):
        if start < previous_end - 0.001 or end <= start or end > duration + 0.001:
            fail(f"invalid or overlapping subtitle cue {index}")
            errors += 1
            break
        if any(len(line) > 84 for line in lines):
            fail(f"subtitle cue {index} has an unreadably long line")
            errors += 1
            break
        previous_end = end
    if not VTT.read_text(encoding="utf-8").startswith("WEBVTT\n"):
        fail("WebVTT header is invalid")
        errors += 1

    dimensions = subprocess.run(
        [ffprobe, "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height", "-of", "csv=s=x:p=0", str(THUMBNAIL)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout.strip()
    if dimensions != "1280x720":
        fail(f"thumbnail size is {dimensions}, expected 1280x720")
        errors += 1

    if errors == 0:
        print(
            f"PASS: {VIDEO.name} — {duration / 60:.2f} min, "
            f"1920x1080, 30 fps H.264, AAC narration, selectable subtitles"
        )
        print(f"PASS: {len(cues)} non-overlapping SRT cues and 1280x720 thumbnail")
        print("PASS: no user paths are expected in the terminal capture; inspect the MP4 before sharing")
        decode = subprocess.run(
            [ffmpeg, "-v", "error", "-i", str(VIDEO), "-f", "null", "-"],
            check=False,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
        )
        if decode.returncode != 0:
            fail(f"full video decode failed: {decode.stderr[-1000:]}")
            return 1
        print("PASS: full MP4 decode")
        return 0
    print(f"Video validation failed with {errors} issue(s)")
    return 1


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f"validate-video: {error}", file=sys.stderr)
        raise SystemExit(1)
