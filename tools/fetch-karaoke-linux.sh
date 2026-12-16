#!/usr/bin/env bash
# Fetches what karaoke mode needs on Linux x86_64 into third_party/ (kept out of git):
#   - ONNX Runtime 1.31.1 with CUDA (Microsoft, MIT licence), from the official NuGet package
#     Microsoft.ML.OnnxRuntime.Gpu.Linux. It runs on an NVIDIA card when the driver, CUDA 13 and
#     cuDNN 9 are installed, and on the CPU otherwise. Goes to third_party/onnxruntime/linux-x64.
#   - HT-Demucs fine-tuned vocals model, half-precision weights (MIT licence, export of
#     facebookresearch/demucs), from huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx
#   - YuNet face detector for Video's face follow (MIT licence), from github.com/opencv/opencv_zoo
# Each download is checked against its SHA-256 before use.
set -euo pipefail
cd "$(dirname "$0")/.."

RUNTIME_URL="https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime.gpu.linux/1.31.1/microsoft.ml.onnxruntime.gpu.linux.1.31.1.nupkg"
RUNTIME_SHA="cfb5315b87f812d8d91194075eb4aab3cbfd97a932f2b56c9bfa41e36087c4a2"
MODEL_URL="https://huggingface.co/StemSplitio/htdemucs-ft-vocals-onnx/resolve/main/htdemucs_ft_vocals_fp16weights.onnx"
MODEL_SHA="0cbe651f535415c9d26a7bb614f7d322dd5a080fa0298f2e50f478030a994dce"
FACES_URL="https://github.com/opencv/opencv_zoo/raw/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/face_detection_yunet_2023mar.onnx"
FACES_SHA="8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4"

check() { [[ "$(sha256sum "$1" | cut -d' ' -f1)" == "$2" ]] || { echo "checksum mismatch: $1" >&2; exit 1; }; }

ort=third_party/onnxruntime/linux-x64
mkdir -p third_party/models "$ort/include" "$ort/lib"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if [[ ! -f "$ort/lib/libonnxruntime.so.1" ]]; then
    echo "Downloading ONNX Runtime 1.31.1 for Linux (about 245 MB)..."
    curl -fsSL -o "$tmp/ort.nupkg" "$RUNTIME_URL"
    check "$tmp/ort.nupkg" "$RUNTIME_SHA"
    native=runtimes/linux-x64/native
    unzip -q "$tmp/ort.nupkg" 'buildTransitive/native/include/*' "$native/libonnxruntime.so" \
        "$native/libonnxruntime_providers_shared.so" "$native/libonnxruntime_providers_cuda.so" \
        LICENSE ThirdPartyNotices.txt -d "$tmp/ort"
    cp "$tmp"/ort/buildTransitive/native/include/*.h "$ort/include/"
    # The library's own name (its SONAME) is libonnxruntime.so.1; the providers are loaded from beside it.
    cp "$tmp/ort/$native/libonnxruntime.so" "$ort/lib/libonnxruntime.so.1"
    ln -sf libonnxruntime.so.1 "$ort/lib/libonnxruntime.so"
    cp "$tmp/ort/$native/libonnxruntime_providers_shared.so" "$tmp/ort/$native/libonnxruntime_providers_cuda.so" "$ort/lib/"
    cp "$tmp/ort/LICENSE" "$tmp/ort/ThirdPartyNotices.txt" "$ort/"
fi

if [[ ! -f third_party/models/htdemucs_ft_vocals_fp16weights.onnx ]]; then
    echo "Downloading the vocals model (about 170 MB)..."
    curl -fsSL -o "$tmp/model.onnx" "$MODEL_URL"
    check "$tmp/model.onnx" "$MODEL_SHA"
    mv "$tmp/model.onnx" third_party/models/htdemucs_ft_vocals_fp16weights.onnx
fi

if [[ ! -f third_party/models/face_detection_yunet_2023mar.onnx ]]; then
    echo "Downloading the face detector (about 230 KB)..."
    curl -fsSL -o "$tmp/faces.onnx" "$FACES_URL"
    check "$tmp/faces.onnx" "$FACES_SHA"
    mv "$tmp/faces.onnx" third_party/models/face_detection_yunet_2023mar.onnx
fi

echo "karaoke files ready"
