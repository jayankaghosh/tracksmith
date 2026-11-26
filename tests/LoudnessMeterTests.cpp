#include "TestHelpers.h"
#include "core/Session.h"
#include "core/LoudnessMeter.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
struct LoudnessMeterTests : juce::UnitTest
{
    LoudnessMeterTests() : juce::UnitTest ("LoudnessMeter", "Tracksmith") {}

    static int metersOnMaster (Session& s)
    {
        int n = 0;
        for (auto* p : s.edit().getMasterPluginList())
            if (dynamic_cast<LoudnessMeterPlugin*> (p) != nullptr)
                ++n;
        return n;
    }

    void runTest() override
    {
        auto& engine = test::engine();

        beginTest ("the meter sits on the master, hidden, outside undo, and never doubles up");
        {
            ProjectFolder folder;
            ProjectFolder::create (test::tempDir(), "Meter", folder);
            {
                auto s = Session::open (engine, folder);
                expectEquals (metersOnMaster (*s), 1);
                for (auto* p : s->effectsOn (-1))
                    expect (dynamic_cast<LoudnessMeterPlugin*> (p) == nullptr, "not shown as an effect");
                expect (! s->edit().getUndoManager().canUndo(), "adding it isn't an undo step");
                expect (! s->hasUnsavedChanges(), "and isn't a change to the song");
                s->save();
            }
            auto reopened = Session::open (engine, folder);
            expectEquals (metersOnMaster (*reopened), 1);
        }

        beginTest ("a -20 dBFS 1 kHz sine reads -20 LUFS short-term; silence reads minus infinity");
        {
            te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                               .inputChannels = 2, .outputChannels = 2,
                                                               .inputNames = {}, .outputNames = {} });
            ProjectFolder folder;
            ProjectFolder::create (test::tempDir(), "Meter", folder);
            auto s = Session::open (engine, folder);
            expect (! std::isfinite (s->loudness().shortTerm), "nothing played yet");

            s->addTrack ("Tone");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("tone.wav"), 6.0, 1000.0, 48000.0, 0.1f, 2), {});
            s->play();
            player.process (48000 * 4);

            auto l = s->loudness();
            expectWithinAbsoluteError (l.shortTerm, -20.0, 0.5);
            expectWithinAbsoluteError (l.momentary, -20.0, 0.5);
            expectWithinAbsoluteError (l.integrated, -20.0, 0.5);

            // What you hear: the master fader counts.
            s->edit().getMasterVolumePlugin()->setVolumeDb (-6.0f);
            player.process (48000 * 1);
            expectWithinAbsoluteError (s->loudness().shortTerm, -26.0, 0.7);
            s->stop();
        }
    }
};

static LoudnessMeterTests loudnessMeterTests;
}
