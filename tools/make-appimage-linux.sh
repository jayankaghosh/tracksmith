#!/usr/bin/env bash
# Builds Tracksmith for Linux x86_64 and packs it as one file: Tracksmith-x86_64.AppImage.
# Run tools/fetch-karaoke-linux.sh first for the vocal remover (without it the AppImage leaves it out).
# Needs the packages in docs/DEVELOPING.md, plus patchelf.
# The packer (appimagetool 1.9.1) and its runtime come from the AppImage project on GitHub and are
# checked against their SHA-256 before use.
# Usage: tools/make-appimage-linux.sh [build-folder]   (default: build-linux)
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD=${1:-build-linux}
TOOL_URL="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
TOOL_SHA="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"
RUNTIME_URL="https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64"
RUNTIME_SHA="2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"

check() { [[ "$(sha256sum "$1" | cut -d' ' -f1)" == "$2" ]] || { echo "checksum mismatch: $1" >&2; exit 1; }; }
command -v patchelf >/dev/null || { echo "patchelf is needed: sudo apt install patchelf" >&2; exit 1; }

cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --target Tracksmith

app=AppDir
rm -rf "$app"
mkdir -p "$app/usr/bin" "$app/usr/lib" "$app/usr/share/tracksmith/Models"
cp "$BUILD/Tracksmith_artefacts/Release/Tracksmith" "$app/usr/bin/"

# whisper.cpp: its libraries in usr/lib, its backends beside the app, where ggml looks for them.
if [[ -d "$BUILD/bin" ]]; then
    find "$BUILD/whisper" \( -name 'libwhisper.so*' -o -name 'libggml.so*' -o -name 'libggml-base.so*' \) -exec cp -a {} "$app/usr/lib/" \;
    cp -a "$BUILD"/bin/libggml-*.so "$app/usr/bin/"
fi

# ONNX Runtime with its providers (CUDA loads only where the machine has it), the vocals model and the face detector.
ort=third_party/onnxruntime/linux-x64/lib
if [[ -f "$ort/libonnxruntime.so.1" ]]; then
    cp -a "$ort"/libonnxruntime.so.1 "$ort"/libonnxruntime_providers_*.so "$app/usr/lib/"
    cp third_party/models/htdemucs_ft_vocals_fp16weights.onnx third_party/models/face_detection_yunet_2023mar.onnx \
        "$app/usr/share/tracksmith/Models/"
fi

# Everything finds what it needs inside the AppImage, never in the build folder.
patchelf --set-rpath '$ORIGIN/../lib' "$app/usr/bin/Tracksmith"
for f in "$app"/usr/bin/libggml-*.so; do [[ -e "$f" ]] && patchelf --set-rpath '$ORIGIN/../lib' "$f"; done
for f in "$app"/usr/lib/*.so*; do [[ -L "$f" ]] || patchelf --set-rpath '$ORIGIN' "$f"; done

ln -s usr/bin/Tracksmith "$app/AppRun"
cp assets/logo-256.png "$app/tracksmith.png"
cat > "$app/tracksmith.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Tracksmith
Comment=Record, mix and sing karaoke
Exec=Tracksmith %F
Icon=tracksmith
Categories=AudioVideo;Audio;Recorder;
Terminal=false
EOF

tools=$(mktemp -d)
trap 'rm -rf "$tools"' EXIT
curl -fsSL -o "$tools/appimagetool" "$TOOL_URL"
check "$tools/appimagetool" "$TOOL_SHA"
curl -fsSL -o "$tools/runtime" "$RUNTIME_URL"
check "$tools/runtime" "$RUNTIME_SHA"
chmod +x "$tools/appimagetool"

# Extract-and-run: no FUSE needed on the build machine.
APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 "$tools/appimagetool" --runtime-file "$tools/runtime" "$app" Tracksmith-x86_64.AppImage
echo "Tracksmith-x86_64.AppImage ready"
