#include "TestHelpers.h"
#include "core/Session.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
/** Records through Tracktion's hosted (fake) audio device, so no real interface is needed. */
struct RecordingTests : juce::UnitTest
{
    RecordingTests() : juce::UnitTest ("Recording", "Tracksmith") {}

    static std::unique_ptr<Session> newSession()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return Session::open (test::engine(), f);
    }

    static juce::AudioBuffer<float> sine (int numChannels, int numSamples, double sampleRate)
    {
        juce::AudioBuffer<float> b (numChannels, numSamples);

        for (int ch = 0; ch < numChannels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sampleRate));

        return b;
    }

    void runTest() override
    {
        auto& engine = test::engine();
        te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                           .inputChannels = 2, .outputChannels = 2,
                                                           .inputNames = {}, .outputNames = {} });

        beginTest ("inputs are listed");
        {
            auto s = newSession();
            auto inputs = s->availableInputs();
            logMessage ("Inputs: " + inputs.joinIntoString (", "));
            expect (inputs.size() >= 1);
        }

        beginTest ("input assignment and arming");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->addTrack ("Vocal");
            auto input = s->availableInputs()[0];

            s->setTrackInput (0, input);
            expectEquals (s->trackInput (0), input);
            expectEquals (s->trackInput (1), juce::String());

            s->setArmed (0, true);
            expect (s->isArmed (0));
            expect (! s->isArmed (1));
            s->setArmed (0, false);
            expect (! s->isArmed (0));

            s->setTrackInput (0, {});
            expectEquals (s->trackInput (0), juce::String());
        }

        beginTest ("recording writes a take into the Audio folder");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->setTrackInput (0, s->availableInputs()[0]);
            s->setArmed (0, true);

            int stoppedCalls = 0;
            s->onRecordingStopped = [&] { ++stoppedCalls; };

            s->toggleRecord();
            expect (s->isRecording());

            auto input = sine (2, 48000, 48000.0);
            player.process (input);

            s->toggleRecord();
            expect (! s->isRecording());
            expectEquals (stoppedCalls, 1);

            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);

            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clips.getFirst()))
            {
                auto file = wc->getOriginalFile();
                expect (file.isAChildOf (s->folder().audioDir()), file.getFullPathName());
                auto info = test::readInfo (file);
                expectWithinAbsoluteError (info.seconds, 1.0, 0.05);
                expect (info.peak > 0.3f, juce::String (info.peak));
            }
        }

        beginTest ("record does nothing with no armed track");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->toggleRecord();
            expect (! s->isRecording());
        }
    }
};

static RecordingTests recordingTests;
}
