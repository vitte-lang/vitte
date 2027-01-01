#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

"""Create the 1080p lesson from verified Vitte source and compiler evidence."""

from __future__ import annotations

import math
import re
import shutil
import subprocess
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


OUT = Path(__file__).resolve().parent
SOURCE = OUT / "source/exercise-1.vit"
TYPO = OUT / "source/mistyped-exercise.vit"
RUN_LOG = OUT / "evidence/run.log"
DIAGNOSTIC = OUT / "evidence/diagnostic-E0501.log"
NARRATION = OUT / "narration.wav"
SRT = OUT / "subtitles.srt"
WIDTH, HEIGHT, FPS = 1920, 1080, 30
FONT_SANS = "/System/Library/Fonts/Supplemental/Arial.ttf"
FONT_BOLD = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
FONT_MONO = "/System/Library/Fonts/Menlo.ttc"
BG = (7, 17, 29)
PANEL = (11, 27, 44)
PANEL_ALT = (14, 35, 54)
CYAN = (83, 218, 242)
BLUE = (91, 156, 255)
GOLD = (249, 196, 111)
GREEN = (149, 220, 159)
RED = (255, 112, 122)
WHITE = (235, 243, 250)
MUTED = (150, 173, 191)
CODE_TOKEN_RE = re.compile(r'"[^"\\]*(?:\\.[^"\\]*)*"|\b(?:struct|proc|const|mut|if|while|return|and|or|not|true|false)\b|\b(?:f64|i32|Bool|OdeState)\b|\b\d+(?:\.\d+)?(?:e[+-]?\d+)?\b|#[A-Za-z_]+|[A-Za-z_][A-Za-z_0-9]*|.', re.UNICODE)

SCENES = [
    ("ODE / INITIAL DATA", "Second-order initial-value problem", "equation"),
    ("STATE FORM", "Reduce the equation to a first-order system", "system"),
    ("EXACT REFERENCE", "The solution is hyperbolic sine", "exact"),
    ("RK4 TABLEAU", "Four derivative samples build one step", "tableau"),
    ("ERROR ORDER", "Halving the step should reduce error by about 16", "convergence"),
    ("FIRST INTEGRAL", "The continuous trajectory preserves v² − y²", "invariant"),
    ("IMPLEMENTATION MAP", "Translate the mathematics into small Vitte functions", "architecture"),
    ("VITTE SOURCE", "Represent the state with named fields", "code:7:24"),
    ("VITTE SOURCE", "Encode y′ = v and v′ = y", "code:10:18"),
    ("VITTE SOURCE", "Create a midpoint or endpoint state", "code:20:24"),
    ("VITTE SOURCE", "Evaluate k₁ and k₂", "code:26:30"),
    ("VITTE SOURCE", "Complete the four RK4 stages", "code:26:35"),
    ("VITTE SOURCE", "Apply the 1–2–2–1 weighted sum", "code:31:35"),
    ("VITTE SOURCE", "Integrate with a fixed, explicit step count", "code:37:50"),
    ("VITTE SOURCE", "Measure endpoint error and invariant drift", "code:52:79"),
    ("VITTE SOURCE", "Make the numerical claims executable", "code:81:108"),
    ("COMPILER CHECK", "A real unknown-name diagnostic, then correction", "diagnostic"),
    ("NATIVE RUN", "Compiler output from the verified Vitte program", "terminal"),
    ("CONVERGENCE", "Measured ratios approach fourth-order behavior", "convergence"),
    ("INVARIANT", "Track drift across all 192 steps", "invariant-result"),
    ("SOURCE REVIEW", "Map each implementation piece back to the model", "mapping"),
    ("SCOPE", "A fixed-step baseline with clear next steps", "limits"),
    ("SUMMARY", "Numerical solution verified against sinh(x)", "summary"),
]


@lru_cache(maxsize=32)
def font(size: int, kind: str = "sans") -> ImageFont.FreeTypeFont:
    path = FONT_MONO if kind == "mono" else (FONT_BOLD if kind == "bold" else FONT_SANS)
    return ImageFont.truetype(path, size)


def rounded(draw: ImageDraw.ImageDraw, box: tuple[int, int, int, int], fill: tuple[int, int, int], radius: int = 22, outline: tuple[int, int, int] | None = None) -> None:
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=2 if outline else 1)


