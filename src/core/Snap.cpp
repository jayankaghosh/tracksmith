#include "Snap.h"

namespace ts
{
te::TimeDuration gridStep (GridSize g, double bpm, int beatsPerBar)
{
    auto beat = 60.0 / juce::jmax (1.0, bpm);

    switch (g)
    {
        case GridSize::bar:     return te::TimeDuration::fromSeconds (beat * juce::jmax (1, beatsPerBar));
        case GridSize::beat:    return te::TimeDuration::fromSeconds (beat);
        case GridSize::half:    return te::TimeDuration::fromSeconds (beat / 2.0);
        case GridSize::quarter: return te::TimeDuration::fromSeconds (beat / 4.0);
        case GridSize::eighth:  return te::TimeDuration::fromSeconds (beat / 8.0);
        case GridSize::off:     break;
    }

    return te::TimeDuration::fromSeconds (0.01);
}

te::TimePosition snapToGrid (te::TimePosition t, GridSize g, double bpm, int beatsPerBar)
{
    auto seconds = juce::jmax (0.0, t.inSeconds());

    if (g == GridSize::off)
        return te::TimePosition::fromSeconds (seconds);

    auto step = gridStep (g, bpm, beatsPerBar).inSeconds();
    return te::TimePosition::fromSeconds (std::round (seconds / step) * step);
}

juce::String gridName (GridSize g)
{
    switch (g)
    {
        case GridSize::bar:     return "Bar";
        case GridSize::beat:    return "Beat";
        case GridSize::half:    return "1/2";
        case GridSize::quarter: return "1/4";
        case GridSize::eighth:  return "1/8";
        case GridSize::off:     break;
    }

    return "Off";
}
}
