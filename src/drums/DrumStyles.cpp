#include "DrumStyles.h"

namespace ts
{
namespace
{
    using V = DrumVoice;

    DrumStyle style (const char* id, const char* name, const char* description, int tempo, float swing, bool eighths, float humanize,
                     std::map<DrumVoice, juce::String> groove, std::map<DrumVoice, juce::String> variation, std::map<DrumVoice, juce::String> fill)
    {
        return { id, name, description, tempo, swing, eighths, humanize, std::move (groove), std::move (variation), std::move (fill) };
    }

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

    /** The 4/4 bar for a section. */
    DrumPattern baseBar (const DrumStyle& s, DrumSection section)
    {
        auto& lines = section == DrumSection::groove ? s.groove : section == DrumSection::variation ? s.variation : s.fill;
        DrumPattern p (4, 4, 1);

        for (auto& [voice, text] : lines)
            for (int i = 0; i < juce::jmin (16, text.length()); ++i)
                p.set (voice, i, velocityFor (text[i]));

        return p;
    }
}

const std::vector<DrumStyle>& drumStyles()
{
    static const std::vector<DrumStyle> styles {
        style ("rock", "Rock", "Straight eighths, backbeat on 2 and 4", 110, 0.0f, false, 0.12f,
               { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.......x.x..x.." }, { V::snare, "....x.......x..o" }, { V::closedHat, "x.x.x.x.x.x.x..." }, { V::openHat, "..............x." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x...xoxo...." }, { V::closedHat, "x.x.x.x........." },
                 { V::highTom, "............xx.." }, { V::midTom, "..............x." }, { V::lowTom, "...............x" } }),

        style ("pop", "Pop", "Bright and simple, made to sit under a vocal", 100, 0.0f, false, 0.1f,
               { { V::kick, "x......x..x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x......x..x...x." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x......x........" }, { V::snare, "....x.......oxxX" }, { V::closedHat, "x.x.x.x.x.x....." } }),

        style ("funk", "Funk", "Busy sixteenths with ghost notes", 102, 0.08f, false, 0.15f,
               { { V::kick, "x.x.......x..x.." }, { V::snare, "....X..g.g..X..g" }, { V::closedHat, "xoxoxoxoxoxoxoxo" } },
               { { V::kick, "x.x....x..x..x.." }, { V::snare, "....X..g.g..X.g." }, { V::closedHat, "xoxoxoxoxoxoxo.o" }, { V::openHat, "..............x." } },
               { { V::kick, "x.x.......x....." }, { V::snare, "....X..g.g..XxXx" }, { V::closedHat, "xoxoxoxoxoxo...." } }),

        style ("hiphop", "Hip-hop", "Boom-bap with a lazy swing", 90, 0.35f, false, 0.2f,
               { { V::kick, "x......x..x....." }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.x....x..x..x.." }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.xxx.x." } },
               { { V::kick, "x......x..x....." }, { V::snare, "....X.......X.xx" }, { V::clap, "............x.x." }, { V::closedHat, "x.x.x.x.x.x....." } }),

        style ("rnb", "R&B", "Slow and smooth, snare and clap together", 75, 0.25f, false, 0.15f,
               { { V::kick, "x.....x...x..x.." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "xoxoxoxoxoxoxoxo" } },
               { { V::kick, "x.....x.x.x..x.." }, { V::snare, "....x.......x..." }, { V::clap, "....x.......x..." }, { V::closedHat, "xoxoxoxoxoxoxxxo" } },
               { { V::kick, "x.....x...x....." }, { V::snare, "....x.......xgxg" }, { V::clap, "....x..........." }, { V::lowTom, "...............x" } }),

        style ("reggae", "Reggae", "One drop: kick and cross-stick on beat 3", 75, 0.5f, true, 0.12f,
               { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::closedHat, "x.x.x.x.x.xxx.x." }, { V::openHat, "......x........." } },
               { { V::kick, "........x......." }, { V::rim, "........x......." }, { V::snare, "...........x.xxx" }, { V::closedHat, "x.x.x.x.x......." } }),

        style ("ballad", "Ballad", "Soft and open, for slow songs", 70, 0.0f, false, 0.12f,
               { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.....x.x......." }, { V::snare, "....x.......x..." }, { V::ride, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......o.ox" }, { V::highTom, "............x..." },
                 { V::midTom, ".............x.." }, { V::lowTom, "..............x." } }),

        style ("shuffle", "Shuffle / Blues", "Swung eighths with a heavy backbeat", 95, 0.9f, true, 0.12f,
               { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.x.....x.x....." }, { V::snare, "....x.......x..." }, { V::ride, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......x.x." }, { V::closedHat, "x.x.x.x.x.x....." }, { V::lowTom, "..............x." } }),

