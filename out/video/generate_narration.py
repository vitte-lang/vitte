#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Generate and time the single-chapter, one-hour English narration locally."""

from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
from typing import Any


ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent
SCRIPT = OUT / "scenario.en.md"
REFERENCE = Path.home() / "voice-clone/voix-vincent.wav"
SAMPLE_RATE = 24_000
PAUSE_RE = re.compile(r"\[\[PAUSE\s+(\d+)(?:\|\s*(.*?))?\]\]")
WORD_RE = re.compile(r"\b[\w’'-]+\b", re.UNICODE)
MAX_CHARS = 240
TARGET_TOTAL_SECONDS = 3600
TARGET_PAUSE_SECONDS = 780
TARGET_SPEECH_SECONDS = TARGET_TOTAL_SECONDS - TARGET_PAUSE_SECONDS
MODEL_NAME = "tts_models/multilingual/multi-dataset/xtts_v2"


def run(args: list[str], *, capture: bool = False) -> subprocess.CompletedProcess[str]:
    return subprocess.run(args, check=True, text=True, capture_output=capture)


def wav_frames(path: Path) -> int:
    with wave.open(str(path), "rb") as wav:
        if wav.getframerate() != SAMPLE_RATE or wav.getnchannels() != 1 or wav.getsampwidth() != 2:
            raise RuntimeError(f"Unexpected WAV format in {path}")
        return wav.getnframes()


def clean_text(text: str) -> str:
    text = re.sub(r"(?m)^#{1,6}\s+.*$", "", text)
    text = re.sub(r"\*\*(.*?)\*\*", r"\1", text)
    text = re.sub(r"`([^`]*)`", r"\1", text)
    return re.sub(r"\s+", " ", text).strip()


def parse_events() -> list[dict[str, Any]]:
    source = SCRIPT.read_text(encoding="utf-8")
    headings = re.findall(r"(?m)^##\s+(.+)$", source)
    if len(headings) != 1:
        raise RuntimeError(f"Expected one chapter heading, found {len(headings)}")
    body = re.sub(r"(?m)^#\s+.*$", "", source)
    body = re.sub(r"(?m)^##\s+.*$", "", body)
    events: list[dict[str, Any]] = []
    marker = re.compile(r"(?m)^(?:###\s+.+|\[\[PAUSE\s+\d+(?:\|.*)?\]\])\s*$")
    cursor = 0
    for match in marker.finditer(body):
        speech = clean_text(body[cursor:match.start()])
        if speech:
            events.append({"type": "narration", "text": speech})
        token = match.group(0).strip()
        pause = PAUSE_RE.fullmatch(token)
        if pause:
            events.append({
                "type": "exercise-pause",
                "seconds": int(pause.group(1)),
                "prompt": clean_text(pause.group(2) or "Pause and complete the exercise."),
            })
        cursor = match.end()
    final_speech = clean_text(body[cursor:])
    if final_speech:
        events.append({"type": "narration", "text": final_speech})
    if sum(event["type"] == "exercise-pause" for event in events) != 5:
        raise RuntimeError("The one-hour script must retain its five planned exercise pauses.")
    if sum(int(event["seconds"]) for event in events if event["type"] == "exercise-pause") != TARGET_PAUSE_SECONDS:
        raise RuntimeError("Exercise pauses must total exactly 13 minutes.")
    return events


def chunks(text: str) -> list[str]:
    sentences = re.split(r"(?<=[.!?])\s+(?=[A-Z0-9“‘\"`])", text)
    safe: list[str] = []
    for sentence in sentences:
        sentence = sentence.strip()
        if len(sentence) <= MAX_CHARS:
            if sentence:
                safe.append(sentence)
            continue
        current = ""
        for word in sentence.split():
            candidate = f"{current} {word}".strip()
            if current and len(candidate) > MAX_CHARS:
                safe.append(current)
                current = word
            else:
                current = candidate
        if current:
            safe.append(current)
    result: list[str] = []
    current = ""
    current_words = 0
    for sentence in safe:
        words = len(WORD_RE.findall(sentence))
        candidate = f"{current} {sentence}".strip()
        if current and (len(candidate) > MAX_CHARS or current_words + words > 64):
            result.append(current)
            current, current_words = sentence, words
        else:
            current, current_words = candidate, current_words + words
    if current:
        result.append(current)
    if not result or any(len(chunk) > MAX_CHARS for chunk in result):
        raise RuntimeError("XTTS chunking failed to keep all text below 240 characters.")
    return result


