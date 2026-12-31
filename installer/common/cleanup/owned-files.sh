#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

# Safe prefix checks. These deliberately reject all symlinked path components.

vitte_path_has_symlink() {
	local path=$1 current='' component rest
	case $path in /*) ;; *) return 0 ;; esac
	rest=${path#/}
	while [[ -n $rest ]]; do
		component=${rest%%/*}
		if [[ $rest == "$component" ]]; then rest=; else rest=${rest#*/}; fi
		[[ -n $component ]] || continue
		current=$current/$component
		[[ ! -L $current ]] || return 0
	done
	return 1
}

vitte_path_writable() {
	local path=$1
	while [[ ! -d $path ]]; do [[ $path != / ]] || break; path=$(dirname "$path"); done
	[[ -w $path ]]
}

vitte_remove_owned_manifest_files() {
	local prefix=$1 manifest=$2 changed_name=$3 relative expected actual target changed=0
	vitte_manifest_product "$manifest" || return 2
	while IFS=$'\t' read -r relative expected; do
		[[ -n $relative ]] || continue
		vitte_safe_relative_path "$relative" || return 2
		target=$prefix/$relative
		if vitte_path_has_symlink "$target"; then vitte_warn "preserving symlinked path: $relative"; changed=1; continue; fi
		if [[ -f $target ]]; then
			actual=$(vitte_checksum "$target") || return 3
			if [[ $actual == "$expected" ]]; then
				rm -f -- "$target" || return 4
			else
				vitte_warn "preserving modified file: $relative"
				changed=1
			fi
		elif [[ -e $target ]]; then
			vitte_warn "preserving non-file: $relative"
			changed=1
		fi
	done < <(vitte_manifest_entries "$manifest")
	printf -v "$changed_name" '%s' "$changed"
}

vitte_remove_owned_manifest_directories() {
	local prefix=$1 manifest=$2 changed_name=$3 relative target changed=0
	while IFS= read -r relative; do
		[[ -n $relative ]] || continue
		vitte_safe_relative_path "$relative" || return 2
		target=$prefix/$relative
		if vitte_path_has_symlink "$target"; then vitte_warn "preserving symlinked directory: $relative"; changed=1; continue; fi
		if [[ -d $target ]]; then
			if ! rmdir -- "$target" 2>/dev/null; then
				vitte_warn "preserving non-empty Vitte directory: $relative"
				changed=1
			fi
		elif [[ -e $target ]]; then
			vitte_warn "preserving non-directory at former Vitte path: $relative"
			changed=1
		fi
	done < <(vitte_manifest_directories "$manifest")
	printf -v "$changed_name" '%s' "$changed"
}
