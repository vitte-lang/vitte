# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Generate local XTTS-v2 narration in Vincent's voice and replace the audio.

Run with the already-installed voice-clone environment. The script works
offline, reads the English narration from script.en.md, and keeps the original
video untouched. The full mode aligns each spoken block to the existing
timeline so the current picture and captions remain synchronized.
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
from types import ModuleType
from typing import Any


LESSON = Path(__file__).resolve().parents[1]
REPOSITORY = LESSON.parents[2]
VIDEO_DIR = LESSON / "video"
VOICE_DIR = VIDEO_DIR / "vincent-voice"
SCRIPT = LESSON / "script.en.md"
TIMELINE = LESSON / "timeline.json"
ORIGINAL_VIDEO = VIDEO_DIR / "lesson-01.mp4"
CAPTIONS = VIDEO_DIR / "lesson-01.en.srt"
REFERENCE = Path.home() / "voice-clone" / "voix-vincent.wav"
MODEL_NAME = "tts_models/multilingual/multi-dataset/xtts_v2"
LANGUAGE = "en"
SAMPLE_RATE = 24_000
CHANNELS = 1
SAMPLE_WIDTH = 2
MAX_CHUNK_CHARS = 240
MAX_CHUNK_WORDS = 70
PREVIEW_TEXT = (
    "Welcome. Today we are going to write numerical software in Vitte, inspect the "
    "mathematics behind it, and solve a real orbital calculation instead of stopping "
    "at a list of calculator buttons. Our main equation is Kepler's equation for an "
    "ellipse. Given eccentricity e and mean anomaly M, we need to find eccentric anomaly E."
)


def run(args: list[str], *, capture: bool = False) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        args,
        check=True,
        text=True,
        capture_output=capture,
    )


def digest(path: Path) -> str:
    hasher = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            hasher.update(chunk)
    return hasher.hexdigest()


