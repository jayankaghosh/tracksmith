# Developing Tracksmith

A multitrack recording and music production app: record from any audio interface, edit, mix with built-in and VST3/AU effects, generate drum beats, and export finished songs.

## Build (macOS)

For karaoke, fetch the vocal model and ONNX Runtime once (kept out of git): `tools/fetch-karaoke.sh` (both chips) or `tools/fetch-karaoke.sh arm64`. Each Mac chip gets its own runtime and headers in `third_party/onnxruntime/<chip>`: 1.31.1 for Apple Silicon, 1.23.2 for Intel (its last Intel Mac release, macOS 13.4+). Without them the app builds and runs, minus vocal removal.

Lyrics by listening uses whisper.cpp (`libs/whisper.cpp`, a submodule, MIT). For its tests, put Whisper's small model in `third_party/whisper/ggml-base.bin` (from huggingface.co/ggerganov/whisper.cpp, SHA-1 `465707469ff3a37a2b9b8d8f89f2f99de7299dac`); the app's Setup installs the multilingual model on each Mac.


Requirements: Xcode, CMake 3.25+, Ninja (`brew install cmake ninja`).

```bash
git -C libs/tracktion_engine config submodule.modules/juce.url https://github.com/juce-framework/JUCE.git
git submodule update --init --recursive
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/TracksmithTests_artefacts/Debug/TracksmithTests
open build/Tracksmith_artefacts/Debug/Tracksmith.app
```

Apple Silicon and Intel are separate apps, each built for its own chip (no universal binary, so neither gives anything up): a build is for this Mac's chip unless `-DCMAKE_OSX_ARCHITECTURES=arm64` or `x86_64` says otherwise. `tools/build-release.sh` builds both Release apps and zips them into `dist/` (`Tracksmith-<version>-AppleSilicon.zip`, `Tracksmith-<version>-Intel.zip`); `tools/build-release.sh $(uname -m)` builds just this Mac's. The Intel test suite runs on Apple Silicon through Rosetta: `cmake -B build-x86_64 -G Ninja -DCMAKE_OSX_ARCHITECTURES=x86_64 && cmake --build build-x86_64 --target TracksmithTests && arch -x86_64 build-x86_64/TracksmithTests_artefacts/Debug/TracksmithTests`. Then `tools/install-app.sh` copies this Mac's build into /Applications (for Spotlight and Launchpad; songs double-clicked in Finder open that copy). Run the script again after each Release build.

## Build (Windows, x64)

Requirements: Visual Studio 2022 with "Desktop development with C++" (it includes CMake). Optional: the Steinberg ASIO SDK for the lowest-latency audio, and the Vulkan SDK so lyrics by listening runs on the GPU (without it, whisper.cpp runs on the CPU with AVX2).

```powershell
git -C libs/tracktion_engine config submodule.modules/juce.url https://github.com/juce-framework/JUCE.git
git submodule update --init --recursive
powershell -ExecutionPolicy Bypass -File tools\fetch-karaoke.ps1
cmake -B build -A x64 -DASIO_SDK_DIR=C:/path/to/asiosdk
cmake --build build --config Debug
.\build\TracksmithTests_artefacts\Debug\TracksmithTests.exe
.\build\Tracksmith_artefacts\Debug\Tracksmith.exe
```

Leave out `-DASIO_SDK_DIR` to build without ASIO (WASAPI and DirectSound only); Steinberg's licence doesn't allow the SDK in this repository. `fetch-karaoke.ps1` puts ONNX Runtime 1.31.1 for x64 in `third_party\onnxruntime\win-x64`; the build copies `onnxruntime.dll` next to each exe (ahead of the older copy Windows keeps in System32) and the model into `Models` beside `Tracksmith.exe`. Setup's tools and models go in `%LOCALAPPDATA%\Tracksmith`. VST3 plugins are hosted; AU is Mac only.

## Build (iPhone)

