#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

# Host detection shared by source-tree installers. Linux distro details remain
# in linux/lib.sh so package-manager policy has a single implementation.

vitte_detect_host() {
	VITTE_OS=$(uname -s)
	VITTE_ARCH=$(uname -m)
	VITTE_DISTRO=unknown
	VITTE_DISTRO_VERSION=unknown
	VITTE_MANAGER=none
	case $VITTE_OS in
	Darwin)
		VITTE_DISTRO=macos
		VITTE_DISTRO_VERSION=$(sw_vers -productVersion 2>/dev/null || printf unknown)
		case $VITTE_ARCH in arm64|aarch64) VITTE_ARCH=arm64 ;; x86_64|amd64) VITTE_ARCH=x86_64 ;; esac
		command -v brew >/dev/null 2>&1 && VITTE_MANAGER=brew
		;;
	Linux)
		local linux_installer_dir
		linux_installer_dir=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../linux" && pwd -P)
		source "$linux_installer_dir/lib.sh"
		vitte_linux_detect_host
		;;
	*) ;;
	esac
}

vitte_platform_label() {
	case ${VITTE_OS:-$(uname -s)} in
	Darwin) printf 'macOS' ;;
	Linux) printf 'Linux' ;;
	*) printf '%s' "${VITTE_OS:-$(uname -s)}" ;;
	esac
}
