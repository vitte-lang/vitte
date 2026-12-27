#!/usr/bin/env bash
set -euo pipefail

readonly payload=/payload
readonly work=/tmp/vitte-wine-smoke
readonly wine=/usr/lib/wine/wine64
readonly version=$(tr -d '\r\n' < "$payload/cross-build.json" | sed -n 's/.*"version": "\([^"]*\)".*/\1/p')

if [[ ! -x "$wine" ]]; then
	printf 'Wine x86_64 runner not found: %s\n' "$wine" >&2
	exit 2
fi
mkdir -p "$work"

"$wine" "$payload/bin/vittec.exe" -v > "$work/version.txt" 2>&1
if ! grep -F "$version" "$work/version.txt" >/dev/null; then
	cat "$work/version.txt" >&2
	printf 'Vitte version check did not report %s.\n' "$version" >&2
	exit 1
fi

"$wine" "$payload/bin/vittec.exe" -a x86_64 -o "$work/hello.ssa" \
	"$payload/tests/hello.vit"
"$wine" "$payload/bin/qbe.exe" -t amd64_win -o "$work/hello.s" "$work/hello.ssa"
x86_64-w64-mingw32-gcc "$work/hello.s" "$payload/lib/libvitte.a" \
	-o "$work/hello.exe" -lm
"$wine" "$work/hello.exe" > "$work/program-output.txt" 2>&1
grep -F 'Hello from Vitte on Windows!' "$work/program-output.txt" >/dev/null

cat > "$payload/wine-test.json" <<EOF
{
  "schema_version": 1,
  "product": "Vitte",
  "version": "$version",
  "architecture": "x86_64",
  "runner": "Wine 9 on Ubuntu 24.04 amd64 under Docker",
  "native_windows": false,
  "checks": {
    "compiler_starts": true,
    "compiler_compiles_vitte_source": true,
    "qbe_emits_amd64_win_assembly": true,
    "mingw_links_generated_executable": true,
    "generated_executable_runs_under_wine": true,
    "generated_executable_runs_on_windows": false
  }
}
EOF

printf 'Wine x64 smoke passed; this is not native Windows validation.\n'
