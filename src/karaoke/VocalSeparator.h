#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Splits a song into its singing and everything else, using a trained model (HT-Demucs, vocals
    specialist) run by ONNX Runtime. The model works on 7.8 s stereo chunks at 44.1 kHz; chunks
    overlap by a quarter and are crossfaded, as the model's reference code does. The backing is
    the mix minus the vocals, so the two always add up to the original. */
struct VocalSeparator
{
    static constexpr double modelRate = 44100.0;
    static constexpr int segmentLength = 343980;   // 7.8 s at 44.1 kHz

    /** One chunk of segmentLength stereo samples in, the vocals of that chunk out. */
    using Model = std::function<bool (const float* left, const float* right, int numSamples, float* vocalsLeft, float* vocalsRight)>;

    /** Vocals of a stereo mix at modelRate (any length). progress gets 0..1 and returns false to
        cancel; returns false when cancelled or the model fails. */
    static bool separate (const juce::AudioBuffer<float>& mix, juce::AudioBuffer<float>& vocals, const Model&,
                          std::function<bool (float)> progress);

    /** True when this build and this Mac can run the model (Apple Silicon, model installed). */
    static bool isAvailable();
    /** The model file: inside the app, or where tools/fetch-karaoke.sh put it. */
    static juce::File modelFile();
    /** Loads the model (a second or two); null with a reason if it can't. */
    static Model loadModel (const juce::File&, juce::String& error);
};

struct SeparationResult
{
    bool ok = false;
    juce::String error;
};

/** Reads any audio file, separates it and writes the backing and the vocals as 24-bit WAV files at
    44.1 kHz stereo. Runs where it is called (use a background thread). Never throws. */
SeparationResult separateSongFile (const juce::File& song, const juce::File& backingOut, const juce::File& vocalsOut,
                                   const VocalSeparator::Model&, std::function<bool (float)> progress);
}
