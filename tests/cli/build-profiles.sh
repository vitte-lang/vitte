#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

compiler=${1:-.bin/vittec}
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
case $compiler in /*) ;; *) compiler=$root/$compiler ;; esac
tmpdir=$(mktemp -d "${TMPDIR:-/tmp}/vitte-profiles.XXXXXX")
trap 'rm -rf "$tmpdir"' EXIT HUP INT TERM

expect_status() {
	expected=$1
	shift
	set +e
	"$@" >"$tmpdir/stdout" 2>"$tmpdir/stderr"
	actual=$?
	set -e
	if [ "$actual" -ne "$expected" ]; then
		cat "$tmpdir/stderr" >&2
		printf 'Build-profile command returned %s, expected %s: %s\n' \
			"$actual" "$expected" "$*" >&2
		exit 1
	fi
}

source_file=$root/tests/llvm/llvm-main.vit
expect_status 1 "$compiler" -O2 -O3 --emit=llvm-ir "$source_file"
grep -F 'choose one LLVM optimization level' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" -g0 -g1 --emit=llvm-ir "$source_file"
grep -F 'choose one debug-information level' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=release -O3 --emit=llvm-ir
grep -F 'conflicts with the explicit LLVM optimization level' \
	"$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=debug -g1 --emit=llvm-ir
grep -F 'conflicts with the explicit debug-information level' \
	"$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=release --lto=thin --emit=exe
grep -F 'selected build profile conflicts with --lto' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=release-lto --lto=off --emit=exe
grep -F 'selected build profile conflicts with --lto' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=release-pgo --emit=exe
grep -F 'release-pgo requires --profile-generate' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=release --profile-generate --emit=exe
grep -F 'require --build-profile=release-pgo' "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=sanitize --emit=exe
grep -F "build profile 'sanitize' requires one supported --sanitize" \
	"$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" build "$source_file" \
	--build-profile=coverage --emit=exe
grep -F "build profile 'coverage' is unavailable" "$tmpdir/stderr" >/dev/null
expect_status 1 "$compiler" --check "$source_file" --build-profile=debug
grep -F 'not check, editor inspection, or JIT modes' "$tmpdir/stderr" >/dev/null
expect_status 0 "$compiler" build "$source_file" \
	--build-profile=debug -g --emit=llvm-ir -o "$tmpdir/debug-profile.ll"
expect_status 0 "$compiler" build "$source_file" \
	--build-profile=release -O2 --emit=llvm-ir -o "$tmpdir/release-profile.ll"
expect_status 0 "$compiler" build "$source_file" \
	--build-profile=release-size --emit=llvm-ir -o "$tmpdir/release-size-profile.ll"
expect_status 0 "$compiler" build "$source_file" \
	--build-profile=release-min-size --emit=llvm-ir -o "$tmpdir/release-min-size-profile.ll"

"$compiler" capabilities | python3 -c 'import json,sys; d=json.load(sys.stdin); assert d["schema"] == "vitte.compiler-capabilities"; assert d["buildProfiles"]["available"] is True; assert "release-pgo" in d["buildProfiles"]["profiles"]; assert d["buildProfiles"]["coverage"]["available"] is False'
printf 'CLI build profiles: OK\n'
