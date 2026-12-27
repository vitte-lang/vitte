#!/usr/bin/env bash
set -euo pipefail

readonly source_root=/src
readonly output_root=/out
readonly qbe_version=1.3
readonly qbe_sha256=d587905d620dc5e1d2bfa7c2cc642b9b837aa89a3188c6e37b53d756cf66e320
readonly qbe_url="https://c9x.me/compile/release/qbe-${qbe_version}.tar.xz"
readonly source_version=$(tr -d '\r\n' < "$source_root/VERSION")
readonly version=${VITTE_VERSION_OVERRIDE:-$source_version}
readonly cross_cc=x86_64-w64-mingw32-gcc
readonly cross_ar=x86_64-w64-mingw32-ar
readonly cross_objdump=x86_64-w64-mingw32-objdump
readonly cflags=(-O2 -std=c11 -D_XOPEN_SOURCE=700 -Iinclude -Wall -Wextra -Werror -pedantic -Wno-unused-parameter)

if [[ ! "$version" =~ ^[0-9][A-Za-z0-9._+-]*$ ]]; then
	printf 'Unsupported Vitte version string: %s\n' "$version" >&2
	exit 2
fi

mkdir -p "$output_root/bin" "$output_root/lib" "$output_root/runtime" \
	"$output_root/tests" "$output_root/licenses"
cp "$source_root/installer/windows/portable/hello.vit" "$output_root/tests/hello.vit"

"$cross_cc" "${cflags[@]}" "-DVERSION=\"$version\"" '-DDEFAULT_TARGET="x86_64"' \
	-o "$output_root/bin/vittec.exe" "$source_root"/src/*.c -lm
"$cross_cc" "${cflags[@]}" -c "$source_root/rt/vitte.c" \
	-o "$output_root/runtime/vitte-runtime.o"
"$cross_cc" "${cflags[@]}" -c "$source_root/rt/vitte_io.c" \
	-o "$output_root/runtime/vitte-runtime-io.o"
"$cross_ar" rcs "$output_root/lib/libvitte.a" \
	"$output_root/runtime/vitte-runtime.o" "$output_root/runtime/vitte-runtime-io.o"

work_dir=$(mktemp -d)
trap 'rm -rf "$work_dir"' EXIT
cc "${cflags[@]}" "-DVERSION=\"$version\"" '-DDEFAULT_TARGET="x86_64"' \
	-o "$work_dir/vittec-host" "$source_root"/src/*.c -lm
"$work_dir/vittec-host" -a x86_64 \
	-o "$output_root/tests/hello.ssa" \
	"$source_root/installer/windows/portable/hello.vit"
curl --fail --location --silent --show-error "$qbe_url" -o "$work_dir/qbe.tar.xz"
printf '%s  %s\n' "$qbe_sha256" "$work_dir/qbe.tar.xz" | sha256sum --check
tar -xf "$work_dir/qbe.tar.xz" -C "$work_dir"
qbe_root="$work_dir/qbe-$qbe_version"

make --directory="$qbe_root" CC=cc
"$qbe_root/qbe" -h >/dev/null
"$qbe_root/qbe" -t amd64_win -o "$output_root/tests/hello.s" \
	"$output_root/tests/hello.ssa"
"$cross_cc" "$output_root/tests/hello.s" "$output_root/lib/libvitte.a" \
	-o "$output_root/tests/hello.exe" -lm

make --directory="$qbe_root" clean
make --directory="$qbe_root" CC="$cross_cc"
cp "$qbe_root/qbe.exe" "$output_root/bin/qbe.exe"
cp "$qbe_root/LICENSE" "$output_root/licenses/QBE-LICENSE"
cp "$source_root/installer/windows/portable/vitte.ps1" "$output_root/bin/vitte.ps1"
cp "$source_root/installer/windows/portable/vitte.cmd" "$output_root/bin/vitte.cmd"

for executable in "$output_root/bin/vittec.exe" "$output_root/bin/qbe.exe" "$output_root/tests/hello.exe"; do
	"$cross_objdump" -p "$executable" > "$work_dir/pe-header.txt"
	grep -F 'pei-x86-64' "$work_dir/pe-header.txt" >/dev/null
done
for object in "$output_root/runtime/vitte-runtime.o" "$output_root/runtime/vitte-runtime-io.o"; do
	"$cross_objdump" -f "$object" > "$work_dir/coff-header.txt"
	grep -F 'pe-x86-64' "$work_dir/coff-header.txt" >/dev/null
done

cat > "$output_root/cross-build.json" <<EOF
{
  "schema_version": 1,
  "product": "Vitte",
  "version": "$version",
  "architecture": "x86_64",
  "qbe_version": "$qbe_version",
  "qbe_target": "amd64_win",
  "native_windows": false,
  "checks": {
    "compiler_pe_x86_64": true,
    "qbe_pe_x86_64": true,
    "runtime_coff_objects": true,
    "qbe_emits_amd64_win_assembly": true,
    "mingw_links_generated_executable": true,
    "generated_executable_runs": false
  }
}
EOF

printf 'Cross-compile complete; no Windows execution was performed.\n'
