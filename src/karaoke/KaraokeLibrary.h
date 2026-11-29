#pragma once

#include <JuceHeader.h>

namespace ts
{
/** A song prepared for karaoke (vocals taken out), kept so it never has to be processed again. */
struct LibrarySong
{
    juce::File folder;
    juce::String title;
    double seconds = 0.0;
    bool hasLyrics = false;
    juce::Time lastSung;
};

/** Every finished karaoke song in `dir`, most recently sung first. */
std::vector<LibrarySong> karaokeLibrary (const juce::File& dir);

/** The songs whose title contains `search` (any case); all of them when it's empty. */
std::vector<LibrarySong> filterLibrary (const std::vector<LibrarySong>&, const juce::String& search);

/** "today", "yesterday", "4 days ago"... */
juce::String whenText (juce::Time, juce::Time now);
}
