#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
lesson_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
repo_root=$(CDPATH= cd -- "$lesson_dir/../../.." && pwd)

command -v ffmpeg >/dev/null 2>&1 || {
	printf '%s\n' 'FFmpeg is required.' >&2
	exit 127
}
command -v ffprobe >/dev/null 2>&1 || {
	printf '%s\n' 'ffprobe is required.' >&2
	exit 127
}

if [ "${VITTE_REGENERATE_AUDIO:-0}" = 1 ] ||
   [ ! -s "$lesson_dir/audio/narration.wav" ] ||
   [ ! -s "$lesson_dir/subtitles/lesson-01.en.srt" ] ||
   [ ! -s "$lesson_dir/subtitles/lesson-01.en.vtt" ]; then
    python3 "$script_dir/generate-subtitles.py"
fi
VITTE_LESSON_DIR=$lesson_dir VITTE_REPO_ROOT=$repo_root \
	exec python3 "$script_dir/render_video.py"
