#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Render the Vitte Math course from its checked-in lesson and voice assets."""

from __future__ import annotations

import json
import math
import re
import shutil
import subprocess
import tempfile
import textwrap
import wave
from functools import lru_cache
from pathlib import Path
from typing import Any

from PIL import Image, ImageDraw, ImageFont


ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent
LESSON = ROOT / "courses/advanced-math/lesson-01"
TIMELINE = OUT / "timeline.json"
SCRIPT = OUT / "scenario.en.md"
VOICE_DIR = LESSON / "video/vincent-voice"
VOICE = OUT / "narration.source.wav"
CAPTIONS = OUT / "narration.source.srt"
LIVE_CODE = LESSON / "video/kepler-code-along.mp4"
BACKGROUND = LESSON / "video/assets/advanced-math-background.png"
LOGO = ROOT / "docs/assets/images/vitte-logo.png"
STORYBOARD = OUT / "storyboard.json"
WIDTH, HEIGHT, FPS = 1920, 1080, 30
FONT_SANS = "/System/Library/Fonts/Supplemental/Arial.ttf"
FONT_SANS_BOLD = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
FONT_MONO = "/System/Library/Fonts/Menlo.ttc"
NAVY = "#061321"
PANEL = "#091a2b"
CYAN = "#55d9f3"
RED = "#ff4058"
WHITE = "#eef6fb"
MUTED = "#a9bdcb"


def command(args: list[str], *, capture: bool = False) -> subprocess.CompletedProcess[str]:
    return subprocess.run(args, check=True, text=True, capture_output=capture)


def require_inputs() -> None:
    for binary in ("ffmpeg", "ffprobe"):
        if shutil.which(binary) is None:
            raise SystemExit(f"Required tool not found: {binary}")
    for path in (TIMELINE, SCRIPT, VOICE, CAPTIONS, LIVE_CODE, BACKGROUND, LOGO, STORYBOARD):
        if not path.is_file():
            raise SystemExit(f"Required lesson asset is missing: {path}")
    for font_path in (FONT_SANS, FONT_MONO):
        if not Path(font_path).is_file():
            raise SystemExit(f"Required font is missing: {font_path}")


@lru_cache(maxsize=32)
def font(size: int, *, mono: bool = False, bold: bool = False) -> ImageFont.FreeTypeFont:
    path = FONT_MONO if mono else (FONT_SANS_BOLD if bold and Path(FONT_SANS_BOLD).is_file() else FONT_SANS)
    return ImageFont.truetype(path, size)


@lru_cache(maxsize=1)
def fit_background() -> Image.Image:
    image = Image.open(BACKGROUND).convert("RGB")
    scale = max(WIDTH / image.width, HEIGHT / image.height)
    resized = image.resize((round(image.width * scale), round(image.height * scale)), Image.Resampling.LANCZOS)
    left = (resized.width - WIDTH) // 2
    top = (resized.height - HEIGHT) // 2
    image = resized.crop((left, top, left + WIDTH, top + HEIGHT))
    tint = Image.new("RGBA", image.size, (3, 10, 20, 162))
    image = Image.alpha_composite(image.convert("RGBA"), tint)
    shade = Image.new("RGBA", (WIDTH, HEIGHT), (0, 0, 0, 0))
    shade_draw = ImageDraw.Draw(shade)
    for x in range(WIDTH):
        alpha = int(55 * x / WIDTH)
        shade_draw.line((x, 0, x, HEIGHT), fill=(2, 8, 17, alpha))
    return Image.alpha_composite(image, shade).convert("RGB")


@lru_cache(maxsize=1)
def transparent_logo() -> Image.Image:
    logo = Image.open(LOGO).convert("RGBA")
    px = logo.load()
    for y in range(logo.height):
        for x in range(logo.width):
            r, g, b, a = px[x, y]
            if max(r, g, b) < 34:
                px[x, y] = (r, g, b, 0)
    box = logo.getbbox()
    if box:
        logo = logo.crop(box)
    logo.thumbnail((150, 150), Image.Resampling.LANCZOS)
    return logo


def rounded(draw: ImageDraw.ImageDraw, box: tuple[int, int, int, int], fill: str, outline: str | None = None, radius: int = 24) -> None:
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=2 if outline else 1)


def wrap_lines(text: str, width: int = 46) -> list[str]:
    return textwrap.wrap(text, width=width, break_long_words=False, break_on_hyphens=False) or [""]


