#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

cat >&2 <<'MESSAGE'
The experimental Windows cross-build is disabled.
The old package used a backend that Vitte has removed. This builder no longer
produces Windows binaries. A supported release needs a Windows-hosted LLVM
build of vittec, LLVM target verification for PE/COFF, the Windows runtime and
linker path, and native Windows execution tests.
MESSAGE
exit 2
