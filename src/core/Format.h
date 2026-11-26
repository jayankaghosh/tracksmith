#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** "5.3 ms", or "-" when the sample rate is unknown. */
juce::String formatLatency (int samples, double sampleRate);

/** "bar.beat.tick" with 960 ticks per beat, bars and beats counted from 1. */
juce::String formatBarsBeats (te::TimePosition, double bpm, int beatsPerBar);

/** "m:ss.mmm" */
juce::String formatClock (te::TimePosition);
}
