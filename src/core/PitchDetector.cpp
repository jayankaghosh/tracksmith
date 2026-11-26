#include "PitchDetector.h"

namespace ts
{
PitchReading detectPitch (const float* x, int n, double sampleRate)
{
    PitchReading out;

    if (x == nullptr || n < 256 || sampleRate <= 0.0)
        return out;

    // Too quiet to be a note
    double energy = 0.0;
    for (int i = 0; i < n; ++i)
        energy += (double) x[i] * x[i];

    if (std::sqrt (energy / n) < 0.01)
        return out;

    const int window = n / 2;
    const int minTau = juce::jmax (2, (int) (sampleRate / 1500.0));
    const int maxTau = juce::jmin (window - 1, (int) (sampleRate / 60.0));

    if (maxTau <= minTau)
        return out;

    // Difference function and its cumulative mean normalised form (YIN steps 2 and 3)
    std::vector<double> d ((size_t) maxTau + 1, 0.0);

    for (int tau = 1; tau <= maxTau; ++tau)
    {
        double sum = 0.0;

        for (int i = 0; i < window; ++i)
        {
            auto diff = (double) x[i] - x[i + tau];
            sum += diff * diff;
        }

        d[(size_t) tau] = sum;
    }

    std::vector<double> cmnd ((size_t) maxTau + 1, 1.0);
    double running = 0.0;

    for (int tau = 1; tau <= maxTau; ++tau)
    {
        running += d[(size_t) tau];
        cmnd[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * tau / running : 1.0;
    }

    // Absolute threshold: first dip under 0.12, then walk to its bottom (YIN step 4)
    int tau = -1;

    for (int t = minTau; t <= maxTau; ++t)
    {
        if (cmnd[(size_t) t] < 0.12)
        {
            while (t + 1 <= maxTau && cmnd[(size_t) t + 1] < cmnd[(size_t) t])
                ++t;

            tau = t;
            break;
        }
    }

    if (tau < 0)
        return out;

    // Parabolic interpolation for sub-sample accuracy (YIN step 5)
    double betterTau = tau;

    if (tau > 1 && tau < maxTau)
    {
        auto a = cmnd[(size_t) tau - 1], b = cmnd[(size_t) tau], c = cmnd[(size_t) tau + 1];
        auto denom = a - 2.0 * b + c;

        if (std::abs (denom) > 1.0e-12)
            betterTau = tau + 0.5 * (a - c) / denom;
    }

    auto hz = sampleRate / betterTau;
    auto midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
    auto nearest = (int) std::round (midi);

    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    out.hz = (float) hz;
    out.note = names[((nearest % 12) + 12) % 12];
    out.octave = nearest / 12 - 1;
    out.cents = (float) ((midi - nearest) * 100.0);
    out.valid = true;
    return out;
}
}
