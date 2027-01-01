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
cd "$repo_root"

if [ -n "${VITTE:-}" ]; then
	driver=$VITTE
elif [ -x "$repo_root/.bin/vitte" ]; then
	driver=$repo_root/.bin/vitte
else
	driver=$(command -v vitte || true)
fi
if [ -z "$driver" ] || [ ! -x "$driver" ]; then
	printf '%s\n' 'Vitte driver not found; set VITTE=/path/to/vitte.' >&2
	exit 127
fi

printf '%s\n' '== Vitte version =='
"$driver" --version
printf '%s\n' '== Supported CLI commands =='
"$driver" --help
printf '%s\n' '== Canonical frontend and implementation files =='
for path in syntax/grammar.ebnf src/lex.c src/parse.c src/check.c src/eval.c src/llvm_backend.c; do
	if [ -f "$path" ]; then
		printf 'present: %s\n' "$path"
	else
		printf 'missing: %s\n' "$path" >&2
		exit 1
	fi
done
printf '%s\n' '== Native capability report =='
if [ -x "$repo_root/.bin/vittec" ]; then
	"$repo_root/.bin/vittec" capabilities --format=text
else
	printf '%s\n' 'Native .bin/vittec not found; backend report was not checked.'
fi
