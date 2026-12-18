#!/usr/bin/env bash
# Reusable checksum verification for manifest-owned prefix files.
vitte_verify_manifest_files() {
	local prefix=$1 manifest=$2 relative expected file actual
	vitte_manifest_product "$manifest" || return 1
	while IFS=$'\t' read -r relative expected; do
		[[ -n $relative ]] || continue
		vitte_safe_relative_path "$relative" || return 1
		file=$prefix/$relative
		vitte_path_has_symlink "$file" && return 1
		[[ -f $file && ! -L $file ]] || return 1
		actual=$(vitte_checksum "$file") || return 1
		[[ $actual == "$expected" ]] || return 1
	done < <(vitte_manifest_entries "$manifest")
}