The iPhone app is its own target (`ios/`, built only when CMake is configured for iOS): Karaoke (a song from Files or the Music library, vocals removed on the phone, synced lyrics with English letters for Bengali and Hindi, lyrics by listening, takes with effects, Sound like the record, share an MP3) and Record (a few tracks over a backing or a click, the built-in effects, share the mix). Song links aren't offered: yt-dlp can't run on iOS.

Requirements: Xcode, CMake 3.25+. Once: `tools/fetch-ios.sh` puts ONNX Runtime 1.31.1 for iOS (the static xcframework from the same NuGet package the Mac uses) and the vocal model in `third_party/ios` (about 225 MB). The vocal model ships inside the app; Whisper's listening model (large-v3-turbo, 5-bit, 574 MB) is downloaded by the app the first time you ask it to listen for lyrics.

- Simulator: `tools/build-ios.sh` (the app lands in `build-ios-sim/TracksmithMobile_artefacts/Debug/Tracksmith.app`).
- Xcode project: `tools/build-ios.sh xcode`, then open `build-ios/Tracksmith.xcodeproj`.

### Putting it on your iPhone (free Apple ID)

1. Xcode > Settings > Accounts > + > Apple ID, and sign in. Xcode makes a free "Personal Team" for you.
2. Find your team ID: in that Accounts pane select the team (it shows as "Your Name (Personal Team)"); or after step 4, Xcode shows it under Signing & Capabilities. It is ten letters and digits.
3. Generate the project with your team (never committed: it comes from the environment or the CMake setting `TS_IOS_TEAM_ID`):
   ```bash
   TRACKSMITH_TEAM_ID=ABCDE12345 tools/build-ios.sh xcode
   ```
4. Open `build-ios/Tracksmith.xcodeproj`, pick the `TracksmithMobile` scheme and your iPhone (connected by cable the first time) at the top, then Signing & Capabilities: check that Team is your Personal Team. If Xcode says the bundle ID is taken, set another: `cmake -B build-ios -DTS_IOS_BUNDLE_ID=com.yourname.tracksmith`.
5. On the iPhone, turn on Developer Mode: Settings > Privacy & Security > Developer Mode (it restarts the phone). It appears after Xcode has seen the phone once.
6. Press Run. The first time, the phone refuses to open the app: Settings > General > VPN & Device Management > your Apple ID > Trust.
7. Free signing lasts 7 days. When the app stops opening, connect the phone and press Run again (your songs stay).

From the command line instead of step 4 and 6: `TRACKSMITH_TEAM_ID=ABCDE12345 tools/build-ios.sh device`, then install `build-ios/TracksmithMobile_artefacts/Debug/Tracksmith.app` with Xcode's Devices window.

### What the iPhone app does for latency and safety

- The audio session is play-and-record with a 128-sample buffer (iOS rounds it to what the phone allows) and, with headphones, measurement mode, which turns off iOS's processing of the mic.
- Bluetooth headphones never take the mic: the hands-free profile is telephone quality, so the phone's own mic is used and the music plays over Bluetooth at full quality. Bluetooth's delay is shown, takes are lined up by the latency iOS reports, and Hear yourself is only offered with wired headphones.
- A call, Siri or an alarm stops the recording and keeps the take; going to the background saves everything, and a take keeps recording in the background (the app has the background audio mode, which free signing allows).
- Takes, songs and exports live in the app's Documents folder, which the Files app shows under On My iPhone > Tracksmith.

GitHub Actions (`.github/workflows/build.yml`) builds and runs the tests on Windows and macOS for every push.

To write a small demo song for checking the UI: `TRACKSMITH_DEMO_DIR=/some/folder ./build/TracksmithTests_artefacts/Debug/TracksmithTests Fixtures`.

## Build (Linux)

Ubuntu 22.04 or later, x86_64, with GCC 11+ or Clang 14+, CMake 3.25+ and Ninja. The packages JUCE and Tracksmith need:

