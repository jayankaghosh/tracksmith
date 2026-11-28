#include "TestHelpers.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
struct SessionTests : juce::UnitTest
{
    SessionTests() : juce::UnitTest ("Session", "Tracksmith") {}

    static ProjectFolder newFolder()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        return f;
    }

    void runTest() override
    {
        auto& engine = test::engine();

        beginTest ("inputs are named by their socket number, so two never look the same");
        {
            // Some interfaces call every channel "Input 1"; others give real names or bare numbers.
            expectEquals (Session::inputLabel ("Input 1", 0), juce::String ("Input 1"));
            expectEquals (Session::inputLabel ("Input 1", 1), juce::String ("Input 2"));
            expectEquals (Session::inputLabel ("2", 1), juce::String ("Input 2"));
            expectEquals (Session::inputLabel ("Mic/Inst 1", 0), juce::String ("Input 1 (Mic/Inst 1)"));
            expectEquals (Session::inputLabel ("", 3), juce::String ("Input 4"));
        }

        beginTest ("identical takes stacked on one track are reduced to one");
        {
            auto folder = newFolder();
            auto wav = test::writeSineWav (folder.audioDir().getChildFile ("Vocal_Take_1.wav"), 1.0, 440.0, 48000.0);
            wav.copyFileTo (folder.audioDir().getChildFile ("Vocal_Take_2.wav"));
            wav.copyFileTo (folder.audioDir().getChildFile ("Vocal_Take_3.wav"));
            auto other = test::writeSineWav (folder.audioDir().getChildFile ("Other.wav"), 1.0, 220.0, 48000.0);

            {
                auto s = Session::open (engine, folder);
                s->addTrack ("Vocal");
                auto at = te::TimePosition::fromSeconds (2.0);

                for (auto name : { "Vocal_Take_1.wav", "Vocal_Take_2.wav", "Vocal_Take_3.wav", "Other.wav" })
                    expect (s->importAudio (0, folder.audioDir().getChildFile (name), at) != nullptr);

                s->importAudio (0, wav, te::TimePosition::fromSeconds (5.0));   // the same take somewhere else stays
                expectEquals (s->track (0)->getClips().size(), 5);

                expectEquals (s->removeStackedDuplicates (true), 2);
                expectEquals (s->track (0)->getClips().size(), 3, "one copy, the different take, and the one elsewhere");
                expect (wav.existsAsFile() && other.existsAsFile(), "files still in use stay");
                expect (! folder.audioDir().getChildFile ("Vocal_Take_2.wav").existsAsFile()
                         && ! folder.audioDir().getChildFile ("Vocal_Take_3.wav").existsAsFile(), "the extra copies' files are deleted");
                expectEquals (s->removeStackedDuplicates (true), 0);

                // A song saved with copies stacked is repaired when it opens (files are left alone then).
                wav.copyFileTo (folder.audioDir().getChildFile ("Vocal_Take_2.wav"));
                s->importAudio (0, folder.audioDir().getChildFile ("Vocal_Take_2.wav"), at);
                expectEquals (s->track (0)->getClips().size(), 4);
                expect (s->save());
            }

            auto reopened = Session::open (engine, folder);
            expectEquals (reopened->track (0)->getClips().size(), 3);
            expect (folder.audioDir().getChildFile ("Vocal_Take_2.wav").existsAsFile());
        }

        beginTest ("new session is empty");
        {
            auto s = Session::open (engine, newFolder());
            expect (s != nullptr);
            expectEquals (s->numTracks(), 0);
        }

        beginTest ("tracks persist");
        {
            auto folder = newFolder();
            {
                auto s = Session::open (engine, folder);
                expect (s->addTrack ("Guitar") != nullptr);
                expect (s->save());
            }
            auto s = Session::open (engine, folder);
            expectEquals (s->numTracks(), 1);
            expectEquals (s->track (0)->getName(), juce::String ("Guitar"));
        }

        beginTest ("delete track");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            s->addTrack ("Vocal");
            s->deleteTrack (0);
            expectEquals (s->numTracks(), 1);
            expectEquals (s->track (0)->getName(), juce::String ("Vocal"));
            s->deleteTrack (5); // out of range is ignored
            expectEquals (s->numTracks(), 1);
        }

        beginTest ("master meter exists once");
        {
            auto folder = newFolder();
            {
                auto s = Session::open (engine, folder);
                expect (s->masterMeter() != nullptr);
                expect (s->masterMeter() == s->masterMeter());
                s->save();
            }
            auto s = Session::open (engine, folder);
            int meters = 0;
            for (auto* p : s->edit().getMasterPluginList())
                meters += dynamic_cast<te::LevelMeterPlugin*> (p) != nullptr ? 1 : 0;
            expect (s->masterMeter() != nullptr);
            expectEquals (meters, 1);
        }

        beginTest ("delete one clip from a track");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto a = test::writeSineWav (test::tempDir().getChildFile ("a.wav"), 1.0, 220.0, 48000.0);
            auto b = test::writeSineWav (test::tempDir().getChildFile ("b.wav"), 1.0, 330.0, 48000.0);
            auto* first = s->importAudio (0, a, te::TimePosition());
            s->importAudio (0, b, te::TimePosition::fromSeconds (2.0));
            expect (s->deleteClip (first));
            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);
            expectWithinAbsoluteError (clips.getFirst()->getPosition().getStart().inSeconds(), 2.0, 0.001);
            expect (! s->deleteClip (nullptr));
        }

        beginTest ("import copies into Audio");
        {
            auto src = test::writeSineWav (test::tempDir().getChildFile ("sine.wav"), 2.0, 440.0, 48000.0);
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto* clip = s->importAudio (0, src, te::TimePosition());
            expect (clip != nullptr);
            expectEquals (s->folder().audioDir().getNumberOfChildFiles (juce::File::findFiles), 1);
            expectWithinAbsoluteError (clip->getPosition().getLength().inSeconds(), 2.0, 0.001);
            expect (clip->getOriginalFile().isAChildOf (s->folder().audioDir()), clip->getOriginalFile().getFullPathName() + " vs " + s->folder().audioDir().getFullPathName());
        }

        beginTest ("clip audio is found again after reopening");
        {
            auto folder = newFolder();
            auto src = test::writeSineWav (test::tempDir().getChildFile ("riff.wav"), 1.0, 330.0, 48000.0);
            {
                auto s = Session::open (engine, folder);
                s->addTrack ("Guitar");
                s->importAudio (0, src, te::TimePosition());
                s->save();
            }
            auto s = Session::open (engine, folder);
            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 1);
            if (auto* wc = dynamic_cast<te::WaveAudioClip*> (clips.getFirst()))
                expect (wc->getOriginalFile() == folder.audioDir().getChildFile ("riff.wav"),
                        wc->getOriginalFile().getFullPathName());
        }

        beginTest ("import can be undone");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            s->edit().getUndoManager().clearUndoHistory();
            s->importAudio (0, test::writeSineWav (test::tempDir().getChildFile ("u.wav"), 1.0, 220.0, 48000.0), {});
            expectEquals (s->track (0)->getClips().size(), 1);
            s->undo();
            expectEquals (s->track (0)->getClips().size(), 0);
        }

        beginTest ("import of a file already in Audio does not copy");
        {
            auto s = Session::open (engine, newFolder());
            s->addTrack ("Guitar");
            auto src = test::writeSineWav (s->folder().audioDir().getChildFile ("take.wav"), 1.0, 220.0, 48000.0);
            expect (s->importAudio (0, src, te::TimePosition()) != nullptr);
            expectEquals (s->folder().audioDir().getNumberOfChildFiles (juce::File::findFiles), 1);
        }
    }
};

static SessionTests sessionTests;
}
