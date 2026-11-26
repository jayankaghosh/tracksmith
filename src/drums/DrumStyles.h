#pragma once

#include "DrumPattern.h"

namespace ts
{
enum class DrumSection { groove, variation, fill };

/** Step strings for one bar per voice: X accent, x normal, o soft, g ghost, . rest. */
using DrumLines = std::map<DrumVoice, juce::String>;

/** A groove, variation and fill for one meter. */
struct DrumBars
{
    DrumLines groove, variation, fill;
};

/** A ready-made style with bars written for 4/4 and 3/4 (16 and 12 sixteenths) and 6/8 (12
    sixteenths: six eighths), plus its feel. */
struct DrumStyle
{
    juce::String id, name, description;
    int tempo = 100;
    float swing = 0.0f;
    bool swingEighths = false;
    float humanize = 0.15f;
    DrumBars four, three, six;
};

const std::vector<DrumStyle>& drumStyles();
const DrumStyle* findDrumStyle (const juce::String& id);

/** One bar of a section for a time signature (beats per bar over beat unit 4 or 8).
    4/4, 3/4 and 6/8 are written out; 2/4 keeps the start of the groove (and the end of a fill);
    5/4 and longer add beats from the 3/4 bar; 12/8, 9/8 and 3/8 are built from 6/8; other x/8
    meters are made from groups of two and three eighths. */
DrumPattern drumSection (const DrumStyle&, DrumSection, int beatsPerBar, int beatUnit = 4);

/** Several bars ready to play: groove, groove, variation, fill (repeating every four bars, the
    last bar always a fill). One bar is just the groove. */
DrumPattern drumPhrase (const DrumStyle&, int bars, int beatsPerBar, int beatUnit = 4);

juce::String drumSectionName (DrumSection);
}
