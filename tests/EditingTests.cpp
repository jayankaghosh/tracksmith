#include "TestHelpers.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
struct EditingTests : juce::UnitTest
{
    EditingTests() : juce::UnitTest ("Editing", "Tracksmith") {}

    /** Track 0: 2 s sine clips at 0 s and 4 s. Track 1: empty. */
    static std::unique_ptr<Session> newSession()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        auto s = Session::open (test::engine(), f);
        s->addTrack ("Guitar");
        s->addTrack ("Vocal");
        auto src = test::tempDir();
        s->importAudio (0, test::writeSineWav (src.getChildFile ("a.wav"), 2.0, 220.0, 48000.0), {});
        s->importAudio (0, test::writeSineWav (src.getChildFile ("b.wav"), 2.0, 330.0, 48000.0), te::TimePosition::fromSeconds (4.0));
        s->edit().getUndoManager().clearUndoHistory();
        return s;
    }

    static ProjectFolder s_folderForMarkers()
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Markers", f);
        return f;
    }

    static te::Clip& first (Session& s, int track = 0)   { return *s.track (track)->getClips().getFirst(); }
    static double start (te::Clip& c)                     { return c.getPosition().getStart().inSeconds(); }
    static double length (te::Clip& c)                    { return c.getPosition().getLength().inSeconds(); }
    static te::TimePosition at (double s)                 { return te::TimePosition::fromSeconds (s); }

    void runTest() override
    {
        beginTest ("move along the track");
        {
            auto s = newSession();
            expect (s->moveClip (first (*s), at (1.0), 0));
            expectWithinAbsoluteError (start (first (*s)), 1.0, 1e-6);
            expectWithinAbsoluteError (length (first (*s)), 2.0, 1e-6);
        }

        beginTest ("move never before zero");
        {
            auto s = newSession();
            s->moveClip (first (*s), at (-3.0), 0);
            expectWithinAbsoluteError (start (first (*s)), 0.0, 1e-6);
        }

        beginTest ("move to another track, then undo and redo");
        {
            auto s = newSession();
            auto id = first (*s).itemID;
            expect (s->moveClip (first (*s), at (0.5), 1));
            expectEquals (s->track (0)->getClips().size(), 1);
            expectEquals (s->track (1)->getClips().size(), 1);
            expectWithinAbsoluteError (start (first (*s, 1)), 0.5, 1e-6);

            expect (s->canUndo());
            s->undo();
            expectEquals (s->track (0)->getClips().size(), 2);
            expectEquals (s->track (1)->getClips().size(), 0);
            auto* back = te::findClipForID (s->edit(), id);
            expect (back != nullptr);
            if (back != nullptr) expectWithinAbsoluteError (start (*back), 0.0, 1e-6);

            expect (s->canRedo());
            s->redo();
            expectEquals (s->track (1)->getClips().size(), 1);
        }

        beginTest ("trim start keeps the audio in place");
        {
            auto s = newSession();
            expect (s->trimClipStart (first (*s), at (0.5)));
            auto& c = first (*s);
            expectWithinAbsoluteError (start (c), 0.5, 1e-6);
            expectWithinAbsoluteError (length (c), 1.5, 1e-6);
            expectWithinAbsoluteError (c.getPosition().getOffset().inSeconds(), 0.5, 1e-6);
        }

        beginTest ("trim cannot extend past the audio or below 10 ms");
        {
            auto s = newSession();
            s->trimClipEnd (first (*s), at (9.0));
            expectWithinAbsoluteError (first (*s).getPosition().getEnd().inSeconds(), 2.0, 1e-6);
            s->trimClipEnd (first (*s), at (0.0));
            expectWithinAbsoluteError (length (first (*s)), 0.01, 1e-6);
        }

        beginTest ("split inside");
        {
            auto s = newSession();
            auto* right = s->splitClip (first (*s), at (1.0));
            expect (right != nullptr);
            auto clips = s->track (0)->getClips();
            expectEquals (clips.size(), 3);
            if (right != nullptr)
            {
                expectWithinAbsoluteError (start (*right), 1.0, 1e-6);
                expectWithinAbsoluteError (length (*right), 1.0, 1e-6);
            }
            expectWithinAbsoluteError (length (first (*s)), 1.0, 1e-6);
        }

        beginTest ("split on the edge or outside does nothing");
        {
            auto s = newSession();
            for (auto t : { 0.0, 2.0, 3.0 })
                expect (s->splitClip (first (*s), at (t)) == nullptr);
            expectEquals (s->track (0)->getClips().size(), 2);
        }

        beginTest ("duplicate goes right after the original");
        {
            auto s = newSession();
            auto* copy = s->duplicateClip (first (*s));
            expect (copy != nullptr);
            if (copy != nullptr)
            {
                expectWithinAbsoluteError (start (*copy), 2.0, 1e-6);
                expectWithinAbsoluteError (length (*copy), 2.0, 1e-6);
            }
            expectEquals (s->track (0)->getClips().size(), 3);
        }

        beginTest ("gain and fades are clamped");
        {
            auto s = newSession();
            expect (s->setClipGainDb (first (*s), 40.0f));
            auto* ac = dynamic_cast<te::AudioClipBase*> (&first (*s));
            expect (ac != nullptr);
            if (ac != nullptr)
            {
                expectWithinAbsoluteError (ac->getGainDB(), 12.0f, 0.01f);
                expect (s->setClipFades (*ac, te::TimeDuration::fromSeconds (5.0), te::TimeDuration::fromSeconds (5.0)));
                expectWithinAbsoluteError (ac->getFadeIn().inSeconds(), 1.0, 1e-6);
                expectWithinAbsoluteError (ac->getFadeOut().inSeconds(), 1.0, 1e-6);
            }
        }

        beginTest ("a drag gesture is one undo step and can be cancelled");
        {
            auto s = newSession();
            s->beginGesture ("Move recording");
            for (auto t : { 0.2, 0.4, 0.6 })
                s->moveClip (first (*s), at (t), 0);
            s->endGesture();
            expectWithinAbsoluteError (start (first (*s)), 0.6, 1e-6);
            s->undo();
            expectWithinAbsoluteError (start (first (*s)), 0.0, 1e-6);

            s->beginGesture ("Move recording");
            s->moveClip (first (*s), at (1.5), 1);
            s->cancelGesture();
            expectEquals (s->track (0)->getClips().size(), 2);
            expectWithinAbsoluteError (start (first (*s)), 0.0, 1e-6);
        }

        beginTest ("tempo is clamped, undoable and leaves recordings in place");
        {
            auto s = newSession();
            expect (s->setTempo (500.0));
            expectWithinAbsoluteError (s->edit().tempoSequence.getBpmAt ({}), 300.0, 1e-6);
            expect (s->setTempo (90.0));
            expectWithinAbsoluteError (s->edit().tempoSequence.getBpmAt ({}), 90.0, 1e-6);
            expectWithinAbsoluteError (start (*s->track (0)->getClips()[1]), 4.0, 1e-6);
            s->undo();
            expectWithinAbsoluteError (s->edit().tempoSequence.getBpmAt ({}), 300.0, 1e-6);
        }

        beginTest ("time signature accepts only sensible values");
        {
            auto s = newSession();
            expect (s->setTimeSignature (3, 4));
            expectEquals (s->edit().tempoSequence.getTimeSigAt (te::TimePosition()).numerator.get(), 3);
            expect (! s->setTimeSignature (7, 5));
            expect (! s->setTimeSignature (0, 4));
            expectEquals (s->edit().tempoSequence.getTimeSigAt (te::TimePosition()).denominator.get(), 4);
        }

        beginTest ("markers add, rename, delete and persist");
        {
            auto folder = s_folderForMarkers();
            {
                auto s = Session::open (test::engine(), folder);
                expect (s->addMarker (at (4.0), "Chorus"));
                expect (s->addMarker (at (1.0), "Verse"));
                auto m = s->markers();
                expectEquals (m.size(), 2);
                expectEquals (m[0].second, juce::String ("Verse"));
                expect (s->renameMarker (0, "Intro"));
                expect (s->deleteMarker (1));
                expect (! s->deleteMarker (5));
                s->save();
            }
            auto s = Session::open (test::engine(), folder);
            auto m = s->markers();
            expectEquals (m.size(), 1);
            expectEquals (m[0].second, juce::String ("Intro"));
            expectWithinAbsoluteError (m[0].first.inSeconds(), 1.0, 1e-6);
        }

        beginTest ("undo is ignored in the middle of a drag");
        {
            auto s = newSession();
            s->moveClip (first (*s), at (1.0), 0);
            s->beginGesture ("Move recording");
            s->moveClip (first (*s), at (1.5), 0);
            expect (s->inGesture());
            s->undo();
            expectWithinAbsoluteError (start (first (*s)), 1.5, 1e-6);
            s->endGesture();
            s->undo();
            expectWithinAbsoluteError (start (first (*s)), 1.0, 1e-6);
        }

        beginTest ("renaming and deleting tracks are their own undo steps");
        {
            auto s = newSession();
            s->moveClip (first (*s), at (1.0), 0);
            s->renameTrack (0, "Lead");
            s->undo();
            expectEquals (s->track (0)->getName(), juce::String ("Guitar"));
            expectWithinAbsoluteError (start (first (*s)), 1.0, 1e-6);
            s->deleteTrack (1);
            s->undo();
            expectEquals (s->numTracks(), 2);
        }

        beginTest ("tempo changes leave markers where they were");
        {
            auto s = newSession();
            s->addMarker (at (4.0), "Chorus");
            s->setTempo (90.0);
            expectWithinAbsoluteError (s->markers()[0].first.inSeconds(), 4.0, 1e-6);
        }

        beginTest ("recordings move freely by default and nudge by 10 ms or 1 ms");
        {
            auto s = newSession();
            expect (s->grid == GridSize::off, "snap is off by default");
            expectWithinAbsoluteError (s->snap (at (1.2345)).inSeconds(), 1.2345, 1e-9);
            expectWithinAbsoluteError (s->nudgeStep (false).inSeconds(), 0.010, 1e-9);
            expectWithinAbsoluteError (s->nudgeStep (true).inSeconds(), 0.001, 1e-9);

            s->grid = GridSize::beat;
            expectWithinAbsoluteError (s->nudgeStep (false).inSeconds(), 0.5, 1e-9);
            expectWithinAbsoluteError (s->nudgeStep (true).inSeconds(), 0.001, 1e-9, "Option always nudges 1 ms");
        }

        beginTest ("move by an exact number of milliseconds");
        {
            auto s = newSession();
            s->moveClip (first (*s), at (1.0), 0);
            expect (s->moveClipBy (first (*s), te::TimeDuration::fromSeconds (-0.012)));
            expectWithinAbsoluteError (start (first (*s)), 0.988, 1e-9);
            s->undo();
            expectWithinAbsoluteError (start (first (*s)), 1.0, 1e-9);
        }

        beginTest ("each edit is one undo step");
        {
            auto s = newSession();
            s->moveClip (first (*s), at (1.0), 0);
            s->setClipGainDb (first (*s), -6.0f);
            s->undo();
            expectWithinAbsoluteError (dynamic_cast<te::AudioClipBase&> (first (*s)).getGainDB(), 0.0f, 0.01f);
            expectWithinAbsoluteError (start (first (*s)), 1.0, 1e-6);
            s->undo();
            expectWithinAbsoluteError (start (first (*s)), 0.0, 1e-6);
        }

        beginTest ("silence turns the chosen part of a track quiet, around and across recordings, as one undo step");
        {
            auto s = newSession();
            s->importAudio (1, test::writeSineWav (test::tempDir().getChildFile ("c.wav"), 6.0, 440.0, 48000.0), {});
            s->edit().getUndoManager().clearUndoHistory();
            auto spans = [&] (int t)
            {
                juce::StringArray out;
                for (auto* c : s->track (t)->getClips())
                    out.add (juce::String (start (*c), 2) + "-" + juce::String (start (*c) + length (*c), 2));
                out.sort (true);
                return out.joinIntoString (" ");
            };

            // 1.5 s to 4.5 s: the end of the first recording, the gap, the start of the second.
            auto part = te::TimeRange (at (1.5), at (4.5));
            s->beginGesture ("Silence");
            expect (s->silence (0, part));
            expect (s->silence (1, part));
            s->endGesture();

            expectEquals (spans (0), juce::String ("0.00-1.50 4.50-6.00"));
            expectEquals (spans (1), juce::String ("0.00-1.50 4.50-6.00"));

            // What's left still plays the same audio at the same time as before.
            auto* later = s->track (0)->getClips().getLast();
            expectWithinAbsoluteError (later->getPosition().getOffset().inSeconds(), 0.5, 0.01);

            expect (! s->silence (0, te::TimeRange (at (2.0), at (3.0))), "nothing there: nothing to do");

            s->undo();
            expectEquals (spans (0), juce::String ("0.00-2.00 4.00-6.00"));
            expectEquals (spans (1), juce::String ("0.00-6.00"));
        }
    }
};

static EditingTests editingTests;
}
