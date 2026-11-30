#!/bin/zsh
# Fetches what the iPhone app's karaoke needs into third_party/ios (kept out of git):
#   - ONNX Runtime 1.31.1 for iOS (Microsoft, MIT licence): the static xcframework inside the official
#     NuGet package, the same package (and checksum) tools/fetch-karaoke.sh uses for macOS
#   - HT-Demucs fine-tuned vocals model, half-precision weights (MIT licence), as for macOS
# The Whisper model for lyrics by listening is downloaded by the app itself, when asked for.
# Each download is checked against its SHA-256 before use.
set -euo pipefail
cd "$(dirname "$0")/.."

RUNTIME_URL="https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.31.1/microsoft.ml.onnxruntime.1.31.1.nupkg"
RUNTIME_SHA="6871ccbc97f3d5bdb4095a1dcec33aa78d56f6ed8de5980ef5fa1d9f2e7c679a"
MODEL_URL="https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx"
MODEL_SHA="0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce"

check() { [[ "$(shasum -a 256 "$1" | cut -d' ' -f1)" == "$2" ]] || { echo "checksum mismatch: $1" >&2; exit 1; } }

out=third_party/ios
mkdir -p $out/models
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if [[ ! -d $out/onnxruntime.xcframework ]]; then
    curl -fsSL -o "$tmp/ort.nupkg" "$RUNTIME_URL"
    check "$tmp/ort.nupkg" "$RUNTIME_SHA"
    unzip -q "$tmp/ort.nupkg" 'runtimes/ios/native/onnxruntime.xcframework.zip' LICENSE ThirdPartyNotices.txt -d "$tmp/ort"
    unzip -q "$tmp/ort/runtimes/ios/native/onnxruntime.xcframework.zip" -d "$tmp/xc"
    mv "$tmp/xc/onnxruntime.xcframework" $out/
    cp "$tmp/ort/LICENSE" $out/onnxruntime-LICENSE
    cp "$tmp/ort/ThirdPartyNotices.txt" $out/onnxruntime-ThirdPartyNotices.txt
fi

if [[ ! -f $out/models/htdemucs_ft_vocals_fp16weights.onnx ]]; then
    # The Mac copy, when there is one, saves downloading it again.
    if [[ -f third_party/models/htdemucs_ft_vocals_fp16weights.onnx ]]; then
        cp third_party/models/htdemucs_ft_vocals_fp16weights.onnx "$tmp/model.onnx"
    else
        curl -fsSL -o "$tmp/model.onnx" "$MODEL_URL"
    fi
    check "$tmp/model.onnx" "$MODEL_SHA"
    mv "$tmp/model.onnx" $out/models/htdemucs_ft_vocals_fp16weights.onnx
fi

echo "iPhone karaoke files ready"