def load_model() -> tuple[Any, str, str]:
    if not REFERENCE.is_file():
        raise SystemExit(f"Voice reference is missing: {REFERENCE}")
    os.environ.setdefault("HF_HUB_OFFLINE", "1")
    os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")
    os.environ.setdefault("COQUI_TOS_AGREED", "1")
    try:
        import torch
        from TTS import __version__ as tts_version
        from TTS.api import TTS
    except ImportError as error:
        raise SystemExit("Use ~/voice-clone/.venv/bin/python; local XTTS-v2 was not found.") from error
    print(f"Loading local {MODEL_NAME} with TTS {tts_version}; network access disabled.", flush=True)
    return TTS(MODEL_NAME, gpu=False, progress_bar=False), tts_version, torch.__version__


def synthesize_event(model: Any, event_number: int, text: str) -> tuple[Path, int, str]:
    text_hash = hashlib.sha256(text.encode("utf-8")).hexdigest()
    output = OUT / f"narration-block-{event_number:02d}.raw.wav"
    sidecar = OUT / f"narration-block-{event_number:02d}.json"
    if output.is_file() and sidecar.is_file():
        try:
            meta = json.loads(sidecar.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError):
            meta = {}
        if meta.get("textSha256") == text_hash and meta.get("model") == MODEL_NAME:
            frames = wav_frames(output)
            print(f"Reusing verified {output.name}: {frames / SAMPLE_RATE:.1f}s", flush=True)
            return output, frames, text_hash

    with tempfile.TemporaryDirectory(prefix="vitte-xtts-", dir=str(OUT)) as temp_name:
        temp = Path(temp_name)
        generated: list[Path] = []
        parts = chunks(text)
        for chunk_index, chunk in enumerate(parts, 1):
            chunk_file = temp / f"chunk-{chunk_index:03d}.wav"
            print(f"Block {event_number:02d}: XTTS chunk {chunk_index}/{len(parts)} ({len(WORD_RE.findall(chunk))} words)", flush=True)
            model.tts_to_file(
                text=chunk,
                speaker_wav=str(REFERENCE),
                language="en",
                file_path=str(chunk_file),
                split_sentences=False,
            )
            generated.append(chunk_file)
        with wave.open(str(output), "wb") as destination:
            destination.setnchannels(1)
            destination.setsampwidth(2)
            destination.setframerate(SAMPLE_RATE)
            for index, chunk_file in enumerate(generated):
                with wave.open(str(chunk_file), "rb") as source:
                    if (source.getnchannels(), source.getsampwidth(), source.getframerate()) != (1, 2, SAMPLE_RATE):
                        raise RuntimeError(f"Unexpected XTTS WAV encoding in {chunk_file.name}")
                    if index:
                        destination.writeframes(b"\0\0" * round(SAMPLE_RATE * 0.1))
                    destination.writeframes(source.readframes(source.getnframes()))
    frames = wav_frames(output)
    sidecar.write_text(json.dumps({"model": MODEL_NAME, "textSha256": text_hash, "frames": frames}, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {output.name}: {frames / SAMPLE_RATE:.1f}s", flush=True)
    return output, frames, text_hash


def atempo(speed: float) -> str:
    factors: list[float] = []
    while speed > 2.0:
        factors.append(2.0)
        speed /= 2.0
    while speed < 0.5:
        factors.append(0.5)
        speed /= 0.5
    factors.append(speed)
    return ",".join(f"atempo={value:.9f}" for value in factors)


def sentences(text: str) -> list[str]:
    return [piece.strip() for piece in re.split(r"(?<=[.!?])\s+(?=[A-Z0-9“‘\"`])", text) if piece.strip()]


def srt_time(seconds: float) -> str:
    milliseconds = round(seconds * 1000)
    hours, remainder = divmod(milliseconds, 3_600_000)
    minutes, remainder = divmod(remainder, 60_000)
    seconds_i, millis = divmod(remainder, 1000)
    return f"{hours:02}:{minutes:02}:{seconds_i:02},{millis:03}"


def silence(destination: wave.Wave_write, frames: int) -> None:
    silence_chunk = b"\0\0" * (SAMPLE_RATE * 10)
    while frames > SAMPLE_RATE * 10:
        destination.writeframes(silence_chunk)
        frames -= SAMPLE_RATE * 10
    if frames:
        destination.writeframes(b"\0\0" * frames)


def create_outputs(events: list[dict[str, Any]], generated: list[tuple[Path, int, str]], tts_version: str, torch_version: str) -> None:
    raw_total = sum(frames for _, frames, _ in generated)
    target_frames_total = TARGET_SPEECH_SECONDS * SAMPLE_RATE
    target_frames: list[int] = []
    assigned = 0
    for index, (_, frames, _) in enumerate(generated):
        target = target_frames_total - assigned if index == len(generated) - 1 else round(frames * target_frames_total / raw_total)
        target_frames.append(target)
        assigned += target

    aligned: list[Path] = []
    for index, ((source, source_frames, _), target_frames) in enumerate(zip(generated, target_frames, strict=True), 1):
        destination = OUT / f"narration-block-{index:02d}.wav"
        speed = source_frames / target_frames
        run([
            "ffmpeg", "-v", "error", "-y", "-i", str(source), "-af", f"{atempo(speed)},apad,atrim=end_sample={target_frames}",
            "-ar", str(SAMPLE_RATE), "-ac", "1", "-c:a", "pcm_s16le", str(destination),
        ])
        if wav_frames(destination) != target_frames:
            raise RuntimeError(f"Aligned block {index} has the wrong sample count")
        aligned.append(destination)
        print(f"Aligned narration block {index:02}: {source_frames / SAMPLE_RATE:.1f}s → {target_frames / SAMPLE_RATE:.1f}s ({speed:.4f}x)", flush=True)

    narration_source = OUT / "narration.source.wav"
    pause_total_frames = TARGET_PAUSE_SECONDS * SAMPLE_RATE
    events_out: list[dict[str, Any]] = []
    cues: list[tuple[float, float, str]] = []
    speech_iterator = iter(zip(aligned, target_frames, generated, strict=True))
    cursor_frames = 0
    with wave.open(str(narration_source), "wb") as destination:
        destination.setnchannels(1)
        destination.setsampwidth(2)
        destination.setframerate(SAMPLE_RATE)
        for event in events:
            start_frames = cursor_frames
            if event["type"] == "exercise-pause":
                pause_frames = int(event["seconds"]) * SAMPLE_RATE
                silence(destination, pause_frames)
                duration = pause_frames / SAMPLE_RATE
                cues.append((start_frames / SAMPLE_RATE, start_frames / SAMPLE_RATE + min(duration, 10.0), event["prompt"]))
                cursor_frames += pause_frames
                events_out.append({"type": "exercise-pause", "start": start_frames / SAMPLE_RATE, "end": cursor_frames / SAMPLE_RATE, "duration": duration, "seconds": event["seconds"], "prompt": event["prompt"]})
                continue

            audio_path, block_frames, (_, _, text_hash) = next(speech_iterator)
            with wave.open(str(audio_path), "rb") as source:
                destination.writeframes(source.readframes(source.getnframes()))
            duration = block_frames / SAMPLE_RATE
            pieces = sentences(event["text"])
            weights = [max(1, len(WORD_RE.findall(piece))) for piece in pieces]
            total_weight = max(1, sum(weights))
            elapsed = 0.0
            for weight, piece in zip(weights, pieces, strict=True):
                cue_duration = duration * weight / total_weight
                cues.append((start_frames / SAMPLE_RATE + elapsed, start_frames / SAMPLE_RATE + elapsed + cue_duration, piece))
                elapsed += cue_duration
            cursor_frames += block_frames
            events_out.append({"type": "narration", "start": start_frames / SAMPLE_RATE, "end": cursor_frames / SAMPLE_RATE, "duration": duration, "textSha256": text_hash})

    if cursor_frames != TARGET_TOTAL_SECONDS * SAMPLE_RATE:
        raise RuntimeError(f"Composed audio is {cursor_frames / SAMPLE_RATE:.6f}s, expected 3600s")
    srt_lines: list[str] = []
    vtt_lines = ["WEBVTT", ""]
    for index, (start, end, text) in enumerate(cues, 1):
        clean = re.sub(r"\s+", " ", text).strip()
        srt_lines.extend([str(index), f"{srt_time(start)} --> {srt_time(end)}", clean, ""])
        vtt_lines.extend([f"{srt_time(start).replace(',', '.')} --> {srt_time(end).replace(',', '.')}", clean, ""])
    (OUT / "narration.source.srt").write_text("\n".join(srt_lines), encoding="utf-8")
    (OUT / "sous-titres.en.vtt").write_text("\n".join(vtt_lines), encoding="utf-8")
    timeline = {
        "schema": "vitte-course-timeline@1",
        "title": "Vitte Math — One-hour numerical methods workshop",
        "language": "en",
        "chapterCount": 1,
        "targetDurationSeconds": TARGET_TOTAL_SECONDS,
        "actualDurationSeconds": cursor_frames / SAMPLE_RATE,
        "actualSpeechSeconds": TARGET_SPEECH_SECONDS,
        "actualExerciseSeconds": TARGET_PAUSE_SECONDS,
        "segments": [{
            "start": 0.0,
            "end": cursor_frames / SAMPLE_RATE,
            "duration": cursor_frames / SAMPLE_RATE,
            "title": "Vitte Math — From checked arithmetic to an orbital calculator",
            "spokenSeconds": TARGET_SPEECH_SECONDS,
            "exerciseSeconds": TARGET_PAUSE_SECONDS,
            "events": events_out,
        }],
    }
    (OUT / "timeline.json").write_text(json.dumps(timeline, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    manifest = {
        "schema": "vitte-one-hour-voice-generation@1",
        "model": MODEL_NAME,
        "language": "en",
        "referenceFilename": REFERENCE.name,
        "ttsVersion": tts_version,
        "torchVersion": torch_version,
        "scenarioWords": sum(len(WORD_RE.findall(event["text"])) for event in events if event["type"] == "narration"),
        "targetTotalSeconds": TARGET_TOTAL_SECONDS,
        "targetSpeechSeconds": TARGET_SPEECH_SECONDS,
        "exercisePauseSeconds": TARGET_PAUSE_SECONDS,
        "narrationSource": narration_source.name,
        "subtitleCues": len(cues),
        "blockTempoFactors": [round(source_frames / target, 6) for (_, source_frames, _), target in zip(generated, target_frames, strict=True)],
    }
    (OUT / "voice-generation.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Narration and exercise timeline: exactly {TARGET_TOTAL_SECONDS / 60:.0f} minutes in one chapter.", flush=True)


def main() -> int:
    if shutil.which("ffmpeg") is None:
        raise SystemExit("Required tool not found: ffmpeg")
    if not SCRIPT.is_file():
        raise SystemExit(f"One-hour scenario is missing: {SCRIPT}")
    OUT.mkdir(parents=True, exist_ok=True)
    events = parse_events()
    speech_events = [event for event in events if event["type"] == "narration"]
    words = sum(len(WORD_RE.findall(event["text"])) for event in speech_events)
    print(f"One chapter · {words} spoken words · target 47:00 speech + 13:00 exercises.", flush=True)
    model, tts_version, torch_version = load_model()
    generated: list[tuple[Path, int, str]] = []
    for index, event in enumerate(speech_events, 1):
        generated.append(synthesize_event(model, index, event["text"]))
    create_outputs(events, generated, tts_version, torch_version)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
