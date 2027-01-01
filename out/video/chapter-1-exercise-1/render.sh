#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
lesson_dir="$repo_root/out/video/chapter-1-exercise-1"
vitte="$repo_root/.bin/vitte"
python="$HOME/voice-clone/.venv/bin/python"
evidence="$lesson_dir/evidence"
mkdir -p "$evidence"

if [ ! -x "$vitte" ]; then
    echo "Missing executable compiler: $vitte" >&2
    exit 1
fi
if [ ! -x "$python" ]; then
    echo "Missing XTTS Python environment: $python" >&2
    exit 1
fi

export VITTE_PACKAGE_PATH="$repo_root/package"
"$vitte" --version > "$evidence/compiler-version.txt" 2>&1
"$vitte" check "$lesson_dir/source/exercise-1.vit" > "$evidence/check.log" 2>&1
"$vitte" run "$lesson_dir/source/exercise-1.vit" > "$evidence/run.log" 2>&1
if "$vitte" check "$lesson_dir/source/mistyped-exercise.vit" > "$evidence/diagnostic-E0501.log" 2>&1; then
    echo "The intentionally mistyped source unexpectedly passed vitte check." >&2
    exit 1
fi
if ! grep -q 'error\[E0501\]' "$evidence/diagnostic-E0501.log"; then
    cat "$evidence/diagnostic-E0501.log" >&2
    echo "The typo fixture failed without the expected E0501 diagnostic." >&2
    exit 1
fi

"$python" "$lesson_dir/generate_narration.py"
"$python" "$lesson_dir/render_video.py"
ffmpeg -v error -i "$lesson_dir/chapter-1-exercise-1-1080p.mp4" -f null -
"$python" "$lesson_dir/validate_media.py"
