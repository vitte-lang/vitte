#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/
set -eu

lesson_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
repo_root=$(CDPATH= cd -- "$lesson_dir/../../.." && pwd)
compiler=${VITTE:-$repo_root/.bin/vitte}
temporary_root=$(mktemp -d "${TMPDIR:-/tmp}/vitte-math-registry.XXXXXX")
trap 'rm -rf "$temporary_root"' EXIT HUP INT TERM
project=$temporary_root/vitte-math-registry-check
mkdir "$project"

printf '%s\n' 'Creating a disposable project and running the real registry install.'
(
	cd "$project"
	"$compiler" init
	set +e
	"$compiler" install math
	status=$?
	set -e
	if [ "$status" -eq 0 ]; then
		printf '%s\n' 'Registry install succeeded for this compiler and registry state.'
		exit 0
	fi
	printf 'Registry install returned exit status %s.\n' "$status"
	exit "$status"
)
