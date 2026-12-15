# Tracksmith: Design

Date: 2026-11-26
Status: draft for approval

## 1. What it is and why

Tracksmith is a native multitrack recording and production app (a DAW) for one musician working alone. The owner records guitars, vocals and other sources through an audio interface (a Focusrite today, but any interface the operating system sees must work), builds songs from those recordings plus generated drums, mixes them with built-in and third-party effects, and exports a finished audio file to send to people and to post on Instagram and similar platforms. Video is made in other software; Tracksmith only delivers the audio.

Success looks like: plug in the interface, open Tracksmith, record a song idea over a metronome or drum beat with no audible delay, shape it into a finished mix, and export a file that sounds right on a phone, without leaving the app.

## 2. Goals

- Record one or more tracks at once from any connected audio interface, with low-latency monitoring.
- See every recording as a waveform on a timeline; isolate (solo/mute), move, trim, split, line up and comp takes.
- A built-in effects library plus hosting of third-party VST3 and AU plugins.
- Metronome and a drum beat generator.
- Mixing (levels, pan, sends, master bus) and export to WAV, MP3 and FLAC at social-media-ready loudness.
- Native install. macOS first; the same codebase builds for Windows and Linux next, then iOS and Android.

## 3. Non-goals (for now)

- MIDI keyboards and virtual instruments (other than the built-in drums).
- Video of any kind (import, sync, or export).
- Cloud sync, collaboration, accounts, publishing straight to Instagram.
- Notation, score editing, pitch correction (see Limitations).

## 4. Anti-goals (it fails if any of these happen, even if features "work")