        style ("metal", "Metal", "Double kick under a driving backbeat", 140, 0.0f, false, 0.05f,
               { { V::kick, "xxxxxxxxxxxxxxxx" }, { V::snare, "....X.......X..." }, { V::closedHat, "x.x.x.x.x.x.x.x." } },
               { { V::kick, "xxxxxxxxxxxxxxxx" }, { V::snare, "....X.......X..." }, { V::crash, "x.......x......." }, { V::closedHat, "..x.x.x...x.x.x." } },
               { { V::kick, "xxxxxxxx....xxxx" }, { V::snare, "....X...xxxxXXXX" }, { V::closedHat, "x.x.x.x........." } }),

        style ("bossa", "Bossa nova", "Gentle Brazilian pulse with a cross-stick clave", 130, 0.0f, false, 0.12f,
               { { V::kick, "x..xx..xx..xx..x" }, { V::rim, "x..x..x...x..x.." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x..xx..xx..xx..x" }, { V::rim, "..x..x...x..x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x..xx..xx..x...." }, { V::rim, "x..x..x...x....." }, { V::snare, "............xxxx" } }),

        style ("house", "House", "Four on the floor with off-beat open hats", 124, 0.0f, false, 0.05f,
               { { V::kick, "x...x...x...x..." }, { V::clap, "....x.......x..." }, { V::openHat, "..x...x...x...x." }, { V::closedHat, "xx..xx..xx..xx.." } },
               { { V::kick, "x...x...x...x..." }, { V::clap, "....x.......x..." }, { V::openHat, "..x...x...x...x." }, { V::closedHat, "xx.xxx.xxx.xxx.x" } },
               { { V::kick, "x...x...x...x..." }, { V::clap, "....x..........." }, { V::snare, "........oooxxxxX" } }),

        style ("lofi", "Lo-fi", "Dusty, swung and a little late", 80, 0.5f, false, 0.3f,
               { { V::kick, "x.......x.x....." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.o.o.o.o.o." } },
               { { V::kick, "x.....x...x...x." }, { V::snare, "....x.......x..." }, { V::closedHat, "o.o.o.ooo.o.o.o." } },
               { { V::kick, "x.......x......." }, { V::snare, "....x.......x.xo" }, { V::closedHat, "o.o.o.o.o.o....." } }),
    };

    return styles;
}

const DrumStyle* findDrumStyle (const juce::String& id)
{
    for (auto& s : drumStyles())
        if (s.id == id)
            return &s;

    return nullptr;
}

DrumPattern drumSection (const DrumStyle& s, DrumSection section, int beatsPerBar)
{
    beatsPerBar = juce::jlimit (1, 16, beatsPerBar);
    auto base = baseBar (s, section);
    auto groove = baseBar (s, DrumSection::groove);
    DrumPattern p (beatsPerBar, 4, 1);
    p.swing = s.swing;
    p.swingEighths = s.swingEighths;
    p.humanize = s.humanize;

    for (int beat = 0; beat < beatsPerBar; ++beat)
    {
        // Which 4/4 beat feeds this one, and from which bar.
        const DrumPattern* source = &base;
        int from = beat % 4;

        if (section == DrumSection::fill)
        {
            auto shifted = beat - (beatsPerBar - 4);   // a fill keeps its last beats
            if (shifted >= 0) from = shifted;
            else              source = &groove;
        }

        for (int v = 0; v < numDrumVoices; ++v)
            for (int i = 0; i < 4; ++i)
                p.set ((DrumVoice) v, beat * 4 + i, source->velocity ((DrumVoice) v, from * 4 + i));
    }

    return p;
}

DrumPattern drumPhrase (const DrumStyle& s, int bars, int beatsPerBar)
{
    bars = juce::jlimit (1, 64, bars);
    auto groove = drumSection (s, DrumSection::groove, beatsPerBar);

    if (bars == 1)
        return groove;

    auto variation = drumSection (s, DrumSection::variation, beatsPerBar);
    auto fill = drumSection (s, DrumSection::fill, beatsPerBar);
    auto p = groove.withBars (bars);
    auto stepsPerBar = groove.numSteps();

    for (int bar = 0; bar < bars; ++bar)
    {
        auto& source = bar == bars - 1 ? fill : bar % 4 == 2 ? variation : groove;

        for (int v = 0; v < numDrumVoices; ++v)
            for (int st = 0; st < stepsPerBar; ++st)
                p.set ((DrumVoice) v, bar * stepsPerBar + st, source.velocity ((DrumVoice) v, st));
    }

    return p;
}

juce::String drumSectionName (DrumSection s)
{
    return s == DrumSection::groove ? "groove" : s == DrumSection::variation ? "variation" : "fill";
}
}