def draw_code(draw: ImageDraw.ImageDraw, lines: list[str], x: int, y: int, max_width: int = 790) -> int:
    code_font = font(27, mono=True)
    line_height = 51
    for index, raw in enumerate(lines[:9]):
        expanded = textwrap.wrap(raw, width=59, subsequent_indent="    ", break_long_words=True) or [""]
        for wrapped in expanded:
            draw.text((x, y), f"{index + 1:02d}", font=font(19, mono=True), fill="#526b7b")
            cursor = x + 46
            segments = re.findall(r'"[^"\\]*(?:\\.[^"\\]*)*"|\b(?:proc|const|mut|if|else|return|while|not|or|and|true|false)\b|\b(?:f64|f32|i32|i64|Bool)\b|\b\d+(?:\.\d+)?(?:e[+-]?\d+)?\b|[A-Za-z_][A-Za-z_0-9]*|.', wrapped)
            for segment in segments:
                if segment.startswith('"'):
                    color = "#f4c47a"
                elif segment in {"proc", "const", "mut", "if", "else", "return", "while", "not", "or", "and"}:
                    color = "#c6a0f6"
                elif segment in {"f64", "f32", "i32", "i64", "Bool"}:
                    color = "#7de0e8"
                elif re.fullmatch(r"\d+(?:\.\d+)?(?:e[+-]?\d+)?", segment):
                    color = "#a6da95"
                else:
                    color = WHITE
                draw.text((cursor, y), segment, font=code_font, fill=color)
                cursor += draw.textlength(segment, font=code_font)
                if cursor > x + max_width:
                    break
            y += line_height
    return y


def chart_points(kind: str) -> list[tuple[str, list[tuple[float, float]], str]]:
    samples = [i / 160 for i in range(161)]
    if kind == "orbit":
        eccentricity, semi_major = 0.8, 1.0
        points = []
        for i in range(241):
            angle = 2 * math.pi * i / 240
            px = semi_major * (math.cos(angle) - eccentricity)
            py = semi_major * math.sqrt(1 - eccentricity * eccentricity) * math.sin(angle)
            points.append((px, py))
        return [("elliptical orbit (e = 0.8)", points, CYAN)]
    if kind == "root":
        x_values = [-1.6 + i * 3.2 / 160 for i in range(161)]
        return [("f(x) = x² − 2", [(x, x * x - 2) for x in x_values], CYAN)]
    if kind == "trig":
        x_values = [-2 * math.pi + i * 4 * math.pi / 160 for i in range(161)]
        return [("sin(x), x in radians", [(x, math.sin(x)) for x in x_values], CYAN)]
    if kind == "exp":
        x_values = [-2 + i * 4 / 160 for i in range(161)]
        return [
            ("exp(x)", [(x, math.exp(x)) for x in x_values], CYAN),
            ("ln(x), x > 0", [(x, math.log(x) if x > 0 else float("nan")) for x in [0.05 + i * 3.95 / 160 for i in range(161)]], RED),
        ]
    if kind == "precision":
        return [("decimal inputs in binary64", [(i, 0.1 + 0.2 if i == 1 else 0.3) for i in range(3)], CYAN)]
    if kind == "arithmetic":
        return [("signed i32 range", [(-2_147_483_648, 0), (0, 0), (2_147_483_647, 0)], CYAN)]
    if kind == "modules":
        return [("dependency direction", [(0, 0), (1, 0), (2, 0)], CYAN)]
    if kind == "recap":
        return [("residual approaches zero", [(i / 160, math.exp(-7 * i / 160)) for i in range(161)], CYAN)]
    return [("checked result", [(0, 0), (1, 0), (2, 0)], CYAN)]


