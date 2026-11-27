#include "TestHelpers.h"
#include "karaoke/VocalSeparator.h"

namespace ts
{
struct VocalSeparatorTests : juce::UnitTest
{
    VocalSeparatorTests() : juce::UnitTest ("VocalSeparator", "Tracksmith") {}

    static juce::AudioBuffer<float> noise (int samples, int seed)
    {
        juce::Random r (seed);
        juce::AudioBuffer<float> b (2, samples);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < samples; ++i)
                b.setSample (ch, i, 0.5f * (r.nextFloat() * 2.0f - 1.0f));
        return b;
    }

    /** A stand-in model: says everything is vocals. */
    static VocalSeparator::Model identity()
    {
        return [] (const float* l, const float* r, int n, float* vl, float* vr)
        {
            std::copy (l, l + n, vl);
            std::copy (r, r + n, vr);
            return true;
        };
    }

    /** A stand-in model whose output depends on which chunk it is (to see the crossfades). */
    static VocalSeparator::Model chunkNumber()
    {
        auto count = std::make_shared<int> (0);
        return [count] (const float*, const float*, int n, float* vl, float* vr)
        {
            auto v = (float) (*count)++;
            std::fill (vl, vl + n, v);
            std::fill (vr, vr + n, v);
            return true;
        };
    }