def load_renderer() -> ModuleType:
    path = LESSON / "scripts" / "render-video.py"
    spec = importlib.util.spec_from_file_location("vitte_lesson_renderer", path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load narration parser from {path}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


def load_model() -> Any:
    if not REFERENCE.is_file():
        raise SystemExit(f"Voice reference file is missing: {REFERENCE}")
    os.environ.setdefault("HF_HUB_OFFLINE", "1")
    os.environ.setdefault("TRANSFORMERS_OFFLINE", "1")
    os.environ.setdefault("COQUI_TOS_AGREED", "1")
    try:
        from TTS import __version__ as tts_version
        from TTS.api import TTS
    except ImportError as error:
        raise SystemExit(
            "XTTS-v2 is unavailable. Use ~/voice-clone/.venv/bin/python."
        ) from error
    print(f"Loading local {MODEL_NAME} with TTS {tts_version}; network access is disabled.")
    return TTS(MODEL_NAME, gpu=False, progress_bar=False)


def speech_chunks(text: str, renderer: ModuleType) -> list[str]:
    normalized = re.sub(r"\s+", " ", text).strip()
    sentences = renderer.sentences(normalized)
    safe_sentences: list[str] = []
    for sentence in sentences:
        if len(sentence) <= MAX_CHUNK_CHARS:
            safe_sentences.append(sentence)
            continue
        words = sentence.split()
        current_words: list[str] = []
        for word in words:
            candidate = " ".join([*current_words, word])
            if current_words and len(candidate) > MAX_CHUNK_CHARS:
                previous = " ".join(current_words)
                if previous[-1] not in ",;:":
                    previous += ","
                safe_sentences.append(previous)
                current_words = [word]
            else:
                current_words.append(word)
        if current_words:
            safe_sentences.append(" ".join(current_words))

    chunks: list[str] = []
    current: list[str] = []
    current_words = 0
    for sentence in safe_sentences:
        word_count = len(renderer.WORD_RE.findall(sentence))
        candidate = " ".join([*current, sentence])
        if current and (
            current_words + word_count > MAX_CHUNK_WORDS
            or len(candidate) > MAX_CHUNK_CHARS
        ):
            chunks.append(" ".join(current))
            current = []
            current_words = 0
        if len(sentence) > MAX_CHUNK_CHARS:
            raise RuntimeError(
                f"Unable to split an XTTS input below {MAX_CHUNK_CHARS} characters"
            )
        current.append(sentence)
        current_words += word_count
    if current:
        chunks.append(" ".join(current))
    if not chunks:
        raise ValueError("Narration block contains no speakable text")
    return chunks


def write_speech(model: Any, text: str, output: Path) -> None:
    renderer = load_renderer()
    chunks = speech_chunks(text, renderer)

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vitte-xtts-chunks-") as temp_name:
        temporary = Path(temp_name)
        chunk_paths: list[Path] = []
        for index, chunk in enumerate(chunks, start=1):
            chunk_path = temporary / f"chunk-{index:03d}.wav"
            print(
                f"Synthesizing {output.stem}: chunk {index}/{len(chunks)} "
                f"({len(renderer.WORD_RE.findall(chunk))} words)",
                flush=True,
            )
            model.tts_to_file(
                text=chunk,
                speaker_wav=str(REFERENCE),
                language=LANGUAGE,
                file_path=str(chunk_path),
                split_sentences=False,
            )
            chunk_paths.append(chunk_path)

        with wave.open(str(output), "wb") as destination:
            params: tuple[int, int, int] | None = None
            for index, chunk_path in enumerate(chunk_paths):
                with wave.open(str(chunk_path), "rb") as source:
                    current_params = (
                        source.getnchannels(),
                        source.getsampwidth(),
                        source.getframerate(),
                    )
                    if params is None:
                        params = current_params
                        destination.setnchannels(params[0])
                        destination.setsampwidth(params[1])
                        destination.setframerate(params[2])
                    elif current_params != params:
                        raise RuntimeError(
                            f"XTTS changed WAV format inside {output.name}: "
                            f"{params} -> {current_params}"
                        )
                    if index:
                        silence_frames = round(params[2] * 0.12)
                        destination.writeframes(
                            b"\x00" * silence_frames * params[0] * params[1]
                        )
                    destination.writeframes(source.readframes(source.getnframes()))
    duration = wav_duration(output)
    print(f"Wrote {output.name}: {duration:.2f}s from {len(chunks)} bounded chunks")


def wav_duration(path: Path) -> float:
    with wave.open(str(path), "rb") as audio:
        return audio.getnframes() / audio.getframerate()


def atempo_filter(speed: float) -> str:
    if speed <= 0:
        raise ValueError(f"Invalid atempo factor: {speed}")
    filters: list[str] = []
    while speed > 2.0:
        filters.append("atempo=2.0")
        speed /= 2.0
    while speed < 0.5:
        filters.append("atempo=0.5")
        speed /= 0.5
    filters.append(f"atempo={speed:.8f}")
    return ",".join(filters)


def align_speech(source: Path, output: Path, target_seconds: float) -> float:
    source_seconds = wav_duration(source)
    speed = source_seconds / target_seconds
    if not 0.8 <= speed <= 1.25:
        print(
            f"Notice: {source.name} needs a {speed:.3f}x tempo adjustment to retain "
            "the original caption and scene timing."
        )
    output.parent.mkdir(parents=True, exist_ok=True)
    target = f"{target_seconds:.6f}"
    fade_start = f"{max(0.0, target_seconds - 0.025):.6f}"
    audio_filter = (
        f"{atempo_filter(speed)},apad,atrim=duration={target},"
        f"afade=t=out:st={fade_start}:d=0.025,asetpts=N/SR/TB"
    )
    run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-i",
            str(source),
            "-af",
            audio_filter,
            "-ar",
            str(SAMPLE_RATE),
            "-ac",
            str(CHANNELS),
            "-c:a",
            "pcm_s16le",
            str(output),
        ]
    )
    return speed


def append_silence(target: wave.Wave_write, frames: int) -> None:
    chunk_frames = SAMPLE_RATE * 10
    zero_chunk = b"\x00" * chunk_frames * SAMPLE_WIDTH
    while frames >= chunk_frames:
        target.writeframes(zero_chunk)
        frames -= chunk_frames
    if frames:
        target.writeframes(b"\x00" * frames * SAMPLE_WIDTH)


