#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
root=$(CDPATH='' cd -- "$script_dir/.." && pwd)
tmp=$(mktemp -d "${TMPDIR:-/tmp}/vfd-editor-tests.XXXXXX")
trap 'rm -rf -- "$tmp"' EXIT HUP INT TERM

VITTE_ROOT=$root \
VITTEC=$root/.bin/vittec \
VITTE_PATH="$script_dir/src:$root/package${VITTE_PATH:+:$VITTE_PATH}" \
	"$root/.bin/vitte" run "$script_dir/tests/core.vit"

editor=$script_dir/build/bin/vfd-e
"$editor" --help >"$tmp/help"
grep -F 'Usage: vfd-e' "$tmp/help" >/dev/null
"$editor" --version | grep -F 'VFD Editor 1.0_12.2026' >/dev/null

set +e
"$editor" --not-an-option >"$tmp/invalid.out" 2>"$tmp/invalid.err"
status=$?
set -e
test "$status" -eq 2
grep -F 'unknown option' "$tmp/invalid.err" >/dev/null

set +e
"$editor" --line invalid >"$tmp/line.out" 2>"$tmp/line.err"
status=$?
set -e
test "$status" -eq 2
grep -F 'positive decimal line number' "$tmp/line.err" >/dev/null

set +e
"$editor" "$tmp/no-terminal.vit" </dev/null >"$tmp/non-tty.out" 2>"$tmp/non-tty.err"
status=$?
set -e
test "$status" -eq 1
grep -F 'requires a POSIX terminal' "$tmp/non-tty.err" >/dev/null

mkdir "$tmp/directory.vit"
set +e
"$editor" "$tmp/directory.vit" </dev/null >"$tmp/directory.out" 2>"$tmp/directory.err"
status=$?
set -e
test "$status" -eq 1
grep -F 'could not read the file' "$tmp/directory.err" >/dev/null

printf data >"$tmp/regular-target.vit"
ln -s "$tmp/regular-target.vit" "$tmp/symbolic-link.vit"
set +e
"$editor" "$tmp/symbolic-link.vit" </dev/null >"$tmp/symlink.out" 2>"$tmp/symlink.err"
status=$?
set -e
test "$status" -eq 1
grep -F 'could not read the file' "$tmp/symlink.err" >/dev/null

dd if=/dev/zero of="$tmp/exact-limit.vit" bs=1024 count=1024 2>/dev/null
set +e
"$editor" "$tmp/exact-limit.vit" </dev/null >"$tmp/exact-limit.out" 2>"$tmp/exact-limit.err"
status=$?
set -e
test "$status" -eq 1
grep -F 'requires a POSIX terminal' "$tmp/exact-limit.err" >/dev/null
printf x >>"$tmp/exact-limit.vit"
set +e
"$editor" "$tmp/exact-limit.vit" </dev/null >"$tmp/oversize.out" 2>"$tmp/oversize.err"
status=$?
set -e
test "$status" -eq 1
grep -F 'could not read the file' "$tmp/oversize.err" >/dev/null

file="$tmp/document à éditer.vit"
printf 'abc' >"$file"
if command -v expect >/dev/null 2>&1; then
	VFD_EDITOR=$editor VFD_FILE=$file expect "$script_dir/tests/pty.exp" >"$tmp/terminal.out"
	if [ "$(cat "$file")" != xabc ]; then
		printf 'Pseudo-terminal edit/save failed; got: ' >&2
		cat "$file" >&2
		exit 1
	fi
	printf 'vfd-editor-pty-save-ok\n'
	chmod 600 "$file"
	mode=$(stat -f '%Lp' "$file")
	test "$mode" = 600
	printf 'abc' >"$file"
	VFD_EDITOR=$editor VFD_FILE=$file expect "$script_dir/tests/pty.exp" >"$tmp/mode.out"
	test "$(cat "$file")" = xabc
	test "$(stat -f '%Lp' "$file")" = 600
	printf 'vfd-editor-mode-preserved-ok\n'
	printf 'abc' >"$file"
	VFD_EDITOR=$editor VFD_FILE=$file VFD_TEST_READONLY=1 \
		expect "$script_dir/tests/pty.exp" >"$tmp/readonly.out"
	test "$(cat "$file")" = abc
	printf 'vfd-editor-readonly-ok\n'
	VFD_EDITOR=$editor VFD_FILE=$file VFD_TEST_UNSAVED=1 \
		expect "$script_dir/tests/pty.exp" >"$tmp/unsaved.out"
	test "$(cat "$file")" = abc
	printf 'vfd-editor-unsaved-confirmation-ok\n'
	VFD_EDITOR=$editor VFD_FILE=$file VFD_TEST_SIGNAL=1 \
		expect "$script_dir/tests/pty.exp" >"$tmp/signal.out"
	grep -F "$(printf '\033[?1049l')" "$tmp/signal.out" >/dev/null
	printf 'vfd-editor-signal-restore-ok\n'
	printf '\033[31mred' >"$tmp/terminal-control.vit"
	VFD_EDITOR=$editor VFD_FILE="$tmp/terminal-control.vit" VFD_TEST_SANITIZE=1 \
		expect "$script_dir/tests/pty.exp" >"$tmp/sanitize.out"
	grep -F '.[31mred' "$tmp/sanitize.out" >/dev/null
	if grep -F "$(printf '\033[31m')" "$tmp/sanitize.out" >/dev/null; then
		echo 'Source file escape sequence reached the terminal unchanged' >&2
		exit 1
	fi
	printf 'vfd-editor-terminal-control-filter-ok\n'
	new_file="$tmp/nouveau fichier.vit"
	VFD_EDITOR=$editor VFD_FILE=$new_file expect "$script_dir/tests/pty.exp" >"$tmp/new-file.out"
	test "$(cat "$new_file")" = x
	printf 'vfd-editor-new-file-ok\n'
	printf 'external-before\n' >"$file"
	VFD_EDITOR=$editor VFD_FILE=$file VFD_TEST_CONFLICT=1 \
		expect "$script_dir/tests/pty.exp" >"$tmp/conflict.out"
	if [ "$(cat "$file")" != external-after ]; then
		printf 'External modification was overwritten: ' >&2
		cat "$file" >&2
		exit 1
	fi
	printf 'vfd-editor-save-conflict-ok\n'
else
	printf 'vfd-editor-pty-save-skipped: expect(1) unavailable\n'
fi

printf 'vfd-editor-cli-ok\n'
