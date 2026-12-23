#!/usr/bin/env bash
set -euo pipefail

here=$(CDPATH='' cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
root=$(CDPATH='' cd -- "$here/../.." && pwd -P)
# shellcheck source=lib.sh
source "$here/lib.sh"
if [[ $(uname -s) == Linux ]]; then
	exec "$root/installer/linux/dependencies.sh" "$@"
fi
qbe_version=$(sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/qbe.json")
qbe_url=$(sed -n 's/^[[:space:]]*"url":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/qbe.json")
qbe_sha=$(sed -n 's/^[[:space:]]*"sha256":[[:space:]]*"\([^"]*\)"[,]*$/\1/p' "$here/qbe.json")
[[ $qbe_version =~ ^[0-9]+\.[0-9]+$ && $qbe_sha =~ ^[a-f0-9]{64}$ && $qbe_url == https://* ]] || vitte_die 'invalid pinned QBE metadata in common/qbe.json'

mode=check
prefix=${HOME:-/tmp}/.local
yes=0 dry_run=0 offline=0
record_file=

usage() {
	cat <<'EOF'
Usage: dependencies.sh [--check|--install] [--prefix DIR] [--yes]
                       [--dry-run] [--offline] [--record FILE] [--help|--version]

Checks or installs only the native build tools used by Vitte: make, a C
compiler, assembler, linker and QBE. Installed dependencies are not owned by
Vitte and are never removed by its uninstaller. --prefix is used only when
building the pinned QBE fallback (default: ~/.local).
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

vitte_detect_host
case $VITTE_OS in
	Darwin)
		[[ $VITTE_ARCH == arm64 || $VITTE_ARCH == x86_64 ]] || vitte_die "unsupported macOS architecture: $VITTE_ARCH"
		if ! xcode-select -p >/dev/null 2>&1; then
			vitte_error 'Xcode Command Line Tools are missing. Run: xcode-select --install'
			exit 1
		fi
		required=(make clang as ld)
		;;
	Linux)
		case $VITTE_ARCH in x86_64|aarch64|riscv64) ;; *) vitte_die "unsupported Linux architecture: $VITTE_ARCH" ;; esac
		required=(make cc as ld)
		;;
	*) vitte_die "native Vitte installs are supported only on Linux and macOS (found $VITTE_OS)" ;;
esac

missing=()
for tool in "${required[@]}"; do command -v "$tool" >/dev/null 2>&1 || missing+=("$tool"); done
qbe_command=${QBE:-qbe}
if ! command -v "$qbe_command" >/dev/null 2>&1; then missing+=(qbe); fi

if [[ $mode == check ]]; then
	if ((${#missing[@]})); then
		vitte_error "missing dependencies: ${missing[*]}"
		vitte_info 'run the platform dependencies.sh --install, or install these tools with your package manager'
		exit 1
	fi
	vitte_info "dependencies available: make, $([[ $VITTE_OS == Darwin ]] && printf clang || printf cc), as, ld, qbe"
	exit 0
fi

if ((${#missing[@]})); then
	if ((offline)); then
		other_missing=()
		for tool in "${missing[@]}"; do [[ $tool == qbe ]] || other_missing+=("$tool"); done
		((${#other_missing[@]} == 0)) || vitte_die "offline mode cannot install missing system packages: ${other_missing[*]}"
		archive=${QBE_ARCHIVE:-$root/installer/cache/qbe-$qbe_version.tar.xz}
		[[ -f $archive ]] || vitte_die "offline QBE archive not found: $archive"
	fi
	if ! ((offline || dry_run)); then
		if ((yes)); then export VITTE_YES=1; fi
	fi
	if ((offline)); then :; else
	case $VITTE_OS:$VITTE_MANAGER in
		Darwin:brew)
			for tool in "${missing[@]}"; do
				case $tool in qbe) ;; *) vitte_die "missing $tool; install Xcode Command Line Tools first" ;; esac
			done
			brew_json=$(brew info --json=v2 qbe 2>/dev/null || true)
			if ! grep -Fq "\"stable\": \"$qbe_version\"" <<< "$brew_json" || ! grep -Fq "\"checksum\": \"$qbe_sha\"" <<< "$brew_json"; then
				vitte_info "Homebrew does not offer the pinned QBE $qbe_version archive; using the verified upstream source archive."
			else
				if ((dry_run)); then vitte_info 'would run: brew install qbe'; exit 0; fi
				vitte_confirm 'Install QBE with Homebrew?' || vitte_die 'dependency installation cancelled'
				brew install qbe
				[[ -z $record_file ]] || printf 'qbe\tbrew\n' >> "$record_file"
			fi
			;;
		Linux:*)
			packages=()
			need_build_tools=0
			for tool in "${missing[@]}"; do [[ $tool == qbe ]] || need_build_tools=1; done
			if ((need_build_tools)); then
				case $VITTE_MANAGER in
					apt-get) packages+=(build-essential binutils make) ;;
				dnf|yum) packages+=(gcc make binutils) ;;
				pacman) packages+=(base-devel) ;;
				zypper) packages+=(gcc make binutils) ;;
				apk) packages+=(build-base binutils) ;;
				*) vitte_die "no supported package manager found for $VITTE_DISTRO" ;;
				esac
			fi
			# Build QBE from the SHA-256-pinned official archive instead of taking
			# an unpinned distribution package or Git branch.
			if ((${#packages[@]})); then
				case $VITTE_MANAGER in
					apt-get) package_command=(apt-get install -y "${packages[@]}") ;;
					dnf) package_command=(dnf install -y "${packages[@]}") ;;
					yum) package_command=(yum install -y "${packages[@]}") ;;
					pacman) package_command=(pacman -S --needed --noconfirm "${packages[@]}") ;;
					zypper) package_command=(zypper --non-interactive install "${packages[@]}") ;;
					apk) package_command=(apk add "${packages[@]}") ;;
					*) vitte_die "unsupported package manager: $VITTE_MANAGER" ;;
				esac
				if ((dry_run)); then printf '[vitte-installer] would run:'; printf ' %q' "${package_command[@]}"; printf '\n'; exit 0; fi
				vitte_confirm "Install required packages: ${packages[*]}?" || vitte_die 'dependency installation cancelled'
				vitte_admin "${package_command[@]}"
				if [[ -n $record_file ]]; then
					for package in "${packages[@]}"; do printf '%s\t%s\n' "$package" "$VITTE_MANAGER" >> "$record_file"; done
				fi
			fi
			;;
		*) vitte_die "cannot install missing dependencies on $VITTE_OS without a supported package manager ($VITTE_MANAGER)" ;;
	esac
	fi
