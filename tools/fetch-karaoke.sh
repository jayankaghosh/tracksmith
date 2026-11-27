#!/bin/zsh
# Fetches what karaoke mode needs into third_party/ (kept out of git):
#   - ONNX Runtime 1.31.1 for macOS (Microsoft, MIT licence), from the official NuGet package
#   - HT-Demucs fine-tuned vocals model, half-precision weights (MIT licence, export of
#     facebookresearch/demucs), from huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx
# Each download is checked against its SHA-256 before use.
set -euo pipefail
cd "$(dirname "$0")/.."

RUNTIME_URL="https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.31.1/microsoft.ml.onnxruntime.1.31.1.nupkg"
RUNTIME_SHA="6871ccbc97f3d5bdb4095a1dcec33aa78d56f6ed8de5980ef5fa1d9f2e7c679a"
MODEL_URL="https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx"
MODEL_SHA="0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce"

check() { [[ "$(shasum -a 256 "$1" | cut -d' ' -f1)" == "$2" ]] || { echo "checksum mismatch: $1" >&2; exit 1; } }

mkdir -p third_party/models third_party/onnxruntime/include third_party/onnxruntime/lib
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if [[ ! -f third_party/onnxruntime/lib/libonnxruntime.1.dylib ]]; then
    curl -fsSL -o "$tmp/ort.nupkg" "$RUNTIME_URL"
    check "$tmp/ort.nupkg" "$RUNTIME_SHA"
    unzip -q "$tmp/ort.nupkg" 'build/native/include/*' 'runtimes/osx-arm64/native/libonnxruntime.dylib' LICENSE ThirdPartyNotices.txt -d "$tmp/ort"
    cp "$tmp"/ort/build/native/include/*.h third_party/onnxruntime/include/
    cp "$tmp/ort/runtimes/osx-arm64/native/libonnxruntime.dylib" third_party/onnxruntime/lib/libonnxruntime.1.dylib
    ln -sf libonnxruntime.1.dylib third_party/onnxruntime/lib/libonnxruntime.dylib
    cp "$tmp/ort/LICENSE" "$tmp/ort/ThirdPartyNotices.txt" third_party/onnxruntime/
fi

if [[ ! -f third_party/models/htdemucs_ft_vocals_fp16weights.onnx ]]; then
    curl -fsSL -o "$tmp/model.onnx" "$MODEL_URL"
    check "$tmp/model.onnx" "$MODEL_SHA"
    mv "$tmp/model.onnx" third_party/models/htdemucs_ft_vocals_fp16weights.onnx
fi

echo "karaoke files ready"
