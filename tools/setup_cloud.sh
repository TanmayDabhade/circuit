#!/usr/bin/env bash
# Prepares a fresh Linux machine, container or cloud session to build and test everything that needs no graphics.
# It downloads all dependencies, so later steps work without a network. Safe to run again.
# Usage: tools/setup_cloud.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
[[ "$(uname -s)" == "Linux" ]] || { echo "This is for Linux. On macOS use tools/dev setup." >&2; exit 2; }

packages=()
command -v g++ >/dev/null || command -v clang++ >/dev/null || packages+=(g++)
command -v cmake >/dev/null || packages+=(cmake)
command -v ninja >/dev/null || packages+=(ninja-build)
command -v git >/dev/null || packages+=(git)
python3 -c 'import ensurepip, venv' 2>/dev/null || packages+=(python3 python3-venv)
[[ -e /etc/ssl/certs/ca-certificates.crt ]] || packages+=(ca-certificates)
if (( ${#packages[@]} )); then
    command -v apt-get >/dev/null || { echo "Install these with your package manager: ${packages[*]}" >&2; exit 1; }
    as_root=(); (( EUID == 0 )) || as_root=(sudo)
    "${as_root[@]}" apt-get update -qq
    "${as_root[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends "${packages[@]}"
fi

tools/dev setup
for preset in headless-debug headless-sanitize; do
    cmake --preset "$preset"
    cmake --build --preset "$preset"
done
echo "Ready. Next: tools/dev test"
