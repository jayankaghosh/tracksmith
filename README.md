# Tracksmith

A multitrack recording and music production app: record from any audio interface, edit, mix with built-in and VST3/AU effects, generate drum beats, and export finished songs.

## Build (macOS)

Requirements: Xcode, CMake 3.25+, Ninja (`brew install cmake ninja`).

```bash
git -C libs/tracktion_engine config submodule.modules/juce.url https://github.com/juce-framework/JUCE.git
git submodule update --init --recursive
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/TracksmithTests_artefacts/Debug/TracksmithTests
open build/Tracksmith_artefacts/Debug/Tracksmith.app
```

Release (universal Apple Silicon + Intel): `cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel`.

To write a small demo song for checking the UI: `TRACKSMITH_DEMO_DIR=/some/folder ./build/TracksmithTests_artefacts/Debug/TracksmithTests Fixtures`.

## Status

Milestone 1 (foundation) is in place:

- Songs are folders (`My Song.tracksmith/`) holding `Song.tracksmithedit` and an `Audio/` folder with every take.
- Audio settings: interface, sample rate, buffer size, channels, with the round-trip latency shown.
- Multitrack recording: pick an input per track, arm, monitor (Auto/On/Off), record several tracks at once.
- Waveforms, live waveform while recording, playhead, zoom (Cmd + scroll or pinch), scroll.
- Never lose a take: autosave every minute and after each take, crashed recordings repaired and put on a "Recovered" track.
- Unplugging the interface stops the transport, keeps the take and falls back to built-in audio.

Shortcuts: Space play/pause, R record, Home to start, Cmd+T add track, Cmd+S save, Cmd+N new song, Cmd+O open.

Next milestones: editing and takes, metronome and count-in, mixer and effects, VST3/AU plugins, drum generator, export, automation and packaging.

## Licence

GPLv3. See `LICENSE`. Built on JUCE and Tracktion Engine.
