#include "EffectTestHelpers.h"
#include "core/PitchDetector.h"

namespace ts
{
using namespace test;

/** Auto-Tune: the voice is pulled to the nearest note of the chosen key and scale. */
struct AutoTuneTests : juce::UnitTest
{
    AutoTuneTests() : juce::UnitTest ("AutoTune", "Tracksmith") {}

    /** A sung-like tone: a fundamental with falling harmonics, optionally with vibrato. */
    static juce::AudioBuffer<float> voice (double hz, double seconds, double vibratoCents = 0.0, double rate = 48000.0)
    {
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        double phase = 0.0;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            auto f = hz * std::pow (2.0, vibratoCents * std::sin (juce::MathConstants<double>::twoPi * 5.5 * i / rate) / 1200.0);
            phase += juce::MathConstants<double>::twoPi * f / rate;
            float s = 0.0f;

            for (int h = 1; h <= 8; ++h)
                s += (float) (std::sin (phase * h) / (h * 1.5));

            b.setSample (0, i, 0.3f * s);
            b.setSample (1, i, 0.3f * s);
        }

        return b;
    }

    static float pitchAt (const juce::AudioBuffer<float>& b, double seconds, double rate = 48000.0)
    {
        auto start = (int) (seconds * rate);
        return detectPitch (b.getReadPointer (0, start), 4096, rate).hz;
    }

    static float cents (float hz, float target) { return 1200.0f * std::log2 (hz / target); }

