#!/bin/zsh
# Builds the Mac apps for release, each for its own chip, and zips them into dist/ ready to send:
#   dist/Tracksmith-<version>-AppleSilicon.zip   (M1 and later, macOS 12+)
#   dist/Tracksmith-<version>-Intel.zip          (Intel Macs, macOS 13.4+)
# Usage: tools/build-release.sh [arm64|x86_64]   (both when none is named)
set -euo pipefail
cd "$(dirname "$0")/.."
version=$(sed -n 's/^project(Tracksmith VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
mkdir -p dist

if [[ -n "${1:-}" ]]; then chips=("$1"); else chips=(arm64 x86_64); fi

for chip in "${chips[@]}"; do
    tools/fetch-karaoke.sh "$chip"
    dir=build-rel-$chip
    cmake -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$chip"
    cmake --build "$dir" --target Tracksmith
    name=$([[ $chip == arm64 ]] && echo AppleSilicon || echo Intel)
    zip=dist/Tracksmith-$version-$name.zip
    rm -f "$zip"
    ditto -c -k --keepParent "$dir/Tracksmith_artefacts/Release/Tracksmith.app" "$zip"
    echo "made $zip"
done
