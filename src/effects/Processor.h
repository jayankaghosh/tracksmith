#pragma once

#include <JuceHeader.h>

namespace ts
{
/** What a processor needs to know about the moment it runs. */
struct ProcessContext
{
    double sampleRate = 48000.0;
    double bpm = 120.0;
};

/** The sound-shaping part of an effect, independent of Tracktion so it can be tested with plain
    buffers. Parameter values arrive as an array in the order the effect's ParamSpecs list them.
    prepare() may allocate; process() must not (no locks, no allocation, no I/O). */
struct Processor
{
    virtual ~Processor() = default;

    virtual void prepare (double sampleRate, int maxBlockSize, int numChannels) = 0;
    virtual void process (juce::AudioBuffer<float>&, int start, int numSamples, const float* params, const ProcessContext&) = 0;
    virtual void reset() {}

    /** Delay this processor adds (lookahead), reported to Tracktion for compensation. */
    virtual double latencySeconds() const { return 0.0; }
};

/** Returns a tempo-synced time in seconds for a sync choice (0 = free, then 1/1, 1/2, 1/4, 1/8, 1/16,
    dotted 1/4, dotted 1/8, triplet 1/4, triplet 1/8), or `freeSeconds` when not synced. */
inline double syncedSeconds (int choice, double freeSeconds, double bpm)
{
    static const double beats[] = { 0.0, 4.0, 2.0, 1.0, 0.5, 0.25, 1.5, 0.75, 2.0 / 3.0, 1.0 / 3.0 };

    if (choice <= 0 || choice >= (int) std::size (beats) || bpm <= 0.0)
        return freeSeconds;

    return beats[choice] * 60.0 / bpm;
}

inline const juce::StringArray& syncChoiceNames()
{
    static const juce::StringArray names { "Free", "1/1", "1/2", "1/4", "1/8", "1/16", "1/4 dotted", "1/8 dotted", "1/4 triplet", "1/8 triplet" };
    return names;
}
}
