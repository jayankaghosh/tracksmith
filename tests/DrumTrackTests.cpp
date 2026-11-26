#include "TestHelpers.h"
#include "core/Session.h"
#include "drums/DrumKitPlugin.h"
#include "drums/DrumStyles.h"

namespace te = tracktion;

namespace ts
{
struct DrumTrackTests : juce::UnitTest
{
    DrumTrackTests() : juce::UnitTest ("DrumTrack", "Tracksmith") {}

    static std::unique_ptr<Session> newSession (ProjectFolder* out = nullptr)
    {
        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Song", f);
        if (out != nullptr) *out = f;
        return Session::open (test::engine(), f);
    }

    /** Rim (short) on beats 1 and 3 of one 4/4 bar. */
    static DrumPattern rimOnOneAndThree()
    {
        DrumPattern p (4, 4, 1);
        p.set (DrumVoice::rim, 0, 110);
        p.set (DrumVoice::rim, 8, 110);
        return p;
    }

    static float levelDb (const juce::AudioBuffer<float>& b, double rate, double from, double to)
    {
        auto start = (int) (from * rate), len = juce::jmax (1, (int) ((to - from) * rate));
        len = juce::jmin (len, b.getNumSamples() - start);
        return len > 0 ? juce::Decibels::gainToDecibels (b.getMagnitude (0, start, len), -200.0f) : -200.0f;
    }

    static int noteCount (te::Clip* c)
    {
        auto* mc = dynamic_cast<te::MidiClip*> (c);
        return mc != nullptr ? mc->getSequence().getNotes().size() : -1;
    }

    void runTest() override
    {
        constexpr double rate = 48000.0;

        beginTest ("a drum track has the kit first, no input and no delay");
        {
            auto s = newSession();
            s->addTrack ("Guitar");
            auto* t = s->addDrumTrack();
            expect (t != nullptr);
            expectEquals (s->numTracks(), 2);
            expect (s->isDrumTrack (1));
            expect (! s->isDrumTrack (0));
            expect (s->trackInput (1).isEmpty());
            expect (dynamic_cast<DrumKitPlugin*> (t->pluginList[0]) != nullptr);
            expect (s->drumKit (1) != nullptr);
            expectEquals (s->drumKit (1)->getLatencySeconds(), 0.0);
            expect (s->effectsOn (1).isEmpty());
            expectEquals (t->getName(), juce::String ("Drums"));
        }

        beginTest ("effects on a drum track go after the kit");
        {
            auto s = newSession();
            auto* t = s->addDrumTrack();
            auto* fx = s->addEffect (0, "compressor");
            expect (fx != nullptr);
            expect (t->pluginList.indexOf (fx) > t->pluginList.indexOf (s->drumKit (0)));
            auto* first = s->addEffect (0, "eq", 0);
            expect (t->pluginList.indexOf (first) > t->pluginList.indexOf (s->drumKit (0)));
            expectEquals ((int) s->effectsOn (0).size(), 2);
        }

        beginTest ("a pattern clip plays its hits on the beat");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            expect (c != nullptr);
            expect (dynamic_cast<te::MidiClip*> (c) != nullptr);
            expectWithinAbsoluteError (c->getPosition().getLength().inSeconds(), 2.0, 1.0e-6);
            expect (s->drumPattern (*c).has_value() && *s->drumPattern (*c) == rimOnOneAndThree());

            juce::AudioBuffer<float> out;
            expect (s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, rate, out));
            expectGreaterThan (levelDb (out, rate, 0.0, 0.03), -30.0f);
            expectLessThan (levelDb (out, rate, 0.3, 0.95), -70.0f);
            expectGreaterThan (levelDb (out, rate, 1.0, 1.03), -30.0f);
            expectLessThan (levelDb (out, rate, 0.98, 0.995), -70.0f);   // nothing early
        }

        beginTest ("hits follow a tempo change");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            s->setTempo (60.0);
            expectWithinAbsoluteError (c->getPosition().getLength().inSeconds(), 4.0, 1.0e-3);

