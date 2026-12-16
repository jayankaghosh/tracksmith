<div align="center">

<img src="docs/images/karaoke.png" alt="Tracksmith karaoke: lyrics lighting up as they're sung, with every singer's take beside them" width="100%">

# Tracksmith

### Every song is yours to sing.

A home recording studio and a karaoke machine in one Mac app, built for people who make music at home.

</div>

---

## Why Tracksmith

I record music at home. Most recording software is built for engineers in big studios: a hundred menus, a manual to read, and a tiny delay between singing and hearing yourself that makes every take feel wrong.

So I made the app I wanted. Plug in a mic, press record, and get a song that sounds finished. And when I just want to sing, give me any song, take the singer out, and put the words on screen.

Tracksmith was built entirely with **Claude**, for my own use, shaped one session at a time around the way I actually record.

---

## Three ways to make music

### 🎚️ Studio: record, mix, finish

<img src="docs/images/studio.png" alt="Studio: tracks, recordings, drums and a mixer" width="100%">

- **Record without the lag.** Your voice comes back to your headphones instantly, so singing along feels natural.
- **Never lose a take.** Everything saves as you go, and even if the app or your audio interface stops mid-song, your recording is kept.
- **Sound good from the first take.** More than 30 studio effects (reverb, echo, compression, EQ, auto-tune and more), plus ready-made chains like *Vocal*, *Acoustic Guitar* and *Master Bus*. Put an effect on a whole track or on just one line you sang.
- **Drums on tap.** Pick a style, get a drummer. No programming needed.
- **Use your plugins.** Your favourite instruments and effects work too.
- **One window per song**, opened and saved like any document. Export a finished MP3, WAV or FLAC ready to share.

### 🎤 Karaoke: sing anything

<img src="docs/images/effects.png" alt="Choosing effects for your voice while you sing" width="100%">

- **Any song, no vocals.** Drop in a song file or paste a link, and Tracksmith takes the singer out right on your Mac.
- **Lyrics that follow along.** The words are found for you and light up as they're sung. For songs whose lyrics aren't online, such as Bengali or Hindi songs, Tracksmith listens and writes them down. Show them in their own script, or in English letters.
- **Sound like the record.** One click makes your voice match the original singer: their level, tone, compression, reverb and echo.
- **Hear yourself, polished.** Add effects to your live voice and hear them as you sing, with nothing out of sync.
- **Everyone gets a turn.** Every recording is kept as its own take, so friends can sing the same song after you. Name each take, set its volume, give it its own effects, or play two together for a duet.
- **Your songs, ready next time.** Every song you've prepared waits in your library and opens instantly.

### 🎬 Video: your song, on camera

<img src="docs/images/video.png" alt="Video: the camera's picture cropped to 9:16 on the singer's face, with the look sliders and the song lined up under it" width="100%">

- **Your song and your camera, in sync.** Drop in a video and your finished song, and Tracksmith lines the song up with the camera's sound for you. Nudge it earlier or later if you like.
- **Trim and fade.** Drag the start and end of the clip, and pull the fade handles on its corners. Picture and sound fade together.
- **The right shape for every site.** Landscape for YouTube (or 4K, when your camera shot it), Cinematic and Square; Portrait for Reels, Shorts and TikTok, or an Instagram post.
- **It follows your face.** The crop keeps the singer in frame as they move, and Zoom brings you closer. Pick whose face to follow when there's more than one person.
- **Look your best.** Start from Natural, Studio, Moody or Warm, then fine-tune with eight sliders: brightness, contrast, highlights, shadows, saturation, warmth, tint and vignette. What you see is exactly what you get.
- **One click to share.** Export a ready-to-post MP4 while you keep working.

---

## Set up in one click

<div align="center">
<img src="docs/images/setup.png" alt="Setup: everything Tracksmith needs, checked and installed" width="70%">
</div>

The first time you open Tracksmith, it checks what it needs: microphone access, the vocal remover, song links, lyrics-by-listening and the video tools. Anything missing installs with one click, straight from its official source.

---

## Install

Tracksmith runs on **macOS**, as two apps each built for its own chip:

- **Apple Silicon** (M1 and later), macOS 12 or later
- **Intel**, macOS 13.4 or later

Windows, Linux, Android and iPhone versions are on the way.

There's no download yet, so for now you build it yourself. It takes about fifteen minutes.

**1. Get the tools** (once): install [Xcode](https://apps.apple.com/app/xcode/id497799835) from the App Store, then in Terminal:

```bash
brew install cmake ninja
```

**2. Get Tracksmith:**

```bash
git clone https://github.com/jayankaghosh/tracksmith.git
cd tracksmith
git -C libs/tracktion_engine config submodule.modules/juce.url https://github.com/juce-framework/JUCE.git
git submodule update --init --recursive
```

**3. Build it and put it in Applications:**

```bash
tools/build-release.sh $(uname -m)
tools/install-app.sh
```

Open **Tracksmith** from Applications or Spotlight. Setup walks you through the rest.

---

<div align="center">

Made at home, for home recording. ❤️

<sub>Songs from links are for your own personal practice only. Please respect artists and their copyright.</sub>

<sub>For developers: build details, tests and how it works are in <a href="docs/DEVELOPING.md">docs/DEVELOPING.md</a>.</sub>

</div>
