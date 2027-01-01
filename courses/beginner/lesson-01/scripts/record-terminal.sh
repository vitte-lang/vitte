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

command -v vhs >/dev/null 2>&1 || {
	printf '%s\n' 'VHS is required. Install it with Homebrew: brew install vhs' >&2
	exit 127
}
command -v ffmpeg >/dev/null 2>&1 || {
	printf '%s\n' 'FFmpeg is required. Install it from the official package source for your OS.' >&2
	exit 127
}

if [ -n "${VITTE:-}" ]; then
	driver=$VITTE
elif [ -x "$repo_root/.bin/vitte" ]; then
	driver=$repo_root/.bin/vitte
else
	driver=$(command -v vitte || true)
fi
if [ -z "$driver" ] || [ ! -x "$driver" ]; then
	printf '%s\n' 'Vitte driver not found. Set VITTE=/path/to/vitte.' >&2
	exit 127
fi

export VITTE_DRIVER=$driver
export VITTE_REPO_ROOT=$repo_root
exec python3 "$script_dir/record_terminal.py" "$@"
