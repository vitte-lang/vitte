#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd -P)
source "$here/lib.sh"
[[ $# -ge 5 && $1 == deploy ]] || vitte_die 'usage: deploy.sh deploy STAGED_PREFIX PREFIX FORCE VERIFY'
payload=$2 prefix=$3 force=$4 verify=$5
[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || vitte_die 'unsafe installation prefix'
prefix=${prefix%/}
[[ -d $payload && ! -L $payload ]] || vitte_die 'staged payload is not a real directory'
mkdir -p "$prefix"
[[ ! -L $prefix ]] || vitte_die 'installation prefix is a symlink'
prefix=$(CDPATH='' cd -- "$prefix" && pwd -P)
manifest=$(vitte_manifest_path "$prefix")
old_present=0
if [[ -f $manifest ]]; then
	vitte_manifest_product "$manifest" || vitte_die 'existing installation manifest is invalid'
	old_present=1
fi
staged_manifest=$payload/share/vitte/install-manifest.json
vitte_manifest_product "$staged_manifest" || vitte_die 'staged manifest is invalid'
txn=$(mktemp -d "/tmp/vitte-deploy.XXXXXX")
: > "$txn/touched"
committed=0
restore_files() {
	local rel target failed=0
	while IFS= read -r rel; do
		[[ -n $rel ]] || continue
		target=$prefix/$rel
		if [[ -f $txn/existed/$rel ]]; then
			mkdir -p "$(dirname "$target")"
			cp -p "$txn/backup/$rel" "$target" || failed=1
		else
			rm -f "$target" || failed=1
		fi
	done < "$txn/touched"
	return "$failed"
}
finish() {
	local exit_status=$? cleanup_txn=1
	trap - EXIT
	if ((exit_status != 0 && ! committed)); then
		if ! restore_files; then
			vitte_error "rollback incomplete; backup retained at $txn"
			cleanup_txn=0
		fi
	fi
	if ((cleanup_txn)); then rm -rf -- "$txn"; fi
	exit "$exit_status"
}
trap finish EXIT
install_one() {
	local rel=$1 target=$prefix/$1 staged=$payload/$1 old_owned=0 path _sha
	vitte_safe_relative_path "$rel" || vitte_die "unsafe payload path: $rel"
	[[ -f $staged && ! -L $staged ]] || vitte_die "payload file is missing or unsafe: $rel"
	vitte_path_has_symlink "$target" && vitte_die "refusing a symlinked destination path: $target"
	if ((old_present)); then
		while IFS=$'\t' read -r path _sha; do [[ $path == "$rel" ]] && old_owned=1; done < <(vitte_manifest_entries "$manifest")
	fi
	if [[ $rel == share/vitte/install-manifest.json && -f $manifest ]]; then old_owned=1; fi
	if [[ -e $target && $old_owned -eq 0 && $force -ne 1 ]]; then
		vitte_die "refusing to overwrite unowned file: $target (use --force after inspecting it)"
	fi
	[[ ! -e $target || -f $target ]] || vitte_die "refusing to replace non-file: $target"
	mkdir -p "$(dirname "$target")" "$txn/existed/$(dirname "$rel")" "$txn/backup/$(dirname "$rel")"
	if [[ -e $target ]]; then
		cp -p "$target" "$txn/backup/$rel"
		: > "$txn/existed/$rel"
	fi
	printf '%s\n' "$rel" >> "$txn/touched"
	tmp_target=$target.vitte-tmp.$$
	[[ ! -e $tmp_target ]] || vitte_die "temporary destination already exists: $tmp_target"
	cp -p "$staged" "$tmp_target"
	mv -f "$tmp_target" "$target"
}
while IFS=$'\t' read -r rel _sha; do
	[[ -n $rel ]] || continue
	install_one "$rel"
done < <(vitte_manifest_entries "$staged_manifest")
install_one share/vitte/install-manifest.json
if ! "$verify" --prefix "$prefix"; then vitte_die 'live verification failed; restoring previous files'; fi
if ((old_present)); then
	while IFS=$'\t' read -r rel expected; do
		[[ -n $rel ]] || continue
		new_owned=0
		while IFS=$'\t' read -r newer _ignored; do [[ $newer == "$rel" ]] && new_owned=1; done < <(vitte_manifest_entries "$staged_manifest")
		if (( ! new_owned )) && [[ -f $prefix/$rel && ! -L $prefix/$rel ]]; then
			actual=$(vitte_checksum "$prefix/$rel")
			if [[ $actual == "$expected" ]]; then
				mkdir -p "$txn/existed/$(dirname "$rel")" "$txn/backup/$(dirname "$rel")"
				cp -p "$prefix/$rel" "$txn/backup/$rel"
				: > "$txn/existed/$rel"
				printf '%s\n' "$rel" >> "$txn/touched"
				rm -f "$prefix/$rel"
			else
				vitte_warn "preserving modified obsolete file: $rel"
			fi
		fi
	done < <(vitte_manifest_entries "$manifest")
fi
if ! "$verify" --prefix "$prefix"; then vitte_die 'post-update verification failed; restoring previous files'; fi
committed=1
vitte_info "deployed Vitte files to $prefix and verified the live installation"
