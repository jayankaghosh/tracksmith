#include "EffectTestHelpers.h"

namespace ts
{
struct NoiseReductionTests : juce::UnitTest
{
    NoiseReductionTests() : juce::UnitTest ("NoiseReduction", "Tracksmith") {}

    static float noise (juce::Random& r) { return r.nextFloat() * 2.0f - 1.0f; }

    /** A sung-like note: a 220 Hz tone with a few harmonics. */
    static float voice (int i, double rate)
    {
        auto ph = juce::MathConstants<double>::twoPi * 220.0 * i / rate;
        return (float) (0.6 * std::sin (ph) + 0.25 * std::sin (2 * ph) + 0.12 * std::sin (3 * ph));
    }

    void runTest() override
    {
        constexpr double rate = 48000.0;

        beginTest ("is listed with the dynamics tools and reports a delay");
        {
            auto* info = effects::find ("denoise");
            expect (info != nullptr);

            if (info == nullptr)
                return;

            expectEquals (info->category, juce::String ("Dynamics"));
            test::EffectRig fx ("denoise", {}, rate);
            expectGreaterThan (fx.processor->latencySeconds(), 0.0);
            expectLessThan (fx.processor->latencySeconds(), 0.06);
        }

        beginTest ("turns steady hiss right down");
        {
            test::EffectRig fx ("denoise", {}, rate);
            juce::Random r (1);
            juce::AudioBuffer<float> b (2, (int) (4.0 * rate));

            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, 0.01f * noise (r));   // about -45 dBFS RMS

            auto before = test::rmsDb (b, (int) (3.0 * rate), (int) rate);
            fx.run (b);
            auto after = test::rmsDb (b, (int) (3.0 * rate), (int) rate);
            logMessage ("hiss " + juce::String (before, 1) + " -> " + juce::String (after, 1) + " dB");
            expectLessThan (after, before - 12.0f);
        }

        beginTest ("keeps a voice over the hiss, lined up with the reported delay");
        {
            test::EffectRig fx ("denoise", {}, rate);
            juce::Random r (2);
            auto n = (int) (5.0 * rate);
            juce::AudioBuffer<float> b (2, n), clean (1, n);

            for (int i = 0; i < n; ++i)
            {
                // Like a take: half a second of room tone, then one-second phrases with short breaths.
                auto t = i / rate;
                auto singing = t > 0.5 && std::fmod (t - 0.5, 1.5) < 1.0;
                auto v = singing ? 0.25f * voice (i, rate) : 0.0f;
                clean.setSample (0, i, v);

                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, v + 0.005f * noise (r));
            }

            fx.run (b);
            auto latency = (int) std::lround (fx.processor->latencySeconds() * rate);

            // Compare the last full phrase (3.5 s to 4.5 s in the take) with the clean voice, shifted by the delay.
            double err = 0.0, ref = 0.0;
            for (int i = (int) (3.55 * rate) + latency; i < (int) (4.45 * rate) + latency && i < n; ++i)
            {
                auto want = clean.getSample (0, i - latency);
                auto d = b.getSample (0, i) - want;
                err += d * d;
                ref += want * want;
            }

            auto errorDb = 10.0 * std::log10 (err / ref);
            logMessage ("voice error " + juce::String (errorDb, 1) + " dB");
            expectLessThan (errorDb, -20.0);
        }

        beginTest ("silence stays silent at any sample rate");
        {
            for (auto sr : { 44100.0, 48000.0, 96000.0 })
            {
                test::EffectRig fx ("denoise", {}, sr);
                juce::AudioBuffer<float> b (2, (int) sr);
                b.clear();
                fx.run (b);
                expectEquals (b.getMagnitude (0, b.getNumSamples()), 0.0f);
            }
        }
    }
};

static NoiseReductionTests noiseReductionTests;
}