def base(label: str, title: str) -> tuple[Image.Image, ImageDraw.ImageDraw]:
    image = Image.new("RGB", (WIDTH, HEIGHT), BG)
    draw = ImageDraw.Draw(image)
    for y in range(HEIGHT):
        factor = y / HEIGHT
        color = (int(7 + factor * 5), int(17 + factor * 8), int(29 + factor * 11))
        draw.line((0, y, WIDTH, y), fill=color)
    draw.ellipse((1450, -320, 2200, 420), fill=(10, 32, 52))
    draw.text((82, 50), label, font=font(19, "bold"), fill=CYAN)
    draw.text((82, 82), title, font=font(37, "bold"), fill=WHITE)
    draw.line((82, 140, 1838, 140), fill=(36, 61, 82), width=2)
    return image, draw


def wrapped(draw: ImageDraw.ImageDraw, text: str, x: int, y: int, width: int, size: int = 29, color: tuple[int, int, int] = WHITE, spacing: int = 12, kind: str = "sans") -> int:
    chosen = font(size, kind)
    words = text.split()
    lines: list[str] = []
    current = ""
    for word in words:
        candidate = f"{current} {word}".strip()
        if current and draw.textlength(candidate, font=chosen) > width:
            lines.append(current)
            current = word
        else:
            current = candidate
    if current:
        lines.append(current)
    for line in lines:
        draw.text((x, y), line, font=chosen, fill=color)
        y += size + spacing
    return y


def code_color(token: str) -> tuple[int, int, int]:
    if token.startswith("#"):
        return CYAN
    if token.startswith('"'):
        return GOLD
    if token in {"struct", "proc", "const", "mut", "if", "while", "return", "and", "or", "not", "true", "false"}:
        return (198, 161, 248)
    if token in {"f64", "i32", "Bool", "OdeState"}:
        return CYAN
    if re.fullmatch(r"\d+(?:\.\d+)?(?:e[+-]?\d+)?", token):
        return GREEN
    if token.startswith("#"):
        return CYAN
    return WHITE


def draw_code(draw: ImageDraw.ImageDraw, start: int, end: int, focus: tuple[int, ...] = ()) -> None:
    lines = SOURCE.read_text(encoding="utf-8").splitlines()
    selected = list(enumerate(lines, 1))[start - 1:end]
    y = 160
    code_font = font(22, "mono")
    line_height = 31
    rounded(draw, (60, 156, 1860, 1038), PANEL, radius=17, outline=(34, 62, 83))
    draw.text((88, 174), "source / exercise-1.vit", font=font(18, "mono"), fill=MUTED)
    y = 218
    max_visible = 29
    if len(selected) > max_visible:
        selected = selected[:max_visible]
    if len(selected) > 25:
        code_font = font(21, "mono")
        line_height = 29
    for number, line in selected:
        if number in focus:
            draw.rounded_rectangle((76, y - 3, 1840, y + line_height - 2), radius=7, fill=(21, 48, 69))
        draw.text((91, y), f"{number:03}", font=font(18, "mono"), fill=(94, 120, 139))
        x = 155
        for token in CODE_TOKEN_RE.findall(line):
            draw.text((x, y), token, font=code_font, fill=code_color(token))
            x += draw.textlength(token, font=code_font)
        y += line_height


def draw_graph(draw: ImageDraw.ImageDraw, rect: tuple[int, int, int, int], fn: Any, x_range: tuple[float, float], y_range: tuple[float, float], color: tuple[int, int, int], label: str, samples: int = 240) -> None:
    left, top, right, bottom = rect
    rounded(draw, rect, (8, 21, 35), radius=14, outline=(37, 65, 87))
    for fraction in (0.25, 0.5, 0.75):
        xx = left + round((right - left) * fraction)
        yy = top + round((bottom - top) * fraction)
        draw.line((xx, top + 18, xx, bottom - 25), fill=(24, 47, 66), width=1)
        draw.line((left + 20, yy, right - 18, yy), fill=(24, 47, 66), width=1)
    points: list[tuple[int, int]] = []
    for index in range(samples + 1):
        x = x_range[0] + (x_range[1] - x_range[0]) * index / samples
        y_value = fn(x)
        if not math.isfinite(y_value):
            continue
        px = left + 22 + (right - left - 44) * index / samples
        py = bottom - 24 - (y_value - y_range[0]) / (y_range[1] - y_range[0]) * (bottom - top - 48)
        if top + 8 <= py <= bottom - 8:
            points.append((round(px), round(py)))
        elif len(points) > 1:
            draw.line(points, fill=color, width=4, joint="curve")
            points = []
    if len(points) > 1:
        draw.line(points, fill=color, width=4, joint="curve")
    draw.text((left + 20, top + 14), label, font=font(19, "bold"), fill=color)


