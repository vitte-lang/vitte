#!/usr/bin/env bash
set -euo pipefail

here=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
root=$(CDPATH= cd -- "$here/../.." && pwd -P)
source "$here/lib.sh"
prefix=
qbe=${QBE:-}
verify_arch=
minimal=0

usage() { printf 'Usage: verify.sh --prefix DIR [--qbe PATH] [--arch arm64|x86_64|universal] [--minimal] [--help]\n'; }
while (($#)); do
	case $1 in
		--prefix) (($# >= 2)) || vitte_die '--prefix needs a directory'; prefix=$2; shift 2 ;;
		--qbe) (($# >= 2)) || vitte_die '--qbe needs a path'; qbe=$2; shift 2 ;;
		--arch)
			(($# >= 2)) || vitte_die '--arch needs arm64, x86_64 or universal'
			case $2 in
				arm64|x86_64|universal) verify_arch=$2 ;;
				*) vitte_die "--arch: unsupported value '$2'" ;;
			esac
			shift 2
			;;
		--minimal) minimal=1; shift ;;
		--help|-h) usage; exit 0 ;;
		*) vitte_die "unknown option: $1" ;;
	esac
done
[[ -n $prefix ]] || vitte_die '--prefix is required'
[[ $prefix == /* && $prefix != / && $prefix != *'/../'* && $prefix != */.. ]] || vitte_die 'prefix must be an absolute non-root path without parent traversal'
prefix=${prefix%/}
[[ ! -L $prefix ]] || vitte_die 'refusing a symlinked installation prefix'
if [[ -d $prefix ]]; then prefix=$(CDPATH= cd -- "$prefix" && pwd -P); fi

manifest=$(vitte_manifest_path "$prefix")
vitte_path_has_symlink "$manifest" && vitte_die 'symlinked install manifest path is not accepted'
[[ -f $manifest ]] || vitte_die "Vitte installation manifest not found: $manifest"
vitte_manifest_product "$manifest" || vitte_die 'invalid Vitte installation manifest'
installed_version=$(vitte_manifest_version "$manifest")
[[ -n $installed_version ]] || vitte_die 'manifest has no version'

vitte_verify_manifest_files "$prefix" "$manifest" || vitte_die 'manifest file verification failed (missing, modified or unsafe file)'

for license_file in COPYING LICENSE; do
	license_path=$prefix/share/doc/vitte/$license_file
	[[ -f $license_path && ! -L $license_path ]] || vitte_die "installed license file is missing or unsafe: $license_file"
done

compiler=$prefix/bin/vittec
driver=$prefix/bin/vitte
language_server=$prefix/bin/vitte-lsp
formatter=$prefix/bin/vitte-fmt
debugger=$prefix/bin/vitte-dbg
if ((minimal)); then
	[[ -x $compiler && -x $driver && -x $language_server && -f $prefix/lib/vitte/vitte.c && -f $prefix/lib/vitte/vitte_io.c && -f $prefix/lib/vitte/vitte.h ]] || vitte_die 'minimal install is missing compiler, CLI, language server, or runtime sources'
	[[ -x $prefix/bin/qbe && -f $prefix/share/doc/vitte/qbe/LICENSE ]] || vitte_die 'minimal install is missing its bundled QBE backend or QBE license'
	[[ -d $prefix/share/vitte/editors && -d $prefix/share/vitte/syntax ]] || vitte_die 'macOS compiler package is missing editor integration files'
	[[ -x "$prefix/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte" ]] || vitte_die 'macOS compiler package is missing the graphical uninstaller'
	[[ ! -e $prefix/share/vitte/editors/tests && ! -e $prefix/share/vitte/editors/__pycache__ ]] || vitte_die 'macOS compiler package contains editor development files'
	for optional in "$prefix/bin/vitte-fmt" "$prefix/bin/vitte-dbg" "$prefix/share/vitte/examples"; do
		[[ ! -e $optional ]] || vitte_die "minimal install contains an optional component: ${optional#"$prefix"/}"
	done
	if find "$prefix" -type f -name '*.vitl' -print -quit | grep -q .; then
		vitte_die 'minimal install unexpectedly contains a Vitte package module'
	fi
else
	[[ -x $compiler && -x $driver && -x $language_server && -x $formatter && -x $debugger ]] || vitte_die 'vittec, vitte, vitte-lsp, vitte-fmt, or vitte-dbg is missing from bin/'
fi
if [[ $verify_arch == universal ]]; then
	command -v lipo >/dev/null 2>&1 || vitte_die 'lipo is required to verify a Universal 2 compiler'
	for executable in "$compiler" "$language_server" "$prefix/bin/qbe" "$prefix/share/vitte/Uninstall Vitte.app/Contents/MacOS/UninstallVitte"; do
		actual_arches=$(lipo -archs "$executable")
		normalised_arches=$(tr ' ' '\n' <<< "$actual_arches" | LC_ALL=C sort | tr '\n' ' ')
		[[ $normalised_arches == 'arm64 x86_64 ' ]] || vitte_die "$(basename "$executable") is not Universal 2 (found: $actual_arches)"
		file "$executable" | grep -q 'Mach-O universal binary' || vitte_die "file did not identify $(basename "$executable") as Universal Mach-O"
	done
