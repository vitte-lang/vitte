#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
script_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
case ${1:-} in
	--help|-h) printf 'Usage: uninstall.sh [--prefix DIR | --user | --system] [--yes] [--complete]\n'; exit 0 ;;
	--version) exec "$(CDPATH='' cd -- "$(dirname -- "$0")/../common" && pwd -P)/uninstall.sh" --version ;;
esac
case $(uname -s) in Darwin) ;; *) printf 'Vitte macOS uninstaller must run on macOS\n' >&2; exit 2 ;; esac
if [[ ${1:-} == --gui ]]; then
	app=/Applications/Uninstall\ Vitte.app
	[[ -d $app ]] || app=/usr/local/share/vitte/Uninstall\ Vitte.app
	[[ -d $app ]] || { printf 'Uninstall Vitte.app is not installed.\n' >&2; exit 2; }
	exec open "$app"
fi
args=("$@")
prefix=/usr/local
index=0
while ((index < ${#args[@]})); do
	case ${args[$index]} in
		--prefix) ((index + 1 < ${#args[@]})) || { printf '%s\n' '--prefix needs a path' >&2; exit 2; }; prefix=${args[$((index + 1))]}; index=$((index + 2)) ;;
		--user) prefix=${HOME:?HOME is not set}/.local; index=$((index + 1)) ;;
		--system) prefix=/usr/local; index=$((index + 1)) ;;
		*) index=$((index + 1)) ;;
	esac
done
"$script_dir/../common/uninstall.sh" "${args[@]}"
prefix=${prefix%/}
link=/Applications/Uninstall\ Vitte.app
target=$prefix/share/vitte/Uninstall\ Vitte.app
if [[ $prefix == /usr/local && -L $link && $(readlink "$link") == "$target" && ! -d $target ]]; then
	rm -f -- "$link" || printf 'Vitte: could not remove its application link: %s\n' "$link" >&2
fi
if [[ $prefix == /usr/local ]] && command -v pkgutil >/dev/null 2>&1 && [[ ! -e $prefix/share/vitte/install-manifest.json ]]; then
	if pkgutil --pkg-info org.vitte.core >/dev/null 2>&1; then
		pkgutil --forget org.vitte.core >/dev/null 2>&1 || printf 'Vitte: package receipt could not be forgotten; files were uninstalled.\n' >&2
	fi
fi
