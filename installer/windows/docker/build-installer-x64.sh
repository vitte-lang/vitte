#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

cat >&2 <<'MESSAGE'
The experimental NSIS package builder is disabled because its Windows compiler
payload was generated with a removed backend. No Windows installer is currently
available. Build a Windows-hosted LLVM compiler and complete the native test
matrix before producing an installer.
MESSAGE
exit 2
