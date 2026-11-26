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
            auto groove = drumSection (s, DrumSection::groove, 4);
            auto variation = drumSection (s, DrumSection::variation, 4);
            auto fill = drumSection (s, DrumSection::fill, 4);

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
            auto shuffle = drumSection (*findDrumStyle ("shuffle"), DrumSection::groove, 4);
            expect (shuffle.swingEighths && shuffle.swing > 0.5f);
            expectEquals (drumSection (*findDrumStyle ("rock"), DrumSection::groove, 4).swing, 0.0f);
            expect (drumSection (*findDrumStyle ("lofi"), DrumSection::groove, 4).swing > 0.0f);
        }

        beginTest ("other time signatures: 3/4 bars have three beats, 6/8-style 6 beats repeat the start");
        {
            auto rock = *findDrumStyle ("rock");
            auto three = drumSection (rock, DrumSection::groove, 3);
            auto four = drumSection (rock, DrumSection::groove, 4);
            expectEquals (three.numSteps(), 12);
            for (int s = 0; s < 12; ++s)
                expectEquals (three.velocity (DrumVoice::kick, s), four.velocity (DrumVoice::kick, s));

            auto six = drumSection (rock, DrumSection::groove, 6);
            expectEquals (six.numSteps(), 24);
            expectEquals (six.velocity (DrumVoice::kick, 16), four.velocity (DrumVoice::kick, 0));

            // A 3/4 fill keeps the fill's ending.
            auto fill4 = drumSection (rock, DrumSection::fill, 4), fill3 = drumSection (rock, DrumSection::fill, 3);
            for (int s = 0; s < 12; ++s)
                expectEquals (fill3.velocity (DrumVoice::snare, s), fill4.velocity (DrumVoice::snare, s + 4));
        }

        beginTest ("a phrase is groove, groove, variation, fill");
        {
            auto& funk = *findDrumStyle ("funk");
            auto phrase = drumPhrase (funk, 4, 4);
            expectEquals (phrase.bars, 4);
            auto groove = drumSection (funk, DrumSection::groove, 4), variation = drumSection (funk, DrumSection::variation, 4),
                 fill = drumSection (funk, DrumSection::fill, 4);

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
            expectEquals (drumPhrase (funk, 1, 4).bars, 1);
            expect (drumPhrase (funk, 1, 4) == fill || drumPhrase (funk, 1, 4) == groove);
        }
    }
};

static DrumStyleTests drumStyleTests;
}
