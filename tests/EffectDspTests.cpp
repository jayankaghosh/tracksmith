#include "EffectTestHelpers.h"

namespace ts
{
using namespace test;

struct EffectDspTests : juce::UnitTest
{
    EffectDspTests() : juce::UnitTest ("EffectDsp", "Tracksmith") {}

    void runTest() override
    {
        constexpr double sr = 48000.0;

        beginTest ("EQ bell boosts its band and leaves others");
        {
            EffectRig fx ("eq", { { "b2freq", 1000 }, { "b2gain", 6 }, { "b2q", 1 } });
            auto in = sineBuffer (1000, 1.0), ref = sineBuffer (1000, 1.0);
            fx.run (in);
            expectWithinAbsoluteError (rmsDb (in, 24000, 12000) - rmsDb (ref, 24000, 12000), 6.0f, 0.3f);

            EffectRig fx2 ("eq", { { "b2freq", 1000 }, { "b2gain", 6 }, { "b2q", 1 } });
            auto low = sineBuffer (100, 1.0), lowRef = sineBuffer (100, 1.0);
            fx2.run (low);
            expect (std::abs (rmsDb (low, 24000, 12000) - rmsDb (lowRef, 24000, 12000)) < 0.5f);
        }

        beginTest ("EQ low cut removes rumble");
        {
            EffectRig fx ("eq", { { "lowcut", 200 } });
            auto in = sineBuffer (40, 1.0), ref = sineBuffer (40, 1.0);
            fx.run (in);
            expect (rmsDb (in, 24000, 12000) - rmsDb (ref, 24000, 12000) < -12.0f);
        }

        beginTest ("compressor reduces by its ratio above threshold");
        {
            EffectRig fx ("compressor", { { "threshold", -20 }, { "ratio", 4 }, { "attack", 1 }, { "release", 50 }, { "knee", 0 }, { "makeup", 0 } });
            // -8 dBFS peak sine is about -11 dB RMS; the detector works on peak level.
            auto gain = juce::Decibels::decibelsToGain (-8.0f);
            auto in = sineBuffer (500, 1.0, gain);
            fx.run (in);
            // 12 dB over threshold at 4:1 leaves 3 dB over: peak around -17 dBFS.
            expectWithinAbsoluteError (peakDb (in, 36000, 12000), -17.0f, 0.75f);
        }

        beginTest ("limiter never exceeds its ceiling");
        {
            EffectRig fx ("limiter", { { "ceiling", -1 } });
            auto in = sineBuffer (200, 1.0, juce::Decibels::decibelsToGain (12.0f));
            fx.run (in);
            expect (peakDb (in, 0, in.getNumSamples()) <= -1.0f + 0.05f, juce::String (peakDb (in, 0, in.getNumSamples())));
            expect (fx.processor->latencySeconds() > 0.0);
        }

        beginTest ("gate silences hiss and passes notes");
        {
            EffectRig fx ("gate", { { "threshold", -40 } });
            juce::AudioBuffer<float> hiss (2, 48000);
            juce::Random rng (1);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < hiss.getNumSamples(); ++i)
                    hiss.setSample (ch, i, juce::Decibels::decibelsToGain (-60.0f) * (rng.nextFloat() * 2.0f - 1.0f));
            fx.run (hiss);
            expect (rmsDb (hiss, 24000, 24000) < -90.0f, juce::String (rmsDb (hiss, 24000, 24000)));

            EffectRig fx2 ("gate", { { "threshold", -40 } });
            auto tone = sineBuffer (300, 1.0, juce::Decibels::decibelsToGain (-10.0f)), ref = sineBuffer (300, 1.0, juce::Decibels::decibelsToGain (-10.0f));
            fx2.run (tone);
            expect (std::abs (rmsDb (tone, 24000, 12000) - rmsDb (ref, 24000, 12000)) < 0.5f);
        }

        beginTest ("delay puts the first echo where it belongs");
        {
            EffectRig fx ("delay", { { "sync", 0 }, { "time", 250 }, { "feedback", 0 }, { "mix", 100 }, { "lowcut", 20 }, { "highcut", 20000 } });
            juce::AudioBuffer<float> in (2, 24000);
            in.clear();
            in.setSample (0, 0, 1.0f);
            in.setSample (1, 0, 1.0f);
            fx.run (in);
            int peakAt = 0;
            for (int i = 1; i < in.getNumSamples(); ++i)
                if (std::abs (in.getSample (0, i)) > std::abs (in.getSample (0, peakAt)))
                    peakAt = i;
            expectWithinAbsoluteError (peakAt, 12000, 2);
        }