    static float maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float d = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < juce::jmin (a.getNumSamples(), b.getNumSamples()); ++i)
                d = juce::jmax (d, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return d;
    }

    void runTest() override
    {
        constexpr int seg = VocalSeparator::segmentLength;

        beginTest ("chunks are stitched back seamlessly at any length");
        for (auto length : { 4410, seg, seg + 1, (int) (seg * 3.3) })
        {
            auto mix = noise (length, length);
            juce::AudioBuffer<float> vocals;
            expect (VocalSeparator::separate (mix, vocals, identity(), {}));
            expectEquals (vocals.getNumSamples(), length);
            expectLessThan (maxDiff (mix, vocals), 1.0e-5f, juce::String (length));
        }

        beginTest ("neighbouring chunks blend smoothly instead of jumping");
        {
            auto mix = noise (seg * 3, 9);
            juce::AudioBuffer<float> vocals;
            VocalSeparator::separate (mix, vocals, chunkNumber(), {});
            float biggestStep = 0.0f;
            for (int i = 1; i < vocals.getNumSamples(); ++i)
                biggestStep = juce::jmax (biggestStep, std::abs (vocals.getSample (0, i) - vocals.getSample (0, i - 1)));
            expectLessThan (biggestStep, 0.001f);
        }

        beginTest ("progress is reported and a separation can be cancelled");
        {
            auto mix = noise (seg * 4, 3);
            juce::AudioBuffer<float> vocals;
            std::vector<float> seen;
            expect (VocalSeparator::separate (mix, vocals, identity(), [&] (float p) { seen.push_back (p); return true; }));
            expect (! seen.empty() && seen.back() >= 0.99f);
            expect (! VocalSeparator::separate (mix, vocals, identity(), [] (float) { return false; }));
        }

        beginTest ("a song file becomes a backing track and a vocal track that add up to it");
        {
            auto dir = test::tempDir();
            auto song = test::writeSineWav (dir.getChildFile ("song.wav"), 3.0, 330.0, 48000.0, 0.5f, 1);
            auto backing = dir.getChildFile ("backing.wav"), vocal = dir.getChildFile ("vocal.wav");

            // Stand-in model: a third of everything is "vocals".
            auto third = [] (const float* l, const float* r, int n, float* vl, float* vr)
            {
                for (int i = 0; i < n; ++i) { vl[i] = l[i] / 3.0f; vr[i] = r[i] / 3.0f; }
                return true;
            };

            auto result = separateSongFile (song, backing, vocal, third, {});
            expect (result.ok, result.error);

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rb (fm.createReaderFor (backing)), rv (fm.createReaderFor (vocal)), rs (fm.createReaderFor (song));
            expect (rb != nullptr && rv != nullptr);
            if (rb == nullptr || rv == nullptr) return;

            expectEquals ((int) rb->numChannels, 2);
            expectWithinAbsoluteError ((double) rb->lengthInSamples / rb->sampleRate, 3.0, 0.01);
            juce::AudioBuffer<float> b (2, (int) rb->lengthInSamples), v (2, (int) rv->lengthInSamples);
            rb->read (&b, 0, b.getNumSamples(), 0, true, true);
            rv->read (&v, 0, v.getNumSamples(), 0, true, true);
            auto mid = b.getNumSamples() / 2;
            expectWithinAbsoluteError (b.getRMSLevel (0, mid, 4410) / v.getRMSLevel (0, mid, 4410), 2.0f, 0.02f);
            expectWithinAbsoluteError (b.getRMSLevel (0, mid, 4410) + v.getRMSLevel (0, mid, 4410), 0.5f / std::sqrt (2.0f), 0.01f);

            expect (! separateSongFile (dir.getChildFile ("missing.wav"), backing, vocal, third, {}).ok);
        }

        beginTest ("the real model finds a sung line in a mix with drums");
        {
            if (! VocalSeparator::isAvailable())
            {
                logMessage ("vocal model not installed here: skipped");
                return;
            }

            juce::String error;
            auto model = VocalSeparator::loadModel (VocalSeparator::modelFile(), error);
            expect (model != nullptr, error);
            if (model == nullptr) return;

            // A real human-sounding voice: macOS's own speech voice, over a drum-machine pattern.
            constexpr double rate = VocalSeparator::modelRate;
            auto speech = test::tempDir().getChildFile ("speech.wav");
            juce::ChildProcess say;
            if (! say.start (juce::StringArray { "/usr/bin/say", "-o", speech.getFullPathName(), "--file-format=WAVE", "--data-format=LEI16@44100",
                                                 "Hello there, this is a test of the vocal separation. The quick brown fox jumps over the lazy dog, again and again." })
                || ! say.waitForProcessToFinish (30000) || ! speech.existsAsFile())
            {
                logMessage ("no speech voice on this Mac: skipped");
                return;
            }

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (speech));
            auto n = (int) reader->lengthInSamples;
            juce::AudioBuffer<float> spoken (1, n), voice (2, n), drums (2, n), mix (2, n);
            reader->read (&spoken, 0, n, 0, true, false);
            juce::Random r (5);

            for (int i = 0; i < n; ++i)
            {
                auto t = i / rate;
                auto beat = std::fmod (t, 0.5);
                auto d = std::exp (-beat * 25.0) * std::sin (juce::MathConstants<double>::twoPi * 55.0 * beat) + 0.3 * std::exp (-beat * 40.0) * (r.nextFloat() * 2.0 - 1.0);
                for (int ch = 0; ch < 2; ++ch)
                {
                    voice.setSample (ch, i, 0.6f * spoken.getSample (0, i));
                    drums.setSample (ch, i, (float) (0.35 * d));
                    mix.setSample (ch, i, voice.getSample (ch, i) + drums.getSample (ch, i));
                }
            }

            juce::AudioBuffer<float> vocals;
            auto start = juce::Time::getMillisecondCounterHiRes();
            expect (VocalSeparator::separate (mix, vocals, model, {}));
            logMessage ("8 s separated in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 1000.0, 1) + " s");

            // How much of the voice, and how much of the drums, ended up in the vocal estimate.
            auto share = [&] (const juce::AudioBuffer<float>& part)
            {
                double dot = 0.0, norm = 0.0;
                for (int i = 0; i < n; ++i) { dot += vocals.getSample (0, i) * part.getSample (0, i); norm += part.getSample (0, i) * part.getSample (0, i); }
                return dot / juce::jmax (1.0e-9, norm);
            };
            auto voiceShare = share (voice), drumShare = share (drums);
            logMessage ("voice kept " + juce::String (voiceShare, 2) + ", drums leaked " + juce::String (drumShare, 2));
            expectGreaterThan (voiceShare, 0.5);
            expectLessThan (drumShare, 0.2);
        }
    }
};

static VocalSeparatorTests vocalSeparatorTests;
}
