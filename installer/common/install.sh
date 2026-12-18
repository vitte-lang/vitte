#!/usr/bin/env bash
set -euo pipefail
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
root=$(CDPATH= cd -- "$here/../.." && pwd -P)
source "$here/lib.sh"
prefix=/usr/local choice=system
yes=0 dry=0 offline=0 no_deps=0 update=0 force=0 configure_path=0 skip_tests=0
usage() {
	cat <<'EOF'
Usage: install.sh [--help|--version] [--prefix DIR | --user | --system]
                  [--yes] [--dry-run] [--offline] [--no-deps]
                  [--update] [--force] [--configure-path] [--skip-tests] [--verbose]

Builds and tests Vitte, stages and verifies it, then deploys transactionally.
System install defaults to /usr/local; --user selects ~/.local. --update
requires a newer release; --force permits same-version or older replacement
of a manifest-tracked install. --configure-path adds a removable Vitte block
to the current user's shell profile on Linux.
--yes explicitly authorizes dependency installation; sudo is sudo -n in that mode.
--skip-tests skips the full project suite but still builds the tools and runs
the Core and standard-library smoke suites. Reserve it for packaging when
unrelated project suites are known to be incomplete.
EOF
}
while (($#)); do
	case $1 in
		--help|-h) usage; exit 0 ;;
		--version) printf 'vitte-installer %s\n' "$(vitte_version "$root")"; exit 0 ;;
		--prefix) (($# >= 2)) || vitte_die '--prefix needs a directory'; prefix=$2; choice=custom; shift 2 ;;
		--user) [[ $choice == system ]] || vitte_die 'choose only one prefix option'; prefix=${HOME:?HOME is not set}/.local; choice=user; shift ;;
		--system) [[ $choice == system ]] || vitte_die 'choose only one prefix option'; prefix=/usr/local; choice=system; shift ;;
		--yes) yes=1; shift ;;
		--dry-run) dry=1; shift ;;
		--offline) offline=1; shift ;;
		--no-deps) no_deps=1; shift ;;
		--update) update=1; shift ;;
		--force) force=1; shift ;;
		--configure-path) configure_path=1; shift ;;
		--skip-tests) skip_tests=1; shift ;;
		--verbose) set -x; shift ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done
if ((yes)); then export VITTE_YES=1; fi
[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || vitte_die 'prefix must be absolute, non-root and contain no parent traversal'
prefix=${prefix%/}
mkdir -p "$(dirname "$prefix")"
parent=$(CDPATH= cd -- "$(dirname "$prefix")" && pwd -P)
prefix=$parent/$(basename "$prefix")
[[ ! -L $prefix ]] || vitte_die "prefix is a symlink: $prefix"

vitte_detect_host
case $VITTE_OS in
	Darwin)
		config=$root/configs/macos.mk
		case $VITTE_ARCH in
			arm64) arch=aarch64 ;;
			x86_64) arch=x86_64 ;;
			*) vitte_die "unsupported macOS architecture: $VITTE_ARCH (expected arm64 or x86_64 from vitte_detect_host)" ;;
		esac
		;;
	Linux)
		config=$root/configs/linux.mk
		vitte_linux_supported_arch || vitte_die "QBE does not support Linux architecture '$VITTE_ARCH'; supported native targets are x86_64, aarch64 and riscv64"
		case $VITTE_LIBC in glibc|musl) ;; *) vitte_die 'could not identify glibc or musl; refusing to claim native Linux compatibility' ;; esac
		arch=$VITTE_ARCH
		;;
	*) vitte_die "native install supports Linux and macOS only (found $VITTE_OS)" ;;
esac
if ((configure_path)) && [[ $VITTE_OS != Linux ]]; then vitte_die '--configure-path is currently supported only on Linux'; fi
path_profile= path_shell=
path_profile_created=0
path_configured=$configure_path old_path_profile= old_path_shell= old_path_created=0 old_path_config_trusted=0
if ((configure_path)); then
	path_shell=${SHELL##*/}
	case $path_shell in
		zsh) path_profile=${ZDOTDIR:-${HOME:?HOME is not set}}/.zprofile ;;
		fish) path_profile=${XDG_CONFIG_HOME:-${HOME:?HOME is not set}/.config}/fish/conf.d/vitte-path.fish ;;
		bash|sh|'')
			path_shell=${path_shell:-bash}
			if [[ -f ${HOME:?HOME is not set}/.bash_profile ]]; then path_profile=$HOME/.bash_profile
			elif [[ -f $HOME/.bash_login ]]; then path_profile=$HOME/.bash_login
			else path_profile=$HOME/.profile; fi
			;;
		*) vitte_die "--configure-path does not know how to update shell '$path_shell'" ;;
	esac
	[[ -e $path_profile ]] || path_profile_created=1