        beginTest ("tempo-synced delay follows the tempo");
        {
            EffectRig fx ("delay", { { "sync", 3 }, { "feedback", 0 }, { "mix", 100 }, { "lowcut", 20 }, { "highcut", 20000 } });
            juce::AudioBuffer<float> in (2, 48000);
            in.clear();
            in.setSample (0, 0, 1.0f);
            fx.run (in, 100.0); // quarter at 100 bpm = 600 ms
            int peakAt = 0;
            for (int i = 1; i < in.getNumSamples(); ++i)
                if (std::abs (in.getSample (0, i)) > std::abs (in.getSample (0, peakAt)))
                    peakAt = i;
            expectWithinAbsoluteError (peakAt, 28800, 2);
        }

        beginTest ("reverb has a tail that dies away");
        {
            EffectRig fx ("reverb", { { "decay", 1.0f }, { "mix", 100 }, { "predelay", 0 } });
            juce::AudioBuffer<float> in (2, 48000 * 4);
            in.clear();
            auto burst = sineBuffer (440, 0.2, 0.5f);
            for (int ch = 0; ch < 2; ++ch) in.copyFrom (ch, 0, burst, ch, 0, burst.getNumSamples());
            fx.run (in);
            auto stop = burst.getNumSamples();
            expect (rmsDb (in, stop + 4800, 2400) > -60.0f, "tail after 100 ms: " + juce::String (rmsDb (in, stop + 4800, 2400)));
            expect (rmsDb (in, stop + 48000 * 3, 4800) < -90.0f, "tail after 3 s: " + juce::String (rmsDb (in, stop + 48000 * 3, 4800)));
        }

        beginTest ("de-esser lowers S frequencies and leaves the voice");
        {
            EffectRig fx ("deesser", { { "frequency", 6000 }, { "threshold", -30 }, { "amount", 12 } });
            auto s = sineBuffer (6000, 1.0, 0.3f), sRef = sineBuffer (6000, 1.0, 0.3f);
            fx.run (s);
            expect (rmsDb (s, 24000, 12000) - rmsDb (sRef, 24000, 12000) < -6.0f);

            EffectRig fx2 ("deesser", { { "frequency", 6000 }, { "threshold", -30 }, { "amount", 12 } });
            auto v = sineBuffer (500, 1.0, 0.3f), vRef = sineBuffer (500, 1.0, 0.3f);
            fx2.run (v);
            expect (std::abs (rmsDb (v, 24000, 12000) - rmsDb (vRef, 24000, 12000)) < 0.5f);
        }

        beginTest ("chorus changes the sound but keeps the level");
        {
            EffectRig fx ("chorus", { { "mix", 50 } });
            auto in = sineBuffer (440, 1.0), ref = sineBuffer (440, 1.0);
            fx.run (in);
            float diff = 0;
            for (int i = 24000; i < 36000; ++i) diff = juce::jmax (diff, std::abs (in.getSample (0, i) - ref.getSample (0, i)));
            expect (diff > 0.01f);
            // A pure tone plus a modulated copy of itself comb-filters, so allow a few dB.
            expect (std::abs (rmsDb (in, 24000, 12000) - rmsDb (ref, 24000, 12000)) < 6.0f);
        }

        beginTest ("overdrive adds harmonics");
        {
            EffectRig fx ("overdrive", { { "drive", 70 } });
            auto in = sineBuffer (220, 1.0, 0.5f);
            fx.run (in);
            auto fundamental = toneDb (in, 24000, 8192, 220), third = toneDb (in, 24000, 8192, 660);
            expect (third - fundamental > -30.0f, juce::String (third - fundamental));
        }

        beginTest ("amp and cabinet roll off the fizz");
        {
            EffectRig fx ("amp", { { "gain", 60 }, { "cabinet", 1 } });
            juce::AudioBuffer<float> noise (2, 48000);
            juce::Random rng (5);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < noise.getNumSamples(); ++i)
                    noise.setSample (ch, i, 0.2f * (rng.nextFloat() * 2.0f - 1.0f));
            fx.run (noise);
            expect (allFinite (noise));
            expect (toneDb (noise, 24000, 8192, 10000) < toneDb (noise, 24000, 8192, 1000) - 20.0f,
                    juce::String (toneDb (noise, 24000, 8192, 10000)) + " vs " + juce::String (toneDb (noise, 24000, 8192, 1000)));
        }

