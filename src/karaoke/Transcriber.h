#pragma once

#include "Lyrics.h"
#include <optional>

namespace ts
{
/** Lyrics by listening: Whisper (whisper.cpp, on this Mac's GPU) writes down the words of a separated
    vocal, with times. For songs whose lyrics can't be found online, such as Bengali or lesser-known songs. */
struct Transcriber
{
    /** Whisper is part of this build (Apple Silicon). */
    static bool isBuiltIn();

    /** The model to use: the multilingual one Setup installs (the small test model invents lines over music). */
    static juce::File modelFile();
    /** Where Setup puts the multilingual model (large-v3-turbo, about 1.6 GB). */
    static juce::File installedModel();
    static bool isAvailable() { return isBuiltIn() && modelFile().existsAsFile(); }

    /** The sung lines in `vocal` (mono, any rate). `language` is a code such as "bn" or "en", or empty to
        detect it (the detected one is returned in `detected`). Blocks; progress gets 0..1 and returns
        false to stop. Nothing when stopped or when it fails (the reason in `error`). */
    static std::optional<std::vector<LyricLine>> transcribe (const juce::AudioBuffer<float>& vocal, double rate, const juce::File& model,
                                                             const juce::String& language, const std::function<bool (float)>& progress,
                                                             juce::String& detected, juce::String& error);
};
}
