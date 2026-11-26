#include "DrumStyles.h"

namespace ts
{
namespace
{
    using V = DrumVoice;

    int velocityFor (juce::juce_wchar c)
    {
        switch (c)
        {
            case 'X': return 124;
            case 'x': return 100;
            case 'o': return 72;
            case 'g': return 44;
            default:  return 0;
        }
    }

    const DrumLines& linesFor (const DrumBars& bars, DrumSection section)
    {
        return section == DrumSection::groove ? bars.groove : section == DrumSection::variation ? bars.variation : bars.fill;
    }

    /** One written bar: `steps` sixteenths, read into a pattern with the given beat layout. */
    DrumPattern writtenBar (const DrumLines& lines, int beatsPerBar, int stepsPerBeat, int beatUnit)
    {
        DrumPattern p (beatsPerBar, stepsPerBeat, 1, beatUnit);

        for (auto& [voice, text] : lines)
            for (int i = 0; i < juce::jmin (p.numSteps(), text.length()); ++i)
                p.set (voice, i, velocityFor (text[i]));

        return p;
    }

    /** Copies `count` steps from one pattern to another. */
    void copySteps (const DrumPattern& from, int fromStep, DrumPattern& to, int toStep, int count)
    {
        for (int v = 0; v < numDrumVoices; ++v)
            for (int i = 0; i < count; ++i)
                to.set ((DrumVoice) v, toStep + i, from.velocity ((DrumVoice) v, fromStep + i));
    }

    void setFeel (DrumPattern& p, const DrumStyle& s)
    {
        // Compound meters already move in threes; swinging them on top would blur the feel.
        p.swing = p.beatUnit == 8 ? 0.0f : s.swing;
        p.swingEighths = s.swingEighths;
        p.humanize = s.humanize;
    }

