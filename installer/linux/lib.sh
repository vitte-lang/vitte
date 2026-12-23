#!/usr/bin/env bash

if ! declare -F vitte_info >/dev/null 2>&1; then
	common_dir=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../common" && pwd -P)
	source "$common_dir/lib.sh"
fi

vitte_linux_os_release_value() {
	local file=$1 wanted=$2 key value
	while IFS='=' read -r key value; do
		[[ $key == "$wanted" ]] || continue
		value=${value%$'\r'}
		if [[ $value == '"'*'"' ]]; then
			value=${value:1:${#value}-2}
		elif [[ $value == "'"*"'" ]]; then
			value=${value:1:${#value}-2}
		fi
		value=${value//\\"/"}
		value=${value//\\\\/\\}
		printf '%s\n' "$value"
		return 0
	done < "$file"
	return 1
}

vitte_linux_has_command() {
	local command_name=$1
	if [[ -n ${VITTE_LINUX_COMMAND_DIR:-} ]]; then
		[[ -x $VITTE_LINUX_COMMAND_DIR/$command_name ]]
	else
		command -v "$command_name" >/dev/null 2>&1
	fi
}

vitte_linux_manager_for_id() {
	local id=$1 id_like=$2 token
	case $id in
		debian|ubuntu|linuxmint|mint|zorin|pop|pop_os|kali|elementary|raspbian)
			vitte_linux_has_command apt-get && { printf 'apt\n'; return 0; }
			;;
		fedora)
			if vitte_linux_has_command dnf; then printf 'dnf\n'; return 0; fi
			if vitte_linux_has_command yum; then printf 'yum\n'; return 0; fi
			;;
		rhel|redhat|redhatenterpriseserver|centos|rocky|rockylinux|almalinux|ol|oraclelinux|amzn)
			if vitte_linux_has_command dnf; then printf 'dnf\n'; return 0; fi
			if vitte_linux_has_command yum; then printf 'yum\n'; return 0; fi
			;;
		arch|archarm|archlinuxarm|manjaro|endeavouros|endeavour)
			vitte_linux_has_command pacman && { printf 'pacman\n'; return 0; }
			;;
		opensuse*|suse|sles)
			vitte_linux_has_command zypper && { printf 'zypper\n'; return 0; }
			;;
		alpine)
			vitte_linux_has_command apk && { printf 'apk\n'; return 0; }
			;;
		gentoo|calculate|funtoo)
			vitte_linux_has_command emerge && { printf 'portage\n'; return 0; }
			;;
		void|voidlinux)
			vitte_linux_has_command xbps-install && { printf 'xbps\n'; return 0; }
			;;
		nixos)
			vitte_linux_has_command nix && { printf 'nix\n'; return 0; }
			;;
		solus)
			vitte_linux_has_command eopkg && { printf 'eopkg\n'; return 0; }
			;;
		slackware|slackware64)
			vitte_linux_has_command slackpkg && { printf 'slackpkg\n'; return 0; }
			;;
	esac
	for token in $id_like; do
		case $token in
			debian|ubuntu) vitte_linux_has_command apt-get && { printf 'apt\n'; return 0; } ;;
			fedora) if vitte_linux_has_command dnf; then printf 'dnf\n'; return 0; elif vitte_linux_has_command yum; then printf 'yum\n'; return 0; fi ;;
			rhel|centos) if vitte_linux_has_command dnf; then printf 'dnf\n'; return 0; elif vitte_linux_has_command yum; then printf 'yum\n'; return 0; fi ;;
		arch|archlinux|archarm) vitte_linux_has_command pacman && { printf 'pacman\n'; return 0; } ;;
		suse) vitte_linux_has_command zypper && { printf 'zypper\n'; return 0; } ;;
		alpine) vitte_linux_has_command apk && { printf 'apk\n'; return 0; } ;;
		gentoo) vitte_linux_has_command emerge && { printf 'portage\n'; return 0; } ;;
		void) vitte_linux_has_command xbps-install && { printf 'xbps\n'; return 0; } ;;
		nixos) vitte_linux_has_command nix && { printf 'nix\n'; return 0; } ;;
		solus) vitte_linux_has_command eopkg && { printf 'eopkg\n'; return 0; } ;;
		slackware) vitte_linux_has_command slackpkg && { printf 'slackpkg\n'; return 0; } ;;
		esac
	done
	for token in apt-get dnf yum pacman zypper apk emerge xbps-install nix eopkg slackpkg; do
		if vitte_linux_has_command "$token"; then
			case $token in
				apt-get) printf 'apt\n' ;;
			emerge) printf 'portage\n' ;;
			xbps-install) printf 'xbps\n' ;;
			*) printf '%s\n' "$token" ;;
			esac
			return 0
		fi
	done
	return 1
}

