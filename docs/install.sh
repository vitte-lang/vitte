#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -Eeuo pipefail

readonly REPOSITORY_BOOTSTRAP_URL="https://raw.githubusercontent.com/vitte-lang/apt-vitte/main/scripts/install-apt-repository.sh"
readonly ARCHIVE_KEY_FINGERPRINT="8C7F22510A9D1D6CE6CA3E986BEE4D8922E6CA47"

work_dir=$(mktemp -d "${TMPDIR:-/tmp}/vitte-install.XXXXXXXX")
trap 'rm -rf -- "$work_dir"' EXIT

curl --fail --show-error --location --retry 3 --proto '=https' --tlsv1.2 \
	"$REPOSITORY_BOOTSTRAP_URL" -o "$work_dir/install-apt-repository.sh"
bash "$work_dir/install-apt-repository.sh" \
	--fingerprint "$ARCHIVE_KEY_FINGERPRINT" \
	--install
