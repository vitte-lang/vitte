#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Generate aligned English narration and captions with local XTTS-v2."""

from __future__ import annotations

import hashlib
import json
import os
import re
import subprocess
import tempfile
import textwrap
import wave
from pathlib import Path
from typing import Any


OUT = Path(__file__).resolve().parent
SCRIPT = OUT / "script.md"
REFERENCE = Path.home() / "voice-clone/voix-vincent.wav"
WORK = OUT / ".audio-work"
MODEL_NAME = "tts_models/multilingual/multi-dataset/xtts_v2"
RATE = 24_000
SILENCE_SECONDS = 0.10
MAX_CHARS = 240
MAX_WORDS = 48
TARGET_EXPLANATION_SECONDS = 7 * 60
TARGET_PROGRAMMING_SECONDS = 16 * 60
WORD_RE = re.compile(r"\b[\w’'-]+\b", re.UNICODE)


def command(args: list[str]) -> None:
    subprocess.run(args, check=True)


def word_count(text: str) -> int:
    return len(WORD_RE.findall(text))


def clean(text: str) -> str:
    text = re.sub(r"(?m)^#{1,6}\s+.*$", "", text)
    text = re.sub(r"\*\*(.*?)\*\*", r"\1", text)
    text = re.sub(r"`([^`]*)`", r"\1", text)
    return re.sub(r"\s+", " ", text).strip()


def parse_scenes() -> list[dict[str, Any]]:
    source = SCRIPT.read_text(encoding="utf-8")
    pattern = re.compile(r"(?m)^### (\d\d):(\d\d)–(\d\d):(\d\d) — (.+)$")
    matches = list(pattern.finditer(source))
    if len(matches) != 23:
        raise RuntimeError(f"Expected 23 one-minute scenes in script.md, found {len(matches)}")
    scenes: list[dict[str, Any]] = []
    for index, match in enumerate(matches):
        start = int(match.group(1)) * 60 + int(match.group(2))
        end = int(match.group(3)) * 60 + int(match.group(4))
        if end - start != 60:
            raise RuntimeError(f"Scene {index + 1} is not exactly one minute")
        body_end = matches[index + 1].start() if index + 1 < len(matches) else len(source)
        speech = clean(source[match.end():body_end])
        if not speech:
            raise RuntimeError(f"Scene {index + 1} has no narration")
        scenes.append({"start": start, "end": end, "title": match.group(5), "text": speech})
    if scenes[0]["start"] != 0 or scenes[-1]["end"] != 23 * 60:
        raise RuntimeError("Script scene time range is not 00:00–23:00")
    return scenes


def split_sentences(text: str) -> list[str]:
    return [part.strip() for part in re.split(r"(?<=[.!?])\s+(?=[A-Z0-9“‘\"`])", text) if part.strip()]


def split_long(sentence: str) -> list[str]:
    if len(sentence) <= MAX_CHARS and word_count(sentence) <= MAX_WORDS:
        return [sentence]
    pieces: list[str] = []
    current: list[str] = []
    for word in sentence.split():
        candidate = " ".join([*current, word])
        if current and (len(candidate) > MAX_CHARS or word_count(candidate) > MAX_WORDS):
            pieces.append(" ".join(current))
            current = [word]
        else:
            current.append(word)
    if current:
        pieces.append(" ".join(current))
    return pieces


def narration_chunks(text: str) -> list[str]:
    sentences = [piece for sentence in split_sentences(text) for piece in split_long(sentence)]
    chunks: list[str] = []
    current = ""
    for sentence in sentences:
        candidate = f"{current} {sentence}".strip()
        if current and (len(candidate) > MAX_CHARS or word_count(candidate) > MAX_WORDS):
            chunks.append(current)
            current = sentence
        else:
            current = candidate
    if current:
        chunks.append(current)
    return chunks


def wav_duration(path: Path) -> float:
    with wave.open(str(path), "rb") as source:
        if (source.getframerate(), source.getnchannels(), source.getsampwidth()) != (RATE, 1, 2):
            raise RuntimeError(f"XTTS produced an unexpected WAV format in {path}")
        return source.getnframes() / RATE


