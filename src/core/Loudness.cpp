#include "Loudness.h"
#include <ebur128.h>

namespace ts
{
LoudnessResult measureLoudness (const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    LoudnessResult result;
    auto channels = juce::jlimit (1, 2, buffer.getNumChannels());
    auto frames = buffer.getNumSamples();

    if (frames <= 0 || sampleRate <= 0.0)
        return result;

    std::unique_ptr<ebur128_state, void (*) (ebur128_state*)> state (
        ebur128_init ((unsigned int) channels, (unsigned long) sampleRate, EBUR128_MODE_I | EBUR128_MODE_S | EBUR128_MODE_TRUE_PEAK),
        [] (ebur128_state* s) { ebur128_destroy (&s); });

    if (state == nullptr)
        return result;

    // Fed in 100 ms pieces so the loudest 3 s stretch (short-term) can be tracked as it goes.
    auto step = juce::jmax (1, (int) (sampleRate * 0.1));
    std::vector<float> interleaved ((size_t) (step * channels));

    for (int start = 0; start < frames; start += step)
    {
        auto n = juce::jmin (step, frames - start);

        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < channels; ++ch)
                interleaved[(size_t) (i * channels + ch)] = buffer.getSample (ch, start + i);

        ebur128_add_frames_float (state.get(), interleaved.data(), (size_t) n);

        double shortTerm = 0.0;
        if (start + n >= (int) (sampleRate * 3.0) && ebur128_loudness_shortterm (state.get(), &shortTerm) == EBUR128_SUCCESS
             && std::isfinite (shortTerm))
            result.shortTermMaxLufs = juce::jmax (result.shortTermMaxLufs, shortTerm);
    }

    double integrated = 0.0;
    if (ebur128_loudness_global (state.get(), &integrated) == EBUR128_SUCCESS && ! std::isnan (integrated))
        result.integratedLufs = integrated;

    // Clips shorter than 3 s have no full short-term window; the whole clip stands in for it.
    if (! std::isfinite (result.shortTermMaxLufs) && std::isfinite (result.integratedLufs))
        result.shortTermMaxLufs = result.integratedLufs;

    double peak = 0.0;
    for (int ch = 0; ch < channels; ++ch)
    {
        double p = 0.0;
        if (ebur128_true_peak (state.get(), (unsigned int) ch, &p) == EBUR128_SUCCESS)
            peak = juce::jmax (peak, p);
    }

    result.truePeakDb = peak > 0.0 ? 20.0 * std::log10 (peak) : -std::numeric_limits<double>::infinity();
    return result;
}

void KWeighting::prepare (double fs)
{
    // ITU-R BS.1770 pre-filter and RLB high-pass, recomputed for any sample rate
    // (the same derivation libebur128 uses).
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        auto K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        auto Vh = std::pow (10.0, G / 20.0);
        auto Vb = std::pow (Vh, 0.4996667741545416);
        auto a0 = 1.0 + K / Q + K * K;
        shelf.c0 = (float) ((Vh + Vb * K / Q + K * K) / a0);
        shelf.c1 = (float) (2.0 * (K * K - Vh) / a0);
        shelf.c2 = (float) ((Vh - Vb * K / Q + K * K) / a0);
        shelf.c3 = (float) (2.0 * (K * K - 1.0) / a0);
        shelf.c4 = (float) ((1.0 - K / Q + K * K) / a0);
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        auto K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        auto a0 = 1.0 + K / Q + K * K;
        highPass.c0 = 1.0f;
        highPass.c1 = -2.0f;
        highPass.c2 = 1.0f;
        highPass.c3 = (float) (2.0 * (K * K - 1.0) / a0);
        highPass.c4 = (float) ((1.0 - K / Q + K * K) / a0);
    }
    reset();
}
}