fi
tmp_root=/tmp
[[ -z ${TMPDIR:-} ]] || tmp_root=$TMPDIR
record=$tmp_root/vitte-dependencies-$$.txt
installed_manifest=$(vitte_manifest_path "$prefix")
if [[ -f $installed_manifest ]]; then
	vitte_manifest_product "$installed_manifest" || vitte_die 'existing install manifest is invalid'
	old=$(vitte_manifest_version "$installed_manifest") new=$(vitte_version "$root")
	comparison=$(vitte_version_compare "$new" "$old")
	((comparison >= 0 || force)) || vitte_die "installed version $old is newer; use --force to downgrade"
	if ((comparison == 0 && !force)); then vitte_die "version $old is already installed; use --force to repair"; fi
	if ((comparison > 0 && !update && !force)); then vitte_die "version $old is installed; use --update"; fi
elif [[ -d $prefix && -n $(ls -A "$prefix" 2>/dev/null) && $force -ne 1 ]]; then
	vitte_die 'prefix is non-empty and has no Vitte manifest; choose an empty prefix or inspect it before --force'
fi
if [[ $VITTE_OS == Linux && -f $installed_manifest && -f $prefix/share/vitte/path-config && ! -L $prefix/share/vitte/path-config ]] && ! vitte_path_has_symlink "$prefix/share/vitte/path-config"; then
	while IFS=$'\t' read -r rel expected; do
		if [[ $rel == share/vitte/path-config ]]; then
			actual=$(vitte_checksum "$prefix/share/vitte/path-config") || vitte_die 'SHA-256 tool unavailable'
			[[ $actual == "$expected" ]] && old_path_config_trusted=1
		fi
	done < <(vitte_manifest_entries "$installed_manifest")
	if ((old_path_config_trusted)); then
		{
			IFS= read -r old_path_profile || true
			IFS= read -r old_path_shell || true
			IFS= read -r old_path_created || true
		} < "$prefix/share/vitte/path-config"
		old_path_created=${old_path_created:-0}
		if ((!configure_path)); then
			path_profile=$old_path_profile path_shell=$old_path_shell path_profile_created=$old_path_created
			path_configured=1
		elif [[ $path_profile == "$old_path_profile" ]]; then
			path_profile_created=$old_path_created
		fi
	fi
fi

log=${VITTE_INSTALL_LOG:-$tmp_root/vitte-install-$$.log}
exec > >(tee -a "$log") 2>&1
vitte_info "installing Vitte $(vitte_version "$root") on $VITTE_OS/$VITTE_DISTRO $VITTE_DISTRO_VERSION/$VITTE_ARCH into $prefix"
vitte_info "log file: $log"
stage=$(mktemp -d "$tmp_root/vitte-stage.XXXXXX")
cleanup() { rm -rf -- "$stage"; [[ ! -f $record ]] || rm -f -- "$record"; }
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
payload=$stage$prefix
mkdir -p "$payload"
if ((no_deps)); then
	"$here/dependencies.sh" --check --prefix "$prefix"
else
	deps=(--install --prefix "$prefix" --record "$record")
	if [[ $VITTE_OS == Linux ]]; then deps+=(--qbe-output "$payload/libexec/vitte/qbe"); fi
	((yes)) && deps+=(--yes)
	((dry)) && deps+=(--dry-run)
	((offline)) && deps+=(--offline)
	"$here/dependencies.sh" "${deps[@]}"
fi
if ((dry)); then vitte_info "dry run: would build, verify and install to $prefix"; exit 0; fi

if [[ $VITTE_OS == Linux && $VITTE_MANAGER == nix ]]; then vitte_linux_activate_nix_profile; fi
case $VITTE_OS in
	Darwin) cc=${CC:-$(command -v clang || true)}; ld=${LD:-$(command -v clang || true)} ;;
	Linux) cc=${CC:-$(command -v cc || command -v gcc || true)}; ld=${LD:-$(command -v ld || true)} ;;