def draw_graph(draw: ImageDraw.ImageDraw, kind: str) -> None:
    left, top, right, bottom = 1055, 420, 1745, 790
    draw.rounded_rectangle((left, top, right, bottom), 18, fill="#061321", outline="#21445a", width=2)
    title = {
        "orbit": "ELLIPTICAL ORBIT",
        "root": "ROOT RESIDUAL",
        "trig": "ANGLE AND PERIOD",
        "exp": "GROWTH AND INVERSE",
        "precision": "ROUNDING SCALE",
        "arithmetic": "REPRESENTABLE RANGE",
        "modules": "SOURCE DEPENDENCIES",
        "diagnostic": "COMPILER EVIDENCE",
        "terminal": "REPRODUCIBLE COMMAND",
        "result": "NUMERICAL EVIDENCE",
        "exercise": "TRY IT YOURSELF",
        "recap": "CONVERGENCE CHECK",
        "live": "LIVE TERMINAL",
    }.get(kind, "NUMERICAL MODEL")
    draw.text((left + 30, top + 22), title, font=font(20, mono=True), fill=CYAN)

    plot_left, plot_top, plot_right, plot_bottom = left + 55, top + 88, right - 35, bottom - 50
    plot_width, plot_height = plot_right - plot_left, plot_bottom - plot_top
    for i in range(7):
        x = plot_left + round(i * plot_width / 6)
        draw.line((x, plot_top, x, plot_bottom), fill="#19374a", width=1)
    for i in range(5):
        y = plot_top + round(i * plot_height / 4)
        draw.line((plot_left, y, plot_right, y), fill="#19374a", width=1)
    draw.line((plot_left, plot_bottom, plot_right, plot_bottom), fill="#698093", width=2)
    draw.line((plot_left, plot_top, plot_left, plot_bottom), fill="#698093", width=2)

    if kind == "orbit":
        cx, cy = plot_left + round(plot_width * 0.61), plot_top + round(plot_height * 0.52)
        rx, ry = round(plot_width * 0.37), round(plot_height * 0.34)
        draw.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), outline=CYAN, width=5)
        body = (cx - round(rx * 0.8), cy)
        draw.ellipse((body[0] - 18, body[1] - 18, body[0] + 18, body[1] + 18), fill="#ffb84d", outline="#ffe0a6", width=3)
        draw.text((plot_left + 12, plot_top + 15), "apoapsis", font=font(16), fill=MUTED)
        draw.text((body[0] - 44, body[1] + 24), "focus", font=font(16), fill=MUTED)
    elif kind == "modules":
        nodes = [(plot_left + 40, plot_top + 140, "program"), (plot_left + 245, plot_top + 140, "Math"), (plot_left + 450, plot_top + 80, "Core"), (plot_left + 450, plot_top + 205, "root / trig")]
        for a, b in [(0, 1), (1, 2), (1, 3)]:
            x1, y1, _ = nodes[a]
            x2, y2, _ = nodes[b]
            draw.line((x1 + 72, y1 + 25, x2, y2 + 25), fill=CYAN, width=4)
        for x, y, label in nodes:
            rounded(draw, (x, y, x + 150, y + 52), "#0b2637", CYAN, 14)
            draw.text((x + 14, y + 13), label, font=font(20, mono=True), fill=WHITE)
    elif kind in {"diagnostic", "terminal", "result", "exercise", "live"}:
        labels = {
            "diagnostic": [("E0401", "type"), ("E0501", "import"), ("E0106", "indent")],
            "terminal": [("VERSION", "2.1_01.2026"), ("CHECK", "passed"), ("RUN", "observed output")],
            "result": [("STATUS", "0 · success"), ("RESIDUAL", "near zero"), ("TEST", "asserted")],
            "exercise": [("PREDICT", "input and expected value"), ("RUN", "real compiler"), ("COMPARE", "status and residual")],
            "live": [("SOURCE", "main.vit"), ("COMPILER", "2.1_01.2026"), ("OUTPUT", "actual terminal")],
        }.get(kind, [])
        y = plot_top + 30
        for label, value in labels:
            rounded(draw, (plot_left + 18, y, plot_right - 18, y + 72), "#0a1c2b", "#23475b", 14)
            draw.text((plot_left + 40, y + 14), label, font=font(17, mono=True), fill=CYAN)
            draw.text((plot_left + 185, y + 12), value, font=font(24, mono=True), fill=WHITE)
            y += 92
    else:
        curves = chart_points(kind)
        finite_values = [value for _, pts, _ in curves for _, value in pts if math.isfinite(value)]
        if kind == "root":
            y_min, y_max = -2.5, 2.5
            x_min, x_max = -1.6, 1.6
        elif kind == "trig":
            y_min, y_max = -1.3, 1.3
            x_min, x_max = -2 * math.pi, 2 * math.pi
        elif kind == "exp":
            y_min, y_max = -2.2, 8.5
            x_min, x_max = -2, 2
        elif kind == "precision":
            y_min, y_max = 0.2999999999999999, 0.3000000000000002
            x_min, x_max = -0.5, 2.5
        elif kind == "arithmetic":
            y_min, y_max = -1, 1
            x_min, x_max = -2_147_483_648, 2_147_483_647
        elif kind == "recap":
            y_min, y_max = -0.05, 1.1
            x_min, x_max = 0, 1
        else:
            y_min, y_max = (min(finite_values) if finite_values else -1), (max(finite_values) if finite_values else 1)
            if y_max - y_min < 1e-8:
                y_min -= 1
                y_max += 1
            x_min, x_max = 0, 1
        if kind == "arithmetic":
            y = plot_top + plot_height // 2
            draw.line((plot_left + 30, y, plot_right - 30, y), fill=CYAN, width=14)
            draw.polygon([(plot_left + 30, y), (plot_left + 57, y - 18), (plot_left + 57, y + 18)], fill=CYAN)
            draw.polygon([(plot_right - 30, y), (plot_right - 57, y - 18), (plot_right - 57, y + 18)], fill=CYAN)
            draw.text((plot_left + 24, y + 38), "−2,147,483,648", font=font(17, mono=True), fill=MUTED)
            draw.text((plot_right - 240, y + 38), "+2,147,483,647", font=font(17, mono=True), fill=MUTED)
        elif kind == "precision":
            y0, y1 = plot_bottom - 46, plot_top + 48
            draw.line((plot_left + 55, y0, plot_right - 45, y0), fill="#314a5c", width=3)
            draw.ellipse((plot_left + 333, y0 - 10, plot_left + 353, y0 + 10), fill=CYAN)
            draw.ellipse((plot_left + 345, y0 - 10, plot_left + 365, y0 + 10), fill=RED)
            draw.text((plot_left + 100, y0 + 48), "0.1 + 0.2", font=font(22, mono=True), fill=CYAN)
            draw.text((plot_left + 435, y0 + 48), "0.3", font=font(22, mono=True), fill=RED)
            draw.line((plot_left + 352, y0 - 105, plot_left + 352, y0 + 100), fill="#a9bdcb", width=2)
            draw.text((plot_left + 140, y1 + 30), "Two decimal inputs can land on adjacent binary64 values.", font=font(17), fill=MUTED)
        else:
            if y_min < 0 < y_max:
                zero_y = plot_bottom - round((0 - y_min) / (y_max - y_min) * plot_height)
                draw.line((plot_left, zero_y, plot_right, zero_y), fill="#688092", width=2)
            for _, pts, color in curves:
                projected: list[tuple[int, int]] = []
                for x, y in pts:
                    if not math.isfinite(y):
                        if len(projected) > 1:
                            draw.line(projected, fill=color, width=5, joint="curve")
                        projected = []
                        continue
                    px = plot_left + round((x - x_min) / (x_max - x_min) * plot_width)
                    py = plot_bottom - round((y - y_min) / (y_max - y_min) * plot_height)
                    projected.append((px, py))
                if len(projected) > 1:
                    draw.line(projected, fill=color, width=5, joint="curve")
            if kind == "root":
                root_x = math.sqrt(2)
                px = plot_left + round((root_x - x_min) / (x_max - x_min) * plot_width)
                draw.line((px, plot_top + 10, px, plot_bottom), fill=RED, width=3)
                draw.text((px + 9, plot_top + 15), "√2", font=font(20, mono=True), fill=RED)
            if kind == "trig":
                draw.text((plot_left + 15, plot_top + 15), "0°", font=font(17, mono=True), fill=MUTED)
                draw.text((plot_right - 95, plot_top + 15), "360°", font=font(17, mono=True), fill=MUTED)
            if kind == "recap":
                draw.text((plot_left + 12, plot_top + 15), "|f(E)|", font=font(17, mono=True), fill=MUTED)
    draw.text((left + 30, bottom - 32), "MODEL · DOMAIN · METHOD · CHECK", font=font(14, mono=True), fill="#708899")