def load_model() -> tuple[Any, str, str]:
    if not REFERENCE.is_file():
        raise SystemExit(f"Voice reference not found: {REFERENCE}")
    os.environ.setdefault("HF_HUB_OFFLINE", "1")
    os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")
    os.environ.setdefault("COQUI_TOS_AGREED", "1")
    try:
        import torch
        from TTS import __version__ as tts_version
        from TTS.api import TTS
    except ImportError as error:
        raise SystemExit("Use ~/voice-clone/.venv/bin/python; local XTTS-v2 is unavailable") from error
    print(f"Loading local XTTS-v2 with TTS {tts_version}; model downloads are disabled.", flush=True)
    return TTS(MODEL_NAME, gpu=False, progress_bar=False), tts_version, torch.__version__


def synthesize(model: Any, tts_version: str, torch_version: str, text: str, scene: int, piece: int, voice_hash: str) -> Path:
    identity = f"{MODEL_NAME}\0{tts_version}\0{torch_version}\0{voice_hash}\0{text}".encode("utf-8")
    digest = hashlib.sha256(identity).hexdigest()
    destination = WORK / f"scene-{scene:02d}-{piece:02d}-{digest[:16]}.wav"
    if destination.is_file():
        try:
            wav_duration(destination)
            return destination
        except (OSError, RuntimeError, wave.Error):
            destination.unlink(missing_ok=True)
    with tempfile.NamedTemporaryFile(prefix="xtts-", suffix=".wav", dir=WORK, delete=False) as handle:
        temporary = Path(handle.name)
    try:
        model.tts_to_file(
            text=text,
            speaker_wav=str(REFERENCE),
            language="en",
            file_path=str(temporary),
            split_sentences=False,
        )
        wav_duration(temporary)
        temporary.replace(destination)
    finally:
        temporary.unlink(missing_ok=True)
    return destination


def write_silence(destination: wave.Wave_write, frames: int) -> None:
    block = b"\x00\x00" * RATE
    while frames >= RATE:
        destination.writeframesraw(block)
        frames -= RATE
    if frames:
        destination.writeframesraw(b"\x00\x00" * frames)


def atempo(speed: float) -> str:
    filters: list[str] = []
    while speed > 2.0:
        filters.append("atempo=2.0")
        speed /= 2.0
    while speed < 0.5:
        filters.append("atempo=0.5")
        speed /= 0.5
    filters.append(f"atempo={speed:.9f}")
    return ",".join(filters)


def caption_parts(text: str) -> list[str]:
    result: list[str] = []
    for sentence in split_sentences(text):
        words = sentence.split()
        current: list[str] = []
        for word in words:
            if current and (len(current) >= 14 or len(" ".join([*current, word])) > 72):
                result.append(" ".join(current))
                current = [word]
            else:
                current.append(word)
        if current:
            result.append(" ".join(current))
    return result


def caption_text(text: str) -> str:
    return "\n".join(textwrap.wrap(text, width=42, break_long_words=False, break_on_hyphens=False))


def timestamp(seconds: float, separator: str) -> str:
    milliseconds = max(0, round(seconds * 1000))
    hours, remainder = divmod(milliseconds, 3_600_000)
    minutes, remainder = divmod(remainder, 60_000)
    second, millis = divmod(remainder, 1000)
    return f"{hours:02}:{minutes:02}:{second:02}{separator}{millis:03}"


