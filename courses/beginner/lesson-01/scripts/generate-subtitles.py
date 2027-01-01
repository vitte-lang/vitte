#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
"""Synthesize narration locally and derive timed SRT/WebVTT captions."""

from __future__ import annotations

import json
import os
import pathlib
import re
import shutil
import subprocess
import tempfile
import textwrap
import wave


LESSON = pathlib.Path(__file__).resolve().parents[1]
AUDIO_DIR = LESSON / "audio"
SUBTITLE_DIR = LESSON / "subtitles"
SCRIPT = LESSON / "script.en.md"
TIMELINE = LESSON / "timeline.json"
SAMPLE_RATE = 24_000
PAUSE_SECONDS = 0.15


def require(program: str) -> str:
    value = shutil.which(program)
    if not value:
        raise RuntimeError(f"required program not found: {program}")
    return value


def timecode(seconds: float, separator: str) -> str:
    milliseconds = round(seconds * 1000)
    hours, remainder = divmod(milliseconds, 3_600_000)
    minutes, remainder = divmod(remainder, 60_000)
    whole_seconds, milliseconds = divmod(remainder, 1000)
    return f"{hours:02}:{minutes:02}:{whole_seconds:02}{separator}{milliseconds:03}"


def read_narration() -> tuple[list[dict[str, object]], list[list[str]]]:
    text = SCRIPT.read_text(encoding="utf-8")
    timeline = json.loads(TIMELINE.read_text(encoding="utf-8"))
    segments: list[dict[str, object]] = timeline["segments"]
    blocks = re.split(r"(?m)^## (\d\d:\d\d)–(\d\d:\d\d) — (.+)$", text)
    spoken: list[list[str]] = []
    for index in range(1, len(blocks), 4):
        heading_start, heading_end, title, body = blocks[index:index + 4]
        match = re.search(
            r"(?ms)^### Narration\s*\n(.*?)(?=^### |\Z)", body
        )
        if not match:
            raise RuntimeError(f"missing narration block: {title}")
        narration = re.sub(r"`([^`]+)`", r"\1", match.group(1))
        narration = re.sub(r"\s+", " ", narration).strip()
        sentences = [
            sentence.strip()
            for sentence in re.split(r"(?<=[.!?])\s+", narration)
            if sentence.strip()
        ]
        sentences = [piece for sentence in sentences for piece in split_long_sentence(sentence)]
        if len(segments) <= len(spoken):
            raise RuntimeError("script contains more narration sections than the timeline")
        segment = segments[len(spoken)]
        if segment["title"] != title:
            raise RuntimeError(
                f"script/timeline title mismatch: {title!r} != {segment['title']!r}"
            )
        if not sentences:
            raise RuntimeError(f"empty narration block: {title}")
        spoken.append(sentences)
    if len(spoken) != len(segments):
        raise RuntimeError(f"timeline has {len(segments)} segments; script has {len(spoken)}")
    return segments, spoken


def split_long_sentence(sentence: str) -> list[str]:
    if len(sentence) <= 64:
        return [sentence]
    words = sentence.split()
    chunks: list[str] = []
    current: list[str] = []
    for word in words:
        proposed = " ".join([*current, word])
        if len(proposed) > 64 and current:
            chunks.append(" ".join(current))
            current = [word]
        else:
            current.append(word)
    if current:
        chunks.append(" ".join(current))
    return chunks


def wrap_caption(text: str) -> str:
    lines = textwrap.wrap(
        text,
        width=42,
        break_long_words=False,
        break_on_hyphens=False,
    )
    if len(lines) > 2:
        raise RuntimeError(f"caption needs more than two lines: {text}")
    return "\n".join(lines)


