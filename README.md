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

Milestones 1 and 2 are in place.

**Recording**
- Songs are folders (`My Song.tracksmith/`) holding `Song.tracksmithedit` and an `Audio/` folder with every take.
- Any audio interface; each input channel is its own mono input; one armed track per input.
- "Hear yourself" switch for live monitoring; 128-sample buffer by default; Bluetooth devices flagged.
- Metronome (never in exports), count-in, loop recording with takes, punch in/out.
- Latency calibration (Audio > Measure Latency) with a loopback cable or headphones against a mic, or type a Recording offset in Audio Settings; corrects new takes and can shift older ones.
- Never lose a take: autosave, crash recovery, and recording stops safely with a reason if the interface, an input or the disk fails.

**Editing**
- Drag recordings left/right or onto other tracks (free by default, Shift for fine moves, snap selector for the grid), trim edges, drag fade handles; Move By... for an exact number of milliseconds.
- Split, duplicate, nudge, clip gain, fades, takes, all undoable.
- Tempo (drag, type or tap), time signature, markers, drag-and-drop import, a tuner on every track.

**Shortcuts**

| Key | Action | Key | Action |
|---|---|---|---|
| Space | Play / pause | R | Record |
| Return / Home | To start | L | Loop |
| P | Punch in/out | K | Metronome |
| Delete | Delete selected recording or track | S | Split at playhead |
| Cmd+D | Duplicate | Left / Right | Nudge (10 ms, or one grid step with snap on) |
| Option+Left / Right | Nudge 1 ms | Shift+drag | Fine drag |
| Up / Down | Select track | M / Shift+S / A | Mute / solo / arm track |
| G | Snap on/off | Shift+M | Add marker |
| Cmd+Z / Cmd+Shift+Z | Undo / redo | Cmd+T | Add track |
| Cmd+I | Import audio | Cmd+= / Cmd+- | Zoom |
| Cmd+, | Audio settings | Cmd+N / Cmd+O / Cmd+S | New / open / save |

Playback pauses by itself after the last recording.

Next milestones: mixer and effects (60+ ready-made effects), VST3/AU plugins, drum generator, export, automation and packaging.

To check the interface without launching the app: `./build/TracksmithSnapshot_artefacts/Debug/TracksmithSnapshot <song.tracksmith> out.png`.

## Licence

GPLv3. See `LICENSE`. Built on JUCE and Tracktion Engine.