def render_slide(scene_number: int, scene_total: int, section_title: str, beat: dict[str, Any], prompt: str | None = None) -> Image.Image:
    image = fit_background()
    overlay = Image.new("RGBA", image.size, (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay)
    rounded(draw, (64, 54, 1856, 1026), "#061321dc", "#1c4357", 36)
    draw.rounded_rectangle((105, 117, 1815, 125), 4, fill="#18374a")
    draw.rounded_rectangle((105, 117, 105 + round(1710 * scene_number / max(1, scene_total)), 125), 4, fill=CYAN)
    draw.text((118, 72), f"VITTE MATH  /  ONE CHAPTER  /  SCENE {scene_number:02d}/{scene_total:02d}", font=font(20, mono=True), fill=CYAN)
    logo = transparent_logo()
    overlay.alpha_composite(logo, (1640, 145))
    draw = ImageDraw.Draw(overlay)

    title = beat.get("title", section_title)
    kicker = section_title.upper()
    draw.text((112, 154), kicker, font=font(21, mono=True), fill=MUTED)
    for row, line in enumerate(wrap_lines(title, 44)[:2]):
        draw.text((108, 192 + row * 60), line, font=font(49, bold=True), fill=WHITE)

    if prompt is not None:
        formula = beat.get("formula", "pause · predict · test")
        rounded(draw, (110, 340, 940, 814), "#091a2bf2", "#23475b", 25)
        draw.text((150, 372), "YOUR TURN", font=font(21, mono=True), fill=CYAN)
        y = 425
        for line in wrap_lines(prompt, 38)[:5]:
            draw.text((150, y), line, font=font(36, bold=True), fill=WHITE)
            y += 50
        draw.text((150, 680), formula, font=font(22, mono=True), fill="#a6da95")
        draw.text((150, 735), "Write → compile → compare", font=font(22), fill=MUTED)
    else:
        rounded(draw, (110, 326, 940, 844), "#091a2bf2", "#23475b", 25)
        draw.text((148, 352), "VITTE SOURCE", font=font(18, mono=True), fill=CYAN)
        lines = list(beat.get("code", []))
        if lines:
            draw_code(draw, lines, 150, 402, max_width=755)
        else:
            draw.text((150, 430), "Actual compiler output", font=font(30, mono=True), fill=WHITE)
        result = beat.get("result", "")
        note = beat.get("note", "")
        rounded(draw, (130, 760, 920, 820), "#0d2737", "#24556a", 15)
        draw.text((152, 776), result[:72], font=font(18, mono=True), fill="#a6da95")

    rounded(draw, (980, 326, 1810, 844), "#091a2bf2", "#23475b", 25)
    formula = beat.get("formula", "")
    draw.text((1018, 352), "MATH · VISUAL MODEL", font=font(18, mono=True), fill=CYAN)
    draw.text((1018, 379), formula[:53], font=font(24, mono=True), fill=WHITE)
    draw_graph(draw, beat.get("kind", "result"))

    note = beat.get("note", "")
    draw.text((112, 882), note[:115], font=font(23), fill=MUTED)
    draw.text((112, 950), "VITTEFOUNDATION", font=font(16, mono=True), fill="#748a99")
    draw.text((1600, 950), "vitte-lang.org", font=font(18, mono=True), fill=CYAN)
    image = Image.alpha_composite(image.convert("RGBA"), overlay)
    return image.convert("RGB")


def render_still_clip(still: Path, output: Path, frames: int, kind: str, code_lines: int) -> None:
    seconds = frames / FPS
    if frames < 1:
        return
    zoom_denominator = max(1, frames - 1)
    filters = [
        f"zoompan=z='1+0.012*on/{zoom_denominator}':x='iw/2-(iw/zoom/2)':y='ih/2-(ih/zoom/2)':d=1:s={WIDTH}x{HEIGHT}:fps={FPS}"
    ]
    if code_lines > 1:
        last_line = min(code_lines - 1, 8)
        y_expr = f"370+floor({last_line}/2*(1+sin(t*0.23)))*50"
        filters.append(f"drawbox=x=136:y='{y_expr}':w=810:h=49:color=0x55d9f3@0.18:t=fill")
    x_expr = "1390+245*cos(t*0.38)"
    if kind == "root":
        q = "0.5+0.5*sin(t*0.31)"
        x_expr = f"1105+600*({q})"
        y_expr = f"750-305*({q})*({q})"
    elif kind == "trig":
        x_expr = "1105+600*(0.5+0.5*sin(t*0.38))"
        y_expr = "575-145*sin(t*0.38)"
    elif kind == "exp":
        q = "0.5+0.5*sin(t*0.31)"
        x_expr = f"1105+600*({q})"
        y_expr = f"755-310*exp(({q})-1)"
    else:
        y_expr = "575+115*sin(t*0.38)"
    filters.append(f"drawbox=x='{x_expr}-7':y='{y_expr}-7':w=30:h=30:color=0x55d9f3@0.26:t=fill")
    filters.append(f"drawbox=x='{x_expr}':y='{y_expr}':w=16:h=16:color=0xff4058@1:t=fill")
    filters.extend([
        "setsar=1",
        "format=yuv420p",
        "fade=t=in:st=0:d=0.45",
        f"fade=t=out:st={max(0.0, seconds - 0.45):.6f}:d=0.45",
    ])
    command([
        "ffmpeg", "-v", "error", "-y", "-loop", "1", "-framerate", str(FPS), "-i", str(still),
        "-frames:v", str(frames), "-vf", ",".join(filters), "-an", "-r", str(FPS),
        "-c:v", "libx264", "-preset", "ultrafast", "-crf", "23", "-tune", "stillimage",
        "-pix_fmt", "yuv420p", str(output),
    ])


def render_live_clip(output: Path, frames: int, scene_number: int, scene_total: int, source_start: float = 0.0) -> None:
    progress_width = round(1680 * scene_number / max(1, scene_total))
    filters = (
        f"scale={WIDTH}:{HEIGHT}:force_original_aspect_ratio=decrease,"
        f"pad={WIDTH}:{HEIGHT}:(ow-iw)/2:(oh-ih)/2,setsar=1,fps={FPS},"
        "drawbox=x=0:y=0:w=1920:h=56:color=0x061321@0.90:t=fill,"
        "drawbox=x=0:y=56:w=1920:h=3:color=0x55d9f3@0.85:t=fill,"
        "drawbox=x=0:y=1040:w=1920:h=40:color=0x061321@0.78:t=fill,"
        f"drawbox=x=120:y=1058:w={progress_width}:h=5:color=0x55d9f3@0.9:t=fill"
    )
    command([
        "ffmpeg", "-v", "error", "-y", "-ss", f"{source_start:.6f}", "-i", str(LIVE_CODE), "-frames:v", str(frames),
        "-vf", filters, "-an", "-r", str(FPS), "-c:v", "libx264", "-preset", "ultrafast",
        "-crf", "23", "-pix_fmt", "yuv420p", str(output),
    ])


def frame_count(duration: float) -> int:
    return round(duration * FPS)


def beat_frames(total: int, beats: list[dict[str, Any]]) -> list[int]:
    fixed: list[int | None] = [round(float(beat["seconds"]) * FPS) if "seconds" in beat else None for beat in beats]
    remaining = total - sum(value or 0 for value in fixed)
    variable = [i for i, value in enumerate(fixed) if value is None]
    if remaining < 0:
        raise ValueError(f"Storyboard beats exceed their event by {-remaining} frames")
    if variable:
        each, extra = divmod(remaining, len(variable))
        for offset, index in enumerate(variable):
            fixed[index] = each + (1 if offset < extra else 0)
    elif remaining:
        fixed[-1] = int(fixed[-1] or 0) + remaining
    return [int(value or 0) for value in fixed]


def render_storyboard(timeline: dict[str, Any], storyboard: dict[str, Any], temp: Path) -> Path:
    segment_specs = storyboard["sections"]
    segments = timeline["segments"]
    if len(segment_specs) != len(segments):
        raise ValueError(f"Storyboard has {len(segment_specs)} sections; timeline has {len(segments)}")
    parts = temp / "parts"
    parts.mkdir(parents=True, exist_ok=True)
    listing = parts / "video-list.txt"
    lines: list[str] = []
    scene_number = 0
    scene_total = sum(len(event.get("beats", [])) for section in segment_specs for event in section.get("events", []))
    for section_index, (section, spec) in enumerate(zip(segments, segment_specs, strict=True), start=1):
        if section["title"] != spec["title"]:
            raise ValueError(f"Storyboard title does not match timeline section {section_index}")
        story_events = list(spec.get("events", []))
        speech_index = 0
        for event_index, event in enumerate(section["events"]):
            event_frames = round(float(event["end"]) * FPS) - round(float(event["start"]) * FPS)
            if event["type"] == "exercise-pause":
                if story_events and story_events[0].get("beats", [{}])[0].get("kind") == "exercise":
                    pause_spec = story_events.pop(0)
                    beat = pause_spec["beats"][0]
                else:
                    beat = {"title": "Your turn", "kind": "exercise", "formula": "predict · write · test", "code": [], "result": "Pause and work through the prompt.", "note": "The lesson resumes after this exercise."}
                slide = temp / f"scene-{scene_number:03d}.png"
                render_slide(scene_number + 1, scene_total, spec["title"], beat, str(event["prompt"])).save(slide)
                clip = parts / f"part-{scene_number:03d}.mp4"
                render_still_clip(slide, clip, event_frames, "exercise", 1)
                lines.append(f"file '{clip.as_posix()}'\n")
                scene_number += 1
                continue

            if not story_events:
                raise ValueError(f"Storyboard has no narration beats for section {section_index}, event {event_index}")
            event_spec = story_events.pop(0)
            beats = event_spec.get("beats", [])
            if not beats:
                raise ValueError(f"Empty storyboard beats in section {section_index}")
            durations = beat_frames(event_frames, beats)
            for beat, frames in zip(beats, durations, strict=True):
                if beat.get("kind") == "live":
                    clip = parts / f"part-{scene_number:03d}-live.mp4"
                    render_live_clip(clip, frames, scene_number + 1, scene_total, float(beat.get("sourceStart", 0.0)))
                else:
                    slide = temp / f"scene-{scene_number:03d}.png"
                    render_slide(scene_number + 1, scene_total, spec["title"], beat).save(slide)
                    clip = parts / f"part-{scene_number:03d}.mp4"
                    render_still_clip(slide, clip, frames, str(beat.get("kind", "result")), len(beat.get("code", [])))
                lines.append(f"file '{clip.as_posix()}'\n")
                scene_number += 1
            speech_index += 1
        if story_events:
            raise ValueError(f"Unused storyboard entries in section {section_index}: {len(story_events)}")
        print(f"Rendered chapter {section_index:02d}/{len(segments)}: {spec['title']}", flush=True)

    listing.write_text("".join(lines), encoding="utf-8")
    video_only = temp / "video-only.mp4"
    command(["ffmpeg", "-v", "error", "-y", "-f", "concat", "-safe", "0", "-i", str(listing), "-c", "copy", "-an", str(video_only)])
    return video_only


def audio_seconds(path: Path) -> float:
    with wave.open(str(path), "rb") as wav:
        return wav.getnframes() / wav.getframerate()


def normalize_audio() -> Path:
    destination = OUT / "narration.wav"
    source_duration = audio_seconds(VOICE)
    if destination.is_file() and abs(audio_seconds(destination) - source_duration) < 0.1:
        print("Reusing the already-normalized narration WAV.", flush=True)
        return destination
    fade_out_start = max(0.0, source_duration - 1.25)
    audio_filter = (
        "loudnorm=I=-18:LRA=7:TP=-2.0:print_format=summary,"
        f"afade=t=in:st=0:d=1.0,afade=t=out:st={fade_out_start:.6f}:d=1.25"
    )
    print("Normalizing narration to −18 LUFS target and applying 1.0/1.25 s fades.", flush=True)
    command(["ffmpeg", "-v", "error", "-y", "-i", str(VOICE), "-af", audio_filter, "-ar", "24000", "-ac", "1", "-c:a", "pcm_s16le", str(destination)])
    return destination


def write_chapter_files(timeline: dict[str, Any]) -> Path:
    chapters = OUT / "chapters.md"
    rows = ["# Vitte Math tutorial chapters", ""]
    metadata = [";FFMETADATA1", "title=Vitte Math — Numerical Methods and an Orbital Calculator"]
    for section in timeline["segments"]:
        seconds = int(section["start"])
        hh, rem = divmod(seconds, 3600)
        mm, ss = divmod(rem, 60)
        rows.append(f"{hh:02d}:{mm:02d}:{ss:02d} {section['title']}")
        metadata.extend([
            "", "[CHAPTER]", "TIMEBASE=1/1000",
            f"START={round(float(section['start']) * 1000)}",
            f"END={round(float(section['end']) * 1000)}",
            f"title={section['title']}",
        ])
    chapters.write_text("\n".join(rows) + "\n", encoding="utf-8")
    chapter_meta = OUT / "chapters.ffmeta"
    chapter_meta.write_text("\n".join(metadata) + "\n", encoding="utf-8")
    return chapter_meta


def mux(video_only: Path, audio: Path, chapter_meta: Path) -> Path:
    output = OUT / "tutoriel-vitte-math-1080p.mp4"
    captions_out = OUT / "sous-titres.en.srt"
    shutil.copy2(CAPTIONS, captions_out)
    command([
        "ffmpeg", "-v", "error", "-y", "-i", str(video_only), "-i", str(audio), "-i", str(captions_out), "-f", "ffmetadata", "-i", str(chapter_meta),
        "-map", "0:v:0", "-map", "1:a:0", "-map", "2:0", "-map_metadata", "3", "-map_chapters", "3",
        "-c:v", "copy", "-c:a", "aac", "-b:a", "192k", "-ar", "24000", "-ac", "1", "-c:s", "mov_text",
        "-metadata:s:s:0", "language=eng", "-metadata:s:s:0", "title=English captions", "-disposition:s:0", "default",
        "-movflags", "+faststart", str(output),
    ])
    return output


def probe(path: Path) -> dict[str, Any]:
    result = command([
        "ffprobe", "-v", "error", "-show_entries", "format=duration,size:stream=codec_type,codec_name,width,height,avg_frame_rate,sample_rate,channels,duration",
        "-of", "json", str(path),
    ], capture=True)
    return json.loads(result.stdout)


def validate_output(video: Path, timeline: dict[str, Any]) -> dict[str, Any]:
    info = probe(video)
    duration = float(info["format"]["duration"])
    expected = float(timeline["actualDurationSeconds"])
    if abs(duration - expected) > 0.08:
        raise RuntimeError(f"Rendered duration {duration:.3f}s differs from timeline {expected:.3f}s")
    streams = info["streams"]
    video_stream = next((stream for stream in streams if stream["codec_type"] == "video"), None)
    audio_stream = next((stream for stream in streams if stream["codec_type"] == "audio"), None)
    subtitle_stream = next((stream for stream in streams if stream["codec_type"] == "subtitle"), None)
    if not video_stream or (video_stream["width"], video_stream["height"]) != (WIDTH, HEIGHT):
        raise RuntimeError("Final MP4 is not 1920x1080")
    if video_stream.get("avg_frame_rate") != f"{FPS}/1":
        raise RuntimeError(f"Unexpected frame rate: {video_stream.get('avg_frame_rate')}")
    if not audio_stream or not subtitle_stream:
        raise RuntimeError("Final MP4 is missing audio or subtitle stream")
    print("Decoding the complete final video and audio streams for errors.", flush=True)
    command(["ffmpeg", "-v", "error", "-i", str(video), "-map", "0:v:0", "-map", "0:a:0", "-f", "null", "-"])
    extracted = OUT / ".subtitle-roundtrip.srt"
    command(["ffmpeg", "-v", "error", "-y", "-i", str(video), "-map", "0:s:0", "-c:s", "srt", "-f", "srt", str(extracted)])
    def cue_text(path: Path) -> list[list[str]]:
        raw = path.read_text(encoding="utf-8-sig").strip()
        return [block.splitlines()[1:] for block in raw.split("\n\n") if block.strip()]
    expected_cues = cue_text(OUT / "sous-titres.en.srt")
    actual_cues = cue_text(extracted)
    extracted.unlink(missing_ok=True)
    if expected_cues != actual_cues:
        raise RuntimeError(f"Subtitle round-trip differs: expected {len(expected_cues)} cues, got {len(actual_cues)}")
    peak_result = command(["ffmpeg", "-hide_banner", "-nostats", "-i", str(OUT / "narration.wav"), "-af", "volumedetect", "-vn", "-f", "null", "-"], capture=True)
    peak_match = re.search(r"max_volume:\s*(-?[0-9.]+) dB", peak_result.stderr)
    if peak_match and float(peak_match.group(1)) > -0.2:
        raise RuntimeError(f"Narration peak is too close to clipping: {peak_match.group(1)} dBFS")
    print(f"Verified {len(expected_cues)} subtitle cues and narration peak {peak_match.group(1) if peak_match else 'not reported'} dBFS.", flush=True)
    return {"durationSeconds": duration, "bytes": int(info["format"]["size"]), "streams": streams}


def main() -> int:
    require_inputs()
    OUT.mkdir(parents=True, exist_ok=True)
    timeline = json.loads(TIMELINE.read_text(encoding="utf-8"))
    storyboard = json.loads(STORYBOARD.read_text(encoding="utf-8"))
    if abs(audio_seconds(VOICE) - float(timeline["actualDurationSeconds"])) > 0.1:
        raise SystemExit("The existing Vincent narration does not match the saved lesson timeline.")
    print("Running the real compiler-backed lesson validation.", flush=True)
    command(["sh", str(LESSON / "scripts/validate-examples.sh")], capture=False)
    audio = normalize_audio()
    chapter_meta = write_chapter_files(timeline)
    with tempfile.TemporaryDirectory(prefix="vitte-video-", dir=str(OUT)) as temp_name:
        video_only = render_storyboard(timeline, storyboard, Path(temp_name))
        video = mux(video_only, audio, chapter_meta)
    report = {
        "schema": "vitte-video-production-report@1",
        "video": video.name,
        "resolution": "1920x1080",
        "fps": FPS,
        "voiceModel": "XTTS-v2; pre-approved local Vincent voice recording",
        "sourceVoice": str(VOICE.relative_to(ROOT)),
        "storyboard": STORYBOARD.name,
        "scenario": "scenario.en.md",
        "captions": "sous-titres.en.srt",
        "chapterCount": len(timeline["segments"]),
        "4k": "Not generated: source pictures are 1920x1080 and 4K upscaling would not add detail; available disk space is limited.",
        "qualityControl": validate_output(video, timeline),
    }
    (OUT / "production-report.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"Rendered {video} ({report['qualityControl']['durationSeconds'] / 60:.2f} min)", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