- Audible delay or crackles while monitoring a guitar through the app at a normal buffer size (128 samples or below at 48 kHz on the owner's Mac).
- Losing a take. If the app or a plugin crashes mid-recording, the audio captured up to that point must still be on disk and recoverable.
- A broken third-party plugin making the app unusable (it must be possible to skip or disable it).
- A cluttered, confusing screen. It should feel like a focused tool, not a cockpit.

## 5. Constraints

- Development machine: Apple M4 Pro, macOS 26, Xcode 27 installed; CMake and Ninja must be installed (Homebrew available).
- Plugin hosting needs a C++ audio engine; this rules out web/Electron and Rust stacks.
- Desktop plugin formats do not exist on phones: iOS can host only AUv3; Android has no standard format.
- Licensing: JUCE and Tracktion Engine are free for personal and open-source use (Tracktion Engine is GPLv3 or commercial; JUCE needs its own licence). Selling Tracksmith later will need paid licences above their revenue limits.

## 6. Approaches considered

1. **C++ with JUCE 8 and Tracktion Engine (chosen).** Tracktion Engine is an open-source DAW core on top of JUCE that already provides the project model (tracks, clips, takes), recording, playback, plugin hosting with delay compensation, tempo, automation and offline rendering. JUCE provides audio device access on every platform, the UI toolkit, and DSP building blocks. Cost: the UI is drawn in C++, so polish takes deliberate effort.
2. **Same C++ engine with a web-technology UI** (React inside a webview). Faster to make pretty, but adds a bridge between UI and engine, makes the waveform/timeline views slower, and complicates mobile. Rejected.
3. **Rust with a web UI.** VST3 hosting in Rust is immature and AU hosting barely exists. Rejected.

The owner picked approach 1.

## 7. Decisions made

### 7.1 Stack and build

- C++20, JUCE 8 and Tracktion Engine, both pinned to exact versions as git submodules under `libs/`.
- CMake (with Ninja) as the only build system; one `CMakeLists.txt` at the root producing the `Tracksmith` app target and a `TracksmithTests` target.
- Tracksmith itself is licensed GPLv3, which keeps the use of Tracktion Engine and JUCE free and compliant. (Builder's call, revisit if the owner ever wants to sell it.)
- macOS build is a universal (arm64 + x86_64) `.app`, packaged as a `.dmg`. Code signing and notarization need an Apple Developer account; until then the app is built and run locally unsigned.

### 7.2 Platforms and phases

- **Phase 1 (this design): macOS.** All features below.
- **Phase 2: Windows and Linux.** Same code; audio via WASAPI (plus ASIO if the Steinberg SDK is added) on Windows and ALSA/JACK on Linux; plugins as VST3 (and LV2 on Linux if Tracktion supports it cleanly). CI builds all three desktops.
- **Phase 3: iOS and Android.** Needs a touch-first UI layout; plugin hosting becomes AUv3 on iOS and none on Android.

The code must stay portable from day one: no macOS-only APIs outside clearly separated platform files.

### 7.3 Audio setup

- Settings screen: choose input/output device, sample rate (44.1/48/96 kHz), buffer size, and which input channels are enabled. Shows the measured round-trip latency.
- Remembers the last device; if the Focusrite (or whatever was used) is unplugged, falls back to built-in audio without crashing and says so.
- Recorded audio is automatically shifted by the reported device latency so takes line up with what was heard.

### 7.4 Projects and files

- A project is a folder, e.g. `My Song.tracksmith/`, containing the Tracktion edit file and an `Audio/` folder with every recording and imported file. Copying the folder moves the whole song.
- Autosave every minute and on every recording stop; crash recovery on next launch.
- Recordings are written to disk while recording (Tracktion does this), so a crash keeps the captured audio.
- Import audio by drag and drop (WAV, AIFF, FLAC, MP3).

### 7.5 Recording

- Arm any number of tracks; each track picks a mono or stereo input from the interface.
- Input monitoring per track (off / on / auto), heard through the track's effects, so a guitar can be played through an amp sim live.
- Count-in (0, 1 or 2 bars), punch in/out range, loop recording that stacks takes, and choosing the best take per section (comping).
- Built-in tuner on any armed track.

### 7.6 Timeline and editing

- Track list on the left (name, colour, arm, solo, mute, monitor, volume), timeline with waveforms on the right, bar/beat ruler on top.
- Select, move, trim, split, duplicate, delete clips; fade in/out and crossfades; clip gain.
- Snap to grid (bar, beat, 1/8, 1/16, off), nudge, zoom and scroll, markers, loop region.
- Unlimited undo/redo.
- Tempo and time signature for the song (one tempo in v1; tempo changes later).

### 7.7 Mixer

- Per track: volume fader, pan, peak meter, insert effect chain (built-in or third-party, reorderable, bypassable), two sends.
- Two aux return buses by default (one with reverb, one with delay), and a master bus with its own insert chain and a final limiter.
- Automation lanes for volume, pan and any effect parameter (draw and edit points). This comes last in phase 1.

### 7.8 Built-in effects library

Each effect has its own simple panel and a few named presets:

| Category | Effects |
|---|---|
| Space | Reverb (room/hall/plate), Delay/Echo (tempo-synced, ping-pong) |
| Tone | 4-band parametric EQ with high/low cut, Tilt EQ |
| Dynamics | Compressor, Noise gate, Limiter, De-esser |
| Modulation | Chorus, Flanger, Phaser, Tremolo |
| Drive | Overdrive/Distortion, Guitar amp simulator with cabinet (impulse-response based) |
| Utility | Gain/trim, Stereo width, Tuner |

Use Tracktion's built-in plugins where they exist and are good enough; write the rest with JUCE's DSP module.

### 7.9 Third-party plugins

- Scan VST3 and AU on macOS from the standard folders plus user-added folders.
- Scan in a separate process so a plugin that crashes during scanning is put on a skip list, not fatal.
- Plugins open their own editor windows; their state saves with the project; latency is compensated automatically.
- A plugin manager screen lists found, failed and disabled plugins with a rescan button.
- The app is native Apple Silicon, so Intel-only plugins are not loaded; they show in the plugin manager as "Intel-only, not supported". No bridge is built in phase 1. (Builder's call; most current plugins ship universal builds.)

### 7.9a Low-latency monitoring (builder's call)

- A "low-latency monitoring" toggle, on by default while recording: plugins that report extra latency (lookahead limiters, linear-phase EQ, some amp sims) on the master bus and on monitored tracks are temporarily bypassed while recording, so the delay heard is only the interface round trip. The plugins come back for playback and export.

### 7.10 Metronome

- On/off, volume, accented downbeat, subdivisions, count-in only option, and a choice of click sounds.
- Click is never included in exports.

### 7.11 Drum beat generator

- A drum track holds pattern clips on the timeline, like audio clips. Each pattern is a step grid (16 or 32 steps per bar, per drum sound, with velocity), editable in a bottom-panel step editor.
- A style library of ready patterns with a main groove, variation and fill each: rock, pop, funk, hip-hop, R&B, reggae, ballad, shuffle/blues, metal, bossa nova, house, lo-fi. Drag a style onto the drum track to fill a section.
- Swing and humanize (small timing and velocity variation).
- Kits:
  - Synthesized kits (classic drum-machine style and an electronic kit) generated in code, so there are no licensing questions and they always work offline.
  - One acoustic kit built from CC0 (public domain) samples, bundled with the app.
  - Load any folder of WAV files as a custom kit.
- The drum track renders through the same mixer and effects as any other track.

### 7.12 Export

- Export the whole song or the loop region as WAV (16/24-bit, 32-bit float), MP3 (128 to 320 kbps) or FLAC, at 44.1 or 48 kHz.
- Optional stems export (one file per track).
- Loudness: a master LUFS meter, and an export option to normalize to a target (default -14 LUFS integrated, -1 dBTP true-peak ceiling) so songs sound right on Instagram and streaming.

### 7.13 Look and layout

Dark theme, one window:

```
+---------------------------------------------------------------+
| Transport: rec play stop loop | 120 BPM 4/4 | click | LUFS    |
+-----------+---------------------------------------+-----------+
| Track     | Bar ruler / markers                   | Browser:  |
| headers   |  [waveform clips ........]            | Effects   |
| (arm, S,  |  [waveform clips ....]                | Plugins   |
|  M, vol)  |  [drum pattern clips ][  ][  ]        | Drum      |
|           |                                       | styles    |
+-----------+---------------------------------------+ Files     |
| Bottom panel tabs: Mixer | Effects chain | Drum editor        |
+---------------------------------------------------------------+
```

Keyboard shortcuts for the common actions (space = play/stop, R = record, S/M = solo/mute, Cmd+Z, etc.).

### 7.14 Testing

- Unit tests for project model operations, drum pattern generation, export settings and loudness maths.
- Offline render tests: build a small project in code, render it, check the output (length, silence where expected, peak and LUFS levels).
- A manual checklist run with the real Focusrite: latency feel, recording alignment, unplugging mid-session, a crashing plugin.

### 7.15 Video

Put your song and your camera together: synced, trimmed, faded, vertical for Reels, and graded. Video is a third card on the start screen, in its own window with its own menu, like Karaoke; Studio, Karaoke and Video can all be open.

- Import: drop or choose a video (MOV, MP4 or M4V; anything ffmpeg reads, including iPhone HEVC and HLG) and a song (any audio file Tracksmith reads, or a Studio export). The song is optional: without one, the camera's own sound is used.
- Sync: the song is lined up with the camera's sound automatically. The offset is shown ("Song starts 2.48 s into the video") with Earlier and Later nudges (10 ms, Shift for one frame) and a Sync again button. If no confident match is found, it says so and leaves the song at 0.
- Trim: drag the start and end of the clip on the timeline; the song is cut to the same range. A time readout shows the length.
- Fades: handles on the clip's top corners, like Studio's clips; one fade-in and one fade-out, applied to picture (to black) and sound together. Defaults: 1.0 s in, 2.0 s out.
- Shape: Landscape or Portrait, preselected from the source's displayed orientation (width at least height is Landscape). Each has format presets in a dropdown, the first being the default. Landscape: YouTube 16:9 (1920x1080), YouTube 4K 16:9 (3840x2160, offered only when the source's largest 16:9 crop is at least 2160 tall), Cinematic 2.39:1 (1920x804) and Square 1:1 (1080x1080). Portrait: Reels / Shorts / TikTok 9:16 (1080x1920), Instagram post 4:5 (1080x1350) and Square 1:1 (1080x1080). Old projects open as Landscape / YouTube 16:9 or Portrait / Reels.
- Zoom: 1.0x to 2.0x with a live readout ("1.4x"), starting at 1.0x in every format and saved per project. 1.0x is the largest crop of the output's shape that fits the source; when the output's shape matches the source's at 1.0x there is no crop at all (the whole frame).
- Face follow: after import, a background pass finds faces ("Finding your face... 40%"). Whenever the crop follows a face (any crop other than the whole frame), a Pick face button is shown: clicking a face in the preview (or just clicking while paused) marks whose face to follow; with one face it is picked automatically. The face sits 0.30 from the top of the crop, which pans smoothly (0.6 s) and never leaves the picture. Anyone seen beside the singer is never followed.
- Look: presets Natural (no change), Studio (the default), Moody and Warm are starting points; eight sliders are always shown and live: Brightness, Contrast, Highlights, Shadows, Saturation, Warmth, Tint (green to magenta) and Vignette. Moving a slider shows the preset label as "Custom"; double-clicking a slider resets it, and Back to preset clears them all. The preview shows exactly what export makes, and a Before/After hold button compares.
- Export: one button. MP4, H.264 (CRF 17), AAC 256 kbps, to `~/Music/Tracksmith Exports/<video name>.mp4`, never overwriting ("name 2.mp4"), with a progress bar and Cancel and "Show in Finder" ("Show in Explorer" on Windows, "Show in Files" on Linux) when done. It runs in the background and the window stays usable.
- Saved: each video project autosaves as a folder in `~/Music/Tracksmith/Video/<name>/` (`video.json`, the face path cache and a proxy). New video and Open recent are in the window menu; the last one reopens with the window.
- Setup: a Video tools (ffmpeg) item. On the Mac it installs ffmpeg with one click through Homebrew. On Windows and Linux it shows the one-line command that installs ffmpeg (`winget install Gyan.FFmpeg`, `sudo apt install ffmpeg`), and its Install button fetches the face finder's model (faces are found with Apple's Vision on the Mac, so there is nothing to fetch there). Until ffmpeg is installed the Video window shows an "Install video tools" button that opens Setup.
- All video work happens in ffmpeg and ffprobe child processes, never inside the app, so a bad file can't crash Tracksmith; they are stopped when a job is cancelled or the window closes. Frames are streamed, never collected, so memory stays flat for any file size.

## 8. Build order for phase 1

1. Engine skeleton: app window, audio device settings, play a file, record one track and play it back.
2. Multitrack timeline and editing, projects on disk, autosave, undo.
3. Metronome, count-in, loop recording and takes.
4. Mixer and the built-in effects library.
5. Third-party plugin scanning and hosting.
6. Drum generator.
7. Export and loudness.
8. Automation, polish, shortcuts, packaging into a `.dmg`.

Each step ends with something the owner can open and use.

This order is also the priority order (builder's call): if time runs short, the later steps shrink first. Within step 4, Tracktion's stock plugins are used wherever they exist, and only missing effects get new DSP; the de-esser, flanger, tilt EQ and stereo width are the first to defer if needed.

## 9. Known limitations (to revisit later)

- No pitch correction (Auto-Tune style) and no time-stretch editing of recordings in phase 1.
- Drum sounds: synthesized kits plus one CC0 acoustic kit. High-quality multi-sampled commercial kits are not freely licensable; the owner can load their own samples.
- Guitar cabinet impulse responses: a few freely licensed IRs will be bundled if suitable CC0/permissive ones are found; otherwise the amp sim uses a modelled cabinet and the owner can load their own IR files.
- A third-party plugin that crashes during playback (not scanning) can still take the app down, because plugins run in the app's process. Autosave and on-disk recording limit the damage.
- Unsigned macOS builds need a right-click > Open the first time.
- Intel-only (x86_64) plugins cannot be loaded by the native Apple Silicon app.
- Phones: no VST/AU desktop plugins; iOS gets AUv3 only, Android none.
- Selling the app later needs commercial JUCE/Tracktion licences.

## 10. Left to the builder

- Exact JUCE and Tracktion Engine versions to pin.
- Internal code structure, class names, file layout beyond what is stated.
- Which Tracktion built-in plugins are good enough versus writing new DSP.
- MP3 encoder choice (must be licence-compatible with GPLv3, e.g. LAME).
- Exact drum patterns, synthesized drum sound design, colour palette and fonts.
- Test framework (JUCE's UnitTest or Catch2).
