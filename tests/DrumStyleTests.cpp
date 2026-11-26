#include "TestHelpers.h"
#include "drums/DrumStyles.h"

namespace ts
{
struct DrumStyleTests : juce::UnitTest
{
    DrumStyleTests() : juce::UnitTest ("DrumStyles", "Tracksmith") {}

    static int hits (const DrumPattern& p, DrumVoice v)
    {
        int n = 0;
        for (int s = 0; s < p.numSteps(); ++s) n += p.velocity (v, s) > 0 ? 1 : 0;
        return n;
    }

    static int hitsInLastBeat (const DrumPattern& p, std::initializer_list<DrumVoice> voices)
    {
        int n = 0;
        for (auto v : voices)
            for (int s = p.numSteps() - p.stepsPerBeat; s < p.numSteps(); ++s)
                n += p.velocity (v, s) > 0 ? 1 : 0;
        return n;
    }

    void runTest() override
    {
        beginTest ("the twelve styles from the design, each with a name and a tempo");
        {
            juce::StringArray want { "rock", "pop", "funk", "hiphop", "rnb", "reggae", "ballad", "shuffle", "metal", "bossa", "house", "lofi" };
            auto& styles = drumStyles();
            expectEquals ((int) styles.size(), 12);

            for (auto& id : want)
            {
                auto* s = findDrumStyle (id);
                expect (s != nullptr, id);

                if (s != nullptr)
                {
                    expect (s->name.isNotEmpty());
                    expect (s->description.isNotEmpty());
                    expect (s->tempo >= 60 && s->tempo <= 180);
                }
            }

            expect (findDrumStyle ("polka") == nullptr);
        }

        beginTest ("every style has a groove, a different variation and a fill that ends busy");
        for (auto& s : drumStyles())
        {
            auto groove = drumSection (s, DrumSection::groove, 4, 4);
            auto variation = drumSection (s, DrumSection::variation, 4, 4);
            auto fill = drumSection (s, DrumSection::fill, 4, 4);

            expectEquals (groove.numSteps(), 16, s.id);
            expect (! groove.isEmpty(), s.id);
            expect (! (variation == groove), s.id + " variation differs");
            expect (hits (groove, DrumVoice::kick) > 0, s.id + " has a kick");
            expectGreaterThan (hitsInLastBeat (fill, { DrumVoice::snare, DrumVoice::lowTom, DrumVoice::midTom, DrumVoice::highTom, DrumVoice::kick }),
                               hitsInLastBeat (groove, { DrumVoice::snare, DrumVoice::lowTom, DrumVoice::midTom, DrumVoice::highTom, DrumVoice::kick }),
                               s.id + " fill is busier at the end");
        }

        beginTest ("swing comes with the style: shuffle swings eighths, rock is straight");
        {
            auto shuffle = drumSection (*findDrumStyle ("shuffle"), DrumSection::groove, 4, 4);
            expect (shuffle.swingEighths && shuffle.swing > 0.5f);
            expectEquals (drumSection (*findDrumStyle ("rock"), DrumSection::groove, 4, 4).swing, 0.0f);
            expect (drumSection (*findDrumStyle ("lofi"), DrumSection::groove, 4, 4).swing > 0.0f);
        }

        beginTest ("3/4 has its own grooves: three beats, kick on one, a backbeat on two");
        for (auto& style : drumStyles())
        {
            auto g = drumSection (style, DrumSection::groove, 3, 4);
            expectEquals (g.numSteps(), 12, style.id);
            expectEquals (g.beatUnit, 4);
            auto backbeat = [&] (int step) { return g.velocity (DrumVoice::snare, step) + g.velocity (DrumVoice::rim, step) + g.velocity (DrumVoice::clap, step) > 0; };
            if (style.id != "reggae" && style.id != "bossa")   // one drop and clave have no backbeat
            {
                expect (g.velocity (DrumVoice::kick, 0) > 0, style.id + " kick on one");
                expect (backbeat (4) || backbeat (8), style.id + " backbeat");
            }
            expect (! (drumSection (style, DrumSection::variation, 3, 4) == g), style.id);
        }

        beginTest ("rock in 3/4 is not just the first three beats of 4/4");
        {
            auto& rock = *findDrumStyle ("rock");
            auto three = drumSection (rock, DrumSection::groove, 3, 4), four = drumSection (rock, DrumSection::groove, 4, 4);
            bool differs = false;
            for (int v = 0; v < numDrumVoices; ++v)
                for (int st = 0; st < 12; ++st)
                    differs = differs || three.velocity ((DrumVoice) v, st) != four.velocity ((DrumVoice) v, st);
            expect (differs);
        }

        beginTest ("6/8 has its own grooves in eighth-note beats, felt in two, never swung");
        for (auto& style : drumStyles())
        {
            auto g = drumSection (style, DrumSection::groove, 6, 8);
            expectEquals (g.beatUnit, 8, style.id);
            expectEquals (g.stepsPerBeat, 2, style.id);
            expectEquals (g.numSteps(), 12, style.id);
            expectEquals (g.swing, 0.0f, style.id);
            expect (g.velocity (DrumVoice::kick, 0) + g.velocity (DrumVoice::kick, 6) > 0, style.id + " kick on a main beat");
        }

        beginTest ("12/8 is two bars of 6/8, 9/8 and 3/8 are built from it, odd meters from twos and threes");
        {
            auto& rock = *findDrumStyle ("rock");
            auto six = drumSection (rock, DrumSection::groove, 6, 8);
            auto twelve = drumSection (rock, DrumSection::groove, 12, 8);
            expectEquals (twelve.numSteps(), 24);
            for (int st = 0; st < 12; ++st)
                expectEquals (twelve.velocity (DrumVoice::kick, st + 12), six.velocity (DrumVoice::kick, st));
            expectEquals (drumSection (rock, DrumSection::groove, 9, 8).numSteps(), 18);
            expectEquals (drumSection (rock, DrumSection::groove, 3, 8).numSteps(), 6);
            auto seven = drumSection (rock, DrumSection::groove, 7, 8);
            expectEquals (seven.numSteps(), 14);
            expect (seven.velocity (DrumVoice::kick, 0) > 0);
            expect (! drumSection (rock, DrumSection::fill, 5, 8).isEmpty());
        }

        beginTest ("2/4 keeps the start of the groove and the end of the fill");
        {
            auto& rock = *findDrumStyle ("rock");
            auto two = drumSection (rock, DrumSection::groove, 2, 4), four = drumSection (rock, DrumSection::groove, 4, 4);
            for (int st = 0; st < 8; ++st)
                expectEquals (two.velocity (DrumVoice::snare, st), four.velocity (DrumVoice::snare, st));
            auto fill2 = drumSection (rock, DrumSection::fill, 2, 4), fill4 = drumSection (rock, DrumSection::fill, 4, 4);
            for (int st = 0; st < 8; ++st)
                expectEquals (fill2.velocity (DrumVoice::highTom, st), fill4.velocity (DrumVoice::highTom, st + 8));
        }

        beginTest ("a phrase is groove, groove, variation, fill");
        {
            auto& funk = *findDrumStyle ("funk");
            auto phrase = drumPhrase (funk, 4, 4, 4);
            expectEquals (phrase.bars, 4);
            auto groove = drumSection (funk, DrumSection::groove, 4, 4), variation = drumSection (funk, DrumSection::variation, 4, 4),
                 fill = drumSection (funk, DrumSection::fill, 4, 4);

            auto barEquals = [&] (int bar, const DrumPattern& want)
            {
                for (int v = 0; v < numDrumVoices; ++v)
                    for (int s = 0; s < 16; ++s)
                        if (phrase.velocity ((DrumVoice) v, bar * 16 + s) != want.velocity ((DrumVoice) v, s))
                            return false;
                return true;
            };

            expect (barEquals (0, groove));
            expect (barEquals (1, groove));
            expect (barEquals (2, variation));
            expect (barEquals (3, fill));
            expectEquals (drumPhrase (funk, 1, 4, 4).bars, 1);
            expect (drumPhrase (funk, 1, 4, 4) == fill || drumPhrase (funk, 1, 4, 4) == groove);
        }
    }
};

static DrumStyleTests drumStyleTests;
}