            juce::AudioBuffer<float> out;
            s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, rate, out);
            expectLessThan (levelDb (out, rate, 0.5, 1.95), -70.0f);
            expectGreaterThan (levelDb (out, rate, 2.0, 2.03), -30.0f);
        }

        beginTest ("pattern edits are undoable");
        {
            auto s = newSession();
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            auto busier = rimOnOneAndThree();
            busier.set (DrumVoice::kick, 4, 100);
            expect (s->setDrumPattern (*c, busier));
            expect (*s->drumPattern (*c) == busier);
            expectEquals (noteCount (c), 3);
            s->undo();
            expect (*s->drumPattern (*c) == rimOnOneAndThree());
            expectEquals (noteCount (c), 2);
        }

        beginTest ("making a pattern clip longer repeats the pattern");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            expect (s->trimClipEnd (*c, te::TimePosition::fromSeconds (6.0)));
            expectWithinAbsoluteError (c->getPosition().getEnd().inSeconds(), 6.0, 1.0e-6);
            expectEquals (noteCount (c), 6);
        }

        beginTest ("a style fills four bars, fitted to the time signature");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->setTimeSignature (3, 4);
            s->addDrumTrack();
            auto* c = s->addDrumStyle (0, "rock", te::TimePosition(), 4);
            expect (c != nullptr);
            expectWithinAbsoluteError (c->getPosition().getLength().inSeconds(), 6.0, 1.0e-6);   // 12 beats
            auto p = s->drumPattern (*c);
            expect (p.has_value() && p->beatsPerBar == 3 && p->bars == 4);
            expectEquals (c->getName(), juce::String ("Rock"));
            expect (s->addDrumStyle (0, "polka", te::TimePosition(), 4) == nullptr);
        }

        beginTest ("the kit and patterns are saved with the song");
        {
            ProjectFolder f;
            {
                auto s = newSession (&f);
                s->addDrumTrack();
                s->setDrumKit (0, "electronic");
                auto p = rimOnOneAndThree();
                p.swing = 0.5f;
                s->addDrumClip (0, p, te::TimePosition::fromSeconds (2.0), "Beat");
                expect (s->save());
            }

            auto s = Session::open (test::engine(), f);
            expect (s->isDrumTrack (0));
            expectEquals (s->drumKit (0)->getKit(), juce::String ("electronic"));
            auto* c = s->track (0)->getClips().getFirst();
            expect (c != nullptr && s->drumPattern (*c).has_value());
            expectEquals (s->drumPattern (*c)->swing, 0.5f);
        }

        beginTest ("exports include the drums and the kit can be swapped and undone");
        {
            auto s = newSession();
            s->addDrumTrack();
            s->addDrumStyle (0, "house", te::TimePosition(), 1);
            auto out = test::tempDir().getChildFile ("drums.wav");
            expect (s->renderTo (out, rate));
            expectGreaterThan (test::readInfo (out).peak, 0.1f);

            expect (s->setDrumKit (0, "studio"));
            expectEquals (s->drumKit (0)->getKit(), juce::String ("studio"));
            s->undo();
            expectEquals (s->drumKit (0)->getKit(), juce::String ("classic"));
            expect (! s->setDrumKit (5, "studio"));
        }

        beginTest ("the next free bar after a pattern whose end is a hair past a bar line");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            // An end a whisker past bar 2, as tempo round trips produce.
            c->setEnd (te::TimePosition::fromSeconds (2.0 + 1.0e-9), true);
            auto at = s->nextFreeBar (0, te::TimePosition::fromSeconds (0.5));
            expect (at >= c->getPosition().getEnd());
            expectWithinAbsoluteError (at.inSeconds(), 2.0, 1.0e-6);
            expectWithinAbsoluteError (s->nextFreeBar (0, te::TimePosition::fromSeconds (5.0)).inSeconds(), 4.0, 1.0e-6);
        }

        beginTest ("dragging a pattern's end writes its notes once, at the end of the drag, as one undo step");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            s->beginGesture ("Trim");
            s->trimClipEnd (*c, te::TimePosition::fromSeconds (3.0));
            s->trimClipEnd (*c, te::TimePosition::fromSeconds (5.0));
            s->trimClipEnd (*c, te::TimePosition::fromSeconds (6.0));
            expectEquals (noteCount (c), 2);   // not rewritten while dragging
            s->endGesture();
            expectEquals (noteCount (c), 6);
            s->undo();
            expectWithinAbsoluteError (c->getPosition().getEnd().inSeconds(), 2.0, 1.0e-6);
            expectEquals (noteCount (c), 2);
        }

        beginTest ("a pattern clip can't be made longer than 64 bars");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            s->trimClipEnd (*c, te::TimePosition::fromSeconds (600.0));
            expectWithinAbsoluteError (c->getPosition().getEnd().inSeconds(), 128.0, 1.0e-6);
        }

        beginTest ("patterns stay on drum tracks and recordings stay off them");
        {
            auto s = newSession();
            s->addDrumTrack();
            s->addTrack ("Guitar");
            auto* c = s->addDrumClip (0, rimOnOneAndThree(), te::TimePosition(), "Beat");
            expect (! s->moveClip (*c, te::TimePosition::fromSeconds (1.0), 1));
            expect (s->track (0)->getClips().contains (c));
            auto* rec = s->importAudio (1, test::writeSineWav (test::tempDir().getChildFile ("g.wav"), 1.0, 220.0, 48000.0), {});
            expect (! s->moveClip (*rec, te::TimePosition(), 0));
            expect (s->moveClip (*c, te::TimePosition::fromSeconds (4.0), 0));
        }

        beginTest ("a duplicated pattern keeps the same humanized feel");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            auto p = rimOnOneAndThree();
            p.humanize = 1.0f;
            auto* c = s->addDrumClip (0, p, te::TimePosition(), "Beat");
            auto* copy = s->duplicateClip (*c);
            expect (copy != nullptr);
            s->setDrumPattern (*copy, p);   // rewrites the copy's notes
            auto& a = dynamic_cast<te::MidiClip*> (c)->getSequence();
            auto& b = dynamic_cast<te::MidiClip*> (copy)->getSequence();
            expectEquals (a.getNotes().size(), b.getNotes().size());
            for (int i = 0; i < a.getNotes().size(); ++i)
                expectWithinAbsoluteError (a.getNotes()[i]->getStartBeat().inBeats(), b.getNotes()[i]->getStartBeat().inBeats(), 1.0e-9);
        }

        beginTest ("adding a style with no drum track is one undo step");
        {
            auto s = newSession();
            auto* c = s->addDrumStyleOnNewTrack ("rock", te::TimePosition(), 4);
            expect (c != nullptr);
            expect (s->isDrumTrack (0));
            s->undo();
            expectEquals (s->numTracks(), 0);
        }

        beginTest ("the closed hat cuts the open hat short");
        {
            auto s = newSession();
            s->setTempo (120.0);
            s->addDrumTrack();
            DrumPattern ringing (4, 4, 1), cut (4, 4, 1);
            ringing.set (DrumVoice::openHat, 0, 120);
            cut.set (DrumVoice::openHat, 0, 120);
            cut.set (DrumVoice::closedHat, 4, 1);   // a near-silent closed hat at beat 2
            juce::AudioBuffer<float> a, b;
            s->addDrumClip (0, ringing, te::TimePosition(), "A");
            s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, rate, a);
            s->undo();
            s->addDrumClip (0, cut, te::TimePosition(), "B");
            s->renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, rate, b);
            expectGreaterThan (levelDb (a, rate, 0.6, 0.7), -60.0f);
            expectLessThan (levelDb (b, rate, 0.6, 0.7), -80.0f);
        }
    }
};

static DrumTrackTests drumTrackTests;
}
