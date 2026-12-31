#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
case $(uname -s) in Darwin) ;; *) printf 'Vitte macOS verifier must run on macOS\n' >&2; exit 2 ;; esac
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
prefix=/usr/local
if [[ $# -gt 0 && $1 == --user ]]; then prefix=$HOME/.local; shift
elif [[ $# -gt 0 && $1 == --system ]]; then shift
elif [[ $# -gt 0 && $1 == --prefix ]]; then [[ $# -ge 2 ]] || exit 2; prefix=$2; shift 2; fi
exec "$script_dir/../common/verify.sh" --prefix "$prefix" "$@"
