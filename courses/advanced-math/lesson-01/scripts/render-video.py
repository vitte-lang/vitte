#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Render Lesson 01 narration, synchronized captions, and a 1080p course film.

Requires macOS `say` with the Samantha voice, FFmpeg/ffprobe, ImageMagick,
and the official Vitte logo. All timings come from measured synthesized
audio and explicit learner-work intervals in script.en.md.
"""

from __future__ import annotations

import concurrent.futures
import json
import re
import shutil
import subprocess
import tempfile
import textwrap
import wave
from dataclasses import dataclass
from pathlib import Path


LESSON = Path(__file__).resolve().parents[1]
REPOSITORY = LESSON.parents[2]
SCRIPT = LESSON / "script.en.md"
VIDEO_DIR = LESSON / "video"
FRAME_DIR = VIDEO_DIR / ".render/frames"
PART_DIR = VIDEO_DIR / ".render/parts"
BG_SOURCE = VIDEO_DIR / "assets/advanced-math-background.png"
LOGO = REPOSITORY / "docs/assets/images/vitte-logo.png"
TARGET_SECONDS = 9000
FPS = 30
SAMPLE_RATE = 22050
VOICE = "Samantha"
SPEECH_RATE = "60"

PAUSE_RE = re.compile(r"\[\[PAUSE\s+(\d+)(?:\|\s*(.*?))?\]\]")
SECTION_RE = re.compile(r"^##\s+(.+)$", re.MULTILINE)
WORD_RE = re.compile(r"\b[\w’'-]+\b", re.UNICODE)

ART = [
    ("A live numerical workshop", "Kepler’s equation: E − e sin(E) = M"),
    ("Compiler and project setup", "Use one compiler. Record its version."),
    ("Read the real Math API", "signature → result → status → contract"),
    ("Integer and floating-point arithmetic", "exact range ≠ approximate value"),
    ("Constants and numerical precision", "representation · algorithm · inputs · model"),
    ("Powers and root-finding methods", "f(x) = x² − 2  |  Newton + bisection"),
    ("Radians and degrees", "π/2 radians = 90 degrees"),
    ("Exponentials and logarithms", "ln(exp(x)) ≈ x, for valid finite inputs"),
    ("Errors, statuses, and convergence", "validate → compute → inspect → report"),
    ("Build a scientific orbit calculator", "E − e sin(E) = M  |  r = a(1 − e cos(E))"),
    ("Practice, test, and explain", "predict → type → run → compare"),
    ("A careful numerical result", "status · units · residual · evidence"),
]


@dataclass
class Event:
    kind: str
    text: str
    requested_seconds: int = 0
    wav: Path | None = None
    duration: float = 0.0


@dataclass
class Section:
    source_title: str
    title: str
    events: list[Event]


def run(args: list[str], *, cwd: Path | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(args, cwd=cwd, check=True, text=True, capture_output=True)


def tool(name: str) -> str:
    path = shutil.which(name)
    if path is None:
        raise SystemExit(f"Required tool not found on PATH: {name}")
    return path


def parse_script() -> list[Section]:
    source = SCRIPT.read_text(encoding="utf-8")
    headings = list(SECTION_RE.finditer(source))
    sections: list[Section] = []
    for index, match in enumerate(headings):
        body_end = headings[index + 1].start() if index + 1 < len(headings) else len(source)
        body = source[match.end() : body_end]
        if "### Narration" not in body:
            continue
        body = body.split("### Narration", 1)[1].strip()
        title = match.group(1).split(" — ", 1)[-1].strip()
        events: list[Event] = []
        cursor = 0
        for pause in PAUSE_RE.finditer(body):
            speech = clean_text(body[cursor : pause.start()])
            if speech:
                events.append(Event("speech", speech))
            events.append(
                Event(
                    "pause",
                    (pause.group(2) or "Take time to complete the exercise in the lesson notes.").strip(),
                    int(pause.group(1)),
                )
            )
            cursor = pause.end()
        trailing = clean_text(body[cursor:])
        if trailing:
            events.append(Event("speech", trailing))
        if events:
            sections.append(Section(match.group(1), title, events))
    if not sections:
        raise SystemExit(f"No narration sections found in {SCRIPT}")
    return sections


def clean_text(text: str) -> str:
    text = re.sub(r"^\s*#+\s+.*$", "", text, flags=re.MULTILINE)
    text = re.sub(r"\*\*(.*?)\*\*", r"\1", text)
    text = re.sub(r"`([^`]*)`", r"\1", text)
    text = re.sub(r"\n{3,}", "\n\n", text)
    return text.strip()


def measure(path: Path) -> float:
    value = run(
        [
            tool("ffprobe"),
            "-v",
            "error",
            "-show_entries",
            "format=duration",
            "-of",
            "default=noprint_wrappers=1:nokey=1",
            str(path),
        ]
    ).stdout.strip()
    return float(value)


def synthesize(event: Event, index: int, temp_dir: Path) -> tuple[Path, float]:
    text_file = temp_dir / f"speech-{index:04d}.txt"
    aiff_file = temp_dir / f"speech-{index:04d}.aiff"
    wav_file = temp_dir / f"speech-{index:04d}.wav"
    text_file.write_text(event.text, encoding="utf-8")
    run(
        [
            tool("say"),
            "-v",
            VOICE,
            "-r",
            SPEECH_RATE,
            "-o",
            str(aiff_file),
            "-f",
            str(text_file),
        ]
    )
    run(
        [
            tool("ffmpeg"),
            "-v",
            "error",
            "-y",
            "-i",
            str(aiff_file),
            "-ar",
            str(SAMPLE_RATE),
            "-ac",
            "1",
            "-c:a",
            "pcm_s16le",
            str(wav_file),
        ]
    )
    return wav_file, measure(wav_file)


def sentences(text: str) -> list[str]:
    normalized = re.sub(r"\s+", " ", text).strip()
    pieces = re.split(r"(?<=[.!?])\s+(?=[A-Z0-9“‘\"`])", normalized)
    result: list[str] = []
    for piece in pieces:
        words = piece.split()
        while len(words) > 24:
            cut = 22
            while cut < min(len(words), 28) and not re.search(r"[,;:]$", words[cut - 1]):
                cut += 1
            result.append(" ".join(words[:cut]))
            words = words[cut:]
        if words:
            result.append(" ".join(words))
    return result


def timestamp(seconds: float, srt: bool = True) -> str:
    milliseconds = max(0, round(seconds * 1000))
    hours, remainder = divmod(milliseconds, 3_600_000)
    minutes, remainder = divmod(remainder, 60_000)
    seconds_i, millis = divmod(remainder, 1000)
    separator = "," if srt else "."
    return f"{hours:02}:{minutes:02}:{seconds_i:02}{separator}{millis:03}"


def safe_name(index: int, text: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")
    return f"{index:02d}-{slug[:48]}"


def make_cards(sections: list[Section]) -> list[Path]:
    FRAME_DIR.mkdir(parents=True, exist_ok=True)
    if not BG_SOURCE.is_file():
        raise SystemExit(
            f"Missing generated background: {BG_SOURCE}. Add the lesson background before rendering."
        )
    cards: list[Path] = []
    logo_path = FRAME_DIR / "official-vitte-logo.png"
    run([tool("magick"), str(LOGO), "-resize", "164x164", str(logo_path)])
    for index, section in enumerate(sections):
        subtitle, detail = ART[min(index, len(ART) - 1)]
        card_path = FRAME_DIR / f"chapter-{index:02d}.png"
        heading = "\n".join(textwrap.wrap(section.title, width=36))
        strapline = "vitte-lang.org" if index == len(sections) - 1 else "VITTE ADVANCED MATH  ·  LESSON 01"
        run(
            [
                tool("magick"),
                str(BG_SOURCE),
                "-resize",
                "1920x1080^",
                "-gravity",
                "center",
                "-extent",
                "1920x1080",
                "-fill",
                "rgba(4,13,24,0.58)",
                "-draw",
                "roundrectangle 76,66 1844,1014 34,34",
                "-fill",
                "#55d9f3",
                "-draw",
                "roundrectangle 125,150 135,850 5,5",
                "-gravity",
                "northwest",
                "-font",
                "/System/Library/Fonts/Supplemental/Arial.ttf",
                "-pointsize",
                "32",
                "-fill",
                "#72e4f7",
                "-annotate",
                "+174+150",
                strapline,
                "-pointsize",
                "62",
                "-fill",
                "#f2f7fb",
                "-annotate",
                "+174+315",
                heading,
                "-pointsize",
                "44",
                "-fill",
                "#d5e8f4",
                "-annotate",
                "+174+510",
                subtitle,
                "-font",
                "/System/Library/Fonts/Menlo.ttc",
                "-pointsize",
                "36",
                "-fill",
                "#72e4f7",
                "-annotate",
                "+174+680",
                detail,
                "-font",
                "/System/Library/Fonts/Supplemental/Arial.ttf",
                "-pointsize",
                "28",
                "-fill",
                "#b8cbd8",
                "-annotate",
                "+174+910",
                "Real Vitte source · actual compiler output · explicit numerical checks",
                str(logo_path),
                "-geometry",
                "+1635+94",
                "-compose",
                "over",
                "-composite",
                str(card_path),
            ]
        )
        cards.append(card_path)
    return cards


def make_pause_card(base: Path, prompt: str, index: int, duration: float) -> Path:
    output = FRAME_DIR / f"exercise-{index:02d}.png"
    wrapped = "\n".join(textwrap.wrap(prompt, width=58))
    minutes = max(1, round(duration / 60))
    run(
        [
            tool("magick"),
            str(base),
            "-fill",
            "rgba(2,9,18,0.94)",
            "-draw",
            "roundrectangle 140,650 1780,955 28,28",
            "-gravity",
            "northwest",
            "-font",
            "/System/Library/Fonts/Supplemental/Arial.ttf",
            "-pointsize",
            "32",
            "-fill",
            "#72e4f7",
            "-annotate",
            "+190+690",
            f"YOUR TURN  ·  {minutes} MIN",
            "-pointsize",
            "38",
            "-fill",
            "#f2f7fb",
            "-annotate",
            "+190+755",
            wrapped,
            "-pointsize",
            "26",
            "-fill",
            "#b8cbd8",
            "-annotate",
            "+190+905",
            "Write, test, and compare before the lesson resumes.",
            str(output),
        ]
    )
    return output


def write_subtitles(cues: list[tuple[float, float, str]]) -> None:
    ordered = sorted(cues, key=lambda cue: (cue[0], cue[1]))
    srt_lines: list[str] = []
    vtt_lines = ["WEBVTT", ""]
    for number, (start, end, text) in enumerate(ordered, start=1):
        if end <= start:
            continue
        clean = re.sub(r"\s+", " ", text).strip()
        srt_lines.extend(
            [str(number), f"{timestamp(start)} --> {timestamp(end)}", clean, ""]
        )
        vtt_lines.extend([f"{timestamp(start, False)} --> {timestamp(end, False)}", clean, ""])
    (VIDEO_DIR / "lesson-01.en.srt").write_text("\n".join(srt_lines), encoding="utf-8")
    (VIDEO_DIR / "lesson-01.en.vtt").write_text("\n".join(vtt_lines), encoding="utf-8")


def render_chapter_clip(image: Path, duration: float, output: Path, *, source: Path | None = None) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    if source is not None:
        run(
            [
                tool("ffmpeg"),
                "-v",
                "error",
                "-y",
                "-i",
                str(source),
                "-t",
                f"{duration:.3f}",
                "-vf",
                "scale=1920:1080:force_original_aspect_ratio=decrease,pad=1920:1080:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=30,format=yuv420p",
                "-an",
                "-c:v",
                "libx264",
                "-preset",
                "ultrafast",
                "-tune",
                "stillimage",
                "-crf",
                "27",
                "-r",
                str(FPS),
                str(output),
            ]
        )
        return
    run(
        [
            tool("ffmpeg"),
            "-v",
            "error",
            "-y",
            "-loop",
            "1",
            "-framerate",
            str(FPS),
            "-i",
            str(image),
            "-t",
            f"{duration:.3f}",
            "-vf",
            "zoompan=z='min(1.035,1+0.000001*on)':d=1:s=1920x1080:fps=30,setsar=1,format=yuv420p",
            "-an",
            "-c:v",
            "libx264",
            "-preset",
            "ultrafast",
            "-tune",
            "stillimage",
            "-crf",
            "27",
            "-r",
            str(FPS),
            str(output),
        ]
    )


def render_video(cards: list[Path], timeline_sections: list[dict[str, object]]) -> None:
    PART_DIR.mkdir(parents=True, exist_ok=True)
    terminal_demo = VIDEO_DIR / "kepler-code-along.mp4"
    if not terminal_demo.is_file():
        raise SystemExit(f"Record the real typed-code segment first: {terminal_demo}")
    terminal_duration = measure(terminal_demo)
    part_paths: list[Path] = []
    pause_number = 0
    for section_index, (card, section) in enumerate(zip(cards, timeline_sections)):
        events = section["events"]
        assert isinstance(events, list)
        live_used = False
        for event_index, event in enumerate(events):
            duration = float(event["duration"])
            if duration <= 0.05:
                continue
            if event["type"] == "exercise-pause":
                pause_number += 1
                image = make_pause_card(card, str(event["prompt"]), pause_number, duration)
                output = PART_DIR / f"part-{section_index:02d}-{event_index:02d}-exercise.mp4"
                render_chapter_clip(image, duration, output)
                part_paths.append(output)
                continue

            if section_index == 9 and not live_used:
                live_duration = min(terminal_duration, duration)
                if live_duration >= 1:
                    live_path = PART_DIR / f"part-{section_index:02d}-{event_index:02d}-typing.mp4"
                    render_chapter_clip(card, live_duration, live_path, source=terminal_demo)
                    part_paths.append(live_path)
                    live_used = True
                duration -= live_duration
            if duration > 0.05:
                output = PART_DIR / f"part-{section_index:02d}-{event_index:02d}-narration.mp4"
                render_chapter_clip(card, duration, output)
                part_paths.append(output)

    concat_file = PART_DIR / "video-list.txt"
    concat_file.write_text(
        "".join(f"file '{path.as_posix()}'\n" for path in part_paths), encoding="utf-8"
    )
    video_only = PART_DIR / "lesson-01-video-only.mp4"
    run(
        [
            tool("ffmpeg"),
            "-v",
            "error",
            "-y",
            "-f",
            "concat",
            "-safe",
            "0",
            "-i",
            str(concat_file),
            "-c",
            "copy",
            "-an",
            str(video_only),
        ]
    )
    audio_wav = VIDEO_DIR / ".render/lesson-01-audio.wav"
    plain_video = VIDEO_DIR / "lesson-01.mp4"
    run(
        [
            tool("ffmpeg"),
            "-v",
            "error",
            "-y",
            "-i",
            str(video_only),
            "-i",
            str(audio_wav),
            "-map",
            "0:v:0",
            "-map",
            "1:a:0",
            "-c:v",
            "copy",
            "-c:a",
            "aac",
            "-b:a",
            "128k",
            "-ar",
            str(SAMPLE_RATE),
            "-movflags",
            "+faststart",
            str(plain_video),
        ]
    )
    captioned = VIDEO_DIR / "lesson-01-captioned.mp4"
    run(
        [
            tool("ffmpeg"),
            "-v",
            "error",
            "-y",
            "-i",
            str(plain_video),
            "-i",
            str(VIDEO_DIR / "lesson-01.en.srt"),
            "-map",
            "0:v:0",
            "-map",
            "0:a:0",
            "-map",
            "1:0",
            "-c:v",
            "copy",
            "-c:a",
            "copy",
            "-c:s",
            "mov_text",
            "-metadata:s:s:0",
            "language=eng",
            "-metadata:s:s:0",
            "title=English captions",
            "-disposition:s:0",
            "default",
            "-movflags",
            "+faststart",
            str(captioned),
        ]
    )


def chapters_markdown(timeline: dict[str, object]) -> str:
    rows = ["# Vitte Advanced Math — Lesson 01", "", "## Chapters", ""]
    segments = timeline["segments"]
    assert isinstance(segments, list)
    for segment in segments:
        seconds = int(segment["start"])
        h, rem = divmod(seconds, 3600)
        m, s = divmod(rem, 60)
        rows.append(f"{h:02}:{m:02}:{s:02} {segment['title']}")
    total_seconds = round(float(timeline["actualDurationSeconds"]))
    hours, remainder = divmod(total_seconds, 3600)
    minutes, seconds = divmod(remainder, 60)
    duration_label = f"{hours}h {minutes:02}m {seconds:02}s"
    rows.extend(
        [
            "",
            "## Description",
            "",
            f"A {duration_label} Vitte Math workshop: checked arithmetic, floating-point",
            "reasoning, roots, trigonometry, exponentials and logarithms, then a",
            "real Kepler-equation project with bisection and Newton's method.",
            "The lesson shows actual compiler commands and progressive code typing.",
            "",
            "Voice-over uses the local macOS Samantha speech synthesizer. The",
            "terminal recording uses the checked-out Vitte 2.1_01.2026 compiler.",
            "",
        ]
    )
    return "\n".join(rows)


def main() -> int:
    for binary in ("say", "ffmpeg", "ffprobe", "magick"):
        tool(binary)
    if not LOGO.is_file():
        raise SystemExit(f"Official Vitte logo is missing: {LOGO}")
    VIDEO_DIR.mkdir(parents=True, exist_ok=True)
    FRAME_DIR.mkdir(parents=True, exist_ok=True)
    sections = parse_script()
    events = [event for section in sections for event in section.events]
    speech_events = [(index, event) for index, event in enumerate(events) if event.kind == "speech"]
    print(
        f"Synthesizing {len(speech_events)} narration blocks in English with {VOICE} "
        f"at system rate {SPEECH_RATE}; exercise intervals are added from the script."
    )

    temp_speech = VIDEO_DIR / ".render/speech"
    temp_speech.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:
        future_map = {
            executor.submit(synthesize, event, index, temp_speech): (index, event)
            for index, event in speech_events
        }
        for future in concurrent.futures.as_completed(future_map):
            index, event = future_map[future]
            event.wav, event.duration = future.result()
            print(f"Narration block {index + 1}/{len(events)}: {event.duration / 60:.1f} min")

    speech_seconds = sum(event.duration for event in events if event.kind == "speech")
    requested_pause = sum(event.requested_seconds for event in events if event.kind == "pause")
    if requested_pause <= 0:
        raise SystemExit("The script needs at least one explicit learner exercise interval.")
    planned_total = speech_seconds + requested_pause
    actual_pause = sum(event.requested_seconds for event in events if event.kind == "pause")
    if not 8400 <= planned_total <= 9600:
        print(
            f"Measured plan is {planned_total / 60:.2f} min; the target window is 140–160 min. "
            "No pauses are stretched to force a target duration."
        )

    audio_path = VIDEO_DIR / ".render/lesson-01-audio.wav"
    audio_path.parent.mkdir(parents=True, exist_ok=True)
    cues: list[tuple[float, float, str]] = []
    timeline_sections: list[dict[str, object]] = []
    cursor = 0.0
    with wave.open(str(audio_path), "wb") as target:
        target.setparams((1, 2, SAMPLE_RATE, 0, "NONE", "not compressed"))
        for section_index, section in enumerate(sections):
            segment_start = cursor
            segment_speech = 0.0
            segment_pause = 0
            segment_events: list[dict[str, object]] = []
            for event in section.events:
                event_start = cursor
                if event.kind == "speech":
                    assert event.wav is not None
                    block_start = cursor
                    sentences_in_block = sentences(event.text)
                    weights = [max(1, len(WORD_RE.findall(sentence))) for sentence in sentences_in_block]
                    total_weight = max(1, sum(weights))
                    elapsed = 0.0
                    with wave.open(str(event.wav), "rb") as source:
                        frames = source.getnframes()
                        block_duration = frames / source.getframerate()
                        for weight, sentence in zip(weights, sentences_in_block):
                            cue_start = block_start + elapsed
                            cue_duration = block_duration * weight / total_weight
                            cues.append((cue_start, cue_start + cue_duration, sentence))
                            elapsed += cue_duration
                        target.writeframes(source.readframes(frames))
                    cursor += block_duration
                    segment_speech += block_duration
                    segment_events.append(
                        {
                            "type": "narration",
                            "start": round(event_start, 3),
                            "end": round(cursor, 3),
                            "duration": round(block_duration, 3),
                        }
                    )
                else:
                    silence_seconds = event.requested_seconds
                    cue_end = min(cursor + 9.0, cursor + silence_seconds)
                    cues.append((cursor, cue_end, event.text))
                    silence = b"\x00\x00" * SAMPLE_RATE
                    for _ in range(silence_seconds):
                        target.writeframes(silence)
                    cursor += silence_seconds
                    segment_pause += silence_seconds
                    segment_events.append(
                        {
                            "type": "exercise-pause",
                            "start": round(event_start, 3),
                            "end": round(cursor, 3),
                            "duration": silence_seconds,
                            "seconds": silence_seconds,
                            "prompt": event.text,
                        }
                    )
            timeline_sections.append(
                {
                    "start": round(segment_start, 3),
                    "end": round(cursor, 3),
                    "duration": round(cursor - segment_start, 3),
                    "title": section.title,
                    "spokenSeconds": round(segment_speech, 3),
                    "exerciseSeconds": segment_pause,
                    "events": segment_events,
                }
            )
            print(
                f"Chapter {section_index + 1:02d}: {section.title} — "
                f"{(cursor - segment_start) / 60:.1f} min"
            )

    total = cursor
    write_subtitles(cues)
    timeline = {
        "schema": "vitte-course-timeline@1",
        "title": "Vitte Advanced Math — Lesson 1: Numerical Methods and an Orbital Calculator",
        "language": "en",
        "targetDurationSeconds": TARGET_SECONDS,
        "actualDurationSeconds": round(total, 3),
        "actualSpeechSeconds": round(speech_seconds, 3),
        "actualExerciseSeconds": actual_pause,
        "durationMinimumSeconds": 8400,
        "durationMaximumSeconds": 9600,
        "recording": {
            "environment": "VHS real-terminal recording and local macOS Samantha synthesis",
            "width": 1920,
            "height": 1080,
            "fps": FPS,
            "fontFamily": "Menlo",
            "fontSize": 24,
            "typingMillisecondsPerCharacter": 80,
            "playbackSpeed": 1,
            "speechVoice": VOICE,
            "speechRate": SPEECH_RATE,
            "note": "The voice is system-generated, not a human recording.",
        },
        "segments": timeline_sections,
    }
    (LESSON / "timeline.json").write_text(
        json.dumps(timeline, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    (VIDEO_DIR / "youtube-description.en.md").write_text(
        chapters_markdown(timeline), encoding="utf-8"
    )
    print(
        f"Measured lesson length: {total / 60:.2f} min "
        f"({total:.1f}s; speech {speech_seconds / 60:.1f} min; "
        f"learner work {actual_pause / 60:.1f} min)."
    )

    cards = make_cards(sections)
    durations = [float(segment["duration"]) for segment in timeline_sections]
    render_video(cards, timeline_sections)
    run(
        [
            tool("magick"),
            str(cards[0]),
            "-resize",
            "1280x720!",
            str(VIDEO_DIR / "thumbnail.png"),
        ]
    )
    preview_paths = [cards[index] for index in (0, 3, 5, 6, 9, 10, 11) if index < len(cards)]
    run(
        [
            tool("magick"),
            "-delay",
            "90",
            *map(str, preview_paths),
            "-resize",
            "480x270!",
            "-loop",
            "0",
            str(VIDEO_DIR / "vitte-advanced-math-preview.gif"),
        ]
    )
    print("Rendered lesson-01.mp4 and selectable-caption lesson-01-captioned.mp4")
    shutil.rmtree(VIDEO_DIR / ".render", ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
