#include "TestHelpers.h"
#include "drums/DrumPattern.h"

namespace ts
{
struct DrumPatternTests : juce::UnitTest
{
    DrumPatternTests() : juce::UnitTest ("DrumPattern", "Tracksmith") {}

    static DrumPattern fourOnTheFloor()
    {
        DrumPattern p (4, 4, 1);
        for (int beat = 0; beat < 4; ++beat)
            p.set (DrumVoice::kick, beat * 4, 100);
        p.set (DrumVoice::closedHat, 2, 80);   // an off-beat sixteenth... the "and" of beat 1 is step 2
        p.set (DrumVoice::closedHat, 1, 60);   // second sixteenth
        return p;
    }

    std::vector<DrumNote> notesFor (const std::vector<DrumNote>& all, DrumVoice v)
    {
        std::vector<DrumNote> out;
        for (auto& n : all) if (n.voice == v) out.push_back (n);
        return out;
    }

    void runTest() override
    {
        beginTest ("voices map to General MIDI drum notes and back");
        expectEquals (drumNoteFor (DrumVoice::kick), 36);
        expectEquals (drumNoteFor (DrumVoice::snare), 38);
        expectEquals (drumNoteFor (DrumVoice::closedHat), 42);
        expectEquals (drumNoteFor (DrumVoice::openHat), 46);
        expectEquals (drumNoteFor (DrumVoice::crash), 49);
        expect (drumVoiceForNote (51) == DrumVoice::ride);
        expect (! drumVoiceForNote (60).has_value());
        expectEquals (numDrumVoices, 11);

        beginTest ("a pattern's size follows bars, beats and steps");
        {
            DrumPattern p (3, 8, 2);
            expectEquals (p.numSteps(), 48);
            expectWithinAbsoluteError (p.lengthBeats(), 6.0, 1e-9);
            expect (p.isEmpty());
            p.set (DrumVoice::snare, 47, 127);
            expectEquals (p.velocity (DrumVoice::snare, 47), 127);
            expect (! p.isEmpty());
            p.set (DrumVoice::snare, 48, 100);   // out of range: ignored
            expectEquals (p.velocity (DrumVoice::snare, 48), 0);
        }

        beginTest ("notes land on their steps without swing or humanize");
        {
            auto notes = fourOnTheFloor().notes (4.0);
            auto kicks = notesFor (notes, DrumVoice::kick);
            expectEquals ((int) kicks.size(), 4);
            for (int i = 0; i < 4; ++i)
                expectWithinAbsoluteError (kicks[(size_t) i].beat, (double) i, 1e-9);
            expectEquals (kicks[0].velocity, 100);
        }

        beginTest ("the pattern repeats to cover the length asked for");
        {
            auto kicks = notesFor (fourOnTheFloor().notes (10.0), DrumVoice::kick);
            expectEquals ((int) kicks.size(), 10);   // beats 0..9
            expectWithinAbsoluteError (kicks.back().beat, 9.0, 1e-9);
        }

        beginTest ("sixteenth swing delays only the second sixteenth of each pair, by a twelfth of a beat at full swing");
        {
            auto p = fourOnTheFloor();
            p.swing = 1.0f;
            auto hats = notesFor (p.notes (1.0), DrumVoice::closedHat);
            expectEquals ((int) hats.size(), 2);
            expectWithinAbsoluteError (hats[0].beat, 0.25 + 1.0 / 12.0, 1e-9);   // step 1
            expectWithinAbsoluteError (hats[1].beat, 0.5, 1e-9);                 // step 2 is on the eighth: unchanged
            expectWithinAbsoluteError (notesFor (p.notes (1.0), DrumVoice::kick)[0].beat, 0.0, 1e-9);
        }

        beginTest ("eighth swing moves the off-beat eighth to the triplet position");
        {
            auto p = fourOnTheFloor();
            p.swing = 1.0f;
            p.swingEighths = true;
            auto hats = notesFor (p.notes (1.0), DrumVoice::closedHat);
            expectWithinAbsoluteError (hats[1].beat, 2.0 / 3.0, 1e-9);          // the "and"
            expect (hats[0].beat > 0.25 && hats[0].beat < 2.0 / 3.0);           // the sixteenth between is stretched
        }

        beginTest ("humanize is small, repeatable and never moves a note before the clip");
        {
            auto p = fourOnTheFloor();
            p.humanize = 1.0f;
            auto a = p.notes (8.0, 7), b = p.notes (8.0, 7);
            expectEquals ((int) a.size(), (int) b.size());
            bool anyMoved = false;

            for (size_t i = 0; i < a.size(); ++i)
            {
                expectWithinAbsoluteError (a[i].beat, b[i].beat, 1e-12);
                expectEquals (a[i].velocity, b[i].velocity);
                expect (a[i].beat >= 0.0);
                expect (a[i].velocity >= 1 && a[i].velocity <= 127);
                auto grid = std::round (a[i].beat * 4.0) / 4.0;
                expect (std::abs (a[i].beat - grid) <= 0.02 + 1e-9);
                anyMoved = anyMoved || std::abs (a[i].beat - grid) > 1e-6;
            }

            expect (anyMoved);
        }

        beginTest ("text round trip keeps everything");
        {
            auto p = fourOnTheFloor();
            p.swing = 0.4f;
            p.swingEighths = true;
            p.humanize = 0.25f;
            p.set (DrumVoice::ride, 15, 127);
            auto back = DrumPattern::fromString (p.toString());
            expect (back.has_value());
            expect (back.has_value() && *back == p);
            expect (! DrumPattern::fromString ("nonsense").has_value());
            expect (! DrumPattern::fromString ({}).has_value());
            auto nan = DrumPattern::fromString (p.toString().replace ("drums1 4 4 1 0.4000", "drums1 4 4 1 nan"));
            expect (! nan.has_value() || (std::isfinite (nan->swing) && nan->swing >= 0.0f && nan->swing <= 1.0f));
        }

        beginTest ("in 6/8 a beat is an eighth note: sixteenth steps, swing within each eighth");
        {
            DrumPattern p (6, 2, 1, 8);
            expectEquals (p.beatUnit, 8);
            expectEquals (p.numSteps(), 12);
            expectWithinAbsoluteError (p.lengthBeats(), 6.0, 1e-9);
            p.set (DrumVoice::closedHat, 1, 100);   // the second sixteenth of the first eighth
            p.set (DrumVoice::kick, 2, 100);        // the second eighth
            p.swing = 1.0f;
            auto hats = notesFor (p.notes (6.0), DrumVoice::closedHat);
            expectWithinAbsoluteError (hats[0].beat, 0.5 + 1.0 / 6.0, 1e-9);
            expectWithinAbsoluteError (notesFor (p.notes (6.0), DrumVoice::kick)[0].beat, 1.0, 1e-9);

            auto back = DrumPattern::fromString (p.toString());
            expect (back.has_value() && *back == p);
            auto current = fourOnTheFloor().toString();
            auto old = DrumPattern::fromString ("drums1 4 4 1 0 0 0|" + current.fromFirstOccurrenceOf ("|", false, false));
            expect (old.has_value() && old->beatUnit == 4, "patterns saved before 6/8 support still load");
        }

        beginTest ("changing steps per beat keeps hits in place");
        {
            auto p = fourOnTheFloor();
            auto fine = p.withStepsPerBeat (8);
            expectEquals (fine.numSteps(), 32);
            expectEquals (fine.velocity (DrumVoice::kick, 8), 100);
            expectEquals (fine.velocity (DrumVoice::closedHat, 2), 60);
            auto back = fine.withStepsPerBeat (4);
            expect (back == p);
        }

        beginTest ("changing bars repeats or cuts the pattern");
        {
            auto p = fourOnTheFloor().withBars (2);
            expectEquals (p.numSteps(), 32);
            expectEquals (p.velocity (DrumVoice::kick, 16), 100);
            expectEquals (p.withBars (1).numSteps(), 16);
        }
    }
};

static DrumPatternTests drumPatternTests;
}
