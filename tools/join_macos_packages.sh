#!/usr/bin/env bash
# Makes one package for all Macs from the one for Apple silicon and the one for Intel. A browser cannot tell which of
# the two a Mac has, so there must be only one to choose.
# Usage: tools/join_macos_packages.sh ARM64_ZIP X86_64_ZIP OUTPUT_ZIP
set -euo pipefail
fail() { echo "FAILED: $1" >&2; exit 1; }
[[ $# == 3 ]] || fail "expected three files"
output="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
[[ ! -e "$output" ]] || fail "$output exists"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
ditto -xk "$1" "$work/arm64"
ditto -xk "$2" "$work/x86_64"

# Both must hold the same data. Only what the material compiler made may differ, and either works on both.
(cd "$work" && diff -rq arm64/Circuit.app/Contents/Resources x86_64/Circuit.app/Contents/Resources >differences) || true
if grep -vE '\.filamat differ$|/manifest\.txt .*differ$' "$work/differences"; then
    fail "the packages hold different data"
fi
cmp "$work"/{arm64,x86_64}/Circuit.app/Contents/Info.plist || fail "the packages are of different versions"

executable="Circuit.app/Contents/MacOS/Circuit"
lipo -create "$work/arm64/$executable" "$work/x86_64/$executable" -output "$work/Circuit"
cat "$work/Circuit" >"$work/arm64/$executable" # Keeps the permissions.
codesign --force --sign - "$work/arm64/Circuit.app"
ditto -c -k --keepParent "$work/arm64/Circuit.app" "$output"
(cd "$(dirname "$output")" && shasum -a 256 "$(basename "$output")" >"$(basename "$output").sha256")
echo "$output: $(lipo -archs "$work/arm64/$executable")"