esac
as=${AS:-$(command -v as || true)}
[[ -n $cc && -n $ld && -n $as ]] || vitte_die 'C compiler, assembler and linker are required after dependency setup'
qbe=
if [[ -x $payload/libexec/vitte/qbe ]]; then qbe=$payload/libexec/vitte/qbe
elif [[ -n ${QBE:-} ]]; then qbe=$QBE
fi
if [[ -z $qbe && -x $prefix/libexec/vitte/qbe ]]; then
	if [[ -f $installed_manifest ]]; then
		while IFS=$'\t' read -r owned_path ignored_sha; do
			if [[ $owned_path == libexec/vitte/qbe ]]; then
				mkdir -p "$payload/libexec/vitte"
				cp -p "$prefix/libexec/vitte/qbe" "$payload/libexec/vitte/qbe"
				qbe=$payload/libexec/vitte/qbe
				break
			fi
		done < <(vitte_manifest_entries "$installed_manifest")
	fi
	[[ -n $qbe ]] || qbe=$prefix/libexec/vitte/qbe
fi
if [[ -z $qbe && -x $prefix/bin/qbe ]]; then qbe=$prefix/bin/qbe; fi
[[ -n $qbe ]] || qbe=$(command -v qbe || true)
[[ -n $qbe && -x $qbe ]] || vitte_die 'QBE command not found after dependency check'

free_kb=$(df -Pk "$root" 2>/dev/null | awk 'NR == 2 { print $4 }')
if [[ $free_kb =~ ^[0-9]+$ ]] && ((free_kb < 200000)); then vitte_warn "less than 200 MB free on build filesystem ($free_kb KB)"; fi
cd "$root"
if ((skip_tests)); then
	vitte_warn 'full project tests explicitly skipped; building tools and running Core/stdlib smoke suites'
	make -f Makefile -f "$config" .bin/vittec .bin/vitte .bin/vitte-lsp .bin/vitte-fmt .bin/vitte-dbg \
		CC="$cc" AS="$as" LD="$ld" QBE="$qbe" ARCH="$arch"
	QBE="$qbe" VITTE_ROOT="$root" VITTE_PATH="$root/package" sh "$root/tests/core/run" "$root/.bin/vitte"
	QBE="$qbe" VITTE_ROOT="$root" VITTE_PATH="$root/package" sh "$root/tests/stdlib/run" "$root/.bin/vitte"
else
	vitte_info 'step 1/4: build and run the complete test suite'
	make -f Makefile -f "$config" check CC="$cc" AS="$as" LD="$ld" QBE="$qbe" ARCH="$arch"
fi

vitte_info 'step 2/4: stage compiler, native LSP, runtime and every discovered .vitl module'
make -f Makefile -f "$config" install CC="$cc" AS="$as" LD="$ld" QBE="$qbe" ARCH="$arch" PREFIX="$prefix" BINDIR="$prefix/bin" DESTDIR="$stage"
# Empty source placeholders do not define importable library modules. Do not
# install them or let the manifest imply that they are usable modules.
empty_module_count=$(find "$payload/lib/vitte/package" -type f -name '*.vitl' -size 0c -print | wc -l | tr -d ' ')
if ((empty_module_count > 0)); then
	find "$payload/lib/vitte/package" -type f -name '*.vitl' -size 0c -delete
	# Verify deletion succeeded — empty modules must not reach the manifest or verify step.
	remaining=$(find "$payload/lib/vitte/package" -type f -name '*.vitl' -size 0c -print | wc -l | tr -d ' ')
	if ((remaining > 0)); then
		vitte_die "could not remove $remaining empty .vitl placeholder(s) from staged package; aborting to prevent manifest inconsistency"
	fi
	vitte_warn "omitted $empty_module_count empty .vitl placeholder(s) from the installed package"
