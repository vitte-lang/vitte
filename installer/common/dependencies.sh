#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -euo pipefail

here=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
root=$(CDPATH='' cd -- "$here/../.." && pwd -P)
source "$here/lib.sh"
source "$here/detection/host.sh"

mode=check prefix=${HOME:-/tmp}/.local yes=0 dry_run=0 offline=0 record_file=
usage() {
	cat <<'EOF'
Usage: dependencies.sh [--check|--install] [--prefix DIR] [--yes]
                       [--dry-run] [--offline] [--record FILE] [--help]

Checks for LLVM 23.1.8 or newer and the native C build tools required by Vitte.
LLVM is selected from local llvm-config/CMake installations; the helper does
not download LLVM. Package-manager installation is used only when requested.
EOF
}
while (($#)); do
	case $1 in
		--check) mode=check; shift ;;
		--install) mode=install; shift ;;
		--prefix) (($# >= 2)) || vitte_die '--prefix needs a directory'; prefix=$2; shift 2 ;;
		--yes) yes=1; shift ;;
		--dry-run) dry_run=1; shift ;;
		--offline) offline=1; shift ;;
		--record) (($# >= 2)) || vitte_die '--record needs a file'; record_file=$2; shift 2 ;;
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$(vitte_version "$root")"; exit 0 ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

if ((yes)); then export VITTE_YES=1; fi
vitte_detect_host
case $VITTE_OS in
	Darwin)
		[[ $VITTE_ARCH == arm64 || $VITTE_ARCH == x86_64 ]] || vitte_die "unsupported macOS architecture: $VITTE_ARCH"
		command -v xcode-select >/dev/null 2>&1 && xcode-select -p >/dev/null 2>&1 ||
			vitte_die 'Xcode Command Line Tools are missing; run xcode-select --install'
		required=(make clang as python3)
		;;
	Linux)
		case $VITTE_ARCH in x86_64|aarch64|riscv64) ;; *) vitte_die "unsupported Linux architecture: $VITTE_ARCH" ;; esac
		case $VITTE_LIBC in glibc|musl) ;; *) vitte_die 'could not identify glibc or musl' ;; esac
		required=(make cc as ld python3)
		;;
	*) vitte_die "native Vitte installs are supported only on Linux and macOS (found $VITTE_OS)" ;;
esac

toolchain_error() {
	local selected=$1
	if [[ -z $selected ]]; then
		printf 'no compatible llvm-config was found (Vitte requires LLVM >= 23.1.8)\n' >&2
		return 1
	fi
	python3 "$root/scripts/llvm_toolchain.py" --llvm-config "$selected" \
		--minimum 23.1.8 --link-mode shared >/dev/null 2>&1
}

select_llvm() {
	python3 "$root/scripts/llvm_toolchain.py" --select \
		--llvm-config "${LLVM_CONFIG:-}" --minimum 23.1.8 2>/dev/null || true
}

