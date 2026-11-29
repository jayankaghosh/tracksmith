#include "TestHelpers.h"
#include "karaoke/VocalMatch.h"

namespace ts
{
/** "Sound like the record": the vocal chain is set so a take measures like the original singer. */
struct VocalMatchTests : juce::UnitTest
{
    VocalMatchTests() : juce::UnitTest ("VocalMatch", "Tracksmith") {}

    static constexpr double rate = 44100.0;

    /** A sung-like line: phrases of a harmonic tone, some loud and some soft, with gaps between. */
    static juce::AudioBuffer<float> voice (double seconds, float gain = 0.25f)
    {
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        b.clear();
        juce::Random r (3);
        double phase = 0.0;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            auto t = i / rate;
            auto phrase = (int) (t / 2.0);
            auto inPhrase = std::fmod (t, 2.0);

            if (inPhrase > 1.3)
                continue;

            auto loudness = (phrase % 3 == 0) ? 1.0f : (phrase % 3 == 1) ? 0.4f : 0.7f;
            auto envelope = juce::jmin (1.0, inPhrase / 0.03, (1.3 - inPhrase) / 0.05);
            auto hz = 196.0 * std::pow (2.0, ((phrase * 5) % 12) / 12.0);
            phase += juce::MathConstants<double>::twoPi * hz / rate;
            float s = 0.0f;

            for (int h = 1; h <= 12; ++h)
                s += (float) (std::sin (phase * h) / h);

            b.setSample (0, i, gain * loudness * (float) envelope * (s + 0.02f * (r.nextFloat() - 0.5f)));
        }

        return b;
    }

    static juce::AudioBuffer<float> music (double seconds)
    {
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        juce::Random r (9);
        float lp = 0.0f;

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            lp += 0.05f * (r.nextFloat() * 2.0f - 1.0f - lp);
            b.setSample (0, i, 0.3f * lp + 0.05f * (float) std::sin (juce::MathConstants<double>::twoPi * 110.0 * i / rate));
        }

        return b;
    }

    void compare (const VoiceProfile& got, const VoiceProfile& want)
    {
        expectWithinAbsoluteError (got.levelVsMusic, want.levelVsMusic, 1.0f, "level against the music");
        expectWithinAbsoluteError (got.range, want.range, 2.5f, "dynamic range (compression)");
        expectWithinAbsoluteError (got.ringOut, want.ringOut, 3.0f, "ring-out (reverb and echo)");

        for (size_t band = 0; band < 8; ++band)
            if (want.tone[band] > -30.0f)   // only bands the voice really has sound in
                expectWithinAbsoluteError (got.tone[band], want.tone[band], 2.5f, "tone band " + juce::String ((int) band));
    }

    void runTest() override
    {
        auto seconds = 24.0;
        auto dry = voice (seconds), song = music (seconds);

        beginTest ("measurements tell compressed, bright and reverby vocals apart");
        {
            VocalSettings produced;
            produced.effects = { { "compressor", { { "threshold", -26 }, { "ratio", 6 }, { "attack", 5 }, { "release", 120 } } },
                                 { "eq", { { "b3freq", 3500 }, { "b3gain", 8 }, { "b3q", 0.7f } } },
                                 { "reverb", { { "mix", 30 }, { "decay", 2.5f } } } };
            auto wet = processWith (produced, dry, rate);
            auto singing = singingFrames (dry, rate);
            auto a = measureVoice (dry, song, singing, rate), b = measureVoice (wet, song, singing, rate);

            expect (b.range < a.range - 2.0f, "compressed: " + juce::String (a.range) + " -> " + juce::String (b.range));
            expect (b.tone[5] > a.tone[5] + 3.0f, "brighter");
            expect (b.ringOut > a.ringOut + 10.0f, "reverb rings on: " + juce::String (a.ringOut) + " -> " + juce::String (b.ringOut));
        }

        beginTest ("a dull, dry, quiet take is matched to a bright, compressed, reverby record");
        {
            VocalSettings record;
            record.effects = { { "compressor", { { "threshold", -24 }, { "ratio", 4 }, { "attack", 5 }, { "release", 120 } } },
                               { "eq", { { "b1freq", 150 }, { "b1gain", -4 }, { "b3freq", 3000 }, { "b3gain", 6 }, { "b3q", 0.7f } } },
                               { "reverb", { { "mix", 22 }, { "decay", 2.0f } } } };
            record.volumeDb = 4.0f;
            auto reference = processWith (record, dry, rate);

            VocalSettings dull;
            dull.effects = { { "eq", { { "b4freq", 6000 }, { "b4gain", -8 }, { "b4q", 0.7f } } } };
            dull.volumeDb = -9.0f;
            auto take = processWith (dull, dry, rate);

            auto settings = matchVocal (take, reference, song, rate, [] (float) { return true; });
            expect (settings.has_value());

            auto singing = singingFrames (reference, rate);
            auto matched = processWith (*settings, take, rate);
            auto want = measureVoice (reference, song, singing, rate), before = measureVoice (take, song, singing, rate);
            auto got = measureVoice (matched, song, singing, rate);
            logMessage ("record  " + describe (want));
            logMessage ("take    " + describe (before));
            logMessage ("matched " + describe (got));
            compare (got, want);
        }

        beginTest ("heavy reverb on the record doesn't read as dynamics");
        {
            // The same singing, once dry and once in a big hall: their loud-versus-soft spread is the same.
            VocalSettings hall;
            hall.effects = { { "reverb", { { "mix", 45 }, { "decay", 3.0f }, { "size", 85 } } } };
            auto wet = processWith (hall, dry, rate);
            auto singing = singingFrames (dry, rate);
            auto a = measureVoice (dry, song, singing, rate), b = measureVoice (wet, song, singing, rate);
            expectWithinAbsoluteError (b.range, a.range, 2.0f, "dry " + juce::String (a.range) + " vs hall " + juce::String (b.range));
        }

        beginTest ("a take that already sounds like the record is left nearly alone");
        {
            auto settings = matchVocal (dry, dry, song, rate, [] (float) { return true; });
            expect (settings.has_value());
            expectWithinAbsoluteError (settings->volumeDb, 0.0f, 1.5f);
            auto singing = singingFrames (dry, rate);
            compare (measureVoice (processWith (*settings, dry, rate), song, singing, rate), measureVoice (dry, song, singing, rate));
        }

        beginTest ("matching can be cancelled, and silence can't be matched");
        {
            expect (! matchVocal (dry, dry, song, rate, [] (float) { return false; }).has_value());
            juce::AudioBuffer<float> silent (1, dry.getNumSamples());
            silent.clear();
            expect (! matchVocal (silent, dry, song, rate, [] (float) { return true; }).has_value());
            expect (! matchVocal (dry, silent, song, rate, [] (float) { return true; }).has_value());
        }
    }
};

static VocalMatchTests vocalMatchTests;
}