def write_silence(path: pathlib.Path, duration: float) -> None:
    with wave.open(str(path), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(SAMPLE_RATE)
        output.writeframes(b"\0\0" * round(SAMPLE_RATE * duration))


def main() -> int:
    say = require("say")
    ffmpeg = require("ffmpeg")
    ffprobe = require("ffprobe")
    segments, narration = read_narration()
    voice = os.environ.get("VITTE_TTS_VOICE", "Samantha")
    base_rate = int(os.environ.get("VITTE_TTS_RATE", "80"))
    AUDIO_DIR.mkdir(parents=True, exist_ok=True)
    SUBTITLE_DIR.mkdir(parents=True, exist_ok=True)

    cues: list[tuple[float, float, str]] = []
    audio_parts: list[pathlib.Path] = []
    cursor = 0.0
    cue_number = 0

    with tempfile.TemporaryDirectory(prefix="lesson-audio-", dir=AUDIO_DIR) as temporary:
        working = pathlib.Path(temporary)
        for segment, sentences in zip(segments, narration, strict=True):
            duration = float(segment["duration"])
            if base_rate < 5 or base_rate > 250:
                raise RuntimeError(
                    "VITTE_TTS_RATE must be between 5 and 250 words per minute"
                )
            segment_start = cursor
            raw_clips: list[tuple[pathlib.Path, str, float]] = []
            raw_duration = 0.0
            for sentence in sentences:
                cue_number += 1
                raw = working / f"speech-{cue_number:04}.aiff"
                clip = working / f"speech-{cue_number:04}.wav"
                subprocess.run(
                    [say, "-v", voice, "-r", str(base_rate), "-o", str(raw), sentence],
                    check=True,
                )
                subprocess.run(
                    [
                        ffmpeg, "-v", "error", "-y", "-i", str(raw), "-ac", "1",
                        "-ar", str(SAMPLE_RATE), "-c:a", "pcm_s16le", str(clip),
                    ],
                    check=True,
                )
                info = json.loads(
                    subprocess.run(
                        [ffprobe, "-v", "error", "-show_entries", "format=duration",
                         "-of", "json", str(clip)],
                        check=True,
                        capture_output=True,
                        text=True,
                    ).stdout
                )
                clip_duration = float(info["format"]["duration"])
                raw_clips.append((clip, sentence, clip_duration))
                raw_duration += clip_duration

            target_speech_duration = (
                duration - PAUSE_SECONDS * len(sentences) - 1.0
            )
            tempo = raw_duration / target_speech_duration
            if tempo < 0.5 or tempo > 2.0:
                raise RuntimeError(
                    f"speech tempo {tempo:.2f} for {segment['title']} is outside "
                    "the clear-render range 0.5–2.0; revise the narration"
                )
            for raw_clip, sentence, _raw_duration in raw_clips:
                adjusted = working / f"adjusted-{len(audio_parts):04}.wav"
                subprocess.run(
                    [
                        ffmpeg, "-v", "error", "-y", "-i", str(raw_clip),
                        "-af", f"atempo={tempo:.8f}", "-ac", "1", "-ar",
                        str(SAMPLE_RATE), "-c:a", "pcm_s16le", str(adjusted),
                    ],
                    check=True,
                )
                adjusted_info = json.loads(
                    subprocess.run(
                        [ffprobe, "-v", "error", "-show_entries", "format=duration",
                         "-of", "json", str(adjusted)],
                        check=True,
                        capture_output=True,
                        text=True,
                    ).stdout
                )
                clip_duration = float(adjusted_info["format"]["duration"])
                start = cursor
                end = start + clip_duration
                cues.append((start, end, wrap_caption(sentence)))
                audio_parts.append(adjusted)
                cursor = end
                pause = working / f"pause-{len(audio_parts):04}.wav"
                write_silence(pause, PAUSE_SECONDS)
                audio_parts.append(pause)
                cursor += PAUSE_SECONDS
            target_end = segment_start + duration
            remaining = target_end - cursor
            if remaining < -0.15:
                raise RuntimeError(
                    f"narration overran {segment['title']} by {-remaining:.2f}s; "
                    "reduce the chapter pause or check the audio tempo"
                )
            if remaining > 2.0:
                raise RuntimeError(
                    f"{segment['title']} has {remaining:.1f}s unused after tempo "
                    "adjustment; inspect the narration and audio timestamps"
                )
            if remaining > 0:
                pause = working / f"chapter-pause-{len(audio_parts):04}.wav"
                write_silence(pause, remaining)
                audio_parts.append(pause)
                cursor = target_end

        concat_list = working / "concat.txt"
        concat_list.write_text(
            "".join(f"file '{part.as_posix()}'\n" for part in audio_parts),
            encoding="utf-8",
        )
        final_audio = AUDIO_DIR / "narration.wav"
        subprocess.run(
            [
                ffmpeg, "-v", "error", "-y", "-f", "concat", "-safe", "0",
                "-i", str(concat_list), "-af", "loudnorm=I=-16:TP=-1.5:LRA=11",
                "-ac", "1", "-ar", str(SAMPLE_RATE), "-c:a", "pcm_s16le",
                str(final_audio),
            ],
            check=True,
        )

    srt_lines: list[str] = []
    vtt_lines = ["WEBVTT", ""]
    for number, (start, end, caption) in enumerate(cues, start=1):
        srt_lines.extend(
            [str(number), f"{timecode(start, ',')} --> {timecode(end, ',')}", caption, ""]
        )
        vtt_lines.extend(
            [f"{timecode(start, '.')} --> {timecode(end, '.')}", caption, ""]
        )
    (SUBTITLE_DIR / "lesson-01.en.srt").write_text(
        "\n".join(srt_lines), encoding="utf-8"
    )
    (SUBTITLE_DIR / "lesson-01.en.vtt").write_text(
        "\n".join(vtt_lines), encoding="utf-8"
    )
    print(f"Narration voice: {voice}")
    print(f"Speech synthesis: {base_rate} wpm base, time-matched to each chapter")
    print(f"Generated {cue_number} synchronized subtitle cues")
    print(f"Audio: {final_audio}")
    print(f"SRT: {SUBTITLE_DIR / 'lesson-01.en.srt'}")
    print(f"WebVTT: {SUBTITLE_DIR / 'lesson-01.en.vtt'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
