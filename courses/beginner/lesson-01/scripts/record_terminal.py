# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
"""Record real Vitte commands as terminal-only VHS scenes."""

from __future__ import annotations

import json
import argparse
import os
import pathlib
import shlex
import shutil
import subprocess
import sys
import tempfile


LESSON = pathlib.Path(__file__).resolve().parents[1]
REPO = pathlib.Path(os.environ["VITTE_REPO_ROOT"]).resolve()
DRIVER = pathlib.Path(os.environ["VITTE_DRIVER"]).resolve()
TIMELINE = json.loads((LESSON / "timeline.json").read_text(encoding="utf-8"))


def fail(message: str) -> int:
    print(f"record-terminal: {message}", file=sys.stderr)
    return 1


def directive_string(value: str) -> str:
    return json.dumps(value, ensure_ascii=False)


def timestamp(seconds: int) -> str:
    minutes, rest = divmod(seconds, 60)
    return f"{minutes:02}:{rest:02}"




def discard_capture(capture_root: pathlib.Path) -> None:
    marker = capture_root / ".vitte-course-capture"
    if (
        capture_root.parent == pathlib.Path("/tmp")
        and capture_root.name.startswith("vitte-lesson-capture-")
        and marker.is_file()
        and marker.read_text(encoding="utf-8") == "vitte lesson 1 temporary capture\n"
    ):
        shutil.rmtree(capture_root, ignore_errors=True)

def stage_course_sources(project: pathlib.Path) -> None:
    for folder in ("examples", "negative", "exercises", "solutions"):
        shutil.copytree(LESSON / folder, project / folder, dirs_exist_ok=True)
    boundaries = project / "boundaries"
    boundaries.mkdir(exist_ok=True)
    source = (LESSON / "examples" / "12-temperature.vit").read_text(encoding="utf-8")
    marker = "const temperature: i32 = 19"
    if source.count(marker) != 1:
        raise RuntimeError("temperature example marker must occur exactly once")
    for value in (18, 19, 20):
        variant = source.replace(marker, f"const temperature: i32 = {value}", 1)
        (boundaries / f"temperature-{value}.vit").write_text(variant, encoding="utf-8")