vitte_linux_detect_libc() {
	local ldd_output
	if command -v getconf >/dev/null 2>&1 && getconf GNU_LIBC_VERSION >/dev/null 2>&1; then
		printf 'glibc\n'
		return 0
	fi
	if command -v ldd >/dev/null 2>&1; then
		ldd_output=$(ldd --version 2>&1 || true)
		if [[ ${ldd_output,,} == *musl* ]]; then
			printf 'musl\n'
			return 0
		fi
		if [[ ${ldd_output,,} == *glibc* || ${ldd_output,,} == *'gnu libc'* || ${ldd_output,,} == *'gnu c library'* ]]; then
			printf 'glibc\n'
			return 0
		fi
	fi
	if compgen -G '/lib/ld-musl-*.so.1' >/dev/null || compgen -G '/usr/lib/ld-musl-*.so.1' >/dev/null; then
		printf 'musl\n'
		return 0
	fi
	if compgen -G '/lib/ld-linux*.so.*' >/dev/null || compgen -G '/lib64/ld-linux*.so.*' >/dev/null; then
		printf 'glibc\n'
		return 0
	fi
	printf 'unknown\n'
}

vitte_linux_detect_host() {
	local release=${1:-/etc/os-release} machine=${2:-$(uname -m)}
	[[ -r $release ]] || vitte_die "cannot read distribution metadata: $release"
	VITTE_OS=Linux
	VITTE_DISTRO=$(vitte_linux_os_release_value "$release" ID | tr '[:upper:]' '[:lower:]')
	VITTE_DISTRO_LIKE=$(vitte_linux_os_release_value "$release" ID_LIKE || true)
	VITTE_DISTRO_VERSION=$(vitte_linux_os_release_value "$release" VERSION_ID || printf unknown)
	VITTE_DISTRO_NAME=$(vitte_linux_os_release_value "$release" PRETTY_NAME || printf '%s' "$VITTE_DISTRO")
	[[ -n $VITTE_DISTRO ]] || vitte_die "distribution metadata has no ID: $release"
	case $machine in
		x86_64|amd64) VITTE_ARCH=x86_64 ;;
		aarch64|arm64) VITTE_ARCH=aarch64 ;;
		riscv64) VITTE_ARCH=riscv64 ;;
		*) VITTE_ARCH=$machine ;;
	esac
	VITTE_LIBC=$(vitte_linux_detect_libc)
	VITTE_MANAGER=$(vitte_linux_manager_for_id "$VITTE_DISTRO" "$VITTE_DISTRO_LIKE" || true)
	VITTE_QBE_TARGET=
	case $VITTE_ARCH in
		x86_64) VITTE_QBE_TARGET=amd64_sysv ;;
		aarch64) VITTE_QBE_TARGET=arm64 ;;
		riscv64) VITTE_QBE_TARGET=rv64 ;;
	esac
}

vitte_linux_activate_nix_profile() {
	local nix_path
	for nix_path in "${HOME:-}/.nix-profile/bin" "${HOME:-}/.local/state/nix/profile/bin" /nix/var/nix/profiles/default/bin; do
		[[ -d $nix_path ]] && PATH=$nix_path:$PATH
	done
	export PATH
}