fi
compiler_version=$("$compiler" -v 2>&1) || vitte_die "vittec -v failed: $compiler_version"
[[ $compiler_version == *"$installed_version"* ]] || vitte_die "compiler version does not match manifest ($installed_version)"
if ((!minimal)); then
formatter_version=$("$formatter" --version 2>&1) || vitte_die "vitte-fmt --version failed: $formatter_version"
debugger_version=$("$debugger" --version 2>&1) || vitte_die "vitte-dbg --version failed: $debugger_version"
[[ $debugger_version == "vitte-dbg $installed_version" ]] || vitte_die "debugger frontend version does not match manifest ($installed_version)"
[[ $formatter_version == "vitte-fmt $installed_version" ]] || vitte_die "vitte-fmt version does not match manifest ($installed_version)"

fi
lsp_version=$("$language_server" --version 2>&1) || vitte_die "vitte-lsp --version failed: $lsp_version"
[[ $lsp_version == "vitte-lsp $installed_version" ]] || vitte_die "vitte-lsp version does not match manifest ($installed_version)"

if [[ -z $qbe ]]; then
	if [[ -x $prefix/libexec/vitte/qbe ]]; then qbe=$prefix/libexec/vitte/qbe
	elif [[ -x $prefix/bin/qbe ]]; then qbe=$prefix/bin/qbe
	else qbe=$(command -v qbe || true); fi
fi
[[ -n $qbe ]] || vitte_die 'QBE was not found; set QBE or pass --qbe'
export QBE=$qbe
export CC=${CC:-cc}
# --arch overrides the host uname -m for cross-compiled package verification.
_verify_os=$(uname -s)
_verify_m=${verify_arch:-$(uname -m)}
case $_verify_os:$_verify_m in
	Darwin:universal) targets=(arm64_apple amd64_apple); target=arm64_apple ;;
	# Apple Silicon: uname -m returns arm64, but aarch64 is kept for robustness
	# (some shell environments report aarch64 instead).
	Darwin:arm64|Darwin:aarch64) target=arm64_apple ;;
	Darwin:x86_64) target=amd64_apple ;;
	Linux:arm64|Linux:aarch64) target=arm64 ;;
	Linux:x86_64|Linux:amd64) target=amd64_sysv ;;
	Linux:riscv64) target=rv64 ;;
	*) vitte_die "unsupported native verification host: $(uname -s) ${verify_arch:-$(uname -m)}" ;;
esac
unset _verify_os _verify_m
work=$(mktemp -d "${TMPDIR:-/tmp}/vitte-verify.XXXXXX")
cleanup() { rm -rf -- "$work"; }
trap cleanup EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
cat > "$work/qbe.ssa" <<'EOF'
export function w $main() {
@start
	ret 0
}
EOF
if [[ ${targets+x} ]]; then
	for target in "${targets[@]}"; do
		"$qbe" -t "$target" -o "$work/qbe-$target.s" "$work/qbe.ssa" || vitte_die "QBE failed to generate $target output"
		[[ -s $work/qbe-$target.s ]] || vitte_die "QBE generated an empty $target output file"
	done
else
	"$qbe" -t "$target" -o "$work/qbe.s" "$work/qbe.ssa" || vitte_die "QBE failed to generate $target output"
	[[ -s $work/qbe.s ]] || vitte_die 'QBE generated an empty output file'
fi

cat > "$work/compiler.vit" <<'EOF'
proc main()
    println("vitte-installed-ok")
EOF
"$driver" check "$work/compiler.vit" >/dev/null
compiler_output=$("$driver" run "$work/compiler.vit")
[[ $compiler_output == vitte-installed-ok ]] || vitte_die "compiler-only native run failed: $compiler_output"

if [[ $verify_arch == universal ]]; then
	x86_output=$work/compiler-x86_64
	"$driver" build --target x86_64-apple-darwin -o "$x86_output" "$work/compiler.vit"
	[[ -x $x86_output ]] || vitte_die 'x86_64 Vitte smoke build produced no executable'
	x86_result=$(arch -x86_64 "$x86_output") || vitte_die 'x86_64 Vitte smoke program failed under Rosetta'
	[[ $x86_result == vitte-installed-ok ]] || vitte_die "x86_64 Vitte smoke output was unexpected: $x86_result"
fi

verify_label=${target:-$verify_arch}
payload_label=complete
((minimal)) && payload_label=minimal
vitte_info "verified Vitte $installed_version at $prefix ($verify_label, $payload_label compiler payload, QBE, native runtime and linker)"