fi

qbe_command=${QBE:-qbe}
if ! command -v "$qbe_command" >/dev/null 2>&1; then
	if ((offline)); then
		archive=${QBE_ARCHIVE:-$root/installer/cache/qbe-$qbe_version.tar.xz}
		[[ -f $archive ]] || vitte_die "offline QBE archive not found: $archive"
	elif ((!offline)); then
		((dry_run)) && { vitte_info "would download, verify and build QBE $qbe_version into $prefix"; exit 0; }
		archive=$(mktemp "${TMPDIR:-/tmp}/vitte-qbe-$qbe_version.XXXXXX.tar.xz")
		trap 'rm -f "${archive:-}"; [[ -n ${work:-} ]] && rm -rf "$work"' EXIT
		if command -v curl >/dev/null 2>&1; then
				curl --fail --location --proto '=https' --tlsv1.2 --output "$archive" "$qbe_url" || vitte_die 'unable to fetch QBE over HTTPS; check network and CA certificates'
		elif command -v wget >/dev/null 2>&1; then
				wget --https-only -O "$archive" "$qbe_url" || vitte_die 'unable to fetch QBE over HTTPS; check network and CA certificates'
		else
			vitte_die 'curl or wget is required to fetch the pinned QBE source archive'
		fi
	fi
	if ((offline)); then trap '[[ -z ${work:-} ]] || rm -rf -- "$work"' EXIT; fi
	command -v tar >/dev/null 2>&1 || vitte_die 'tar is required to unpack the verified QBE source archive'
	actual=$(vitte_checksum "$archive") || vitte_die 'a SHA-256 tool (shasum or sha256sum) is required'
	[[ $actual == "$qbe_sha" ]] || vitte_die "QBE archive checksum mismatch: $actual"
	if ((dry_run)); then vitte_info "would build verified QBE $qbe_version into $prefix"; exit 0; fi
	vitte_confirm "Build and install verified QBE $qbe_version into $prefix/bin?" || vitte_die 'dependency installation cancelled'
	work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-qbe-build.XXXXXX")
	tar -xJf "$archive" -C "$work"
	qbe_source=$work/qbe-$qbe_version
	[[ -d $qbe_source ]] || vitte_die 'QBE archive has an unexpected layout'
	make -C "$qbe_source" CC="${CC:-cc}"
	install_command=(install -d "$prefix/bin")
	if ! vitte_path_writable "$prefix" && [[ $(id -u) -ne 0 ]]; then vitte_admin "${install_command[@]}"; else "${install_command[@]}"; fi
	if ! vitte_path_writable "$prefix" && [[ $(id -u) -ne 0 ]]; then vitte_admin install -m 755 "$qbe_source/qbe" "$prefix/bin/qbe"; else install -m 755 "$qbe_source/qbe" "$prefix/bin/qbe"; fi
	[[ -z $record_file ]] || printf 'qbe-%s\tpinned-source\n' "$qbe_version" >> "$record_file"
	qbe_command=$prefix/bin/qbe
fi

[[ -x $qbe_command ]] || command -v "$qbe_command" >/dev/null 2>&1 || vitte_die 'QBE is not executable after dependency setup'
vitte_info 'native build dependencies are ready'
