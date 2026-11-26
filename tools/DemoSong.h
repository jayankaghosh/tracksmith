#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Builds "Late Night Demo.tracksmith" inside parentDir (replacing any earlier one): five tracks of
    synthesised drums, bass, guitar, vocal and harmony with markers and a loop, so interface
    snapshots show real waveforms. Returns the song folder, or an empty File on failure. */
juce::File buildDemoSong (tracktion::Engine&, const juce::File& parentDir);
}