vitte_linux_supported_arch() {
	case $VITTE_ARCH in x86_64|aarch64|riscv64) return 0 ;; *) return 1 ;; esac
}

vitte_linux_package_list() {
	case $1 in
		apt) VITTE_LINUX_PACKAGES=(build-essential binutils make python3 ca-certificates curl xz-utils tar coreutils grep sed findutils gawk) ;;
		dnf|yum) VITTE_LINUX_PACKAGES=(gcc make binutils python3 ca-certificates curl xz tar coreutils grep sed findutils gawk) ;;
		pacman) VITTE_LINUX_PACKAGES=(base-devel binutils python ca-certificates curl xz tar coreutils grep sed findutils gawk) ;;
		zypper) VITTE_LINUX_PACKAGES=(gcc make binutils python3 ca-certificates curl xz tar coreutils grep sed findutils gawk) ;;
		apk) VITTE_LINUX_PACKAGES=(build-base binutils make python3 ca-certificates curl xz tar coreutils grep sed findutils gawk) ;;
		portage) VITTE_LINUX_PACKAGES=(sys-devel/gcc sys-devel/binutils dev-build/make dev-lang/python net-misc/curl app-arch/xz-utils app-arch/tar sys-apps/coreutils sys-apps/grep sys-apps/sed sys-apps/findutils sys-apps/gawk) ;;
		xbps) VITTE_LINUX_PACKAGES=(base-devel gcc binutils make python3 curl xz tar coreutils grep sed findutils gawk) ;;
		nix) VITTE_LINUX_PACKAGES=(nixpkgs#gcc nixpkgs#gnumake nixpkgs#binutils nixpkgs#python3 nixpkgs#curl nixpkgs#xz nixpkgs#gnutar nixpkgs#coreutils nixpkgs#gnugrep nixpkgs#gnused nixpkgs#findutils nixpkgs#gawk) ;;
		eopkg) VITTE_LINUX_PACKAGES=(binutils python3 curl xz tar coreutils grep sed findutils gawk) ;;
		slackpkg) VITTE_LINUX_PACKAGES=(gcc gcc-g++ make binutils python3 curl xz tar ca-certificates coreutils grep sed findutils gawk) ;;
		*) return 1 ;;
	esac
}

vitte_linux_qbe_package() {
	case $1 in
		portage) printf 'sys-devel/qbe\n' ;;
		nix) printf 'nixpkgs#qbe\n' ;;
		apt|dnf|yum|pacman|zypper|apk|xbps|eopkg|slackpkg) printf 'qbe\n' ;;
		*) return 1 ;;
	esac
}

vitte_linux_command_path() {
	local command_name=$1 path
	path=$(command -v "$command_name" 2>/dev/null || true)
	[[ -n $path ]] || return 1
	case $path in /*) printf '%s\n' "$path" ;; *) printf '%s/%s\n' "$PWD" "$path" ;; esac
}

vitte_linux_qbe_check() {
	local qbe=$1 work=${2:-${TMPDIR:-/tmp}} check_dir
	check_dir=$(mktemp -d "$work/vitte-qbe-check.XXXXXX") || return 1
	cat > "$check_dir/qbe.ssa" <<'EOF'
export function w $main() {
@start
	ret 0
}
EOF
	if "$qbe" -t "$VITTE_QBE_TARGET" -o "$check_dir/qbe.s" "$check_dir/qbe.ssa" >/dev/null 2>&1 && [[ -s $check_dir/qbe.s ]]; then
		rm -rf -- "$check_dir"
		return 0
	fi
	rm -rf -- "$check_dir"
	return 1
}

vitte_linux_report_platform() {
	vitte_info "Linux distribution: $VITTE_DISTRO_NAME (id=$VITTE_DISTRO, version=$VITTE_DISTRO_VERSION)"
	vitte_info "package manager: ${VITTE_MANAGER:-unsupported}; architecture: $VITTE_ARCH; libc: $VITTE_LIBC; QBE target: ${VITTE_QBE_TARGET:-unsupported}"
}
