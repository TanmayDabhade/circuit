#!/usr/bin/env bash
# Checks the package in dist/ as a player would get it: checksum, unpacking elsewhere, contents, data verification,
# and refusal to start when a file is damaged. Needs no GPU. Works on macOS and in Git Bash on Windows.
# Usage: tools/check_package.sh [dist/Circuit-....zip]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
archive="${1:-$(ls -t dist/Circuit-*.zip | head -1)}"
fail() { echo "FAILED: $1" >&2; exit 1; }

if command -v shasum >/dev/null; then hash_tool=(shasum -a 256); else hash_tool=(sha256sum); fi
expected="$(cut -d ' ' -f 1 "$archive.sha256")"
actual="$("${hash_tool[@]}" "$archive" | cut -d ' ' -f 1)"
[[ "$expected" == "$actual" ]] || fail "checksum of $archive"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
place="$work/a folder with spaces"
mkdir "$place"
if [[ "$(uname -s)" == "Darwin" ]]; then
    ditto -xk "$archive" "$place"
    app="$place/Circuit.app"
    executable="$app/Contents/MacOS/Circuit"
    data="$app/Contents/Resources"
    codesign --verify --deep --strict "$app" || fail "signature"
    if otool -L "$executable" | grep '^[[:space:]]' | grep -vE '^[[:space:]]+(/usr/lib|/System)/'; then
        fail "the libraries above are not part of macOS"
    fi
else
    archive_path="$PWD/$archive"
    (cd "$place" && cmake -E tar xf "$(cygpath -m "$archive_path" 2>/dev/null || echo "$archive_path")")
    executable="$(find "$place" -name Circuit.exe | head -1)"
    [[ -n "$executable" ]] || fail "Circuit.exe is not in the package"
    data="$(dirname "$executable")"
fi

for item in manifest.txt assets/CREDITS.md licenses/Circuit.txt licenses/SDL3.txt licenses/GLM.txt licenses/Filament.txt; do
    [[ -s "$data/$item" ]] || fail "$item is not in the package"
done
if grep -qF "$PWD" "$executable"; then fail "the executable contains the build folder's path"; fi

"$executable" --check-resources || fail "the unpacked application rejects its own data"
if [[ "$(uname -s)" == "Darwin" ]]; then
    for processor in $(lipo -archs "$executable"); do
        if arch "-$processor" /usr/bin/true 2>/dev/null; then
            arch "-$processor" "$executable" --check-resources || fail "the part for $processor"
            echo "Runs as $processor"
        else
            echo "Not run as $processor: this Mac cannot"
        fi
    done
fi
printf 'x' >> "$data/assets/textures/ground_color.jpg"
if "$executable" --check-resources >/dev/null 2>&1; then fail "a damaged file went unnoticed"; fi
echo "Package is good: $archive"