fi
mkdir -p "$payload/share/doc/vitte" "$payload/share/vitte/examples" "$payload/share/vitte/editors" "$payload/share/vitte/syntax"
install -m 644 "$root/README.md" "$payload/share/doc/vitte/README.md"
install -m 644 "$root/STDLIB.md" "$payload/share/doc/vitte/STDLIB.md"
install -m 644 "$root/COPYING" "$payload/share/doc/vitte/COPYING"
install -m 644 "$root/LICENSE" "$payload/share/doc/vitte/LICENSE"
# The repository contains identical docs/LICENSE and docs/license trees. They
# also collide with the installed LICENSE text file on a case-insensitive
# macOS volume. That text license and the Installer license pane are shipped,
# so omit these duplicate HTML redirect pages from this documentation copy.
while IFS= read -r -d '' doc_entry; do
	rel=${doc_entry#"$root/docs/"}
	case $rel in LICENSE|LICENSE/*|license|license/*) continue ;; esac
	if [[ -d $doc_entry ]]; then
		mkdir -p "$payload/share/doc/vitte/$rel"
	else
		mkdir -p "$(dirname "$payload/share/doc/vitte/$rel")"
		cp -p "$doc_entry" "$payload/share/doc/vitte/$rel"
	fi
done < <(find "$root/docs" -mindepth 1 -print0)
cp -R "$root/examples/." "$payload/share/vitte/examples/"
[[ ! -d $root/syntax ]] || cp -R "$root/syntax/." "$payload/share/vitte/syntax/"
while IFS= read -r -d '' file; do
	rel=${file#"$root/editors/"}
	case /$rel/ in */node_modules/*|*/.build/*|*/target/*|*/build/*|*/__pycache__/*) continue ;; esac
	case $rel in *.o|*.a|*.dylib|*.so|*.dll|*.exe|*.pyc) continue ;; esac
	dest=$payload/share/vitte/editors/$rel
	mkdir -p "$(dirname "$dest")"
	if [[ -x $file ]]; then install -m 755 "$file" "$dest"; else install -m 644 "$file" "$dest"; fi
done < <(find "$root/editors" -type f -print0)
# Ship the checksum-aware uninstaller and the shared helpers used by it. The
# installed Vitte can then be removed without retaining the source checkout.
installer_payload=$payload/share/vitte/installer
mkdir -p "$installer_payload/common"
install -m 644 "$root/installer/common/lib.sh" "$installer_payload/common/lib.sh"
install -m 755 "$root/installer/common/uninstall.sh" "$installer_payload/common/uninstall.sh"
cp -R "$root/installer/common/manifest" "$root/installer/common/detection" \
	"$root/installer/common/cleanup" "$root/installer/common/verification" "$installer_payload/common/"
install -m 644 "$root/installer/common/version" "$installer_payload/common/version"
if [[ $VITTE_OS == Linux ]]; then
	mkdir -p "$installer_payload/linux/gui/uninstall" "$payload/share/applications"
	install -m 755 "$root/installer/linux/uninstall.sh" "$installer_payload/linux/uninstall.sh"
	install -m 755 "$root/installer/linux/path.sh" "$installer_payload/linux/path.sh"
	install -m 755 "$root/installer/linux/gui/uninstall/vitte-uninstall-gui.sh" \
		"$installer_payload/linux/gui/uninstall/vitte-uninstall-gui.sh"
	if [[ -f $root/assets/logo.png ]]; then
		mkdir -p "$payload/share/icons/hicolor/256x256/apps"
		install -m 644 "$root/assets/logo.png" "$payload/share/icons/hicolor/256x256/apps/vitte.png"
	fi
	desktop_exec=$prefix/share/vitte/installer/linux/gui/uninstall/vitte-uninstall-gui.sh
	desktop_exec=${desktop_exec//\\/\\\\}
	desktop_exec=${desktop_exec//\"/\\\"}
	desktop_exec=${desktop_exec//%/%%}
	cat > "$payload/share/applications/vitte-uninstall.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Uninstall Vitte
Comment=Review and remove this Vitte installation
Exec="$desktop_exec"
Icon=vitte
Terminal=false
Categories=Development;Utility;
EOF
else
	mkdir -p "$installer_payload/macos"
	install -m 755 "$root/installer/macos/uninstall.sh" "$installer_payload/macos/uninstall.sh"
	"$root/installer/macos/gui/uninstall/build-app.sh" \
		--output "$payload/share/vitte/Uninstall Vitte.app" \
		--version "$(vitte_version "$root")" --logo "$root/assets/logo.png"
fi
if ((path_configured)); then
	mkdir -p "$payload/share/vitte"
	printf '%s\n%s\n%s\n' "$path_profile" "$path_shell" "$path_profile_created" > "$payload/share/vitte/path-config"
fi

vitte_info 'step 3/4: generate manifest and verify the staged installation'
manifest="$payload/share/vitte/install-manifest.json"
{
	printf '{\n  "schema_version": 1,\n  "product": "Vitte",\n'
	printf '  "version": "%s",\n' "$(vitte_json_escape "$(vitte_version "$root")")"
	printf '  "installed_at": "%s",\n' "$(vitte_timestamp)"
	printf '  "platform": "%s %s %s",\n' "$(vitte_json_escape "$VITTE_OS")" "$(vitte_json_escape "$VITTE_DISTRO")" "$(vitte_json_escape "$VITTE_DISTRO_VERSION")"
	printf '  "architecture": "%s",\n  "prefix": "%s",\n' "$(vitte_json_escape "$VITTE_ARCH")" "$(vitte_json_escape "$prefix")"
	printf '  "files": [\n'
	first=1
	while IFS= read -r file; do
		rel=${file#"$payload/"}; vitte_safe_relative_path "$rel" || vitte_die "unsafe installed path: $rel"
		sha=$(vitte_checksum "$file") || vitte_die 'SHA-256 tool unavailable'
		((first)) || printf ',\n'
		printf '    {"path":"%s","sha256":"%s"}' "$rel" "$sha"; first=0
	done < <(find "$payload" -type f ! -path "$manifest" -print | LC_ALL=C sort)
	printf '\n  ],\n  "installed_directories": [\n'; first=1
	while IFS= read -r directory; do
		[[ $directory == "$payload" ]] && continue
		rel=${directory#"$payload/"}; vitte_safe_relative_path "$rel" || vitte_die "unsafe installed directory: $rel"
		((first)) || printf ',\n'
		printf '    "%s"' "$(vitte_json_escape "$rel")"; first=0
	done < <(find "$payload" -type d -print | LC_ALL=C sort -r)
	printf '\n  ],\n  "modules": [\n'; first=1
	while IFS= read -r file; do
		mod=${file#"$payload/lib/vitte/package/"}; mod=${mod%.vitl}
		((first)) || printf ',\n'; printf '    "%s"' "$(vitte_json_escape "$mod")"; first=0
	done < <(find "$payload/lib/vitte/package" -type f -name '*.vitl' -print | LC_ALL=C sort)
	printf '\n  ],\n  "dependencies": ['; first=1
	if [[ -f $record ]]; then
		while IFS=$'\t' read -r name manager; do
			[[ -n $name ]] || continue
			((first)) || printf ','
			printf '{"name":"%s","installed_by":"%s"}' "$(vitte_json_escape "$name")" "$(vitte_json_escape "$manager")"; first=0
		done < "$record"
	fi
	if ((path_configured)); then
		printf '],\n  "environment": {"modified": true, "recommended_path": "%s/bin", "profile": "%s"}\n}\n' "$(vitte_json_escape "$prefix")" "$(vitte_json_escape "$path_profile")"
	else
		printf '],\n  "environment": {"modified": false, "recommended_path": "%s/bin"}\n}\n' "$(vitte_json_escape "$prefix")"
	fi
} > "$manifest"
"$here/verify.sh" --prefix "$payload" --qbe "$qbe"

vitte_info 'step 4/4: deploy verified payload; rollback on failure'
args=(deploy "$payload" "$prefix" "$force" "$here/verify.sh" "$qbe")
if ! vitte_path_writable "$prefix" && [[ $(id -u) -ne 0 ]]; then
	vitte_admin "$here/deploy.sh" "${args[@]}"
else
	"$here/deploy.sh" "${args[@]}"
fi
if ((configure_path)); then
	if "$root/installer/linux/path.sh" add "$path_profile" "$prefix/bin" "$path_shell"; then
		if ((old_path_config_trusted)) && [[ -n $old_path_profile && $old_path_profile != "$path_profile" ]]; then
			"$root/installer/linux/path.sh" remove "$old_path_profile" "${old_path_created:-0}" || vitte_warn "could not remove the previous PATH block from $old_path_profile"
		fi
	else
		vitte_warn "Vitte was installed, but could not update $path_profile; add $prefix/bin to PATH manually"
	fi
fi
vitte_info "installation successful: $prefix/bin/vitte"
vitte_info "language server: $prefix/bin/vitte-lsp (vitte lsp --stdio)"
vitte_info "debugger frontend: $prefix/bin/vitte-dbg (requires an installed GDB or LLDB)"
vitte_info "start with: $prefix/bin/vitte --help"
if ((!configure_path)); then vitte_info "add $prefix/bin to PATH manually if needed; rerun with --configure-path to configure it"; fi
vitte_info "log file: $log"