```bash
sudo apt install build-essential cmake ninja-build pkg-config patchelf \
    libasound2-dev libjack-jackd2-dev ladspa-sdk libcurl4-openssl-dev \
    libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev \
    libxinerama-dev libxrandr-dev libxrender-dev libxi-dev libegl-dev libglu1-mesa-dev mesa-common-dev \
    libvulkan-dev glslc spirv-headers ffmpeg
```

WebKit2GTK isn't needed: the app has no web view (`JUCE_WEB_BROWSER=0`). On Ubuntu 22.04 the CMake in apt is too old; use Kitware's apt repository or `pip install cmake`.

```bash
git -C libs/tracktion_engine config submodule.modules/juce.url https://github.com/juce-framework/JUCE.git
git submodule update --init --recursive
tools/fetch-karaoke-linux.sh          # optional: vocal removal (ONNX Runtime 1.31.1 with CUDA, and the model)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/TracksmithTests_artefacts/Debug/TracksmithTests
./build/Tracksmith_artefacts/Debug/Tracksmith
tools/make-appimage-linux.sh          # Release build packed as Tracksmith-x86_64.AppImage
```

How Linux gets the best of each part:

- **Audio:** JACK first (PipeWire's JACK on current Ubuntu, or jackd), chosen once when its server runs, asking PipeWire for a 128-sample period; ALSA is the fallback. Real-time scheduling needs the user in the `audio` group with real-time rights: Setup checks and names the fix (`sudo usermod -aG audio $USER`, then log out and in). Direct monitoring never goes to the onboard sound chip (a laptop's speakers), only to an interface.
- **Plugins:** VST3 and LV2.
- **Vocal remover:** ONNX Runtime's CUDA build. With an NVIDIA card, its driver, CUDA 13 and cuDNN 9 it runs on the GPU; otherwise on the CPU, on half the cores.
- **Lyrics by listening:** whisper.cpp's backends are loaded at run time: the best CPU variant for the machine (AVX2 and up), plus Vulkan when the machine has a Vulkan driver. The Vulkan backend is built when `libvulkan-dev` and `glslc` are installed with `spirv-headers` (`-DTS_WHISPER_VULKAN=OFF` turns it off); the CUDA backend with `-DTS_WHISPER_CUDA=ON` and the CUDA toolkit. ggml's own threads are used, not OpenMP's, which spin beside the audio thread.
- **Background work** (vocal removal, lyrics, downloads) runs with batch scheduling and a lower priority than the audio engine.
- **Song links:** yt-dlp's Linux build, checked against its published SHA-256 (Setup puts it in `~/.local/share/Tracksmith/Tools`), and ffmpeg (`sudo apt install ffmpeg`) to turn the audio into FLAC.
- **Menus:** each window has its own menu bar.

`.github/workflows/linux.yml` builds and runs the tests on Ubuntu for every push.

## Build (Android)

The phone app is its own build: `android/` (Gradle, plus `android/CMakeLists.txt` for the native code) and `src/mobile/`. It shares the desktop's effects, lyrics, Bengali/Hindi letters, vocal model code, voice matching, loudness and take repair, but not its Tracktion engine or windows: it has its own low-latency audio engine on Oboe (AAudio) and a touch interface. Android 10 or later, 64-bit ARM.

Requirements (macOS shown): a JDK 17+ (`brew install openjdk@21`), the Android command-line tools (`brew install --cask android-commandlinetools`), then:

