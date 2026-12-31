#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

usage() { printf 'Usage: path.sh add PROFILE BIN_DIR SHELL | remove PROFILE\n'; }
(($# >= 1)) || { usage >&2; exit 2; }
operation=$1
case $operation in add) (($# == 4)) || { usage >&2; exit 2; } ;; remove) (($# == 2 || $# == 3)) || { usage >&2; exit 2; } ;; *) usage >&2; exit 2 ;; esac
profile=$2
[[ $profile == /* ]] || { printf 'PATH profile must be an absolute path\n' >&2; exit 2; }
[[ ! -L $profile ]] || { printf 'refusing symlinked PATH profile: %s\n' "$profile" >&2; exit 1; }
start='# >>> Vitte managed PATH >>>'
finish='# <<< Vitte managed PATH <<<'

if [[ $operation == add ]]; then
	bin_dir=$3 shell_name=$4
	[[ $bin_dir == /* && $bin_dir != *"'"* && $bin_dir != *$'\n'* && $bin_dir != *$'\t'* ]] || {
		printf 'PATH directory must be absolute and cannot contain quotes, tabs or newlines\n' >&2
		exit 2
	}
	case $shell_name in
		bash|sh|zsh) path_line="export PATH='$bin_dir':\"\$PATH\"" ;;
		fish) path_line="set -gx PATH '$bin_dir' \$PATH" ;;
		*) printf 'unsupported shell for persistent PATH setup: %s\n' "$shell_name" >&2; exit 2 ;;
	esac
fi

created_by_vitte=0
if [[ $operation == remove && ${3:-0} == 1 ]]; then created_by_vitte=1; fi
if [[ -e $profile ]]; then
	[[ -f $profile && -r $profile && -w $profile ]] || { printf 'PATH profile is not a writable regular file: %s\n' "$profile" >&2; exit 1; }
elif [[ $operation == remove ]]; then
	printf 'PATH profile is already absent: %s\n' "$profile"
	exit 0
else
	mkdir -p "$(dirname -- "$profile")"
	: > "$profile"
fi

tmp=$(mktemp "$(dirname -- "$profile")/.vitte-path.XXXXXX")
tmp_new=$tmp.new
cleanup() { [[ ! -e $tmp ]] || rm -f -- "$tmp"; [[ ! -e $tmp_new ]] || rm -f -- "$tmp_new"; }
trap cleanup EXIT
awk -v start="$start" -v finish="$finish" '
	$0 == start { if (inside) bad=1; inside=1; next }
	$0 == finish { if (!inside) bad=1; inside=0; next }
	!inside { print }
	END { if (inside || bad) exit 2 }
' "$profile" > "$tmp" || { printf 'malformed Vitte PATH block in %s\n' "$profile" >&2; exit 1; }

if [[ $operation == add ]]; then
	{
		cat "$tmp"
		if [[ -s $tmp ]] && [[ $(tail -c 1 "$tmp" | wc -l) -eq 0 ]]; then printf '\n'; fi
		printf '%s\n%s\n%s\n' "$start" "$path_line" "$finish"
	} > "$tmp_new"
	mv -f -- "$tmp_new" "$tmp"
fi

mode=$(stat -c '%a' "$profile" 2>/dev/null || printf '644')
owner=$(stat -c '%u:%g' "$profile" 2>/dev/null || true)
chmod "$mode" "$tmp"
if [[ $(id -u) -eq 0 && -n $owner ]]; then chown "$owner" "$tmp"; fi
mv -f -- "$tmp" "$profile"
trap - EXIT
if [[ $operation == add ]]; then
	printf 'Configured PATH in %s; start a new shell or source this file.\n' "$profile"
else
	printf 'Removed the Vitte PATH block from %s.\n' "$profile"
	if ((created_by_vitte)) && ! grep -q '[^[:space:]]' "$profile"; then
		rm -f -- "$profile"
		printf 'Removed the empty profile created for Vitte.\n'
	fi
fi
