#!/usr/bin/env bash
set -euo pipefail

here=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
root=$(CDPATH= cd -- "$here/../.." && pwd -P)
source "$here/lib.sh"
prefix=
qbe=${QBE:-}
verify_arch=

usage() { printf 'Usage: verify.sh --prefix DIR [--qbe PATH] [--arch arm64|x86_64] [--help]\n'; }
while (($#)); do
	case $1 in
		--prefix) (($# >= 2)) || vitte_die '--prefix needs a directory'; prefix=$2; shift 2 ;;
		--qbe) (($# >= 2)) || vitte_die '--qbe needs a path'; qbe=$2; shift 2 ;;
		--arch)
			(($# >= 2)) || vitte_die '--arch needs arm64 or x86_64'
			case $2 in
				arm64|x86_64) verify_arch=$2 ;;
				*) vitte_die "--arch: unsupported value '$2'" ;;
			esac
			shift 2
			;;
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
[[ -x $compiler && -x $driver && -x $language_server && -x $formatter && -x $debugger ]] || vitte_die 'vittec, vitte, vitte-lsp, vitte-fmt, or vitte-dbg is missing from bin/'
compiler_version=$("$compiler" -v 2>&1) || vitte_die "vittec -v failed: $compiler_version"
[[ $compiler_version == *"$installed_version"* ]] || vitte_die "compiler version does not match manifest ($installed_version)"
lsp_version=$("$language_server" --version 2>&1) || vitte_die "vitte-lsp --version failed: $lsp_version"
[[ $lsp_version == "vitte-lsp $installed_version" ]] || vitte_die "vitte-lsp version does not match manifest ($installed_version)"
formatter_version=$("$formatter" --version 2>&1) || vitte_die "vitte-fmt --version failed: $formatter_version"
debugger_version=$("$debugger" --version 2>&1) || vitte_die "vitte-dbg --version failed: $debugger_version"
[[ $debugger_version == "vitte-dbg $installed_version" ]] || vitte_die "debugger frontend version does not match manifest ($installed_version)"
[[ $formatter_version == "vitte-fmt $installed_version" ]] || vitte_die "vitte-fmt version does not match manifest ($installed_version)"

module_root=$prefix/lib/vitte/package
[[ -d $module_root && ! -L $module_root ]] || vitte_die 'installed package/ directory is missing or unsafe'
[[ -f $module_root/io/README.md && ! -L $module_root/io/README.md ]] || vitte_die 'installed IO package documentation is missing or unsafe'
module_count=0
while IFS= read -r module; do
	[[ -n $module ]] || continue
	# Empty placeholder modules are not importable; skip rather than fail.
	if [[ ! -s $module ]]; then
		vitte_warn "skipping zero-size module: ${module#"$module_root/"}"
		continue
	fi
	"$driver" check "$module" >/dev/null || vitte_die "installed library module failed to resolve: ${module#"$module_root/"}"
	module_count=$((module_count + 1))
done < <(find "$module_root" -type f -name '*.vitl' -print | LC_ALL=C sort)
((module_count > 0)) || vitte_die 'no installed .vitl modules were found'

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
"$qbe" -t "$target" -o "$work/qbe.s" "$work/qbe.ssa" || vitte_die "QBE failed to generate $target output"
[[ -s $work/qbe.s ]] || vitte_die 'QBE generated an empty output file'

cat > "$work/core.vit" <<'EOF'
#import <core/array>
#import <core/arithmetic>
proc main()
    mut values: i32[4] = [4, 3, 2, 1]
    core_array_sort_stable_i32(values, 4)
    if arithmetic_saturating_add_i32(20, 22) == 42 and core_array_sum_i32(values, 4) == 10 and values[0] == 1
        println("core-ok")
    else
        println("core-failed")
EOF
"$driver" check "$work/core.vit" >/dev/null
core_output=$("$driver" run "$work/core.vit")
[[ $core_output == core-ok ]] || vitte_die "core import/run failed: $core_output"

cat > "$work/math.vit" <<'EOF'
#import <math>
proc main()
    if square_root_f64(9.0) == 3.0
        println("module-ok")
    else
        println("module-failed")
EOF
"$driver" check "$work/math.vit" >/dev/null
module_output=$("$driver" run "$work/math.vit")
[[ $module_output == module-ok ]] || vitte_die "math module, runtime or native linking failed: $module_output"

cat > "$work/io.vit" <<'EOF'
#import <io>
proc main()
    mut input: u8[16] = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
    mut count: u64 = 0
    if io_stdin_read_line(input, &mut count) == IO_OK and count == 9 and input[0] == 105
        println("io-installed-ok")
    else
        println("io-installed-failed")
EOF
"$driver" check "$work/io.vit" >/dev/null
io_output=$(printf 'installed\n' | "$driver" run "$work/io.vit")
[[ $io_output == io-installed-ok ]] || vitte_die "installed IO package or redirected stdin failed: $io_output"

cat > "$work/array.vit" <<'EOF'
#import <core/array>
proc main()
    if core_sum_i32_4([1, 2, 3, 4]) == 10
        println("array-ok")
    else
        println("array-failed")
EOF
array_output=$("$driver" run "$work/array.vit")
[[ $array_output == array-ok ]] || vitte_die "core/array import failed: $array_output"

cat > "$work/legacy-array.vit" <<'EOF'
#import <array>
proc main()
    if sum_i32_4([1, 2, 3, 4]) == 10
        println("legacy-array-ok")
    else
        println("legacy-array-failed")
EOF
legacy_array_output=$("$driver" run "$work/legacy-array.vit")
[[ $legacy_array_output == legacy-array-ok ]] || vitte_die "legacy array import failed: $legacy_array_output"

vitte_info "verified Vitte $installed_version at $prefix ($target, QBE, $module_count library modules, core/math/io/array imports, native runtime and linker)"
