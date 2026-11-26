#include "TestHelpers.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
struct RenderTests : juce::UnitTest
{
    RenderTests() : juce::UnitTest ("Render", "Tracksmith") {}

    static std::unique_ptr<Session> newSession()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return Session::open (test::engine(), f);
    }

    void runTest() override
    {
        beginTest ("render of imported sine is not silent");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("a.wav"), 2.0, 440.0, 48000.0), {});
            expectWithinAbsoluteError (s->length().inSeconds(), 2.0, 0.001);

            auto out = test::tempDir().getChildFile ("mix.wav");
            expect (s->renderTo (out, 48000.0));
            auto info = test::readInfo (out);
            expectWithinAbsoluteError (info.seconds, 2.0, 0.01);
            expect (info.peak > 0.3f && info.peak < 0.7f, juce::String (info.peak));
        }

        beginTest ("render at a different rate keeps length");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("b.wav"), 2.0, 440.0, 44100.0), {});

            auto out = test::tempDir().getChildFile ("mix.wav");
            expect (s->renderTo (out, 48000.0));
            auto info = test::readInfo (out);
            expectEquals (info.sampleRate, 48000.0);
            expectWithinAbsoluteError (info.seconds, 2.0, 0.01);
        }

        beginTest ("render never contains the metronome");
        {
            auto s = newSession();
            s->addTrack ("Silence");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("silent.wav"), 2.0, 440.0, 48000.0, 0.0f), {});
            s->setMetronome (true);
            s->setMetronomeVolume (1.0f);
            expect (s->metronome());

            auto out = test::tempDir().getChildFile ("mix.wav");
            expect (s->renderTo (out, 48000.0));
            auto peakDb = juce::Decibels::gainToDecibels (test::readInfo (out).peak, -120.0f);
            expect (peakDb < -90.0f, "click leaked into render at " + juce::String (peakDb) + " dB");
            expect (s->metronome(), "metronome setting is restored after rendering");
        }

        beginTest ("count-in setting round trips");
        {
            auto s = newSession();
            s->setCountIn (te::Edit::CountIn::oneBar);
            expect (s->countIn() == te::Edit::CountIn::oneBar);
            s->setCountIn (te::Edit::CountIn::none);
            expect (s->countIn() == te::Edit::CountIn::none);
        }

        beginTest ("empty session renders nothing");
        {
            auto s = newSession();
            auto out = test::tempDir().getChildFile ("mix.wav");
            expect (! s->renderTo (out, 48000.0));
            expect (! out.exists());
        }

        beginTest ("position can be set and read");
        {
            auto s = newSession();
            s->setPosition (te::TimePosition::fromSeconds (1.5));
            expectWithinAbsoluteError (s->position().inSeconds(), 1.5, 0.001);
            expect (! s->isPlaying());
        }
    }
};

static RenderTests renderTests;
}
