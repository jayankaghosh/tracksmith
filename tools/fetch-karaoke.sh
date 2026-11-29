#!/bin/zsh
# Fetches what karaoke mode needs into third_party/ (kept out of git):
#   - ONNX Runtime for each Mac chip (Microsoft, MIT licence), from the official NuGet packages:
#       Apple Silicon: 1.31.1. Intel: 1.23.2, the last release with an Intel Mac build.
#     Each chip gets its own library and the headers of its own version, in third_party/onnxruntime/<chip>.
#   - HT-Demucs fine-tuned vocals model, half-precision weights (MIT licence, export of
#     facebookresearch/demucs), from huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx
# Each download is checked against its SHA-256 before use.
# Usage: tools/fetch-karaoke.sh [arm64|x86_64]   (both chips when none is named)
set -euo pipefail
cd "$(dirname "$0")/.."

MODEL_URL="https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx"
MODEL_SHA="0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce"

runtime() {   # chip -> version, checksum, and the package's folder for that chip
    case "$1" in
        arm64)  echo "1.31.1 6871ccbc97f3d5bdb4095a1dcec33aa78d56f6ed8de5980ef5fa1d9f2e7c679a osx-arm64" ;;
        x86_64) echo "1.23.2 25fe172f7fcdf34f2b5b02c8b997f6b88abc282956849d4af4335af23d0c4e4a osx-x64" ;;
        *)      echo "unknown chip: $1 (arm64 or x86_64)" >&2; exit 1 ;;
    esac
}

check() { [[ "$(shasum -a 256 "$1" | cut -d' ' -f1)" == "$2" ]] || { echo "checksum mismatch: $1" >&2; exit 1; } }

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Earlier versions of this script kept the Apple Silicon runtime directly in third_party/onnxruntime.
if [[ -f third_party/onnxruntime/lib/libonnxruntime.1.dylib && ! -d third_party/onnxruntime/arm64 ]]; then
    mkdir -p third_party/onnxruntime/arm64
    mv third_party/onnxruntime/include third_party/onnxruntime/lib third_party/onnxruntime/arm64/
    mv third_party/onnxruntime/LICENSE third_party/onnxruntime/ThirdPartyNotices.txt third_party/onnxruntime/arm64/ 2>/dev/null || true
fi

if [[ -n "${1:-}" ]]; then chips=("$1"); else chips=(arm64 x86_64); fi

for chip in "${chips[@]}"; do
    read version sha folder <<< "$(runtime "$chip")"
    dest=third_party/onnxruntime/$chip

    if [[ ! -f $dest/lib/libonnxruntime.1.dylib ]]; then
        mkdir -p "$dest/include" "$dest/lib"
        curl -fsSL -o "$tmp/ort-$chip.nupkg" "https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/$version/microsoft.ml.onnxruntime.$version.nupkg"
        check "$tmp/ort-$chip.nupkg" "$sha"
        unzip -q "$tmp/ort-$chip.nupkg" 'build/native/include/*' "runtimes/$folder/native/libonnxruntime.dylib" LICENSE ThirdPartyNotices.txt -d "$tmp/ort-$chip"
        cp "$tmp/ort-$chip"/build/native/include/*.h "$dest/include/"
        cp "$tmp/ort-$chip/runtimes/$folder/native/libonnxruntime.dylib" "$dest/lib/libonnxruntime.1.dylib"
        ln -sf libonnxruntime.1.dylib "$dest/lib/libonnxruntime.dylib"
        cp "$tmp/ort-$chip/LICENSE" "$tmp/ort-$chip/ThirdPartyNotices.txt" "$dest/"
    fi

    # The app loads the runtime by the name it's bundled under; some releases call themselves
    # libonnxruntime.1.<version>.dylib, so they're given that name (and signed again, ad hoc).
    if [[ "$(otool -D "$dest/lib/libonnxruntime.1.dylib" | tail -1)" != "@rpath/libonnxruntime.1.dylib" ]]; then
        install_name_tool -id @rpath/libonnxruntime.1.dylib "$dest/lib/libonnxruntime.1.dylib" 2>/dev/null
        codesign --force --sign - "$dest/lib/libonnxruntime.1.dylib" >/dev/null 2>&1
    fi
done

if [[ ! -f third_party/models/htdemucs_ft_vocals_fp16weights.onnx ]]; then
    mkdir -p third_party/models
    curl -fsSL -o "$tmp/model.onnx" "$MODEL_URL"
    check "$tmp/model.onnx" "$MODEL_SHA"
    mv "$tmp/model.onnx" third_party/models/htdemucs_ft_vocals_fp16weights.onnx
fi

echo "karaoke files ready"