def explain_scene(index: int, label: str, title: str) -> Image.Image:
    image, draw = base(label, title)
    if index == 0:
        rounded(draw, (100, 190, 1160, 835), PANEL, outline=(37, 65, 87))
        draw.text((165, 260), "y″(x) = y(x)", font=font(74, "bold"), fill=WHITE)
        draw.text((175, 390), "y(0) = 0", font=font(44, "mono"), fill=CYAN)
        draw.text((175, 470), "y′(0) = 1", font=font(44, "mono"), fill=CYAN)
        draw.text((175, 610), "Find y(x) numerically.", font=font(32), fill=MUTED)
        draw.text((175, 665), "Then verify against an exact solution.", font=font(30), fill=WHITE)
        draw_graph(draw, (1210, 205, 1780, 830), math.sinh, (0, 3), (0, 11), CYAN, "y = sinh(x)")
        draw.ellipse((1230, 780, 1248, 798), fill=GOLD)
        draw.text((1258, 765), "initial value", font=font(18), fill=GOLD)
    elif index == 1:
        rounded(draw, (100, 205, 845, 785), PANEL, outline=(37, 65, 87))
        draw.text((155, 260), "v = y′", font=font(46, "mono"), fill=CYAN)
        draw.text((155, 360), "y′ = v", font=font(46, "mono"), fill=WHITE)
        draw.text((155, 440), "v′ = y″ = y", font=font(46, "mono"), fill=WHITE)
        draw.text((155, 570), "z′ = A z", font=font(50, "mono"), fill=GOLD)
        draw.text((155, 650), "z = [ y, v ]ᵀ", font=font(34, "mono"), fill=MUTED)
        draw.text((1010, 250), "A =", font=font(38, "mono"), fill=WHITE)
        draw.text((1130, 220), "⎡ 0  1 ⎤", font=font(47, "mono"), fill=CYAN)
        draw.text((1130, 280), "⎣ 1  0 ⎦", font=font(47, "mono"), fill=CYAN)
        draw.text((1010, 460), "z(0) = [ 0, 1 ]ᵀ", font=font(36, "mono"), fill=WHITE)
        draw.text((1010, 550), "two coupled first-order equations", font=font(26), fill=MUTED)
    elif index == 2:
        rounded(draw, (110, 200, 980, 790), PANEL, outline=(37, 65, 87))
        formulas = ["y(x) = C₁eˣ + C₂e⁻ˣ", "y(0) = 0  ⇒  C₂ = −C₁", "y′(0) = 1  ⇒  C₁ = 1/2", "y(x) = (eˣ − e⁻ˣ)/2", "y(x) = sinh(x)"]
        y = 265
        for formula in formulas:
            draw.text((160, y), formula, font=font(34, "mono"), fill=CYAN if formula.endswith("sinh(x)") else WHITE)
            y += 92
        draw_graph(draw, (1065, 220, 1775, 775), math.cosh, (0, 3), (0, 11), GOLD, "y′ = cosh(x)")
    elif index == 3:
        rounded(draw, (110, 205, 820, 815), PANEL, outline=(37, 65, 87))
        draw.text((170, 265), "k₁ = f(zₙ)", font=font(38, "mono"), fill=CYAN)
        draw.text((170, 370), "k₂ = f(zₙ + h k₁/2)", font=font(32, "mono"), fill=WHITE)
        draw.text((170, 475), "k₃ = f(zₙ + h k₂/2)", font=font(32, "mono"), fill=WHITE)
        draw.text((170, 580), "k₄ = f(zₙ + h k₃)", font=font(32, "mono"), fill=WHITE)
        draw.text((170, 700), "zₙ₊₁ = zₙ + h/6 · (…)" , font=font(31, "mono"), fill=GOLD)
        rounded(draw, (910, 250, 1780, 750), (8, 21, 35), outline=(37, 65, 87))
        x0, x1, yy = 1010, 1680, 495
        draw.line((x0, yy, x1, yy), fill=MUTED, width=3)
        positions = [x0, x0 + (x1 - x0) // 2, x0 + (x1 - x0) // 2, x1]
        for pos, k, color in zip(positions, ("k₁", "k₂", "k₃", "k₄"), (CYAN, GREEN, GOLD, RED), strict=True):
            draw.ellipse((pos - 15, yy - 15, pos + 15, yy + 15), fill=color)
            draw.text((pos - 25, yy - 76), k, font=font(27, "bold"), fill=color)
        draw.text((x0 - 20, yy + 50), "start", font=font(23), fill=WHITE)
        draw.text((x0 + 245, yy + 50), "midpoint", font=font(23), fill=WHITE)
        draw.text((x1 - 35, yy + 50), "end", font=font(23), fill=WHITE)
        draw.text((1050, 650), "weights: 1, 2, 2, 1", font=font(34, "mono"), fill=CYAN)
    elif index == 4 or index == 17:
        log = RUN_LOG.read_text(encoding="utf-8")
        errors = [float(value) for value in re.findall(r"(?m)^([0-9].*e[+-]\d+)$", log)[:4]]
        if len(errors) != 4:
            raise RuntimeError("Could not read the four measured errors from evidence/run.log")
        rounded(draw, (110, 200, 1780, 870), PANEL, outline=(37, 65, 87))
        left, top, right, bottom = 220, 300, 1600, 760
        draw.line((left, bottom, right, bottom), fill=(92, 116, 135), width=2)
        draw.line((left, top, left, bottom), fill=(92, 116, 135), width=2)
        min_log, max_log = math.log10(min(errors)) - 0.4, math.log10(max(errors)) + 0.4
        points = []
        for idx, (steps, error) in enumerate(zip((24, 48, 96, 192), errors, strict=True)):
            x = left + idx * (right - left) / 3
            y = bottom - (math.log10(error) - min_log) / (max_log - min_log) * (bottom - top)
            points.append((round(x), round(y)))
            draw.ellipse((x - 11, y - 11, x + 11, y + 11), fill=CYAN)
            draw.text((x - 30, bottom + 23), str(steps), font=font(24, "mono"), fill=WHITE)
            draw.text((x - 95, y - 46), f"{error:.2e}", font=font(21, "mono"), fill=GOLD)
        draw.line(points, fill=CYAN, width=5, joint="curve")
        draw.text((780, 790), "number of RK4 steps (each refinement halves h)", font=font(22), fill=MUTED)
        draw.text((125, 287), "absolute endpoint error · logarithmic scale", font=font(23), fill=WHITE)
        draw.text((1320, 235), "observed ratios → 16", font=font(24, "bold"), fill=GREEN)
    elif index == 5 or index == 18:
        rounded(draw, (105, 195, 1150, 845), PANEL, outline=(37, 65, 87))
        left, top, right, bottom = 180, 280, 1050, 760
        draw.line((left, bottom, right, bottom), fill=MUTED, width=2)
        draw.line((left, top, left, bottom), fill=MUTED, width=2)
        points_up, points_down = [], []
        for i in range(260):
            yv = -10.5 + 21 * i / 259
            v = math.sqrt(1 + yv * yv)
            px = left + (yv + 10.5) / 21 * (right - left)
            py_up = bottom - (v / 11.5) * (bottom - top)
            py_down = bottom - (-v / 11.5) * (bottom - top)
            points_up.append((round(px), round(py_up)))
            points_down.append((round(px), round(py_down)))
        draw.line(points_up, fill=CYAN, width=4)
        draw.line(points_down, fill=BLUE, width=4)
        parameter = 3.0
        py = math.sinh(parameter)
        pv = math.cosh(parameter)
        px = left + (py + 10.5) / 21 * (right - left)
        py_pixel = bottom - (pv / 11.5) * (bottom - top)
        draw.ellipse((px - 10, py_pixel - 10, px + 10, py_pixel + 10), fill=GOLD)
        draw.text((1185, 275), "v² − y² = 1", font=font(42, "mono"), fill=CYAN)
        draw.text((1185, 395), "d/dx (v² − y²)", font=font(29, "mono"), fill=WHITE)
        draw.text((1185, 455), "= 2v·y − 2y·v", font=font(29, "mono"), fill=WHITE)
        draw.text((1185, 515), "= 0", font=font(34, "mono"), fill=GREEN)
        if index == 18:
            drift = float(re.search(r"(?m)^([0-9].*e[+-]\d+)$", RUN_LOG.read_text(encoding="utf-8").split("maximum drift", 1)[1]).group(1))
            draw.text((1185, 665), f"measured max drift: {drift:.3e}", font=font(24, "mono"), fill=GOLD)
    elif index == 6 or index == 20:
        cards = [("STATE", "y, v"), ("RHS", "v, y"), ("RK4 STEP", "k₁ … k₄"), ("SOLVER", "fixed grid"), ("CHECKS", "error + invariant")]
        x = 100
        for heading, sub in cards:
            rounded(draw, (x, 330, x + 315, 610), PANEL_ALT, outline=(43, 82, 108))
            draw.text((x + 25, 395), heading, font=font(22, "bold"), fill=CYAN)
            draw.text((x + 25, 472), sub, font=font(26, "mono"), fill=WHITE)
            x += 350
        for center in (425, 775, 1125, 1475):
            draw.line((center + 165, 470, center + 183, 470), fill=GOLD, width=3)
            draw.polygon(((center + 183, 462), (center + 196, 470), (center + 183, 478)), fill=GOLD)
        if index == 20:
            draw.text((170, 715), "Model equation and numerical method stay separate from the exact reference.", font=font(28), fill=MUTED)
    return image


def code_scene(label: str, title: str, descriptor: str, index: int) -> Image.Image:
    image, draw = base(label, title)
    match = re.fullmatch(r"code:(\d+):(\d+)", descriptor)
    if not match:
        raise RuntimeError(f"Invalid source window {descriptor}")
    start, end = int(match.group(1)), int(match.group(2))
    focus_map = {
        7: (10, 14), 8: (14, 16, 17), 9: (20, 21, 22, 23, 24),
        10: (27, 28), 11: (27, 28, 29, 30), 12: (32, 33, 34, 35),
        13: (45, 47, 48, 49), 14: (70, 71, 72, 73),
        15: (100, 102, 104, 105, 108),
    }
    draw_code(draw, start, end, focus_map.get(index, ()))
    return image


def terminal_scene(label: str, title: str, diagnostic: bool = False) -> Image.Image:
    image, draw = base(label, title)
    path = DIAGNOSTIC if diagnostic else RUN_LOG
    lines = path.read_text(encoding="utf-8").rstrip().splitlines()
    rounded(draw, (90, 165, 1830, 1010), (5, 14, 23), radius=18, outline=(35, 62, 82))
    draw.ellipse((122, 193, 139, 210), fill=RED)
    draw.ellipse((153, 193, 170, 210), fill=GOLD)
    draw.ellipse((184, 193, 201, 210), fill=GREEN)
    y = 245
    if diagnostic:
        draw.text((125, y), "$ vitte check source/mistyped-exercise.vit", font=font(24, "mono"), fill=CYAN)
        y += 54
        for line in lines:
            if line.startswith("error["):
                color = RED
            elif "k_1" in line:
                color = GOLD
            else:
                color = WHITE
            draw.text((125, y), line[:115], font=font(22, "mono"), fill=color)
            y += 35
        y += 30
        draw.text((125, y), "Corrected in exercise-1.vit: k_1  →  k1", font=font(24, "mono"), fill=GREEN)
    else:
        draw.text((125, y), "$ VITTE_PACKAGE_PATH=\"$PWD/package\" ./.bin/vitte run out/video/chapter-1-exercise-1/source/exercise-1.vit", font=font(22, "mono"), fill=CYAN)
        y += 58
        for line in lines:
            color = GREEN if "all numerical checks passed" in line else (GOLD if "e-" in line or "e+" in line else WHITE)
            draw.text((125, y), line, font=font(23, "mono"), fill=color)
            y += 31
    return image


def limits_scene(label: str, title: str) -> Image.Image:
    image, draw = base(label, title)
    entries = [
        ("IMPLEMENTED", "Fixed-step RK4", GREEN),
        ("IMPLEMENTED", "Exact-reference and invariant checks", GREEN),
        ("NEXT", "Adaptive step-size control", GOLD),
        ("NEXT", "Structured invalid-input / failure status", GOLD),
        ("NEXT", "Stiff-system methods and broader test suite", GOLD),
    ]
    y = 210
    for category, text, color in entries:
        rounded(draw, (120, y, 1790, y + 115), PANEL, radius=18, outline=(37, 65, 87))
        draw.text((155, y + 38), category, font=font(20, "bold"), fill=color)
        draw.text((460, y + 32), text, font=font(28), fill=WHITE)
        y += 142
    return image


def summary_scene(label: str, title: str) -> Image.Image:
    image, draw = base(label, title)
    rounded(draw, (110, 205, 1780, 850), PANEL, outline=(37, 65, 87))
    draw.text((170, 275), "y″ = y", font=font(50, "mono"), fill=WHITE)
    draw.text((170, 365), "y(0) = 0,   y′(0) = 1", font=font(33, "mono"), fill=CYAN)
    draw.text((170, 470), "RK4 at x = 3  ≈  sinh(3)", font=font(34, "mono"), fill=WHITE)
    draw.text((170, 565), "error ratios  15.19  ·  15.59  ·  15.79  →  16", font=font(29, "mono"), fill=GREEN)
    draw.text((170, 665), "max invariant drift  3.872 × 10⁻¹¹", font=font(30, "mono"), fill=GOLD)
    draw.text((170, 755), "verified with Vitte Math · compiler 2.1_01.2026", font=font(23), fill=MUTED)
    return image


def build_frames() -> list[Path]:
    frames_dir = OUT / "frames"
    frames_dir.mkdir(parents=True, exist_ok=True)
    paths: list[Path] = []
    for index, (label, title, kind) in enumerate(SCENES):
        if kind.startswith("code:"):
            image = code_scene(label, title, kind, index)
        elif kind == "diagnostic":
            image = terminal_scene(label, title, diagnostic=True)
        elif kind == "terminal":
            image = terminal_scene(label, title)
        elif kind == "limits":
            image = limits_scene(label, title)
        elif kind == "summary":
            image = summary_scene(label, title)
        else:
            image = explain_scene(index, label, title)
        path = frames_dir / f"scene-{index + 1:02d}.png"
        image.save(path, format="PNG", optimize=True)
        paths.append(path)
    shutil.copyfile(paths[-1], OUT / "thumbnail.png")
    return paths


def render(paths: list[Path]) -> None:
    for path in (NARRATION, SRT, RUN_LOG, DIAGNOSTIC):
        if not path.is_file():
            raise SystemExit(f"Required generated asset is missing: {path}")
    if shutil.which("ffmpeg") is None:
        raise SystemExit("ffmpeg is required")
    output = OUT / "chapter-1-exercise-1-1080p.mp4"
    arguments = ["ffmpeg", "-hide_banner", "-y"]
    for index, frame in enumerate(paths):
        duration = "60" if index == len(paths) - 1 else "61"
        arguments.extend(["-loop", "1", "-framerate", str(FPS), "-t", duration, "-i", str(frame)])
    arguments.extend(["-i", str(NARRATION), "-f", "srt", "-i", str(SRT)])

    filters: list[str] = []
    for index in range(len(paths)):
        filters.append(
            f"[{index}:v]scale={WIDTH}:{HEIGHT},"
            f"zoompan=z='1+0.006*on/1830':x='iw/2-(iw/zoom/2)':y='ih/2-(ih/zoom/2)':"
            f"d=1:s={WIDTH}x{HEIGHT}:fps={FPS},setsar=1,format=yuv420p[v{index}]"
        )
    previous = "v0"
    for index in range(1, len(paths)):
        current = f"xf{index}"
        filters.append(f"[{previous}][v{index}]xfade=transition=fade:duration=1:offset={index * 60}[{current}]")
        previous = current
    arguments.extend([
        "-filter_complex", ";".join(filters),
        "-map", f"[{previous}]", "-map", f"{len(paths)}:a:0", "-map", f"{len(paths) + 1}:s:0",
        "-t", "1380", "-c:v", "libx264", "-preset", "fast", "-crf", "19", "-profile:v", "high",
        "-level:v", "4.1", "-pix_fmt", "yuv420p", "-r", str(FPS),
        "-c:a", "aac", "-b:a", "192k", "-ar", "48000", "-c:s", "mov_text",
        "-metadata:s:a:0", "language=eng", "-metadata:s:s:0", "language=eng",
        "-metadata:s:s:0", "title=English captions", "-movflags", "+faststart", str(output),
    ])
    print(f"Rendering 23 scenes with gentle zoom and 1-second crossfades to {output}", flush=True)
    subprocess.run(arguments, check=True)
    print(f"Wrote {output}", flush=True)


def main() -> None:
    if not SOURCE.is_file() or not TYPO.is_file():
        raise SystemExit("Vitte source files are missing")
    frames = build_frames()
    render(frames)


if __name__ == "__main__":
    main()
