#include "TestHelpers.h"
#include "core/PitchDetector.h"

namespace ts
{
struct PitchDetectorTests : juce::UnitTest
{
    PitchDetectorTests() : juce::UnitTest ("PitchDetector", "Tracksmith") {}

    static std::vector<float> tone (double hz, double sampleRate = 48000.0, int n = 4096)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i)
            v[(size_t) i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sampleRate);
        return v;
    }

    void runTest() override
    {
        beginTest ("A4");
        {
            auto s = tone (440.0);
            auto r = detectPitch (s.data(), (int) s.size(), 48000.0);
            expect (r.valid);
            expectEquals (r.note, juce::String ("A"));
            expectEquals (r.octave, 4);
            expectWithinAbsoluteError (r.cents, 0.0f, 1.0f);
        }

        beginTest ("low E string");
        {
            auto s = tone (82.41);
            auto r = detectPitch (s.data(), (int) s.size(), 48000.0);
            expect (r.valid);
            expectEquals (r.note, juce::String ("E"));
            expectEquals (r.octave, 2);
            expectWithinAbsoluteError (r.cents, 0.0f, 2.0f);
        }

        beginTest ("sharp E4 reads +20 cents");
        {
            auto s = tone (329.63 * std::pow (2.0, 20.0 / 1200.0));
            auto r = detectPitch (s.data(), (int) s.size(), 48000.0);
            expect (r.valid);
            expectEquals (r.note, juce::String ("E"));
            expectEquals (r.octave, 4);
            expectWithinAbsoluteError (r.cents, 20.0f, 2.0f);
        }

        beginTest ("guitar-like tone with harmonics still reads the fundamental");
        {
            std::vector<float> s (4096);
            for (size_t i = 0; i < s.size(); ++i)
            {
                auto t = juce::MathConstants<double>::twoPi * 110.0 * (double) i / 48000.0;
                s[i] = (float) (0.4 * std::sin (t) + 0.3 * std::sin (2 * t) + 0.2 * std::sin (3 * t));
            }
            auto r = detectPitch (s.data(), (int) s.size(), 48000.0);
            expect (r.valid);
            expectEquals (r.note, juce::String ("A"));
            expectEquals (r.octave, 2);
        }

        beginTest ("silence and noise are not a note");
        {
            std::vector<float> silence (4096, 0.0f);
            expect (! detectPitch (silence.data(), (int) silence.size(), 48000.0).valid);

            juce::Random rng (7);
            std::vector<float> noise (4096);
            for (auto& x : noise) x = rng.nextFloat() * 2.0f - 1.0f;
            expect (! detectPitch (noise.data(), (int) noise.size(), 48000.0).valid);
        }
    }
};

static PitchDetectorTests pitchDetectorTests;
}
