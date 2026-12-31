#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

cat >&2 <<'MESSAGE'
The old Wine smoke test depended on the removed native code generator and is
disabled. Wine evidence did not establish native Windows support. Re-enable
this test only after a Windows LLVM payload and validation report exist.
MESSAGE
exit 2
