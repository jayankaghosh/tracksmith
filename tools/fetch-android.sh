#!/bin/zsh
# Fetches what the Android build needs into third_party/onnxruntime/android (kept out of git):
#   ONNX Runtime 1.31.1 for Android (Microsoft, MIT licence), the official AAR from Maven Central:
#   its C/C++ headers and the 64-bit ARM library. Checked against its SHA-256 before use.
# The vocal model itself is not bundled: the app downloads it on a phone the first time it's needed.
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION=1.31.1
SHA=d4d50660300ed2c4f38ffdfd5ab5bfa3a22f995f282dda24f42ea3ea55467b49
dest=third_party/onnxruntime/android

if [[ -f $dest/jni/arm64-v8a/libonnxruntime.so ]]; then
    echo "ONNX Runtime for Android is already in $dest"
    exit 0
fi

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

curl -fsSL -o "$tmp/ort.aar" "https://repo1.maven.org/maven2/com/microsoft/onnxruntime/onnxruntime-android/$VERSION/onnxruntime-android-$VERSION.aar"
[[ "$(shasum -a 256 "$tmp/ort.aar" | cut -d' ' -f1)" == "$SHA" ]] || { echo "checksum mismatch: onnxruntime-android-$VERSION.aar" >&2; exit 1; }

unzip -q "$tmp/ort.aar" 'headers/*' 'jni/arm64-v8a/libonnxruntime.so' -d "$tmp/ort"
mkdir -p "$dest"
rm -rf "$dest/include" "$dest/jni"
cp -R "$tmp/ort/headers" "$dest/include"
cp -R "$tmp/ort/jni" "$dest/jni"
echo "ONNX Runtime $VERSION for Android: $dest"
