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

if [ -n "${VITTE:-}" ]; then
	compiler=$VITTE
elif [ -x "$repo_root/.bin/vitte" ]; then
	compiler=$repo_root/.bin/vitte
elif command -v vitte >/dev/null 2>&1; then
	compiler=$(command -v vitte)
else
	printf '%s\n' 'Vitte compiler not found. Set VITTE=/path/to/vitte or build .bin/vitte.' >&2
	exit 127
fi

export VITTE_COMPILER=$compiler
export VITTE_LESSON_DIR=$lesson_dir
exec python3 "$script_dir/validate_examples.py"