        beginTest ("tape at zero drive is nearly transparent");
        {
            EffectRig fx ("tape", { { "drive", 0 }, { "warmth", 0 }, { "wow", 0 } });
            auto in = sineBuffer (440, 1.0), ref = sineBuffer (440, 1.0);
            fx.run (in);
            expect (std::abs (rmsDb (in, 24000, 12000) - rmsDb (ref, 24000, 12000)) < 0.5f);
        }

        beginTest ("utility gain, mono and polarity are exact");
        {
            EffectRig fx ("utility", { { "gain", 6 } });
            auto in = sineBuffer (440, 0.5), ref = sineBuffer (440, 0.5);
            fx.run (in);
            expectWithinAbsoluteError (rmsDb (in, 0, 24000) - rmsDb (ref, 0, 24000), 6.0f, 0.01f);

            EffectRig inv ("utility", { { "polarity", 1 } });
            auto p = sineBuffer (440, 0.1);
            auto pRef = sineBuffer (440, 0.1);
            inv.run (p);
            expectWithinAbsoluteError (p.getSample (0, 100), -pRef.getSample (0, 100), 1e-6f);

            EffectRig mono ("utility", { { "mono", 1 } });
            juce::AudioBuffer<float> st (2, 1000);
            for (int i = 0; i < 1000; ++i) { st.setSample (0, i, 0.5f); st.setSample (1, i, -0.1f); }
            mono.run (st);
            expectWithinAbsoluteError (st.getSample (0, 500), 0.2f, 1e-5f);
            expectWithinAbsoluteError (st.getSample (1, 500), 0.2f, 1e-5f);
        }

        beginTest ("every effect: extreme settings stay finite and bounded");
        for (auto& info : effects::catalogue())
        {
            for (auto useMax : { true, false })
            {
                EffectRig fx (info.id);
                for (size_t i = 0; i < info.params.size(); ++i)
                    fx.params[i] = useMax ? info.params[i].range().end : info.params[i].range().start;

                auto in = sineBuffer (150, 1.0, 1.0f);
                fx.run (in);
                expect (allFinite (in), info.id + " produced NaN or infinity");
                // Gain controls can legitimately add up to about +24 dB; this catches runaway feedback.
                expect (peakDb (in, 0, in.getNumSamples()) < 36.0f, info.id + " peak " + juce::String (peakDb (in, 0, in.getNumSamples())));
            }
        }

        beginTest ("every effect: silence in gives silence out");
        for (auto& info : effects::catalogue())
        {
            EffectRig fx (info.id);
            juce::AudioBuffer<float> in (2, 48000 * 3);
            in.clear();
            fx.run (in);
            expect (peakDb (in, 48000 * 2, 48000) < -90.0f, info.id + " " + juce::String (peakDb (in, 48000 * 2, 48000)));
        }

        beginTest ("every effect: sample rate changes keep times and frequencies");
        {
            for (auto rate : { 44100.0, 96000.0 })
            {
                EffectRig d ("delay", { { "sync", 0 }, { "time", 100 }, { "feedback", 0 }, { "mix", 100 }, { "lowcut", 20 }, { "highcut", 20000 } }, rate);
                juce::AudioBuffer<float> in (2, (int) rate);
                in.clear();
                in.setSample (0, 0, 1.0f);
                d.run (in);
                int peakAt = 0;
                for (int i = 1; i < in.getNumSamples(); ++i)
                    if (std::abs (in.getSample (0, i)) > std::abs (in.getSample (0, peakAt)))
                        peakAt = i;
                expectWithinAbsoluteError (peakAt, (int) (rate * 0.1), 2);

                EffectRig e ("eq", { { "b2freq", 1000 }, { "b2gain", 12 }, { "b2q", 2 } }, rate);
                auto at = sineBuffer (1000, 1.0, 0.25f, rate), off = sineBuffer (1100, 1.0, 0.25f, rate);
                e.run (at);
                EffectRig e2 ("eq", { { "b2freq", 1000 }, { "b2gain", 12 }, { "b2q", 2 } }, rate);
                e2.run (off);
                expect (rmsDb (at, (int) rate / 2, (int) rate / 4) > rmsDb (off, (int) rate / 2, (int) rate / 4), "EQ peak stays at 1 kHz");
            }
        }
    }
};

static EffectDspTests effectDspTests;
}