    void runTest() override
    {
        beginTest ("a sharp or flat note comes out on pitch");
        for (auto [in, target] : { std::pair { 452.0f, 440.0f }, { 431.0f, 440.0f }, { 256.0f, 261.63f }, { 199.0f, 196.0f } })
        {
            EffectRig fx ("autotune", { { "scale", 0 }, { "retune", 0 } });
            auto b = voice (in, 2.0);
            fx.run (b);
            auto out = pitchAt (b, 1.5);
            expect (std::abs (cents (out, target)) < 8.0f,
                    juce::String (in) + " Hz came out at " + juce::String (out) + " Hz, wanted " + juce::String (target));
        }

        beginTest ("only notes of the key and scale are used");
        {
            // 285 Hz sits between C# and D; C# isn't in C major, so it goes to D.
            EffectRig major ("autotune", { { "key", 0 }, { "scale", 1 }, { "retune", 0 } });
            auto b = voice (285.0, 2.0);
            major.run (b);
            expect (std::abs (cents (pitchAt (b, 1.5), 293.66f)) < 8.0f, juce::String (pitchAt (b, 1.5)));

            // 405 Hz is nearest G# (415), which A minor doesn't have: of G (0.56 semitones away) and A (1.44), G.
            EffectRig minor ("autotune", { { "key", 9 }, { "scale", 2 }, { "retune", 0 } });
            auto c = voice (405.0, 2.0);
            minor.run (c);
            expect (std::abs (cents (pitchAt (c, 1.5), 392.0f)) < 8.0f, juce::String (pitchAt (c, 1.5)));
        }

        beginTest ("a slow retune speed glides to the note instead of snapping");
        {
            EffectRig fx ("autotune", { { "scale", 0 }, { "retune", 400 } });
            auto b = voice (452.0, 3.0);
            fx.run (b);
            auto latency = fx.processor->latencySeconds();
            auto early = std::abs (cents (pitchAt (b, latency + 0.05), 440.0f));
            auto late = std::abs (cents (pitchAt (b, 2.5), 440.0f));
            expect (early > 15.0f, "still on its way after 50 ms: " + juce::String (early));
            expect (late < 8.0f, "there in the end: " + juce::String (late));
        }

        beginTest ("vibrato survives a natural retune speed");
        {
            EffectRig fx ("autotune", { { "scale", 0 }, { "retune", 80 } });
            auto b = voice (440.0, 3.0, 40.0);
            fx.run (b);
            float lo = 10000.0f, hi = 0.0f;

            for (double t = 1.5; t < 2.5; t += 0.02)
            {
                auto hz = detectPitch (b.getReadPointer (0, (int) (t * 48000)), 2048, 48000.0).hz;
                lo = juce::jmin (lo, hz);
                hi = juce::jmax (hi, hz);
            }

            expect (cents (hi, lo) > 25.0f, "the wobble is kept: " + juce::String (cents (hi, lo)) + " cents");
        }

        beginTest ("amount 0 or mix 0 leaves the voice alone");
        for (auto settings : { std::vector<std::pair<juce::String, float>> { { "amount", 0 } }, { { "mix", 0 } } })
        {
            EffectRig fx ("autotune", settings);
            fx.set ("scale", 0);
            fx.set ("retune", 0);
            auto b = voice (452.0, 2.0);
            fx.run (b);
            expect (std::abs (cents (pitchAt (b, 1.5), 452.0f)) < 5.0f, juce::String (pitchAt (b, 1.5)));
        }

        beginTest ("silence stays silent and the delay is reported");
        {
            EffectRig fx ("autotune");
            juce::AudioBuffer<float> b (2, 48000);
            b.clear();
            fx.run (b);
            expect (b.getMagnitude (0, b.getNumSamples()) < 1.0e-4f);
            expect (fx.processor->latencySeconds() > 0.0 && fx.processor->latencySeconds() < 0.08,
                    juce::String (fx.processor->latencySeconds()));
        }

        beginTest ("a real voice lands on exact notes with hard tune");
        {
            // The Mac's own speech voice: real vocal cords, gliding pitch, consonants and breaths.
            auto speech = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tracksmith-autotune-voice.wav");
            juce::ChildProcess say;

            if (! say.start (juce::StringArray { "/usr/bin/say", "-o", speech.getFullPathName(), "--file-format=WAVE", "--data-format=LEI16@44100",
                                                 "Sing a song of sixpence, a pocket full of rye. Four and twenty blackbirds, baked in a pie." })
                || ! say.waitForProcessToFinish (30000) || ! speech.existsAsFile())
            {
                logMessage ("no speech voice on this Mac: skipped");
            }
            else
            {
                juce::AudioFormatManager fm;
                fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (speech));
                auto n = (int) reader->lengthInSamples;
                juce::AudioBuffer<float> spoken (2, n);
                reader->read (&spoken, 0, n, 0, true, false);
                spoken.copyFrom (1, 0, spoken, 0, 0, n);
                auto original = spoken;

                EffectRig fx ("autotune", { { "scale", 0 }, { "retune", 0 } }, 44100.0, 256);
                fx.run (spoken);
                auto lag = (int) std::round (fx.processor->latencySeconds() * 44100.0);

                // How far each voiced moment is from the nearest semitone, before and after.
                auto offNote = [] (float hz) { auto m = 69.0f + 12.0f * std::log2 (hz / 440.0f); return 100.0f * std::abs (m - std::round (m)); };
                std::vector<float> before, after;
                auto median = [] (std::vector<float> v) { std::sort (v.begin(), v.end()); return v.empty() ? 100.0f : v[v.size() / 2]; };

                for (int at = 4096; at + lag + 2048 < n; at += 441)
                {
                    auto a = detectPitch (original.getReadPointer (0, at), 2048, 44100.0);
                    auto b = detectPitch (spoken.getReadPointer (0, at + lag), 2048, 44100.0);

                    if (a.valid && b.valid && std::abs (12.0f * std::log2 (b.hz / a.hz)) < 1.0f)
                    {
                        before.push_back (offNote (a.hz));
                        after.push_back (offNote (b.hz));
                    }
                }

                // Speech glides all the time, so a measuring window often straddles a step between notes:
                // judge by how many moments sit right on a note (by chance about one in five would).
                auto onNote = [] (const std::vector<float>& v) { return (float) std::count_if (v.begin(), v.end(), [] (float c) { return c < 10.0f; }) / (float) juce::jmax ((size_t) 1, v.size()); };
                logMessage ("voiced moments " + juce::String ((int) before.size()) + ", within 10 cents of a note: before "
                            + juce::String (100.0f * onNote (before), 0) + "%, after " + juce::String (100.0f * onNote (after), 0)
                            + "%; median cents off: before " + juce::String (median (before), 1) + ", after " + juce::String (median (after), 1));
                expect (before.size() > 50, "enough voiced moments to judge");
                expect (onNote (after) > 0.45f, "most of the voice sits on notes");
                expect (onNote (after) > 2.0f * onNote (before), "and it was the effect that did it");
                expect (spoken.getMagnitude (0, 0, n) < original.getMagnitude (0, 0, n) * 1.6f, "no bursts or clicks");
                speech.deleteFile();
            }
        }

        beginTest ("the output keeps the input's level");
        {
            EffectRig fx ("autotune", { { "scale", 0 }, { "retune", 0 } });
            auto b = voice (452.0, 2.0), ref = voice (452.0, 2.0);
            fx.run (b);
            expectWithinAbsoluteError (rmsDb (b, 48000, 48000) - rmsDb (ref, 48000, 48000), 0.0f, 1.5f);
        }
    }
};

static AutoTuneTests autoTuneTests;
}
