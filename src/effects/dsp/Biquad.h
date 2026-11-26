#pragma once

#include <JuceHeader.h>

namespace ts::dsp
{
/** Second-order filter (RBJ cookbook), transposed direct form II, up to 2 channels. */
struct Biquad
{
    enum class Type { lowPass, highPass, bandPass, bell, lowShelf, highShelf, allPass };

    void set (Type type, double sampleRate, double freq, double q = 0.7071, double gainDb = 0.0)
    {
        freq = juce::jlimit (5.0, sampleRate * 0.49, freq);
        q = juce::jmax (0.05, q);

        auto w = juce::MathConstants<double>::twoPi * freq / sampleRate;
        auto cw = std::cos (w), sw = std::sin (w);
        auto alpha = sw / (2.0 * q);
        auto A = std::pow (10.0, gainDb / 40.0);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

        switch (type)
        {
            case Type::lowPass:  b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::highPass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::bandPass: b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::bell:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case Type::allPass:  b0 = 1 - alpha; b1 = -2 * cw; b2 = 1 + alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::lowShelf:
            {
                auto s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s; break;
            }
            case Type::highShelf:
            {
                auto s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }

        c0 = (float) (b0 / a0); c1 = (float) (b1 / a0); c2 = (float) (b2 / a0);
        c3 = (float) (a1 / a0); c4 = (float) (a2 / a0);
    }

    float process (float x, int ch) noexcept
    {
        auto& s = state[(size_t) (ch & 1)];
        auto y = c0 * x + s[0];
        s[0] = c1 * x - c3 * y + s[1];
        s[1] = c2 * x - c4 * y;
        return y;
    }

    void processBlock (float* data, int n, int ch) noexcept
    {
        for (int i = 0; i < n; ++i)
            data[i] = process (data[i], ch);
    }

    void reset() noexcept { state = {}; }

    float c0 = 1, c1 = 0, c2 = 0, c3 = 0, c4 = 0;
    std::array<std::array<float, 2>, 2> state {};
};

/** One-pole low-pass, used for smoothing and gentle tone roll-off. */
struct OnePole
{
    void setCutoff (double sampleRate, double freq) { a = (float) std::exp (-juce::MathConstants<double>::twoPi * juce::jmin (freq, sampleRate * 0.49) / sampleRate); }
    float process (float x, int ch) noexcept { auto& z = s[(size_t) (ch & 1)]; z = x + a * (z - x); return z; }
    void reset() noexcept { s = {}; }

    float a = 0.0f;
    std::array<float, 2> s {};
};

/** Attack/release envelope follower on a level in linear gain. */
struct Envelope
{
    void set (double sampleRate, double attackMs, double releaseMs)
    {
        att = (float) std::exp (-1.0 / (juce::jmax (0.01, attackMs) * 0.001 * sampleRate));
        rel = (float) std::exp (-1.0 / (juce::jmax (0.01, releaseMs) * 0.001 * sampleRate));
    }

    float process (float level) noexcept
    {
        auto c = level > value ? att : rel;
        value = level + c * (value - level);
        return value;
    }

    void reset() noexcept { value = 0.0f; }

    float att = 0.0f, rel = 0.0f, value = 0.0f;
};

/** Fractional delay line (linear interpolation), sized in prepare. */
struct DelayLine
{
    void prepare (int maxSamples) { buffer.assign ((size_t) maxSamples + 4, 0.0f); write = 0; }
    void reset() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); }

    void push (float x) noexcept
    {
        buffer[(size_t) write] = x;
        if (++write >= (int) buffer.size()) write = 0;
    }

    /** Sample from `delay` samples ago (0 = the one just pushed), linearly interpolated.
        Whole samples and the fraction are handled separately in integers, so float rounding
        can never index outside the buffer. */
    float read (float delay) const noexcept
    {
        auto size = (int) buffer.size();
        delay = juce::jlimit (0.0f, (float) (size - 3), delay);
        auto whole = (int) delay;
        auto frac = delay - (float) whole;

        auto newer = write - 1 - whole;
        if (newer < 0) newer += size;
        auto older = newer - 1;
        if (older < 0) older += size;

        return buffer[(size_t) newer] + frac * (buffer[(size_t) older] - buffer[(size_t) newer]);
    }

    std::vector<float> buffer;
    int write = 0;
};

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (juce::jmax (1.0e-9f, g)); }
}