def make_tape(segment: dict[str, object], output: pathlib.Path) -> str:
    lines = [
        f"Output {directive_string(str(output))}",
        "Require vitte",
        "Require nano",
        'Set Shell "bash"',
        "Set FontSize 27",
        'Set FontFamily "Menlo"',
        "Set Width 1920",
        "Set Height 1080",
        'Set Theme "Dracula"',
        "Set Framerate 30",
        "Set Padding 60",
        'Set WindowBar "Rings"',
        "Set BorderRadius 12",
        "Set TypingSpeed 20ms",
        "Set PlaybackSpeed 1",
        "Hide",
        "Type \"export PS1='vitte$ '\"",
        "Enter",
        'Type "clear"',
        "Enter",
        "Show",
    ]
    start = int(segment["start"])
    title = f"{timestamp(start)}  {segment['title']}"
    title_command = f"echo {shlex.quote(title)}"
    events = [{"command": title_command}, *segment["events"]]
    estimated = 1.0
    for event in events:
        if "command" in event:
            command = str(event["command"])
            lines.extend([f"Type {directive_string(command)}", "Enter"])
            wait = float(event.get("wait", 0.45))
            lines.append(f"Sleep {wait:g}s")
            estimated += len(command) * 0.020 + wait + 0.20
        elif "type" in event:
            text = str(event["type"])
            # VHS accepts single-quoted Type arguments, which preserves Vitte's
            # double-quoted string literals without parser-level escaping.
            lines.append(f"Type {shlex.quote(text)}")
            estimated += len(text) * 0.020
        elif "key" in event:
            key = str(event["key"]).lower()
            key = "Ctrl+" + key[-1].upper() if key.startswith("ctrl+") else key.title()
            lines.append(key)
            estimated += 0.20
        elif "sleep" in event:
            seconds = float(event["sleep"])
            lines.append(f"Sleep {seconds:g}s")
            estimated += seconds
        else:
            raise RuntimeError(f"unknown tape event: {event}")
    # The render stage holds the last real terminal frame for the rest of the
    # narration chapter, so capture time stays proportional to the interactions.
    lines.append("Sleep 0.60s")
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--smoke",
        action="store_true",
        help="record a short opening scene to verify VHS and the local toolchain",
    )
    options = parser.parse_args()
    if not DRIVER.is_file():
        return fail(f"Vitte driver does not exist: {DRIVER}")
    native = pathlib.Path(os.environ.get("VITTEC", REPO / ".bin" / "vittec"))
    if not native.is_file():
        return fail(f"native vittec was not found beside the selected toolchain: {native}")
    bin_vhs = shutil.which("vhs")
    if not bin_vhs:
        return fail("VHS is not on PATH")

    capture_root = pathlib.Path(tempfile.mkdtemp(prefix="vitte-lesson-capture-", dir="/tmp"))
    (capture_root / ".vitte-course-capture").write_text(
        "vitte lesson 1 temporary capture\n", encoding="utf-8"
    )
    bin_dir = capture_root / "bin"
    workspace = capture_root / "workspace"
    project = workspace / "vitte-lesson-01"
    scenes_dir = capture_root / "scenes"
    for path in (bin_dir, workspace, scenes_dir):
        path.mkdir(parents=True, exist_ok=True)

    local_driver = bin_dir / "vitte"
    shutil.copy2(DRIVER, local_driver)
    local_driver.chmod(0o755)
    shutil.copy2(REPO / "scripts" / "vitte_cli.py", bin_dir / "vitte_cli.py")
    local_native = bin_dir / "vittec"
    local_native.symlink_to(native)
    environment = dict(os.environ)
    environment.update(
        {
            "PATH": f"{bin_dir}{os.pathsep}{environment.get('PATH', '')}",
            "VITTE_ROOT": str(REPO),
            "VITTE_HOME": str(REPO),
            "VITTE_PATH": str(REPO / "package"),
            "VITTE_PACKAGE_PATH": str(REPO / "package"),
            "VITTEC": str(local_native),
            "VITTE_COLOR": "always",
            "TERM": "xterm-256color",
            "LANG": "en_US.UTF-8",
            "HOME": str(workspace),
            "TMPDIR": "/tmp",
        }
    )

    version = subprocess.run(
        [str(local_driver), "--version"],
        cwd=workspace,
        env=environment,
        text=True,
        capture_output=True,
        check=False,
    )
    if version.returncode != 0:
        return fail(f"selected compiler failed its version check: {version.stderr.strip()}")
    print(f"Vitte evidence: {version.stdout.strip()}")
    segments = list(TIMELINE["segments"])
    if options.smoke:
        segments = [dict(segments[0], duration=12)]
    print(f"VHS scenes: {len(segments)}; terminal-only 1920x1080 capture")
    print("The video contains no desktop or IDE windows.")

    for index, segment in enumerate(segments, start=1):
        working_directory = workspace if segment["workdir"] == "root" else project
        if not working_directory.is_dir():
            discard_capture(capture_root)
            return fail(f"scene {index}: project workspace is missing")
        output = scenes_dir / f"scene-{index:02}.mp4"
        tape = capture_root / f"scene-{index:02}.tape"
        tape.write_text(make_tape(segment, output), encoding="utf-8")
        print(
            f"Recording {index:02}/{len(segments):02}: "
            f"{segment['title']} ({segment['duration']}s)",
            flush=True,
        )
        result = subprocess.run(
            [bin_vhs, str(tape)],
            cwd=working_directory,
            env=environment,
            check=False,
        )
        if result.returncode != 0 or not output.is_file():
            discard_capture(capture_root)
            return fail(f"VHS could not record scene {index}: {segment['title']}")
        if not options.smoke and segment["title"] == "Create the first project":
            stage_course_sources(project)

    if options.smoke:
        print(f"Smoke recording created: {scenes_dir / 'scene-01.mp4'}")
        discard_capture(capture_root)
        print("Temporary smoke capture removed.")
        return 0

    video_dir = LESSON / "video"
    video_dir.mkdir(parents=True, exist_ok=True)
    pointer = video_dir / ".last-build"
    pointer.write_text(str(capture_root) + "\n", encoding="utf-8")
    print(f"Terminal scenes recorded under {capture_root}")
    print(f"Build pointer: {pointer}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
