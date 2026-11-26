#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** Grid sizes for snapping. Half, quarter and eighth are fractions of a beat. */
enum class GridSize { off, bar, beat, half, quarter, eighth };

/** Distance between grid lines (10 ms when the grid is off, used for nudging). */
te::TimeDuration gridStep (GridSize, double bpm, int beatsPerBar);

/** Rounds a time to the nearest grid line, never before zero. */
te::TimePosition snapToGrid (te::TimePosition, GridSize, double bpm, int beatsPerBar);

/** Menu label for a grid size ("Off", "Bar", "Beat", "1/2", "1/4", "1/8"). */
juce::String gridName (GridSize);
}
