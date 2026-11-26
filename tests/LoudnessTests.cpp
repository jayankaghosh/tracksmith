#include "EffectTestHelpers.h"
#include "core/Loudness.h"

namespace ts
{
struct LoudnessTests : juce::UnitTest
{
    LoudnessTests() : juce::UnitTest ("Loudness", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("a -20 dBFS 1 kHz stereo sine measures -20.0 LUFS (1 kHz at 0 dBFS in one channel is -3.01 LUFS by definition)");
        for (auto rate : { 44100.0, 48000.0 })
        {
            auto b = test::sineBuffer (1000.0, 10.0, 0.1f, rate);
            auto r = measureLoudness (b, rate);
            expectWithinAbsoluteError (r.integratedLufs, -20.0, 0.1);
            expectWithinAbsoluteError (r.truePeakDb, -20.0, 0.1);
            expectWithinAbsoluteError (r.shortTermMaxLufs, -20.0, 0.2);
        }

        beginTest ("silence is minus infinity, never NaN");
        {
            juce::AudioBuffer<float> b (2, 48000);
            b.clear();
            auto r = measureLoudness (b, 48000.0);
            expect (std::isinf (r.integratedLufs) && r.integratedLufs < 0);
            expect (! std::isnan (r.truePeakDb));
        }

        beginTest ("a clip shorter than the 400 ms window gives no NaN");
        {
            auto b = test::sineBuffer (1000.0, 0.2, 0.5f);
            auto r = measureLoudness (b, 48000.0);
            expect (! std::isnan (r.integratedLufs) && ! std::isnan (r.truePeakDb));
        }

        beginTest ("K-weighting lifts highs by about 4 dB");
        for (auto rate : { 44100.0, 48000.0 })
        {
            KWeighting k;
            k.prepare (rate);
            auto gainAt = [&] (double hz)
            {
                k.reset();
                double sum = 0;
                for (int i = 0; i < (int) rate; ++i)
                {
                    auto y = k.process ((float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate), 0);
                    if (i > rate / 2) sum += y * y;
                }
                return 10.0 * std::log10 (sum / (rate / 2) * 2.0);
            };
            expectWithinAbsoluteError (gainAt (8000.0), 4.0, 0.5);
            expectWithinAbsoluteError (gainAt (1000.0), 0.0, 0.8);
            expect (gainAt (30.0) < -2.0, "low cut");
        }
    }
};

static LoudnessTests loudnessTests;
}
