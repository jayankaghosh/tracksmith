#pragma once

#include <JuceHeader.h>
#include "effects/dsp/Biquad.h"

namespace ts
{
/** Loudness of a finished mix, per ITU-R BS.1770-4 / EBU R128 (what Instagram and streaming use). */
struct LoudnessResult
{
    double integratedLufs = -std::numeric_limits<double>::infinity();
    double truePeakDb = -std::numeric_limits<double>::infinity();
    double shortTermMaxLufs = -std::numeric_limits<double>::infinity();
};

/** Measures a whole buffer (1 or 2 channels). Silence gives minus infinity, never NaN. */
LoudnessResult measureLoudness (const juce::AudioBuffer<float>&, double sampleRate);

/** The BS.1770 K-weighting filter (a high shelf then a high-pass), for up to two channels. */
struct KWeighting
{
    void prepare (double sampleRate);
    void reset() noexcept { shelf.reset(); highPass.reset(); }
    float process (float x, int channel) noexcept { return highPass.process (shelf.process (x, channel), channel); }

    dsp::Biquad shelf, highPass;
};
}
