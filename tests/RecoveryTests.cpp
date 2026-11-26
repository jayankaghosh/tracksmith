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

        beginTest ("unused files older than the last save are left alone");
        {
            // e.g. a take whose clip the user deleted before the song was saved
            auto s = newSession();
            auto old = test::writeSineWav (s->folder().audioDir().getChildFile ("deleted.wav"), 1.0, 440.0, 48000.0);
            s->addTrack ("Guitar");
            s->save();
            old.setLastModificationTime (s->folder().editFile().getLastModificationTime() - juce::RelativeTime::minutes (5));
            expectEquals (recoverOrphanedTakes (*s), 0);
        }

        beginTest ("a finished take that didn't become a clip is put on its track straight away");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            auto take = test::writeSineWav (s->folder().audioDir().getChildFile ("Guitar_Take_7.wav"), 1.0, 220.0, 48000.0);
            expectEquals (s->keepUnreferencedRecordings ({ { take, 0, te::TimePosition::fromSeconds (2.0) } }), 1);
            expectEquals (s->track (0)->getClips().size(), 1);
            expectWithinAbsoluteError (s->track (0)->getClips()[0]->getPosition().getStart().inSeconds(), 2.0, 1e-6);
            expectEquals (s->keepUnreferencedRecordings ({ { take, 0, te::TimePosition::fromSeconds (2.0) } }), 0, "already in the song");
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

            reopened->setPosition (te::TimePosition::fromSeconds (3.0));
            expect (! reopened->hasUnsavedChanges(), "moving the playhead is not a change to the song");

            // Tracktion adds and drops input-device entries as interfaces come and go.
            auto inputs = reopened->edit().state.getOrCreateChildWithName (te::IDs::INPUTDEVICES, nullptr);
            reopened->save();
            inputs.appendChild (juce::ValueTree (te::IDs::INPUTDEVICE), nullptr);
            expect (! reopened->hasUnsavedChanges(), "device bookkeeping is not a change to the song");
        }
    }
};

static RecoveryTests recoveryTests;
}
