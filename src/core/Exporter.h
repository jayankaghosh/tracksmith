#pragma once

#include "Session.h"
#include "Loudness.h"

namespace ts
{
/** What to export and how. */
struct ExportSettings
{
    enum class Format { wav, mp3, flac };

    Format format = Format::wav;
    int bitDepth = 24;            // WAV: 16, 24 or 32 (float). FLAC: 16 or 24.
    int mp3Kbps = 320;            // 128, 192, 256 or 320
    double sampleRate = 48000.0;  // 44100 or 48000
    bool loopRegionOnly = false;
    bool stems = false;           // also one file per track, in "<name> stems/" next to the mix
    bool normalise = true;
    double targetLufs = -14.0;
    double ceilingDbtp = -1.0;
    juce::File destination;       // the mix file; its extension is set from the format

    static juce::String extensionFor (Format);
};

/** Ready-made settings for the usual jobs. */
struct ExportPreset
{
    juce::String name, description;
    ExportSettings settings;
};

/** "For video and Instagram", "To send to people", "Master", "Lossless". */
const std::vector<ExportPreset>& exportPresets();

/** Where exports go unless you choose another place: ~/Music/Tracksmith Exports */
juce::File defaultExportsDir();

/** The first preset, saving to "~/Music/Tracksmith Exports/<song name>.<ext>". */
ExportSettings defaultExportSettings (const Session&);



struct ExportResult
{
    bool ok = false;
    juce::String error;
    juce::String warning;            // set when the exporter had to step in (e.g. stop a too-hot mix clipping)
    juce::Array<juce::File> files;   // the mix first, then any stems
    LoudnessResult loudness;         // of the exported mix
};

/** An export in two halves: rendering reads the song, so it runs on the message thread; finishing
    (normalising, measuring, encoding, writing) touches only these buffers, so it can run on any thread. */
struct ExportJob
{
    ExportSettings settings;
    double sampleRate = 48000.0;
    juce::AudioBuffer<float> mix;
    std::vector<std::pair<juce::String, juce::AudioBuffer<float>>> stems;   // file name, audio
    ExportResult result;
};

/** Message thread. Returns false (with job.result.error set) if there's nothing to export or it can't render. */
bool renderForExport (Session&, const ExportSettings&, ExportJob&, std::function<void (float progress)> onProgress = {});

/** Any thread. Fills job.result. */
void finishExport (ExportJob&, std::function<void (float progress)> onProgress = {});

/** Both halves in one go, on the message thread. Renders the song (or loop region) and writes it. Runs on the message thread; refuses while recording
    and stops playback first. The metronome is never included. */
ExportResult exportSong (Session&, const ExportSettings&, std::function<void (float progress)> onProgress = {});

/** Gain to the target loudness, then a lookahead limiter so the true peak stays under the ceiling.
    Silence comes back unchanged. */
juce::AudioBuffer<float> normaliseLoudness (juce::AudioBuffer<float>, double sampleRate, double targetLufs, double ceilingDbtp);

/** A file name macOS, Windows and Linux all accept ("Verse 1: take/2" becomes "Verse 1- take-2"). */
juce::String safeFileName (const juce::String&);

/** Writes a buffer in the given format (dithered to 16-bit when asked). */
bool writeAudioFile (const juce::AudioBuffer<float>&, double sampleRate, const ExportSettings&, const juce::File&, juce::String& error);
}
