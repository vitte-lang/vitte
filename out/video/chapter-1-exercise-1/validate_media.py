#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Validate media format, caption coverage, sampled frames, and audio headroom."""

from __future__ import annotations

import json
import re
import subprocess
import wave
from pathlib import Path

from PIL import Image


OUT = Path(__file__).resolve().parent
VIDEO = OUT / "chapter-1-exercise-1-1080p.mp4"
NARRATION = OUT / "narration.wav"
SRT = OUT / "subtitles.srt"
THUMBNAIL = OUT / "thumbnail.png"


def run(args: list[str], *, capture: bool = False, text: bool = True) -> subprocess.CompletedProcess:
    return subprocess.run(args, check=True, text=text, capture_output=capture)


def parse_srt_time(value: str) -> float:
    hour, minute, rest = value.split(":")
    second, millis = rest.split(",")
    return int(hour) * 3600 + int(minute) * 60 + int(second) + int(millis) / 1000


def main() -> None:
    for path in (VIDEO, NARRATION, SRT, THUMBNAIL):
        if not path.is_file() or path.stat().st_size == 0:
            raise SystemExit(f"Missing or empty media output: {path.name}")

    probe = run([
        "ffprobe", "-v", "error", "-show_format", "-show_streams", "-of", "json", str(VIDEO),
    ], capture=True)
    data = json.loads(probe.stdout)
    duration = float(data["format"]["duration"])
    if abs(duration - 1380.0) > 0.6:
        raise SystemExit(f"Video duration {duration:.3f}s is not the expected 1380s")
    video = next(stream for stream in data["streams"] if stream["codec_type"] == "video")
    audio = next(stream for stream in data["streams"] if stream["codec_type"] == "audio")
    subtitle = next((stream for stream in data["streams"] if stream["codec_type"] == "subtitle"), None)
    if (video.get("width"), video.get("height")) != (1920, 1080):
        raise SystemExit("Video is not 1920 × 1080")
    if video.get("r_frame_rate") != "30/1":
        raise SystemExit(f"Unexpected frame rate: {video.get('r_frame_rate')}")
    if audio.get("codec_name") != "aac" or subtitle is None or subtitle.get("codec_name") != "mov_text":
        raise SystemExit("Expected AAC narration and embedded selectable English captions")

    with wave.open(str(NARRATION), "rb") as source:
        if (source.getframerate(), source.getnchannels(), source.getsampwidth()) != (24_000, 1, 2):
            raise SystemExit("Narration WAV is not 24 kHz mono PCM16")
        narration_duration = source.getnframes() / source.getframerate()
    if abs(narration_duration - 1380.0) > 0.06:
        raise SystemExit(f"Narration duration {narration_duration:.3f}s is not 1380s")

    blocks = re.findall(r"(?m)^(\d+)\n(\d\d:\d\d:\d\d,\d{3}) --> (\d\d:\d\d:\d\d,\d{3})\n(.+?)(?=\n\n|\Z)", SRT.read_text(encoding="utf-8"), re.DOTALL)
    if len(blocks) < 100:
        raise SystemExit(f"Too few caption cues: {len(blocks)}")
    previous_end = 0.0
    for _, start_text, end_text, cue in blocks:
        start, end = parse_srt_time(start_text), parse_srt_time(end_text)
        if start < previous_end - 0.02 or end <= start or end > duration + 0.1:
            raise SystemExit(f"Invalid or overlapping caption cue near {start_text}")
        if any(len(line) > 52 for line in cue.splitlines()):
            raise SystemExit(f"Caption line is too long near {start_text}")
        previous_end = end

    with Image.open(THUMBNAIL) as image:
        if image.size != (1920, 1080):
            raise SystemExit("Thumbnail is not 1920 × 1080")

    frame_checks: list[str] = []
    for seconds in (2, 185, 425, 785, 1025, 1375):
        frame = run([
            "ffmpeg", "-v", "error", "-ss", str(seconds), "-i", str(VIDEO),
            "-frames:v", "1", "-f", "image2pipe", "-vcodec", "png", "pipe:1",
        ], capture=True, text=False)
        import io
        with Image.open(io.BytesIO(frame.stdout)) as image:
            gray = image.convert("L")
            sample = gray.resize((64, 36))
            mean = sum(sample.getdata()) / (64 * 36)
            if mean < 5.0:
                raise SystemExit(f"Unexpected black frame near {seconds}s")
            frame_checks.append(f"{seconds}s mean luma={mean:.1f}")

    levels = run([
        "ffmpeg", "-hide_banner", "-i", str(NARRATION), "-af", "volumedetect", "-f", "null", "-",
    ], capture=True)
    match = re.search(r"max_volume:\s*(-?[0-9.]+) dB", levels.stderr)
    if not match or float(match.group(1)) >= 0.0:
        raise SystemExit("Narration has no measurable peak level or reaches digital clipping")

    report = {
        "videoDurationSeconds": duration,
        "resolution": "1920x1080",
        "frameRate": video.get("r_frame_rate"),
        "videoCodec": video.get("codec_name"),
        "audioCodec": audio.get("codec_name"),
        "audioSampleRate": audio.get("sample_rate"),
        "subtitleCodec": subtitle.get("codec_name"),
        "captionCount": len(blocks),
        "wavDurationSeconds": narration_duration,
        "wavSampleRate": 24_000,
        "audioPeakDb": float(match.group(1)),
        "sampledFrames": frame_checks,
    }
    (OUT / "evidence/media-validation.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