    /** x/8 meters other than 3, 6, 9 and 12: groups of two and three eighths (5 = 3+2,
        7 = 2+2+3, ...), kick on the first group, a backbeat on the last, hats on every eighth. */
    DrumPattern groupedEighths (const DrumStyle& s, DrumSection section, int eighths)
    {
        DrumPattern p (eighths, 2, 1, 8);
        std::vector<int> groups;

        for (int left = eighths; left > 0;)
        {
            auto g = left == 3 || left == 5 ? 3 : 2;
            groups.push_back (juce::jmin (g, left));
            left -= groups.back();
        }

        std::reverse (groups.begin(), groups.end());   // the three comes last (2+2+3)
        auto six = writtenBar (linesFor (s.six, DrumSection::groove), 6, 2, 8);
        auto backbeat = six.velocity (V::snare, 6) > 0 ? V::snare : six.velocity (V::rim, 6) > 0 ? V::rim : V::clap;
        auto hat = six.velocity (V::ride, 0) > 0 ? V::ride : V::closedHat;
        int at = 0;

        for (size_t g = 0; g < groups.size(); ++g)
        {
            auto step = at * 2;
            auto last = g + 1 == groups.size();

            if (g == 0) p.set (V::kick, step, 100);
            else if (last) p.set (backbeat, step, 100);
            else p.set (section == DrumSection::variation ? V::kick : backbeat, step, section == DrumSection::variation ? 90 : 72);

            for (int e = 0; e < groups[g]; ++e)
                p.set (hat, (at + e) * 2, e == 0 ? 90 : 70);

            if (section == DrumSection::fill && last)
                for (int e = 0; e < groups[g] * 2; ++e)
                    p.set (e % 2 == 0 ? V::snare : V::lowTom, step + e, 80 + e * 8);

            at += groups[g];
        }

        return p;
    }
}

const std::vector<DrumStyle>& drumStyles()
{
    static const std::vector<DrumStyle> styles = []
    {
        std::vector<DrumStyle> list;
        auto add = [&] (const char* id, const char* name, const char* description, int tempo, float swing, bool eighths, float humanize,
                        DrumBars four, DrumBars three, DrumBars six)
        {
            list.push_back ({ id, name, description, tempo, swing, eighths, humanize, std::move (four), std::move (three), std::move (six) });
        };

        add ("rock", "Rock", "Straight eighths, backbeat on 2 and 4", 110, 0.0f, false, 0.12f,
             { { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.......x.x..x.." }, { V::snare, "....x.......x..o" }, { V::closedHat, "x.x.x.x.x.x.x..." }, { V::openHat, "..............x." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x...xoxo...." }, { V::closedHat, "x.x.x.x........." },
                 { V::highTom, "............xx.." }, { V::midTom, "..............x." }, { V::lowTom, "...............x" } } },
             { { { V::kick, "x.......x..." }, { V::snare, "....x......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x.....x.x..." }, { V::snare, "....x......o" }, { V::closedHat, "x.x.x.x.x..." }, { V::openHat, "..........x." } },
               { { V::kick, "x..........." }, { V::snare, "....x......." }, { V::highTom, "........xx.." }, { V::midTom, "..........x." }, { V::lowTom, "...........x" } } },
             { { { V::kick, "x.........x." }, { V::snare, "......x....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x...x.....x." }, { V::snare, "......x....." }, { V::closedHat, "x.x.x.x.x..." }, { V::openHat, "..........x." } },
               { { V::kick, "x..........." }, { V::snare, "......x....." }, { V::highTom, "......xx...." }, { V::midTom, "........xx.." }, { V::lowTom, "..........xx" } } });

        add ("pop", "Pop", "Bright and simple, made to sit under a vocal", 100, 0.0f, false, 0.1f,
             { { { V::kick, "x......x..x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x......x..x...x." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x......x........" }, { V::snare, "....x.......oxxX" }, { V::closedHat, "x.x.x.x.x.x....." } } },
             { { { V::kick, "x.....x....." }, { V::snare, "....x......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x.....x...x." }, { V::snare, "....x......." }, { V::clap, "....x......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x..........." }, { V::snare, "....x...oxxX" }, { V::closedHat, "x.x.x.x....." } } },
             { { { V::kick, "x.......x..." }, { V::snare, "......x....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x...x...x..." }, { V::snare, "......x....." }, { V::clap, "......x....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x..........." }, { V::snare, "......x.oxxX" }, { V::closedHat, "x.x.x.x....." } } });

        add ("funk", "Funk", "Busy sixteenths with ghost notes", 102, 0.08f, false, 0.15f,
             { { { V::kick, "x.x.......x..x.." }, { V::snare, "....X..g.g..X..g" }, { V::closedHat, "xoxoxoxoxoxoxoxo" } },
               { { V::kick, "x.x....x..x..x.." }, { V::snare, "....X..g.g..X.g." }, { V::closedHat, "xoxoxoxoxoxoxo.o" }, { V::openHat, "..............x." } },
               { { V::kick, "x.x.......x....." }, { V::snare, "....X..g.g..XxXx" }, { V::closedHat, "xoxoxoxoxoxo...." } } },
             { { { V::kick, "x.x.......x." }, { V::snare, "....X..g.g.." }, { V::closedHat, "xoxoxoxoxoxo" } },
               { { V::kick, "x.x....x..x." }, { V::snare, "....X..g..g." }, { V::closedHat, "xoxoxoxoxo.o" }, { V::openHat, "..........x." } },
               { { V::kick, "x.x........." }, { V::snare, "....X..gXxXx" }, { V::closedHat, "xoxoxoxo...." } } },
             { { { V::kick, "x..x......x." }, { V::snare, "......X..g.." }, { V::closedHat, "xoxoxoxoxoxo" } },
               { { V::kick, "x..x...x..x." }, { V::snare, "......X.g..g" }, { V::closedHat, "xoxoxoxoxoxo" } },
               { { V::kick, "x..x........" }, { V::snare, "......X.gXxX" }, { V::closedHat, "xoxoxoxo...." } } });

        add ("hiphop", "Hip-hop", "Boom-bap with a lazy swing", 90, 0.35f, false, 0.2f,
             { { { V::kick, "x......x..x....." }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.x....x..x..x.." }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.xxx.x." } },
               { { V::kick, "x......x..x....." }, { V::snare, "....X.......X.xx" }, { V::clap, "............x.x." }, { V::closedHat, "x.x.x.x.x.x....." } } },
             { { { V::kick, "x.....x..x.." }, { V::snare, "....X......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x.x....x.x.." }, { V::snare, "....X......." }, { V::closedHat, "x.x.x.xxx.x." } },
               { { V::kick, "x.....x....." }, { V::snare, "....X...X.xx" }, { V::clap, "........x.x." }, { V::closedHat, "x.x.x.x....." } } },
             { { { V::kick, "x...x.....x." }, { V::snare, "......X....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x.x.x.....x." }, { V::snare, "......X....." }, { V::closedHat, "x.x.x.xxx.x." } },
               { { V::kick, "x...x......." }, { V::snare, "......X...xx" }, { V::clap, "........x.x." }, { V::closedHat, "x.x.x.x....." } } });

        add ("rnb", "R&B", "Slow and smooth, snare and clap together", 75, 0.25f, false, 0.15f,
             { { { V::kick, "x.....x...x..x.." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "xoxoxoxoxoxoxoxo" } },
               { { V::kick, "x.....x.x.x..x.." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "xoxoxoxoxoxoxxxo" } },
               { { V::kick, "x.....x...x....." }, { V::snare, "....x.......xgxg" }, { V::clap, "....x..........." }, { V::lowTom, "...............x" } } },
             { { { V::kick, "x.....x....." }, { V::snare, "....x......." }, { V::clap, "....x......." }, { V::closedHat, "xoxoxoxoxoxo" } },
               { { V::kick, "x.....x.x.x." }, { V::snare, "....x......." }, { V::clap, "....x......." }, { V::closedHat, "xoxoxoxoxxxo" } },
               { { V::kick, "x.....x....." }, { V::snare, "....x...xgxg" }, { V::clap, "....x......." }, { V::lowTom, "...........x" } } },
             { { { V::kick, "x.....x...x." }, { V::snare, "......x....." }, { V::clap, "......x....." }, { V::closedHat, "xoxoxoxoxoxo" } },
               { { V::kick, "x...x.x...x." }, { V::snare, "......x....." }, { V::clap, "......x....." }, { V::closedHat, "xoxoxoxoxxxo" } },
               { { V::kick, "x..........." }, { V::snare, "......x.xgxg" }, { V::clap, "......x....." }, { V::lowTom, "...........x" } } });

        add ("reggae", "Reggae", "One drop: kick and cross-stick on the third beat", 75, 0.5f, true, 0.12f,
             { { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::closedHat, "x.x.x.x.x.xxx.x." }, { V::openHat, "......x........." } },
               { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::snare, "...........x.xxx" }, { V::closedHat, "x.x.x.x.x......." } } },
             { { { V::kick, "........x..." }, { V::rim, "........x..." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "........x..." }, { V::rim, "........x..." }, { V::closedHat, "x.x.x.x.xxx." }, { V::openHat, "......x....." } },
               { { V::kick, "........x..." }, { V::rim, "........x..." }, { V::snare, ".......x.xxx" }, { V::closedHat, "x.x.x.x....." } } },
             { { { V::kick, "......x....." }, { V::rim, "......x....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "......x....." }, { V::rim, "......x....." }, { V::closedHat, "x.x.x.x.x.x." }, { V::openHat, "....x......." } },
               { { V::kick, "......x....." }, { V::rim, "......x....." }, { V::snare, ".......x.xxx" }, { V::closedHat, "x.x.x.x....." } } });

        add ("ballad", "Ballad", "Soft and open, for slow songs", 70, 0.0f, false, 0.12f,
             { { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.....x.x......." }, { V::snare, "....x.......x..." }, { V::ride, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......o.ox" }, { V::highTom, "............x..." },
                 { V::midTom, ".............x.." }, { V::lowTom, "..............x." } } },
             { { { V::kick, "x..........." }, { V::snare, "....o...o..." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x.....x....." }, { V::snare, "....o...o..." }, { V::ride, "o.o.o.o.o.o." } },
               { { V::kick, "x..........." }, { V::snare, "....o...o.ox" }, { V::midTom, "........x..." }, { V::lowTom, "..........x." } } },
             { { { V::kick, "x.......x..." }, { V::snare, "......o....." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x...x......." }, { V::snare, "......o....." }, { V::ride, "o.o.o.o.o.o." } },
               { { V::kick, "x..........." }, { V::snare, "......o...ox" }, { V::highTom, "........x..." }, { V::midTom, ".........x.." }, { V::lowTom, "..........x." } } });

        add ("shuffle", "Shuffle / Blues", "Swung eighths with a heavy backbeat", 95, 0.9f, true, 0.12f,
             { { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.x.....x.x....." }, { V::snare, "....x.......x..." }, { V::ride, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......x.x." }, { V::closedHat, "x.x.x.x.x.x....." }, { V::lowTom, "..............x." } } },
             { { { V::kick, "x.......x..." }, { V::snare, "....x......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x.x.....x..." }, { V::snare, "....x......." }, { V::ride, "x.x.x.x.x.x." } },
               { { V::kick, "x..........." }, { V::snare, "....x...x.x." }, { V::closedHat, "x.x.x.x....." }, { V::lowTom, "..........x." } } },
             { { { V::kick, "x.....x....." }, { V::snare, "......x....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "x...x.x....." }, { V::snare, "......x....." }, { V::ride, "x.x.x.x.x.x." } },
               { { V::kick, "x..........." }, { V::snare, "......x.x.x." }, { V::closedHat, "x.x.x.x....." }, { V::lowTom, "..........x." } } });

        add ("metal", "Metal", "Double kick under a driving backbeat", 140, 0.0f, false, 0.05f,
             { { { V::kick, "xxxxxxxxxxxxxxxx" }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "xxxxxxxxxxxxxxxx" }, { V::snare, "....X.......X..." }, { V::crash, "x.......x......." }, { V::closedHat, "..x.x.x...x.x.x." } },
               { { V::kick, "xxxxxxxx....xxxx" }, { V::snare, "....X...xxxxXXXX" }, { V::closedHat, "x.x.x.x........." } } },
             { { { V::kick, "xxxxxxxxxxxx" }, { V::snare, "....X......." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "xxxxxxxxxxxx" }, { V::snare, "....X......." }, { V::crash, "x.......x..." }, { V::closedHat, "..x.x.x...x." } },
               { { V::kick, "xxxx....xxxx" }, { V::snare, "....X...XXXX" }, { V::closedHat, "x.x.x.x....." } } },
             { { { V::kick, "xxxxxxxxxxxx" }, { V::snare, "......X....." }, { V::closedHat, "x.x.x.x.x.x." } },
               { { V::kick, "xxxxxxxxxxxx" }, { V::snare, "......X....." }, { V::crash, "x.....x....." }, { V::closedHat, "..x.x...x.x." } },
               { { V::kick, "xxxxxx....xx" }, { V::snare, "......X.XXXX" }, { V::closedHat, "x.x.x......." } } });

        add ("bossa", "Bossa nova", "Gentle Brazilian pulse with a cross-stick clave", 130, 0.0f, false, 0.12f,
             { { { V::kick, "x..xx..xx..xx..x" }, { V::rim, "x..x..x...x..x.." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x..xx..xx..xx..x" }, { V::rim, "..x..x...x..x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x..xx..xx..x...." }, { V::rim, "x..x..x...x....." }, { V::snare, "............xxxx" } } },
             { { { V::kick, "x..xx..xx..x" }, { V::rim, "x..x..x...x." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x..xx..xx..x" }, { V::rim, "..x..x...x.." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x..xx..x...." }, { V::rim, "x..x..x....." }, { V::snare, "........xxxx" } } },
             { { { V::kick, "x..x..x..x.." }, { V::rim, "x...x...x..." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x..x..x..x.." }, { V::rim, "..x...x...x." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x..x..x....." }, { V::rim, "x...x......." }, { V::snare, "........xxxx" } } });

        add ("house", "House", "Four on the floor with off-beat open hats", 124, 0.0f, false, 0.05f,
             { { { V::kick, "x...x...x...x..." }, { V::clap, "....x.......x..." }, { V::openHat, "..x...x...x...x." }, { V::closedHat, "xx..xx..xx..xx.." } },
               { { V::kick, "x...x...x...x..." }, { V::clap, "....x.......x..." }, { V::openHat, "..x...x...x...x." }, { V::closedHat, "xx.xxx.xxx.xxx.x" } },
               { { V::kick, "x...x...x...x..." }, { V::clap, "....x..........." }, { V::snare, "........oooxxxxX" } } },
             { { { V::kick, "x...x...x..." }, { V::clap, "....x......." }, { V::openHat, "..x...x...x." }, { V::closedHat, "xx..xx..xx.." } },
               { { V::kick, "x...x...x..." }, { V::clap, "....x......." }, { V::openHat, "..x...x...x." }, { V::closedHat, "xx.xxx.xxx.x" } },
               { { V::kick, "x...x...x..." }, { V::clap, "....x......." }, { V::snare, "........xxxX" } } },
             { { { V::kick, "x.....x....." }, { V::clap, "......x....." }, { V::openHat, "..x.....x..." }, { V::closedHat, "x...x.x...x." } },
               { { V::kick, "x.....x....." }, { V::clap, "......x....." }, { V::openHat, "..x.....x..." }, { V::closedHat, "x...x.x...x." }, { V::rim, "...x.....x.." } },
               { { V::kick, "x.....x....." }, { V::clap, "......x....." }, { V::snare, "......ooxxxX" } } });

        add ("lofi", "Lo-fi", "Dusty, swung and a little late", 80, 0.5f, false, 0.3f,
             { { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.....x...x...x." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.ooo.o.o.o." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......x.xo" }, { V::closedHat, "o.o.o.o.o.o....." } } },
             { { { V::kick, "x.......x..." }, { V::snare, "....x......." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x.....x...x." }, { V::snare, "....x......." }, { V::closedHat, "o.o.o.ooo.o." } },
               { { V::kick, "x..........." }, { V::snare, "....x...x.xo" }, { V::closedHat, "o.o.o.o....." } } },
             { { { V::kick, "x.......x..." }, { V::snare, "......x....." }, { V::closedHat, "o.o.o.o.o.o." } },
               { { V::kick, "x...x.....x." }, { V::snare, "......x....." }, { V::closedHat, "o.o.o.ooo.o." } },
               { { V::kick, "x..........." }, { V::snare, "......x...xo" }, { V::closedHat, "o.o.o.o....." } } });

        return list;
    }();

    return styles;
}

const DrumStyle* findDrumStyle (const juce::String& id)
{
    for (auto& s : drumStyles())
        if (s.id == id)
            return &s;

    return nullptr;
}

DrumPattern drumSection (const DrumStyle& s, DrumSection section, int beatsPerBar, int beatUnit)
{
    beatsPerBar = juce::jlimit (1, 16, beatsPerBar);
    DrumPattern p;

    if (beatUnit == 8)
    {
        auto six = writtenBar (linesFor (s.six, section), 6, 2, 8);
        auto sixGroove = writtenBar (linesFor (s.six, DrumSection::groove), 6, 2, 8);
        p = DrumPattern (beatsPerBar, 2, 1, 8);

        switch (beatsPerBar)
        {
            case 6:  p = six; break;
            case 3:  copySteps (six, section == DrumSection::fill ? 6 : 0, p, 0, 6); break;
            case 12: copySteps (sixGroove, 0, p, 0, 12);   // feel in two halves: the section lands in the second
                     copySteps (six, 0, p, 12, 12); break;
            case 9:  copySteps (section == DrumSection::fill ? sixGroove : six, 0, p, 0, 6);
                     copySteps (section == DrumSection::fill ? six : sixGroove, section == DrumSection::fill ? 6 : 0, p, 6, 6);
                     copySteps (six, 6, p, 12, 6); break;
            default: p = groupedEighths (s, section, beatsPerBar); break;
        }
    }
    else
    {
        auto four = writtenBar (linesFor (s.four, section), 4, 4, 4);
        auto three = writtenBar (linesFor (s.three, section), 3, 4, 4);
        auto threeGroove = writtenBar (linesFor (s.three, DrumSection::groove), 3, 4, 4);
        p = DrumPattern (beatsPerBar, 4, 1, 4);

        if (beatsPerBar == 4)      p = four;
        else if (beatsPerBar == 3) p = three;
        else if (beatsPerBar < 3)  copySteps (four, section == DrumSection::fill ? 16 - beatsPerBar * 4 : 0, p, 0, beatsPerBar * 4);
        else
        {
            // 5/4 and longer: a 4/4 bar plus beats of the 3/4 groove (a fill keeps its own ending).
            auto extra = beatsPerBar - 4;
            auto fourGroove = writtenBar (linesFor (s.four, DrumSection::groove), 4, 4, 4);
            copySteps (section == DrumSection::fill ? fourGroove : four, 0, p, 0, 16);
            for (int b = 0; b < extra; ++b)
                copySteps (threeGroove, (b % 3) * 4, p, 16 + b * 4, 4);
            if (section == DrumSection::fill)
                copySteps (four, 0, p, (beatsPerBar - 4) * 4, 16);
        }
    }

    setFeel (p, s);
    return p;
}

DrumPattern drumPhrase (const DrumStyle& s, int bars, int beatsPerBar, int beatUnit)
{
    bars = juce::jlimit (1, 64, bars);
    auto groove = drumSection (s, DrumSection::groove, beatsPerBar, beatUnit);

    if (bars == 1)
        return groove;

    auto variation = drumSection (s, DrumSection::variation, beatsPerBar, beatUnit);
    auto fill = drumSection (s, DrumSection::fill, beatsPerBar, beatUnit);
    auto p = groove.withBars (bars);
    auto stepsPerBar = groove.numSteps();

    for (int bar = 0; bar < bars; ++bar)
    {
        auto& source = bar == bars - 1 ? fill : bar % 4 == 2 ? variation : groove;
        copySteps (source, 0, p, bar * stepsPerBar, stepsPerBar);
    }

    return p;
}

juce::String drumSectionName (DrumSection s)
{
    return s == DrumSection::groove ? "groove" : s == DrumSection::variation ? "variation" : "fill";
}
}
