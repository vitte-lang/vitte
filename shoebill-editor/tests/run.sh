#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/shoebill-tests.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT HUP INT TERM

command -v pkg-config >/dev/null 2>&1 || {
	echo 'shoebill tests: pkg-config is required' >&2
	exit 1
}
pkg-config --exists sdl3 sdl3-ttf libpng || {
	echo 'shoebill tests: install SDL3, SDL3_ttf, and libpng development packages' >&2
	exit 1
}

"$script_dir/build.sh"
VITTE_ROOT=$root \
VITTEC=$root/.bin/vittec \
VITTE_PATH="$script_dir/src:$root/vfd-editor/src:$root/package${VITTE_PATH:+:$VITTE_PATH}" \
	"$root/.bin/vitte" run "$script_dir/tests/core.vit"

app=$script_dir/build/bin/shoebill
"$app" --help >"$tmp/help"
grep -F 'Usage: shoebill' "$tmp/help" >/dev/null
"$app" --version | grep -F 'Shoebill Editor 1.0_12.2026' >/dev/null
set +e
"$app" --unsupported >"$tmp/invalid.out" 2>"$tmp/invalid.err"
invalid_status=$?
set -e
test "$invalid_status" -eq 2
grep -F 'unsupported option' "$tmp/invalid.err" >/dev/null
printf 'shoebill-cli-ok\n'

cc=${CC:-clang}
pkg_cflags=$(pkg-config --cflags sdl3 sdl3-ttf libpng)
pkg_libs=$(pkg-config --libs sdl3 sdl3-ttf libpng)
"$cc" $pkg_cflags -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	"$script_dir/tests/native_smoke.c" \
	"$script_dir/build/obj/sdl3_bridge.o" \
	"$script_dir/build/obj/arguments.o" $pkg_libs \
	-o "$tmp/native-smoke"
if SDL_VIDEODRIVER=dummy SHOEBILL_LOGO="$script_dir/build/share/assets/logo.png" \
	"$tmp/native-smoke"; then
	:
else
	status=$?
	cat >&2 <<EOF_ERROR
shoebill tests: SDL dummy-driver smoke test failed (exit $status).
The Vitte application and CLI checks passed, but this machine cannot validate
SDL through its dummy video driver. Run this test in a graphical session.
EOF_ERROR
	exit "$status"
fi

"$cc" -DVFD_DOCUMENT_ONLY -I"$root/rt" -std=c17 -Wall -Wextra -Werror \
	-c "$root/vfd-editor/src/platform/native.c" \
	-o "$tmp/document_posix.o"
VITTE_ROOT=$root \
VITTEC=$root/.bin/vittec \
VITTE_PATH="$script_dir/src:$root/vfd-editor/src:$root/package${VITTE_PATH:+:$VITTE_PATH}" \
	"$root/.bin/vitte" build "$script_dir/tests/document.vit" \
	--main-symbol shoebill_document_test_entry \
	--link-file "$script_dir/build/obj/arguments.o" \
	--link-file "$script_dir/tests/launcher.c" \
	--link-file "$tmp/document_posix.o" \
	-o "$tmp/document-test"

source_file="$tmp/source à éditer.vit"
copy_file="$tmp/copy à créer.vit"
existing_file="$tmp/existing.vit"
printf 'abc' >"$source_file"
printf 'keep this file' >"$existing_file"
"$tmp/document-test" "$source_file" "$copy_file" "$existing_file"
test "$(cat "$source_file")" = Xabc
test "$(cat "$copy_file")" = Xabc
test "$(cat "$existing_file")" = 'keep this file'
printf 'shoebill-document-open-edit-save-ok\n'