```bash
sdkmanager --sdk_root=$HOME/Library/Android/sdk "platform-tools" "platforms;android-35" "build-tools;35.0.0" "ndk;28.2.13676358" "cmake;3.31.6"
tools/build-android.sh
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

`build-android.sh` runs `tools/fetch-android.sh` (ONNX Runtime 1.31.1 for Android from Maven Central, 55 MB, checked by SHA-256, into `third_party/onnxruntime/android`) and Gradle, capped at three jobs. The vocal model isn't in the APK: the app downloads it (165 MB, SHA-256 checked) the first time a song is prepared. To try it in an emulator, add `"emulator" "system-images;android-35;google_apis;arm64-v8a"` and create a device with `avdmanager`.

What the phone app does:
- **Sing**: pick any song on the phone (Android's own picker; MP3, AAC/M4A, FLAC, Ogg, Opus or WAV, decoded by MediaCodec), the vocals are taken out on the phone with a progress ring (the vocal model needs about 3.5 GB, so phones with under 7 GB of RAM, and emulators, use a quick centre cut instead that keeps the bass), synced lyrics come from LRCLIB lined up with the singing and are shown big, with Bengali and Hindi in English letters. Takes are recorded straight to disk, each kept as its own take; Mix has the mic, music and original-singer levels, every take's level, name and effects, and "Like the record" to make a take sound like the original singer.
- **Record**: takes layered over music from the phone or a click, with any of the 31 built-in effects and their presets per take.
- Export mixes everything to -14 LUFS as a 192 kbps MP3, then Share (Android's share sheet) or Save to phone.
- Latency first: Oboe at the smallest buffer the phone offers, stepping up only if it glitches (and never during a take); you hear yourself straight from the audio callback through your effects, leaving out any that add delay; takes are placed allowing for the measured round trip.
- Never lose a take: a take is written as it's sung; it's finished and saved when the app goes to the background, and one cut short by a crash is repaired and listed next time the song opens.
- Not on the phone: song links (yt-dlp doesn't run on Android), lyrics by listening, the arranger, drums and third-party plugins.

## Status

Milestones 1 to 6, karaoke mode and Video mode are in place.

**Recording**
- Songs are folders (`My Song.tracksmith/`) holding `Song.tracksmithedit` and an `Audio/` folder with every take. Finder shows each as one document; double-click to open it.
- Each song opens in its own window (Window menu to switch); the songs open at quit come back at launch. Only one song uses the audio interface at a time: the one in front, unless another is still playing or recording. Play in one window stops the other; nothing else can start while a song records.
- New songs are "Untitled", "Untitled 1"...; Save names one the first time, Save As copies a song, Rename Song (or click its name) renames it. An untouched new song leaves nothing behind when closed.
- Any audio interface; each input channel is its own mono input; one armed track per input.
- "Hear yourself" switch for live monitoring, with or without a track: armed tracks are heard through their effects, every other input straight from the interface; 128-sample buffer by default; Bluetooth devices flagged.
- Metronome (never in exports), count-in, loop recording with takes, punch in/out.
- Latency calibration (Audio > Measure Latency) with a loopback cable or headphones against a mic, or type a Recording offset in Audio Settings; corrects new takes and can shift older ones.
- Never lose a take: autosave, crash recovery, and recording stops safely with a reason if the interface, an input or the disk fails.

**Editing**
- Drag a recording by its name bar left/right or onto other tracks (free by default, Shift for fine moves, snap selector for the grid), trim edges, drag fade handles; Move By... for an exact number of milliseconds.
- Split, duplicate, nudge, clip gain, fades, takes, all undoable.
- Effects on part of a recording: drag across its waveform to select a part, then drag in or double-click any effect, chain or plugin. That part is split off into its own recording carrying the effect (one undo step); reverb and echo tails ring on after it. Click the part to see and change its effects; Escape drops the selection.
- Tempo (drag, type or tap), time signature, markers, drag-and-drop import, a tuner on every track.

**Mixing and effects**
- Mixer with a strip per track, Reverb and Delay send buses and their return strips, and the master. New songs get a master limiter.
- 31 built-in effects with 72 ready-made presets, in six groups:
  - Space: Reverb, Convolution Reverb (room, hall, plate, spring), Delay, Ping-Pong Delay, Tape Echo
  - Tone: EQ, Tilt EQ, Filter with sweep, Auto-Wah
  - Dynamics: Compressor, Limiter, Noise Gate, Noise Reduction, De-esser, Transient Shaper, Multiband Compressor
  - Modulation: Chorus, Flanger, Phaser, Tremolo, Vibrato, Rotary Speaker, Stereo Widener
  - Drive & Amp: Overdrive, Amp + Cab, Tape, Distortion / Fuzz, Bitcrusher
  - Pitch & Utility: Auto-Tune (key, scale, retune speed from natural to hard tune, keeps the voice's own tone), Pitch Shifter, Utility
- Ready-made chains: Vocal, Acoustic Guitar, Electric Clean, Electric Crunch, Bass DI and Master Bus.
- The Effects tab shows the selected track's chain (or the master's) as cards: drag to reorder, click the power icon to bypass, drag effects in from the library on the right.
- Low-latency mode: while recording, effects that would delay what you hear are paused and come back when you stop.
- Pitch shifting uses Signalsmith Stretch (MIT).

**Drums**
- Drum tracks play pattern clips on the timeline (track menu > Add drum track, or the Drums tab on the right).
- Twelve styles, each with a groove, a variation and a fill: Rock, Pop, Funk, Hip-hop, R&B, Reggae, Ballad, Shuffle / Blues, Metal, Bossa nova, House, Lo-fi. Double-click one to add four bars at the playhead (groove, groove, variation, fill), or drag it onto the timeline. Patterns fit the song's time signature and keep their beats when the tempo changes.
- The Drums tab at the bottom is a step editor: 16 or 32 steps per bar, click or drag to add hits, right-click (or Shift-click) for accent, soft and ghost hits, 1 to 8 bars, swing and humanize. Click a sound's name to hear it. Making a pattern clip longer repeats it.
- Kits made in code: Classic machine, Electronic, Studio (an acoustic-style kit, also synthesised; no sampled kit is bundled yet); or any folder of WAV/AIFF/FLAC files as a kit (named kick, snare, hat, open hat, tom, crash, ride...), which is how to use real acoustic drum samples. The kit plays through the track's effects and mixer strip and adds no delay.

**Third-party plugins (VST3 and Audio Units)**
- Plugins tab: Scan for plugins, then double-click an effect to add it to the selected track, or drag it onto a track or into the effects rack. Its own window opens when it is added; double-click its card (or Open plugin window) to bring it back.
- Scanning happens in a helper copy of the app, so a plugin that crashes or hangs can't take Tracksmith down; it is skipped and remembered. Intel-only plugins are recognised from their files and never loaded on Apple Silicon.
- Audio > Plugins... lists everything found, what was skipped and why, Intel-only plugins, and lets you hide plugins, rescan, try skipped ones again and add folders.
- Plugin settings are saved with the song and their delay is compensated. While recording with low latency, plugins that add delay are switched off for the take and come back after. A song whose plugin is missing still opens and plays (the plugin passes the sound through and keeps its settings); a plugin that crashes the app while a song loads is turned off until you try it again.
- Instruments (synths) are found but not used yet.

**Start screen and Setup**
- Tracksmith starts by asking Studio (everything below) or Karaoke. Either opens the other in its own window, and both stay open until closed; a song double-clicked in Finder opens in Studio.
- Setup checks what the app needs on this Mac and installs what's missing with one click: microphone access, the vocal remover, yt-dlp (with Homebrew, or yt-dlp's own build checked against its published checksums) and Whisper's multilingual model. Shown on first launch when something is missing; also in the menus and on the start screen.

**Karaoke mode**
- Drop a song, choose one, paste a link to it (YouTube today, in any of its forms: youtu.be, watch, Shorts, Music; playlist and radio parts are ignored, and only a clean link is passed on; a one-time personal-use agreement; yt-dlp downloads the audio only), or click one of the songs downloaded in the last three days. Once a song is open, New song offers the library, a file or a link, and Studio opens in its own window. The vocals are taken out on your Mac.
- Every prepared song is kept in Music > Tracksmith > Karaoke and listed in Your library (searchable, newest first), so it opens straight away next time without being processed again.
- Input and output pickers sit in the dock, next to the mic and Hear yourself.
- Synced lyrics are found by name (LRCLIB), the version that fits this recording's singing is chosen, and they are lined up with it, first as a whole (downloads often have a different intro), then line by line to where each phrase is sung. Find lyrics shows every version found (closest length first) to pick from, or listens to the singer in a chosen language. Shown large, each line filling in as it is sung, with the next lines below. Songs not found online (Bengali, lesser-known) are written down by listening with Whisper on the Mac's GPU (the model Setup installs), dropping lines nobody sings; pasted lyrics are timed to the singing; Earlier/Later nudges them. Bengali and Hindi lyrics can be shown in English letters ("Ami tomake bhalobasi") with the small switch on the lyrics, and back to their own script.
- Voices: the live card on top is your voice as you hear it now, with Hear yourself, its level and its effects; it is outlined until you record, red while you do, and then kept as a take below while a fresh live card (same effects and level) takes its place. Every take has its level, its effects, an on/off switch for playback (several together for a duet), and a menu to rename, match to the record or delete; coloured lanes under the timeline show where each take sang.
- Play, Record (always a new take), the mic with its input light, Hear yourself, the original voice faded in to sing along with, and Export (an MP3 in Music > Tracksmith Exports, with the takes that are switched on).
- Effects: any voice, live or recorded, opens Studio's effects rack (every effect and chain, presets, reorder, bypass, remove). New songs start with a voice chain that adds no delay: a leveller that lifts quiet singing, presence, a plate and a soft echo.
- Music and Original voice levels sit in the dock.
- Sound like the record (from a take's menu, or the dock for the newest take): your voice is made to sound like the record: its level against the music, EQ, compression, reverb and echo are set to match the original singer, measured from the separated vocal (one undo step; Sound like the record runs it again).

**Karaoke in Studio**
- File > Karaoke from a Song... (Cmd+Shift+K): pick any song (WAV, AIFF, FLAC, MP3...). Its vocals are taken out on your Mac by a trained model (HT-Demucs, vocals specialist), at about a quarter of the song's length on Apple Silicon, on the CPU on Intel.
- You get three tracks: the backing, the original vocal muted (unmute and turn it down to sing with a guide), and Your vocal, armed on your first free input with the Vocal chain and Hear yourself on. Press R to sing, then export as usual.
- Works on both Apple Silicon and Intel Macs; lyrics by listening runs on the GPU (Metal) on Apple Silicon and on the CPU (AVX2, Accelerate) on Intel. The model and ONNX Runtime come from `tools/fetch-karaoke.sh` (both MIT licensed, checked against fixed checksums) and are built into the app.

**Video mode**
- A third start-screen card and its own window (from the start screen or the other modes' menus). Import a video (MOV, MP4, M4V; anything ffmpeg reads, including iPhone HEVC and HLG) and optionally a song; without one, the camera's sound is used.
- Sync lines the song up with the camera's sound (Earlier/Later nudges, Sync again; no confident match leaves it at 0 and says so). Trim and one fade-in and fade-out on the timeline, for picture and sound together.
- Shape: Landscape or Portrait, preselected from the source, each with format presets (YouTube 16:9, YouTube 4K when the source's 16:9 crop is at least 2160 tall, Cinematic 2.39:1, Square; Reels / Shorts / TikTok 9:16, Instagram post 4:5, Square). Zoom 1.0x to 2.0x; no crop when the output's shape matches the source's at 1.0x. Otherwise the crop follows the picked face (Pick face), smoothed over 0.6 s and never leaving the picture.
- Look: Natural, Studio, Moody and Warm presets as starting points and eight sliders (Brightness, Contrast, Highlights, Shadows, Saturation, Warmth, Tint, Vignette). Preview and export share `VideoLook` and `FaceTrack`'s crops, so the preview is what export makes.
- Export: one click to an H.264 (CRF 17) / AAC 256 kbps MP4 in Music > Tracksmith Exports, in the background with progress and Cancel; written as `name.partial.mp4`, then renamed.
- Projects autosave as folders in Music > Tracksmith > Video (`video.json`, the face cache and a preview copy).
- Platforms: all video work runs in ffmpeg and ffprobe child processes, never in the app (a bad file can't crash it). Faces are found with Apple's Vision on both Macs (no model to ship), and with OpenCV's YuNet on the shipped CPU ONNX Runtime on Windows and Linux. The YuNet model (`face_detection_yunet_2023mar.onnx`, pinned to an opencv_zoo commit and its SHA-256) is fetched by `tools/fetch-karaoke.ps1` and `tools/fetch-karaoke-linux.sh` into `third_party/models`, or by Setup's Video tools item. ffmpeg comes from Homebrew through Setup on the Mac, and from the command Setup shows on Windows (`winget install Gyan.FFmpeg`) and Linux (`sudo apt install ffmpeg`).
- Known limits: PQ (HDR10) sources are only relabelled, not tone-mapped (HLG is converted properly); camera sound that starts later than the picture loses the gap; face follow has no appearance re-identification, so a stranger seen alone for a moment in a long gap can be taken for the singer; rendering the song before an export blocks the window briefly, with a message.

**Export**
- File > Export... (Cmd+E): WAV (16, 24 or 32-bit float), MP3 (128 to 320 kbps) or FLAC, at 44.1 or 48 kHz; the whole song, the loop region, and optionally one file per track (stems).
- Presets: For video and Instagram, To send to people, Master, Lossless.
- Loudness normalising to -14 LUFS with true peaks under -1 dB (EBU R128 / ITU-R BS.1770 via libebur128); a live LUFS readout in the top bar.
- MP3 encoding uses LAME (LGPL).

**Shortcuts**

| Key | Action | Key | Action |
|---|---|---|---|
| Space | Play / pause | R | Record |
| Return / Home / Cmd+Left | To start | L | Loop |
| End / Cmd+Right | To end (after the last recording) | | |
| P | Punch in/out | K | Metronome |
| Delete | Delete selected recording or track | S | Split at playhead |
| Cmd+D | Duplicate | Left / Right | Nudge (10 ms, or one grid step with snap on) |
| Option+Left / Right | Nudge 1 ms | Shift+drag | Fine drag |
| Up / Down | Select track | M / Shift+S / A | Mute / solo / arm track |
| G | Snap on/off | Shift+M | Add marker |
| Cmd+Z / Cmd+Shift+Z | Undo / redo | Cmd+T | Add track |
| Cmd+I | Import audio | Cmd+= / Cmd+- | Zoom |
| Cmd+E | Export | | |
| Cmd+, | Audio settings | Cmd+N / Cmd+O / Cmd+S | New / open / save |
| Cmd+Shift+S | Save as | Cmd+W | Close window |

Playback pauses by itself after the last recording.

Next milestones: automation and packaging.

To check CPU use on a Release build: `./build-rel/TracksmithTests_artefacts/Release/TracksmithTests Performance`. To check scanning against this Mac's Audio Units: `./build/TracksmithTests_artefacts/Debug/TracksmithTests PluginsLive`.

To check the interface without launching the app: `./build/TracksmithSnapshot_artefacts/Debug/TracksmithSnapshot <song.tracksmith> out.png` (or `--demo` for a generated five-track song). The Video window: `TracksmithSnapshot --video <video file or project folder> out.png [song] [seconds] [portrait]`.

## Licence

GPLv3. See `LICENSE`. Built on JUCE, Tracktion Engine, Signalsmith Stretch, libebur128 and LAME.
