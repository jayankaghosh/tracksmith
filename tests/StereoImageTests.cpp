#include "TestHelpers.h"
#include "core/Session.h"
#include "effects/Registry.h"

namespace ts
{
/** A mono recording (a voice or a guitar) must come out of both speakers, whatever effects it goes through. */
struct StereoImageTests : juce::UnitTest
{
    StereoImageTests() : juce::UnitTest ("StereoImage", "Tracksmith") {}

    /** Mono noise: broadband like a voice, so reverbs and echoes average out the way they do on real material. */
    static juce::File writeNoise (const juce::File& dest)
    {
        juce::AudioBuffer<float> b (1, 96000);
        juce::Random rng (5);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.2f * (rng.nextFloat() * 2.0f - 1.0f));
        dest.deleteFile();
        std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (dest), 48000.0, 1, 24, {}, 0));
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return dest;
    }

    /** Renders mono noise through the given chain; returns right minus left level in dB. */
    float rightMinusLeftDb (const std::function<void (Session&)>& setUp)
    {
        ProjectFolder folder;
        ProjectFolder::create (test::tempDir(), "Mono", folder);
        auto s = Session::open (test::engine(), folder);
        s->addTrack ("Vocal");
        s->importAudio (0, writeNoise (test::tempDir().getChildFile ("mono.wav")), {});
        setUp (*s);

        auto out = test::tempDir().getChildFile ("mono-out.wav");
        s->renderTo (out, 48000.0);
        std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (new juce::FileInputStream (out), true));
        juce::AudioBuffer<float> b ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&b, 0, b.getNumSamples(), 0, true, true);

        if (b.getNumChannels() < 2)
            return 0.0f;

        auto l = b.getRMSLevel (0, 24000, 48000), r = b.getRMSLevel (1, 24000, 48000);
        return juce::Decibels::gainToDecibels (r, -120.0f) - juce::Decibels::gainToDecibels (l, -120.0f);
    }

    void runTest() override
    {
        beginTest ("a mono recording with no effects is centred");
        expectWithinAbsoluteError (rightMinusLeftDb ([] (Session&) {}), 0.0f, 0.5f);

        beginTest ("the Vocal chain keeps a mono voice centred");
        expectWithinAbsoluteError (rightMinusLeftDb ([] (Session& s) { s.applyChain (0, "Vocal"); }), 0.0f, 1.0f);

        beginTest ("every effect keeps a mono recording in both speakers");
        for (auto& info : effects::catalogue())
        {
            // The widener and ping-pong delay move sound between the sides on purpose, but both sides must sound.
            auto allowed = (info.id == "widener" || info.id == "pingpong") ? 12.0f : 3.0f;
            auto diff = rightMinusLeftDb ([&] (Session& s) { s.addEffect (0, info.id); });
            expect (std::abs (diff) < allowed, info.id + ": right minus left " + juce::String (diff, 1) + " dB");
        }
    }
};

static StereoImageTests stereoImageTests;
}
