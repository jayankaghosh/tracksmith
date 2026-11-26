# Tracksmith

A multitrack recording and music production app: record from any audio interface, edit, mix with built-in and VST3/AU effects, generate drum beats, and export finished songs.

## Build (macOS)

Requirements: Xcode, CMake 3.25+, Ninja (`brew install cmake ninja`).

```bash
git submodule update --init --recursive
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/TracksmithTests_artefacts/Debug/TracksmithTests
open build/Tracksmith_artefacts/Debug/Tracksmith.app
```

## Licence

GPLv3. See `LICENSE`. Built on JUCE and Tracktion Engine.
