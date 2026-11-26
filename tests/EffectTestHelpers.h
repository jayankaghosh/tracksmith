#pragma once

#include "TestHelpers.h"
#include "effects/Registry.h"

namespace ts::test
{
/** Runs one effect's processor directly on buffers, block by block, like the engine would. */
struct EffectRig
{
    EffectRig (const juce::String& id, std::vector<std::pair<juce::String, float>> overrides = {}, double rate = 48000.0, int block = 256)
        : info (effects::find (id)), sampleRate (rate), blockSize (block)
    {
        jassert (info != nullptr);
        processor = info->create();
        processor->prepare (rate, block, 2);

        for (auto& p : info->params)
            params.push_back (p.def);

        for (auto& [k, v] : overrides)
            set (k, v);
    }

    void set (const juce::String& id, float value)
    {
        auto i = info->indexOf (id);
        jassert (i >= 0);
        if (i >= 0) params[(size_t) i] = value;
    }

    /** Processes the whole buffer in place, in engine-sized blocks. */
    void run (juce::AudioBuffer<float>& buffer, double bpm = 120.0)
    {
        for (int start = 0; start < buffer.getNumSamples(); start += blockSize)
            processor->process (buffer, start, juce::jmin (blockSize, buffer.getNumSamples() - start), params.data(), { sampleRate, bpm });
    }

    const EffectInfo* info;
    std::unique_ptr<Processor> processor;
    std::vector<float> params;
    double sampleRate;
    int blockSize;
};

inline juce::AudioBuffer<float> sineBuffer (double hz, double seconds, float gain = 0.5f, double rate = 48000.0, int channels = 2)
{
    juce::AudioBuffer<float> b (channels, (int) std::lround (seconds * rate));

    for (int ch = 0; ch < channels; ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (ch, i, gain * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate));

    return b;
}

/** RMS of a range on one channel, in dB. */
inline float rmsDb (const juce::AudioBuffer<float>& b, int start, int length, int channel = 0)
{
    return juce::Decibels::gainToDecibels (b.getRMSLevel (channel, start, length), -200.0f);
}

inline float peakDb (const juce::AudioBuffer<float>& b, int start, int length)
{
    float peak = 0.0f;

    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        peak = juce::jmax (peak, b.getMagnitude (ch, start, length));

    return juce::Decibels::gainToDecibels (peak, -200.0f);
}

inline bool allFinite (const juce::AudioBuffer<float>& b)
{
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (ch, i)))
                return false;

    return true;
}

/** Level of one frequency in a signal (single-bin DFT), in dB relative to full scale sine. */
inline float toneDb (const juce::AudioBuffer<float>& b, int start, int length, double hz, double rate = 48000.0)
{
    double re = 0.0, im = 0.0;

    for (int i = 0; i < length; ++i)
    {
        auto w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / (length - 1)); // Hann
        auto x = b.getSample (0, start + i) * w;
        auto ph = juce::MathConstants<double>::twoPi * hz * i / rate;
        re += x * std::cos (ph);
        im -= x * std::sin (ph);
    }

    auto mag = std::sqrt (re * re + im * im) / (length * 0.25); // Hann coherent gain 0.5, two-sided
    return juce::Decibels::gainToDecibels ((float) mag, -200.0f);
}
}
