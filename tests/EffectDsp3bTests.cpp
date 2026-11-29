#include "EffectTestHelpers.h"
#include "core/PitchDetector.h"
#include <set>

namespace ts
{
using namespace test;

struct EffectDsp3bTests : juce::UnitTest
{
    EffectDsp3bTests() : juce::UnitTest ("EffectDsp3b", "Tracksmith") {}

    static int firstPeak (const juce::AudioBuffer<float>& b, int from = 1)
    {
        int at = from;
        for (int i = from; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, at)))
                at = i;
        return at;
    }

    void runTest() override
    {
        beginTest ("the catalogue has all 31 effects");
        expectEquals ((int) effects::catalogue().size(), 31);

        beginTest ("filter low-pass removes highs steeply");
        {
            EffectRig fx ("filter", { { "type", 0 }, { "cutoff", 1000 }, { "resonance", 0 }, { "lfoDepth", 0 } });
            auto hi = sineBuffer (4000, 1.0), ref = sineBuffer (4000, 1.0);
            fx.run (hi);
            expect (rmsDb (hi, 24000, 12000) - rmsDb (ref, 24000, 12000) < -20.0f, juce::String (rmsDb (hi, 24000, 12000)));
        }

        beginTest ("tilt raises highs and lowers lows");
        {
            EffectRig a ("tilt", { { "tilt", 6 }, { "pivot", 1000 } });
            auto hi = sineBuffer (10000, 1.0), hiRef = sineBuffer (10000, 1.0);
            a.run (hi);
            EffectRig b ("tilt", { { "tilt", 6 }, { "pivot", 1000 } });
            auto lo = sineBuffer (100, 1.0), loRef = sineBuffer (100, 1.0);
            b.run (lo);
            expectWithinAbsoluteError (rmsDb (hi, 24000, 12000) - rmsDb (hiRef, 24000, 12000), 3.0f, 1.0f);
            expectWithinAbsoluteError (rmsDb (lo, 24000, 12000) - rmsDb (loRef, 24000, 12000), -3.0f, 1.0f);
        }

        beginTest ("multiband at neutral settings is flat");
        for (auto hz : { 80.0, 200.0, 1000.0, 3000.0, 8000.0 })
        {
            EffectRig fx ("multiband", { { "lowThresh", 0 }, { "midThresh", 0 }, { "highThresh", 0 },
                                         { "lowRatio", 1 }, { "midRatio", 1 }, { "highRatio", 1 } });
            auto in = sineBuffer (hz, 1.0, 0.25f), ref = sineBuffer (hz, 1.0, 0.25f);
            fx.run (in);
            expectWithinAbsoluteError (rmsDb (in, 24000, 12000) - rmsDb (ref, 24000, 12000), 0.0f, 0.5f);
        }

        beginTest ("auto-wah moves with the input level");
        {
            auto brightness = [] (float gain)
            {
                EffectRig fx ("autowah", { { "sensitivity", 80 }, { "mix", 100 } });
                juce::AudioBuffer<float> saw (2, 48000);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 48000; ++i)
                        saw.setSample (ch, i, gain * (2.0f * (float) std::fmod (i * 110.0 / 48000.0, 1.0) - 1.0f));
                fx.run (saw);
                return toneDb (saw, 24000, 8192, 1980) - toneDb (saw, 24000, 8192, 220);
            };
            expect (brightness (0.6f) > brightness (0.02f) + 3.0f);
        }

        beginTest ("ping-pong alternates sides");
        {
            EffectRig fx ("pingpong", { { "sync", 0 }, { "time", 100 }, { "feedback", 50 }, { "mix", 100 }, { "spread", 100 }, { "tone", 20000 } });
            juce::AudioBuffer<float> in (2, 48000);
            in.clear();
            in.setSample (0, 0, 1.0f);
            in.setSample (1, 0, 1.0f);
            fx.run (in);
            auto l1 = std::abs (in.getSample (0, 4800)) + std::abs (in.getSample (0, 4801));
            auto r1 = std::abs (in.getSample (1, 4800)) + std::abs (in.getSample (1, 4801));
            auto l2 = std::abs (in.getSample (0, 9600)) + std::abs (in.getSample (0, 9601));
            auto r2 = std::abs (in.getSample (1, 9600)) + std::abs (in.getSample (1, 9601));
            expect (l1 > r1 * 2.0f && r2 > l2 * 2.0f, juce::String (l1) + " " + juce::String (r1) + " " + juce::String (l2) + " " + juce::String (r2));
        }

        beginTest ("tremolo modulates the level at its rate");
        {
            EffectRig fx ("tremolo", { { "sync", 0 }, { "rate", 4 }, { "depth", 100 }, { "shape", 0 } });
            auto in = sineBuffer (1000, 1.0);
            fx.run (in);
            auto quiet = 1.0f, loud = 0.0f;
            for (int w = 0; w < 8; ++w)
            {
                auto level = in.getRMSLevel (0, 24000 + w * 750, 240);
                quiet = juce::jmin (quiet, level);
                loud = juce::jmax (loud, level);
            }
            expect (loud > quiet * 4.0f);
        }

        beginTest ("bitcrusher at 4 bits has at most 16 levels");
        {
            EffectRig fx ("bitcrusher", { { "bits", 4 }, { "downsample", 1 }, { "mix", 100 } });
            auto in = sineBuffer (100, 0.5, 0.9f);
            fx.run (in);
            std::set<int> levels;
            for (int i = 0; i < in.getNumSamples(); ++i)
                levels.insert (juce::roundToInt (in.getSample (0, i) * 10000.0f));
            expect (levels.size() <= 16, juce::String ((int) levels.size()));
        }

        beginTest ("pitch shifter +12 turns 220 Hz into 440 Hz");
        {
            EffectRig fx ("pitch", { { "semitones", 12 }, { "cents", 0 }, { "mix", 100 } });
            auto in = sineBuffer (220, 2.0, 0.5f);
            fx.run (in);
            std::vector<float> tail (4096);
            for (int i = 0; i < 4096; ++i) tail[(size_t) i] = in.getSample (0, 60000 + i);
            auto r = detectPitch (tail.data(), 4096, 48000.0);
            expect (r.valid);
            expectWithinAbsoluteError (r.hz, 440.0f, 3.0f);
            expect (fx.processor->latencySeconds() > 0.0);
        }

        beginTest ("flanger, phaser, vibrato, rotary and widener change the sound");
        for (auto id : { "flanger", "phaser", "vibrato", "rotary", "widener", "tapeecho", "distortion", "transient" })
        {
            EffectRig fx (id);
            juce::AudioBuffer<float> in (2, 48000);
            juce::Random rng (9);
            for (int i = 0; i < 48000; ++i)
            {
                auto x = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * i / 48000.0) * (i % 12000 < 6000 ? 1.0f : 0.2f);
                in.setSample (0, i, x + 0.02f * (rng.nextFloat() - 0.5f));
                in.setSample (1, i, x * 0.8f);
            }
            juce::AudioBuffer<float> ref;
            ref.makeCopyOf (in);
            fx.run (in);
            float diff = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 12000; i < 48000; ++i)
                    diff = juce::jmax (diff, std::abs (in.getSample (ch, i) - ref.getSample (ch, i)));
            expect (diff > 0.005f, juce::String (id) + " did nothing");
            expect (allFinite (in), juce::String (id) + " not finite");
        }

        beginTest ("convolution reverb rings out once its impulse has loaded");
        {
            EffectRig fx ("convolution", { { "impulse", 2 }, { "mix", 100 } });
            juce::AudioBuffer<float> warm (2, 4800);
            for (int i = 0; i < 20; ++i)        // the impulse loads in the background
            {
                warm.clear();
                fx.run (warm);
                juce::Thread::sleep (20);
            }
            juce::AudioBuffer<float> in (2, 48000);
            in.clear();
            in.setSample (0, 0, 1.0f);
            in.setSample (1, 0, 1.0f);
            fx.run (in);
            expect (rmsDb (in, 9600, 4800) > -70.0f, juce::String (rmsDb (in, 9600, 4800)));
        }
    }
};

static EffectDsp3bTests effectDsp3bTests;
}