install_package_set() {
	local -a packages=() command_line=()
	case $VITTE_OS:$VITTE_MANAGER in
		Darwin:brew)
			packages=(llvm)
			command_line=(brew install "${packages[@]}")
			;;
		Linux:apt)
			packages=(build-essential binutils make python3 llvm-23 llvm-23-dev clang-23 lld-23)
			command_line=(apt-get install -y "${packages[@]}")
			;;
		Linux:dnf|Linux:yum)
			packages=(gcc make binutils python3 llvm-devel clang lld)
			command_line=($VITTE_MANAGER install -y "${packages[@]}")
			;;
		Linux:pacman)
			packages=(base-devel llvm clang lld python)
			command_line=(pacman -S --needed --noconfirm "${packages[@]}")
			;;
		Linux:zypper)
			packages=(gcc make binutils python3 llvm-devel clang lld)
			command_line=(zypper --non-interactive install "${packages[@]}")
			;;
		Linux:apk)
			packages=(build-base llvm-dev clang lld python3)
			command_line=(apk add --no-interactive "${packages[@]}")
			;;
		Linux:portage)
			packages=(sys-devel/gcc sys-devel/binutils dev-build/make dev-lang/python sys-devel/llvm sys-devel/clang sys-devel/lld)
			command_line=(emerge --ask=n --quiet "${packages[@]}")
			;;
		Linux:xbps)
			packages=(base-devel gcc binutils make python3 llvm llvm-devel clang lld)
			command_line=(xbps-install -Syu "${packages[@]}")
			;;
		Linux:nix)
			packages=(nixpkgs#gcc nixpkgs#binutils nixpkgs#gnumake nixpkgs#python3 nixpkgs#llvmPackages_23.llvm nixpkgs#clang nixpkgs#lld)
			command_line=(nix profile install --extra-experimental-features 'nix-command flakes' "${packages[@]}")
			;;
		Linux:eopkg)
			packages=(system.devel llvm-devel llvm clang lld python3)
			command_line=(eopkg install -y "${packages[@]}")
			;;
		Linux:slackpkg)
			packages=(gcc gcc-g++ make binutils python3 llvm clang lld)
			command_line=(slackpkg -dialog=off -batch=on -default_answer=y install "${packages[@]}")
			;;
		*) vitte_die "no LLVM package installation mapping for $VITTE_OS/$VITTE_MANAGER; install LLVM 23.1.8+ and set LLVM_CONFIG" ;;
	esac
	if ((dry_run)); then
		printf '[vitte-installer] would run:'
		printf ' %q' "${command_line[@]}"
		printf '\n'
		return 0
	fi
	vitte_confirm "Install LLVM 23 and native build tools using $VITTE_MANAGER?" ||
		vitte_die 'dependency installation cancelled'
	if [[ $VITTE_OS == Linux && $VITTE_MANAGER == apt ]]; then
		local -a privilege=()
		if [[ $(id -u) -ne 0 ]]; then
			command -v sudo >/dev/null 2>&1 || vitte_die 'sudo is required to configure apt.llvm.org'
			privilege=(sudo)
			[[ ${VITTE_YES:-0} != 1 ]] || privilege+=( -n )
		fi
		"${privilege[@]}" apt-get update
		"${privilege[@]}" apt-get install -y --no-install-recommends ca-certificates curl gnupg
		"${privilege[@]}" python3 "$root/installer/linux/add-llvm-apt-repository.py"
	fi
	if [[ $VITTE_OS == Linux && $(id -u) -ne 0 ]]; then
		command -v sudo >/dev/null 2>&1 || vitte_die 'sudo is required to install system packages'
		if [[ ${VITTE_YES:-0} == 1 ]]; then sudo -n "${command_line[@]}"; else sudo "${command_line[@]}"; fi
	else
		"${command_line[@]}"
	fi
	if [[ -n $record_file ]]; then
		for package in "${packages[@]}"; do printf '%s\t%s\n' "$package" "$VITTE_MANAGER" >> "$record_file"; done
	fi
}

missing=()
for tool in "${required[@]}"; do command -v "$tool" >/dev/null 2>&1 || missing+=("$tool"); done
llvm_config=$(select_llvm)
llvm_valid=0
if [[ -n $llvm_config ]] && toolchain_error "$llvm_config"; then llvm_valid=1; fi

if [[ $mode == check ]]; then
	((${#missing[@]} == 0)) || vitte_die "missing native build tools: ${missing[*]}"
	((llvm_valid)) || vitte_die 'LLVM 23.1.8+ with Core, Analysis, Passes, BitWriter and the host target is required; set LLVM_CONFIG to select it (ORC LLJIT is optional)'
	vitte_info "dependencies available: ${required[*]}, LLVM $($llvm_config --version) at $llvm_config"
	exit 0
fi

if ((!llvm_valid || ${#missing[@]})); then
	if ((offline)); then
		vitte_die 'offline install needs LLVM 23.1.8+ and all native build tools already installed'
	fi
	install_package_set
	llvm_config=$(select_llvm)
	llvm_valid=0
	if [[ -n $llvm_config ]] && toolchain_error "$llvm_config"; then llvm_valid=1; fi
	missing=()
	for tool in "${required[@]}"; do command -v "$tool" >/dev/null 2>&1 || missing+=("$tool"); done
	((${#missing[@]} == 0)) || vitte_die "required build tools remain unavailable: ${missing[*]}"
	((llvm_valid)) || vitte_die 'package setup did not provide compatible LLVM 23.1.8+; install a compatible toolchain and set LLVM_CONFIG'
fi

((dry_run)) && { vitte_info 'dry run complete; no files or packages were changed'; exit 0; }
vitte_info "native dependencies are ready: LLVM $($llvm_config --version) ($llvm_config)"
