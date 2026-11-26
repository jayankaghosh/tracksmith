#pragma once

#include <JuceHeader.h>

namespace ts
{
/** A detected note: "E", octave 2, -3 cents. valid is false for silence, noise or chords. */
struct PitchReading
{
    float hz = 0.0f;
    juce::String note;
    int octave = 0;
    float cents = 0.0f;
    bool valid = false;
};

/** YIN pitch detection between 60 and 1500 Hz (guitar, bass, voice). Not for the audio thread. */
PitchReading detectPitch (const float* samples, int numSamples, double sampleRate);
}
