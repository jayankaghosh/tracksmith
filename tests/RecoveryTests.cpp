#include "TestHelpers.h"
#include "core/Recovery.h"
#include "core/Autosaver.h"

namespace te = tracktion;

namespace ts
{
struct RecoveryTests : juce::UnitTest
{
    RecoveryTests() : juce::UnitTest ("Recovery", "Tracksmith") {}

    static std::unique_ptr<Session> newSession()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return Session::open (test::engine(), f);
    }

    static te::AudioTrack* trackNamed (Session& s, const juce::String& name)
    {
        for (int i = 0; i < s.numTracks(); ++i)
            if (s.track (i)->getName() == name)
                return s.track (i);

        return nullptr;
    }

    void runTest() override
    {
        beginTest ("orphan becomes clip on Recovered track");
        {
            auto s = newSession();
            auto orphan = s->folder().audioDir().getChildFile ("Guitar_Take_1.wav");
            test::writeSineWav (orphan, 1.0, 440.0, 48000.0);
            test::truncateFile (orphan, orphan.getSize() - 1000); // like a take cut short by a crash

            expectEquals (recoverOrphanedTakes (*s), 1);
            auto* t = trackNamed (*s, "Recovered");
            expect (t != nullptr);
            if (t != nullptr)
                expectEquals (t->getClips().size(), 1);
        }

        beginTest ("two orphans are laid end to end");
        {
            auto s = newSession();
            test::writeSineWav (s->folder().audioDir().getChildFile ("a.wav"), 1.0, 440.0, 48000.0);
            test::writeSineWav (s->folder().audioDir().getChildFile ("b.wav"), 2.0, 440.0, 48000.0);
            expectEquals (recoverOrphanedTakes (*s), 2);
            auto clips = trackNamed (*s, "Recovered")->getClips();
            expectEquals (clips.size(), 2);
            expectWithinAbsoluteError (s->length().inSeconds(), 3.0, 0.01);
        }

        beginTest ("referenced files are left alone");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("x.wav"), 1.0, 440.0, 48000.0), {});
            expectEquals (recoverOrphanedTakes (*s), 0);
            expect (trackNamed (*s, "Recovered") == nullptr);
        }

        beginTest ("second call adds nothing");
        {
            auto s = newSession();
            test::writeSineWav (s->folder().audioDir().getChildFile ("a.wav"), 1.0, 440.0, 48000.0);
            expectEquals (recoverOrphanedTakes (*s), 1);
            expectEquals (recoverOrphanedTakes (*s), 0);
        }

        beginTest ("autosaver saves changes");
        {
            auto s = newSession();
            Autosaver saver (*s, 60000);
            expect (! s->hasUnsavedChanges());
            s->addTrack ("Bass");
            expect (s->hasUnsavedChanges());
            saver.saveNow();
            expect (! s->hasUnsavedChanges());
            expect (s->folder().editFile().existsAsFile());

            auto reopened = Session::open (test::engine(), s->folder());
            expect (! reopened->hasUnsavedChanges());
        }
    }
};

static RecoveryTests recoveryTests;
}
