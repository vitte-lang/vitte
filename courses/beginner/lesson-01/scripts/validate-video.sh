#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
lesson_dir=$(CDPATH= cd -- "$script_dir/.." && pwd)
exec env VITTE_LESSON_DIR="$lesson_dir" python3 "$script_dir/validate_video.py"
