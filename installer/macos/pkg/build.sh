#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
exec "$script_dir/package.sh" "$@"
