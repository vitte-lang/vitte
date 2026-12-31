#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
source "$here/lib.sh"
prefix=/usr/local
choice=system yes=0 complete=0 internal=0
usage() { printf 'Usage: uninstall.sh [--prefix DIR | --user | --system] [--yes] [--complete]\n'; }
while (($#)); do
	case $1 in
		--prefix) (($# >= 2)) || vitte_die '--prefix needs a directory'; prefix=$2; choice=custom; shift 2 ;;
		--user) prefix=$HOME/.local; choice=user; shift ;;
		--system) prefix=/usr/local; choice=system; shift ;;
		--yes) yes=1; shift ;;
		--complete) complete=1; shift ;;
		--internal-remove) internal=1; shift ;;
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$(vitte_version "$(cd "$here/../.." && pwd)")"; exit 0 ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done
[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || vitte_die 'prefix must be absolute, non-root and contain no parent traversal'
prefix=${prefix%/}
[[ ! -L $prefix ]] || vitte_die 'refusing a symlinked installation prefix'
if [[ -d $prefix ]]; then prefix=$(CDPATH='' cd -- "$prefix" && pwd -P); fi
manifest=$(vitte_manifest_path "$prefix")
modified=0
path_profile='' path_profile_created=0 path_config_trusted=0
path_config=$prefix/share/vitte/path-config
if [[ -f $manifest && -f $path_config && ! -L $path_config ]] && ! vitte_path_has_symlink "$path_config"; then
	while IFS=$'\t' read -r rel expected; do
		if [[ $rel == share/vitte/path-config ]]; then
			actual=$(vitte_checksum "$path_config") || vitte_die 'SHA-256 tool unavailable'
			[[ $actual == "$expected" ]] && path_config_trusted=1
		fi
	done < <(vitte_manifest_entries "$manifest")
	if ((path_config_trusted)); then
		{
			IFS= read -r path_profile || true
			IFS= read -r _ignored_shell || true
			IFS= read -r path_profile_created || true
		} < "$path_config"
	fi
fi
if (( ! internal )); then
	if [[ ! -f $manifest ]]; then
		if ((complete)); then
			[[ ! -d $HOME/.config/vitte ]] || rm -rf -- "$HOME/.config/vitte"
			[[ ! -d $HOME/.local/state/vitte ]] || rm -rf -- "$HOME/.local/state/vitte"
			vitte_info 'removed per-user Vitte configuration/state by explicit request'
		fi
		vitte_info "no Vitte manifest at $prefix; already uninstalled"
		exit 0
	fi
	vitte_manifest_product "$manifest" || vitte_die 'refusing to use an invalid or foreign manifest'
	if (( ! yes )); then vitte_confirm "Remove manifest-owned Vitte files from $prefix?" || vitte_die 'uninstall cancelled'; fi
	if ((yes)); then export VITTE_YES=1; fi
	if [[ $choice == system && $(id -u) -ne 0 ]]; then
		vitte_admin "$0" --internal-remove --prefix "$prefix"
	else
		"$0" --internal-remove --prefix "$prefix"
	fi
	if ((complete)); then
		[[ ! -d $HOME/.config/vitte ]] || rm -rf -- "$HOME/.config/vitte"
		[[ ! -d $HOME/.local/state/vitte ]] || rm -rf -- "$HOME/.local/state/vitte"
		vitte_info 'removed per-user Vitte configuration/state by explicit request'
	fi
	vitte_info 'Vitte files removed; system packages such as LLVM, GCC and Clang were left installed'
	exit 0
fi
[[ -f $manifest ]] || { vitte_info 'no Vitte manifest; nothing to remove'; exit 0; }
vitte_manifest_product "$manifest" || vitte_die 'refusing to use an invalid or foreign manifest'
directories=$(vitte_manifest_directories "$manifest") || vitte_die 'manifest directory list is invalid'
vitte_remove_owned_manifest_files "$prefix" "$manifest" modified || vitte_die 'manifest cleanup could not safely complete'
if ((modified == 0)); then
	rm -f -- "$manifest"
	while IFS= read -r relative; do
		[[ -n $relative ]] || continue
		vitte_safe_relative_path "$relative" || vitte_die 'manifest contains an unsafe directory path'
		target=$prefix/$relative
		if vitte_path_has_symlink "$target"; then
			vitte_warn "preserving symlinked directory: $relative"
		elif [[ -d $target ]] && ! rmdir -- "$target" 2>/dev/null; then
			vitte_warn "preserving non-empty Vitte directory: $relative"
		elif [[ -e $target && ! -d $target ]]; then
			vitte_warn "preserving non-directory at former Vitte path: $relative"
		fi
	done <<< "$directories"
else
	vitte_remove_owned_manifest_directories "$prefix" "$manifest" modified || vitte_die 'manifest directory cleanup could not safely complete'
	vitte_warn "manifest retained for modified files: $manifest"
fi
if ((path_config_trusted)) && [[ $(uname -s) == Linux && $path_profile == /* ]]; then
	path_tool=$(CDPATH='' cd -- "$here/../linux" && pwd -P)/path.sh
	"$path_tool" remove "$path_profile" "${path_profile_created:-0}"
fi
vitte_info "removed unmodified manifest-owned files from $prefix"