def write_aligned_track(
    sections: list[Any],
    timeline_sections: list[dict[str, Any]],
    model: Any,
) -> tuple[list[dict[str, Any]], float]:
    block_number = 0
    block_manifest: list[dict[str, Any]] = []
    generated_events: list[tuple[Path | None, float, str, str]] = []
    with tempfile.TemporaryDirectory(prefix="vitte-xtts-") as temp_name:
        temporary = Path(temp_name)
        for section_index, (section, timeline_section) in enumerate(
            zip(sections, timeline_sections, strict=True)
        ):
            timeline_events = timeline_section["events"]
            if len(section.events) != len(timeline_events):
                raise RuntimeError(
                    f"Narration/timeline event count differs in section {section_index + 1}"
                )
            for event_index, (event, timing) in enumerate(
                zip(section.events, timeline_events, strict=True)
            ):
                if event.kind == "pause":
                    if timing["type"] != "exercise-pause":
                        raise RuntimeError("Exercise pause does not match the saved timeline")
                    generated_events.append(
                        (None, float(timing["duration"]), "pause", str(event.text))
                    )
                    continue
                if timing["type"] != "narration":
                    raise RuntimeError("Speech block does not match the saved timeline")
                block_number += 1
                raw = temporary / f"block-{block_number:02d}-raw.wav"
                aligned = VOICE_DIR / f"block-{block_number:02d}.wav"
                target_duration = float(timing["duration"])
                normalized_text = re.sub(r"\s+", " ", event.text).strip()
                text_hash = hashlib.sha256(normalized_text.encode("utf-8")).hexdigest()
                sidecar = VOICE_DIR / f"block-{block_number:02d}.json"
                old_meta: dict[str, Any] | None = None
                if aligned.is_file() and sidecar.is_file():
                    try:
                        old_meta = json.loads(sidecar.read_text(encoding="utf-8"))
                    except (OSError, json.JSONDecodeError):
                        old_meta = None
                reusable = (
                    old_meta is not None
                    and old_meta.get("model") == MODEL_NAME
                    and old_meta.get("textSha256") == text_hash
                    and abs(float(old_meta.get("targetSeconds", -1)) - target_duration) < 0.001
                    and abs(wav_duration(aligned) - target_duration) <= 2 / SAMPLE_RATE
                )
                if reusable:
                    speed = float(old_meta.get("atempo", 1.0))
                    source_seconds = float(old_meta.get("sourceSeconds", target_duration))
                    print(f"Reusing verified {aligned.name}", flush=True)
                else:
                    write_speech(model, event.text, raw)
                    source_seconds = wav_duration(raw)
                    speed = align_speech(raw, aligned, target_duration)
                    sidecar.write_text(
                        json.dumps(
                            {
                                "model": MODEL_NAME,
                                "textSha256": text_hash,
                                "targetSeconds": round(target_duration, 6),
                                "sourceSeconds": round(source_seconds, 6),
                                "atempo": round(speed, 6),
                            },
                            indent=2,
                        )
                        + "\n",
                        encoding="utf-8",
                    )
                generated_events.append((aligned, target_duration, "speech", event.text))
                block_manifest.append(
                    {
                        "file": aligned.name,
                        "section": section.title,
                        "event": event_index + 1,
                        "sourceSeconds": round(source_seconds, 6),
                        "alignedSeconds": round(target_duration, 6),
                        "atempo": round(speed, 6),
                        "textSha256": text_hash,
                    }
                )

        full_track = VOICE_DIR / "lesson-01-vincent.wav"
        expected_video_seconds = video_duration(ORIGINAL_VIDEO)
        expected_frames = round(expected_video_seconds * SAMPLE_RATE)
        written_frames = 0
        with wave.open(str(full_track), "wb") as destination:
            destination.setnchannels(CHANNELS)
            destination.setsampwidth(SAMPLE_WIDTH)
            destination.setframerate(SAMPLE_RATE)
            for audio_path, duration, kind, _ in generated_events:
                target_frames = round(duration * SAMPLE_RATE)
                if kind == "pause":
                    append_silence(destination, target_frames)
                else:
                    assert audio_path is not None
                    with wave.open(str(audio_path), "rb") as source:
                        frames = source.readframes(source.getnframes())
                    source_frame_count = len(frames) // SAMPLE_WIDTH
                    if source_frame_count < target_frames:
                        frames += b"\x00" * (target_frames - source_frame_count) * SAMPLE_WIDTH
                    elif source_frame_count > target_frames:
                        frames = frames[: target_frames * SAMPLE_WIDTH]
                    destination.writeframes(frames)
                written_frames += target_frames

            tail_frames = expected_frames - written_frames
            if tail_frames < 0:
                raise RuntimeError(
                    f"Aligned audio exceeds the original video by {-tail_frames / SAMPLE_RATE:.3f}s"
                )
            append_silence(destination, tail_frames)

    duration = wav_duration(full_track)
    if abs(duration - expected_video_seconds) > 1 / SAMPLE_RATE:
        raise RuntimeError(
            f"Aligned WAV duration {duration:.6f}s differs from video "
            f"{expected_video_seconds:.6f}s"
        )
    return block_manifest, duration


