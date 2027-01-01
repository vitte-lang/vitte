#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

repo_root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
python="$HOME/voice-clone/.venv/bin/python"
"$python" "$repo_root/out/video/generate_narration.py"
exec "$python" "$repo_root/out/video/render_tutorial.py" "$@"
