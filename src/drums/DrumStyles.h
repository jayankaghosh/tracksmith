#pragma once

#include "DrumPattern.h"

namespace ts
{
enum class DrumSection { groove, variation, fill };

/** A ready-made style: one bar of 4/4 each for groove, variation and fill, written as step strings
    (16 sixteenths per voice: X accent, x normal, o soft, g ghost, . rest), plus its feel. */
struct DrumStyle
{
    juce::String id, name, description;
    int tempo = 100;
    float swing = 0.0f;
    bool swingEighths = false;
    float humanize = 0.15f;
    std::map<DrumVoice, juce::String> groove, variation, fill;
};

const std::vector<DrumStyle>& drumStyles();
const DrumStyle* findDrumStyle (const juce::String& id);

/** One bar of a section, fitted to the song's beats per bar: shorter bars keep the start (a fill
    keeps its ending), longer bars repeat the groove. */
DrumPattern drumSection (const DrumStyle&, DrumSection, int beatsPerBar);

/** Several bars ready to play: groove, groove, variation, fill (repeating every four bars, the
    last bar always a fill). One bar is just the groove. */
DrumPattern drumPhrase (const DrumStyle&, int bars, int beatsPerBar);

juce::String drumSectionName (DrumSection);
}
