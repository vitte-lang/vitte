#!/usr/bin/env bash
set -euo pipefail

here=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
root=$(CDPATH= cd -- "$here/../.." && pwd -P)
source "$here/../common/lib.sh"
source "$here/lib.sh"

mode=check prefix=${HOME:-/tmp}/.local yes=0 dry_run=0 offline=0 record_file= qbe_output=
usage() {
	cat <<'EOF'
Usage: dependencies.sh [--check|--install] [--prefix DIR] [--yes]
                       [--dry-run] [--offline] [--record FILE]
                       [--qbe-output FILE] [--help|--version]

Supports APT, DNF, YUM, Pacman, Zypper, APK, Portage, XBPS, Nix, Eopkg and
Slackpkg. QBE is accepted only when it can emit the host target. Otherwise the
SHA-256-pinned upstream QBE source archive is built into PREFIX/libexec/vitte.
System packages are never removed by the Vitte uninstaller.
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
		--qbe-output) (($# >= 2)) || vitte_die '--qbe-output needs a file'; qbe_output=$2; shift 2 ;;
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$(vitte_version "$root")"; exit 0 ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done

if ((yes)); then export VITTE_YES=1; fi

[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || vitte_die 'prefix must be absolute, non-root and contain no parent traversal'
prefix=${prefix%/}
vitte_linux_detect_host
vitte_linux_report_platform
vitte_linux_supported_arch || vitte_die "QBE does not support Linux architecture '$VITTE_ARCH'; supported native targets are x86_64, aarch64 and riscv64"
case $VITTE_LIBC in glibc|musl) ;; *) vitte_die 'could not identify glibc or musl; refusing to claim native Linux compatibility' ;; esac
[[ -n $VITTE_MANAGER ]] || vitte_die "no supported package manager found for $VITTE_DISTRO (ID_LIKE='$VITTE_DISTRO_LIKE')"

if [[ $VITTE_MANAGER == nix ]]; then
	vitte_linux_activate_nix_profile
fi

vitte_linux_package_list "$VITTE_MANAGER" || vitte_die "no dependency mapping for package manager $VITTE_MANAGER"
required=(make cc as ld curl tar xz awk find grep sed tee sort df head tail wc python3)
missing_tools=()
for tool in "${required[@]}"; do command -v "$tool" >/dev/null 2>&1 || missing_tools+=("$tool"); done
if ! command -v sha256sum >/dev/null 2>&1 && ! command -v shasum >/dev/null 2>&1; then missing_tools+=(sha256sum); fi

qbe_version=$(sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/../common/qbe.json")
qbe_url=$(sed -n 's/^[[:space:]]*"url":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/../common/qbe.json")
qbe_sha=$(sed -n 's/^[[:space:]]*"sha256":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/../common/qbe.json")
[[ $qbe_version =~ ^[0-9]+\.[0-9]+$ && $qbe_sha =~ ^[a-f0-9]{64}$ && $qbe_url == https://* ]] || vitte_die 'invalid pinned QBE metadata in common/qbe.json'

qbe_path=${QBE:-}
if [[ -z $qbe_path ]]; then
	if [[ -x $prefix/libexec/vitte/qbe ]] && vitte_linux_qbe_check "$prefix/libexec/vitte/qbe" "${TMPDIR:-/tmp}"; then
		qbe_path=$prefix/libexec/vitte/qbe
	elif command -v qbe >/dev/null 2>&1; then
		qbe_path=$(command -v qbe)
	fi
fi
qbe_valid=0
if [[ -n $qbe_path ]] && command -v "$qbe_path" >/dev/null 2>&1 || [[ -n $qbe_path && -x $qbe_path ]]; then
	vitte_linux_qbe_check "$qbe_path" "${TMPDIR:-/tmp}" && qbe_valid=1 || true
fi

if [[ $mode == check ]]; then
	((${#missing_tools[@]} == 0)) || vitte_die "missing native build tools: ${missing_tools[*]}"
	((qbe_valid)) || vitte_die "QBE is missing or cannot emit target $VITTE_QBE_TARGET; run installer/linux/dependencies.sh --install"
	vitte_info "dependencies available: ${required[*]}, SHA-256, QBE target $VITTE_QBE_TARGET"
	exit 0
fi

if ((offline)); then
	other_missing=()
	for tool in "${missing_tools[@]}"; do other_missing+=("$tool"); done
	((${#other_missing[@]} == 0)) || vitte_die "offline mode cannot install missing system packages: ${other_missing[*]}"
	if ((!qbe_valid)); then
		archive=${QBE_ARCHIVE:-$root/installer/cache/qbe-$qbe_version.tar.xz}
		[[ -f $archive ]] || vitte_die "offline QBE archive not found: $archive"
	fi
fi

install_packages() {
	local -a command_line=() update_line=()
	case $VITTE_MANAGER in
		apt)
			command_line=(apt-get install -y "${VITTE_LINUX_PACKAGES[@]}")
			update_line=(apt-get update)
			;;
		dnf) command_line=(dnf install -y "${VITTE_LINUX_PACKAGES[@]}") ;;
		yum) command_line=(yum install -y "${VITTE_LINUX_PACKAGES[@]}") ;;
		pacman) command_line=(pacman -Syu --needed --noconfirm "${VITTE_LINUX_PACKAGES[@]}") ;;
		zypper) command_line=(zypper --non-interactive install "${VITTE_LINUX_PACKAGES[@]}"); update_line=(zypper --non-interactive refresh) ;;
		apk) command_line=(apk add --no-interactive "${VITTE_LINUX_PACKAGES[@]}"); update_line=(apk update) ;;
		portage) command_line=(emerge --ask=n --quiet "${VITTE_LINUX_PACKAGES[@]}"); update_line=(emerge --sync) ;;
		xbps) command_line=(xbps-install -Syu "${VITTE_LINUX_PACKAGES[@]}") ;;
		nix)
			command_line=(nix profile install --extra-experimental-features 'nix-command flakes' "${VITTE_LINUX_PACKAGES[@]}")
			;;
		eopkg)
			command_line=(eopkg install -y -c system.devel "${VITTE_LINUX_PACKAGES[@]}" ca-certs)
			update_line=(eopkg update-repo)
			;;
		slackpkg)
			command_line=(slackpkg -dialog=off -batch=on -default_answer=y install "${VITTE_LINUX_PACKAGES[@]}")
			;;
		*) vitte_die "unsupported package manager: $VITTE_MANAGER" ;;
	esac
	if ((dry_run)); then
		if ((${#update_line[@]})); then printf '[vitte-installer] would run:'; printf ' %q' "${update_line[@]}"; printf '\n'; fi
		printf '[vitte-installer] would run:'; printf ' %q' "${command_line[@]}"; printf '\n'
		return 0
	fi
	if [[ $VITTE_MANAGER == pacman ]]; then
		vitte_warn 'Pacman dependency installation runs a full -Syu update to avoid unsupported partial upgrades.'
	elif [[ $VITTE_MANAGER == xbps ]]; then
		vitte_warn 'XBPS dependency installation runs a full -Syu update to keep the rolling system consistent.'
	fi
	vitte_confirm "Install compiler and build dependencies for $VITTE_DISTRO?" || vitte_die 'dependency installation cancelled'
	if [[ $VITTE_MANAGER == slackpkg ]]; then
		vitte_admin slackpkg -dialog=off -batch=on -default_answer=y update gpg
		vitte_admin slackpkg -dialog=off -batch=on -default_answer=y update
	elif ((${#update_line[@]})); then
		vitte_admin "${update_line[@]}"
	fi
	if [[ $VITTE_MANAGER == nix ]]; then
		if ! "${command_line[@]}"; then
			local -a nix_env_packages=()
			for nix_ref in "${VITTE_LINUX_PACKAGES[@]}"; do nix_env_packages+=("nixpkgs.${nix_ref#nixpkgs#}"); done
			nix-env -iA "${nix_env_packages[@]}"
		fi
	else
		vitte_admin "${command_line[@]}"
	fi
	if [[ -n $record_file ]]; then
		if [[ $VITTE_MANAGER == eopkg ]]; then
			printf 'system.devel\teopkg\n'
			for package in "${VITTE_LINUX_PACKAGES[@]}" ca-certs; do printf '%s\teopkg\n' "$package"; done
		elif [[ $VITTE_MANAGER == nix ]]; then
			for package in "${VITTE_LINUX_PACKAGES[@]}"; do printf '%s\tnix\n' "$package"; done
		else
			for package in "${VITTE_LINUX_PACKAGES[@]}"; do printf '%s\t%s\n' "$package" "$VITTE_MANAGER"; done
		fi >> "$record_file"
	fi
}

install_qbe_package() {
	local package=${1:-} update_mode=0
	local -a command_line=() update_line=()
	[[ -n $package ]] || package=$(vitte_linux_qbe_package "$VITTE_MANAGER") || return 1
	case $VITTE_MANAGER in
		apt) command_line=(apt-get install -y "$package"); update_line=(apt-get update) ;;
		dnf) command_line=(dnf install -y "$package") ;;
		yum) command_line=(yum install -y "$package") ;;
		pacman) command_line=(pacman -Syu --needed --noconfirm "$package") ;;
		zypper) command_line=(zypper --non-interactive install "$package"); update_line=(zypper --non-interactive refresh) ;;
		apk) command_line=(apk add --no-interactive "$package"); update_line=(apk update) ;;
		portage) command_line=(emerge --ask=n --quiet "$package"); update_line=(emerge --sync) ;;
		xbps) command_line=(xbps-install -Syu "$package") ;;
		nix) command_line=(nix profile install --extra-experimental-features 'nix-command flakes' "$package") ;;
		eopkg) command_line=(eopkg install -y "$package"); update_line=(eopkg update-repo) ;;
		slackpkg) command_line=(slackpkg -dialog=off -batch=on -default_answer=y install "$package"); update_mode=1 ;;
		*) return 1 ;;
	esac
	if [[ $VITTE_MANAGER == pacman ]]; then
		vitte_warn 'Pacman QBE installation runs a full -Syu update to avoid unsupported partial upgrades.'
	elif [[ $VITTE_MANAGER == xbps ]]; then
		vitte_warn 'XBPS QBE installation runs a full -Syu update to keep the rolling system consistent.'
	fi
	vitte_confirm "Try the $VITTE_MANAGER repository package '$package' for QBE?" || vitte_die 'QBE package installation cancelled'
	if [[ $VITTE_MANAGER == slackpkg ]]; then
		vitte_admin slackpkg -dialog=off -batch=on -default_answer=y update gpg || return 1
		vitte_admin slackpkg -dialog=off -batch=on -default_answer=y update || return 1
	elif ((${#update_line[@]})); then
		if [[ $VITTE_MANAGER == nix ]]; then "${update_line[@]}"; else vitte_admin "${update_line[@]}"; fi
	fi
	if [[ $VITTE_MANAGER == nix ]]; then
		if ! "${command_line[@]}"; then nix-env -iA nixpkgs.qbe; fi
	else
		vitte_admin "${command_line[@]}" || return 1
	fi
	if [[ -n $record_file ]]; then printf '%s\t%s\n' "$package" "$VITTE_MANAGER" >> "$record_file"; fi
}

if ((dry_run)); then
	if ((${#missing_tools[@]})); then install_packages; fi
	if ((!qbe_valid)); then
		package=$(vitte_linux_qbe_package "$VITTE_MANAGER" || printf unknown)
		vitte_info "would try repository QBE package '$package'; if unavailable or incompatible, build pinned QBE $qbe_version for $VITTE_QBE_TARGET into ${qbe_output:-$prefix/libexec/vitte/qbe}"
	fi
	vitte_info 'dry run complete; no files or packages were changed'
	exit 0
fi

if ((${#missing_tools[@]})) && ((!offline)); then install_packages; fi

# Nix profile commands add executables to the profile without changing this
# process's PATH. Add the conventional profile locations before rechecking.
if [[ $VITTE_MANAGER == nix ]]; then
	vitte_linux_activate_nix_profile
fi
missing_after=()
for tool in "${required[@]}"; do command -v "$tool" >/dev/null 2>&1 || missing_after+=("$tool"); done
if ! command -v sha256sum >/dev/null 2>&1 && ! command -v shasum >/dev/null 2>&1; then missing_after+=(sha256sum); fi
((${#missing_after[@]} == 0)) || vitte_die "required build tools remain unavailable after package setup: ${missing_after[*]}"

if ((!qbe_valid && !offline)); then
	qbe_package=$(vitte_linux_qbe_package "$VITTE_MANAGER")
	if install_qbe_package "$qbe_package"; then
		qbe_candidate=${QBE:-$(command -v qbe || true)}
		if [[ -n $qbe_candidate ]] && vitte_linux_qbe_check "$qbe_candidate" "${TMPDIR:-/tmp}"; then
			qbe_path=$qbe_candidate
			qbe_valid=1
		else
			vitte_warn "repository QBE package did not emit target $VITTE_QBE_TARGET; using the pinned source fallback"
		fi
	else
		vitte_warn "QBE package '$qbe_package' is unavailable or failed to install; using the pinned source fallback"
	fi
fi

if ((!qbe_valid)); then
	if ((!offline)); then
		archive=$(mktemp "${TMPDIR:-/tmp}/vitte-qbe-$qbe_version.XXXXXX.tar.xz")
		trap 'rm -f -- "${archive:-}"; [[ -z ${work:-} ]] || rm -rf -- "$work"' EXIT
		if command -v curl >/dev/null 2>&1; then
			curl --fail --location --proto '=https' --tlsv1.2 --output "$archive" "$qbe_url" || vitte_die 'unable to fetch QBE over HTTPS; check network and CA certificates'
		else
			wget --https-only -O "$archive" "$qbe_url" || vitte_die 'unable to fetch QBE over HTTPS; check network and CA certificates'
		fi
	else
		archive=${QBE_ARCHIVE:-$root/installer/cache/qbe-$qbe_version.tar.xz}
	fi
	actual=$(vitte_checksum "$archive") || vitte_die 'a SHA-256 tool (sha256sum or shasum) is required'
	[[ $actual == "$qbe_sha" ]] || vitte_die "QBE archive checksum mismatch: $actual"
	work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-qbe-build.XXXXXX")
	tar -xJf "$archive" -C "$work"
	qbe_source=$work/qbe-$qbe_version
	[[ -d $qbe_source ]] || vitte_die 'QBE archive has an unexpected layout'
	make -C "$qbe_source" CC="${CC:-cc}"
	qbe_path=${qbe_output:-$prefix/libexec/vitte/qbe}
	install_dir=$(dirname -- "$qbe_path")
	if [[ -e $qbe_path && -z $qbe_output ]]; then
		old_manifest=$(vitte_manifest_path "$prefix")
		owned=0
		if [[ -f $old_manifest ]]; then
			while IFS=$'\t' read -r old_path old_sha; do [[ $old_path == libexec/vitte/qbe ]] && owned=1; done < <(vitte_manifest_entries "$old_manifest")
		fi
		((owned)) || vitte_die "refusing to replace unowned file: $qbe_path"
	fi
	install -d "$install_dir"
	install -m 755 "$qbe_source/qbe" "$qbe_path"
	vitte_linux_qbe_check "$qbe_path" "$work" || vitte_die "built QBE cannot emit $VITTE_QBE_TARGET"
	[[ -z $record_file ]] || printf 'qbe-%s\tpinned-source\n' "$qbe_version" >> "$record_file"
fi

if ((dry_run)); then vitte_info 'dry run complete; no files or packages were changed'; exit 0; fi
vitte_info "native dependencies are ready for $VITTE_DISTRO_NAME on $VITTE_ARCH ($VITTE_LIBC)"
