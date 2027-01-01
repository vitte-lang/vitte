#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

lesson_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
repo_root=$(CDPATH= cd -- "$lesson_dir/../../.." && pwd)
compiler=${VITTE:-$repo_root/.bin/vitte}

need() {
	if ! command -v "$1" >/dev/null 2>&1; then
		printf 'Missing required command: %s\n' "$1" >&2
		exit 127
	fi
}

for tool in python3 ffmpeg ffprobe vhs magick say; do need "$tool"; done
if [ ! -x "$compiler" ]; then
	printf 'Vitte compiler is not executable: %s\n' "$compiler" >&2
	exit 127
fi
version=$($compiler --version)
printf 'Compiler: %s\n' "$version"
printf 'VHS: '; vhs --version
printf 'FFmpeg: '; ffmpeg -version | sed -n '1p'
printf 'ImageMagick: '; magick -version | sed -n '1p'
printf 'Voice: %s\n' "${VITTE_TTS_VOICE:-Samantha}"
printf '%s\n' 'Tool check passed. The compiler version is reported, not assumed.'
