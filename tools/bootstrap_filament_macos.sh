#!/usr/bin/env bash
# Builds Filament from its pinned source release for Intel Macs.
#
# Google's prebuilt macOS package contains arm64 libraries only, so Apple Silicon machines download it
# (see cmake/Filament.cmake) and Intel machines run this once. The result has the same layout as the
# prebuilt package, limited to the Metal backend and the libraries Circuit links.
#
# Everything stays inside <repo>/.deps. Rerunning resumes an interrupted build and is a no-op once installed.
set -euo pipefail

version="1.82.0"
sha256="820ee29627ea4f196e0e9fe92c907bc8f8df7d556f5e5596e1219dc17a84da67"
arch="$(uname -m)"
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
deps="$root/.deps"
archive="$deps/downloads/filament-src-$version.tar.gz"
source_dir="$deps/src/filament-$version"
build_dir="$deps/build/filament-$version-$arch"
install_dir="$deps/filament-$version-macos-$arch"
jobs="${CIRCUIT_JOBS:-$(( $(sysctl -n hw.ncpu) * 3 / 4 ))}"

if [[ -f "$install_dir/.complete" ]]; then
    echo "Filament $version ($arch) is already installed in $install_dir"
    exit 0
fi

mkdir -p "$deps/downloads" "$deps/src" "$build_dir"
if [[ ! -f "$archive" ]]; then
    echo "Downloading the Filament $version source (about 830 MB)..."
    curl -fL --retry 3 -o "$archive.part" \
        "https://github.com/google/filament/archive/refs/tags/v$version.tar.gz"
    mv "$archive.part" "$archive"
fi
echo "$sha256  $archive" | shasum -a 256 -c - >/dev/null || {
    echo "error: checksum mismatch for $archive; delete it and retry" >&2
    exit 1
}
if [[ ! -f "$source_dir/.extracted" ]]; then
    mkdir -p "$source_dir"
    tar xzf "$archive" -C "$source_dir" --strip-components=1
    touch "$source_dir/.extracted"
fi

# 11.0 is upstream's own deployment target. A newer one turns Metal deprecations into errors (upstream uses
# -Werror), and libraries built for 11.0 link into Circuit's 13.3 target without a problem.
# The prefix map keeps this machine's folder names out of the binaries players receive.
prefix_map="-ffile-prefix-map=$source_dir=filament"
cmake -S "$source_dir" -B "$build_dir" -G Ninja \
    -DCMAKE_C_FLAGS="$prefix_map" \
    -DCMAKE_CXX_FLAGS="$prefix_map" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$arch" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
    -DFILAMENT_SUPPORTS_METAL=ON \
    -DFILAMENT_SUPPORTS_OPENGL=OFF \
    -DFILAMENT_SUPPORTS_VULKAN=OFF \
    -DFILAMENT_SUPPORTS_WEBGPU=OFF \
    -DFILAMENT_BUILD_TESTING=OFF \
    -DFILAMENT_SKIP_SAMPLES=ON

# Link order for these lives in cmake/Filament.cmake.
libraries=(filament backend filabridge filaflat utils geometry ibl-lite abseil zstd smol-v
    gltfio_core uberarchive uberzlib dracodec meshoptimizer stb filament-iblprefilter)
# libabseil.a is the only library whose target name differs.
cmake --build "$build_dir" --parallel "$jobs" --target "${libraries[@]/#abseil/filament-abseil}" matc

mkdir -p "$install_dir/lib/$arch" "$install_dir/bin" "$install_dir/include/gltfio/materials"
for library in "${libraries[@]}"; do
    # Some targets are aggregated into lib<name>_combined.a, which upstream installs as lib<name>.a.
    file="$(find "$build_dir" -name "lib${library}_combined.a" -print -quit)"
    [[ -n "$file" ]] || file="$(find "$build_dir" -name "lib$library.a" -print -quit)"
    [[ -n "$file" ]] || { echo "error: lib$library.a was not produced" >&2; exit 1; }
    cp "$file" "$install_dir/lib/$arch/lib$library.a"
done
cp "$(find "$build_dir" -name matc -type f -perm +111 -print -quit)" "$install_dir/bin/"
for include in filament/include filament/backend/include libs/utils/include libs/math/include \
    libs/gltfio/include libs/filabridge/include libs/iblprefilter/include libs/geometry/include; do
    cp -R "$source_dir/$include/." "$install_dir/include/"
done
cp "$(find "$build_dir" -name uberarchive.h -print -quit)" "$install_dir/include/gltfio/materials/"
cp "$source_dir/LICENSE" "$install_dir/LICENSE"
touch "$install_dir/.complete"
echo "Installed Filament $version ($arch) in $install_dir"