def main() -> None:
    WORK.mkdir(parents=True, exist_ok=True)
    scenes = parse_scenes()
    explanation = scenes[:7]
    programming = scenes[7:]
    if len(explanation) != 7 or len(programming) != 16:
        raise RuntimeError("The video must retain the 7-minute / 16-minute split")
    model, tts_version, torch_version = load_model()
    voice_hash = hashlib.sha256(REFERENCE.read_bytes()).hexdigest()
    all_cues: list[tuple[float, float, str]] = []
    aligned_sections: list[Path] = []
    global_start = 0.0

    for section_name, section_scenes, target_seconds in (
        ("explanation", explanation, TARGET_EXPLANATION_SECONDS),
        ("programming", programming, TARGET_PROGRAMMING_SECONDS),
    ):
        raw_path = WORK / f"{section_name}.raw.wav"
        scene_timings: list[dict[str, Any]] = []
        cursor = 0.0
        with wave.open(str(raw_path), "wb") as destination:
            destination.setnchannels(1)
            destination.setsampwidth(2)
            destination.setframerate(RATE)
            for scene_index, scene in enumerate(section_scenes, 1):
                scene_start = cursor
                for piece_index, text in enumerate(narration_chunks(scene["text"]), 1):
                    audio_path = synthesize(model, tts_version, torch_version, text, scene["start"] // 60 + 1, piece_index, voice_hash)
                    with wave.open(str(audio_path), "rb") as source:
                        frames = source.getnframes()
                        destination.writeframesraw(source.readframes(frames))
                    duration = frames / RATE
                    chunk_start = cursor
                    cursor += duration
                    scene_timings.append({"start": chunk_start, "duration": duration, "text": text, "scene": scene})
                    silence_frames = round(SILENCE_SECONDS * RATE)
                    write_silence(destination, silence_frames)
                    cursor += SILENCE_SECONDS
                    print(f"{section_name}: scene {scene['start']//60 + 1:02d}, chunk {piece_index:02d}: {duration:.1f}s", flush=True)
                scene_timings[-1]["sceneEnd"] = cursor
                scene_timings[-1]["sceneStart"] = scene_start

        raw_duration = wav_duration(raw_path)
        speed = raw_duration / target_seconds
        aligned = WORK / f"{section_name}.wav"
        command([
            "ffmpeg", "-v", "error", "-y", "-i", str(raw_path),
            "-af", f"{atempo(speed)},loudnorm=I=-18:LRA=11:TP=-2,apad,atrim=duration={target_seconds}",
            "-ar", str(RATE), "-ac", "1", "-c:a", "pcm_s16le", str(aligned),
        ])
        actual_duration = wav_duration(aligned)
        if abs(actual_duration - target_seconds) > 0.06:
            raise RuntimeError(f"{section_name} audio is {actual_duration:.3f}s, expected {target_seconds}s")
        scale = raw_duration / target_seconds
        for item in scene_timings:
            chunk_text = item["text"]
            captions = caption_parts(chunk_text)
            total_words = max(1, sum(word_count(part) for part in captions))
            chunk_start = global_start + item["start"] / scale
            chunk_duration = item["duration"] / scale
            local = 0.0
            for part in captions:
                part_duration = chunk_duration * word_count(part) / total_words
                cue_start = chunk_start + local
                cue_end = chunk_start + local + part_duration
                all_cues.append((cue_start, cue_end, part))
                local += part_duration
        aligned_sections.append(aligned)
        print(f"Aligned {section_name}: {raw_duration:.1f}s raw → {actual_duration:.1f}s ({speed:.3f}x)", flush=True)
        global_start += target_seconds

    narration = OUT / "narration.wav"
    with wave.open(str(narration), "wb") as destination:
        destination.setnchannels(1)
        destination.setsampwidth(2)
        destination.setframerate(RATE)
        for section in aligned_sections:
            with wave.open(str(section), "rb") as source:
                destination.writeframes(source.readframes(source.getnframes()))
    if abs(wav_duration(narration) - 23 * 60) > 0.06:
        raise RuntimeError("Final narration is not exactly 23 minutes")

    srt_lines: list[str] = []
    vtt_lines = ["WEBVTT", ""]
    for index, (start, end, text) in enumerate(all_cues, 1):
        end = min(end, 23 * 60)
        start = max(start, 0.0)
        if end <= start:
            continue
        rendered = caption_text(text)
        srt_lines.extend([str(index), f"{timestamp(start, ',')} --> {timestamp(end, ',')}", rendered, ""])
        vtt_lines.extend([f"{timestamp(start, '.')} --> {timestamp(end, '.')}", rendered, ""])
    (OUT / "subtitles.srt").write_text("\n".join(srt_lines), encoding="utf-8")
    (OUT / "subtitles.vtt").write_text("\n".join(vtt_lines), encoding="utf-8")
    metadata = {
        "model": MODEL_NAME,
        "ttsVersion": tts_version,
        "torchVersion": torch_version,
        "referenceSha256": voice_hash,
        "sampleRate": RATE,
        "durationSeconds": 23 * 60,
        "explanationSeconds": TARGET_EXPLANATION_SECONDS,
        "programmingSeconds": TARGET_PROGRAMMING_SECONDS,
        "captionCount": len(all_cues),
    }
    (OUT / "narration-metadata.json").write_text(json.dumps(metadata, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {narration} ({wav_duration(narration):.1f}s) and {len(all_cues)} caption cues.", flush=True)


if __name__ == "__main__":
    main()