def video_duration(path: Path) -> float:
    result = run(
        [
            "ffprobe",
            "-v",
            "error",
            "-show_entries",
            "format=duration",
            "-of",
            "default=noprint_wrappers=1:nokey=1",
            str(path),
        ],
        capture=True,
    )
    return float(result.stdout.strip())


def mux_video() -> None:
    full_track = VOICE_DIR / "lesson-01-vincent.wav"
    plain_output = VOICE_DIR / "lesson-01-vincent.mp4"
    captioned_output = VOICE_DIR / "lesson-01-vincent-captioned.mp4"
    caption_sidecar = VOICE_DIR / "lesson-01-vincent.en.srt"
    # SRT treats angle-bracket text as markup. Preserve Vitte's literal import
    # example when FFmpeg converts captions to the MP4 mov_text format.
    caption_text = CAPTIONS.read_text(encoding="utf-8").replace(
        "<math/root>", "&lt;math/root&gt;"
    )
    caption_sidecar.write_text(caption_text, encoding="utf-8")
    run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-i",
            str(ORIGINAL_VIDEO),
            "-i",
            str(full_track),
            "-map",
            "0:v:0",
            "-map",
            "1:a:0",
            "-map_metadata",
            "0",
            "-c:v",
            "copy",
            "-c:a",
            "aac",
            "-b:a",
            "160k",
            "-ar",
            str(SAMPLE_RATE),
            "-movflags",
            "+faststart",
            str(plain_output),
        ]
    )
    run(
        [
            "ffmpeg",
            "-v",
            "error",
            "-y",
            "-i",
            str(plain_output),
            "-i",
            str(caption_sidecar),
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
            str(captioned_output),
        ]
    )
    print(f"Wrote {plain_output}")
    print(f"Wrote {captioned_output}")


def generate_preview(model: Any) -> None:
    output = VOICE_DIR / "preview.wav"
    write_speech(model, PREVIEW_TEXT, output)
    print(f"Listen to the preview before running --full: {output}")


def generate_full(model: Any) -> None:
    for binary in ("ffmpeg", "ffprobe"):
        if shutil.which(binary) is None:
            raise SystemExit(f"Required tool not found: {binary}")
    for required in (SCRIPT, TIMELINE, ORIGINAL_VIDEO, CAPTIONS):
        if not required.is_file():
            raise SystemExit(f"Required lesson file is missing: {required}")
    renderer = load_renderer()
    sections = renderer.parse_script()
    timeline = json.loads(TIMELINE.read_text(encoding="utf-8"))
    timeline_sections = timeline["segments"]
    if len(sections) != len(timeline_sections):
        raise RuntimeError("Narration section count differs from the saved timeline")
    VOICE_DIR.mkdir(parents=True, exist_ok=True)
    block_manifest, duration = write_aligned_track(sections, timeline_sections, model)
    mux_video()
    try:
        import torch
        from TTS import __version__ as tts_version

        torch_version = torch.__version__
    except ImportError:
        torch_version = "unknown"
        tts_version = "unknown"
    manifest = {
        "schema": "vitte-xtts-voice-generation@1",
        "model": MODEL_NAME,
        "language": LANGUAGE,
        "sampleRate": SAMPLE_RATE,
        "channels": CHANNELS,
        "ttsVersion": tts_version,
        "torchVersion": torch_version,
        "referenceFilename": REFERENCE.name,
        "sourceScriptSha256": digest(SCRIPT),
        "originalVideoSeconds": round(video_duration(ORIGINAL_VIDEO), 6),
        "alignedNarrationSeconds": round(duration, 6),
        "blocks": block_manifest,
        "outputs": [
            "lesson-01-vincent.wav",
            "lesson-01-vincent.mp4",
            "lesson-01-vincent-captioned.mp4",
            "lesson-01-vincent.en.srt",
        ],
    }
    (VOICE_DIR / "voice-generation.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    print(f"Narration track: {duration / 60:.2f} minutes, {SAMPLE_RATE} Hz mono PCM")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--preview", action="store_true", help="Generate a short listening sample")
    mode.add_argument("--full", action="store_true", help="Generate all narration WAVs and both MP4s")
    args = parser.parse_args()
    if sys.version_info < (3, 10):
        raise SystemExit("Use Python 3.10 or newer from ~/voice-clone/.venv")
    VOICE_DIR.mkdir(parents=True, exist_ok=True)
    if args.full:
        model = load_model()
        generate_full(model)
    else:
        model = load_model()
        generate_preview(model)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
