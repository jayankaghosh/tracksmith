#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** Maps song time to horizontal pixels for the arrange view. */
struct TimelineView
{
    static constexpr double minPixelsPerSecond = 2.0;
    static constexpr double maxPixelsPerSecond = 2000.0;

    double pixelsPerSecond = 40.0;
    double startSeconds = 0.0;   // time at x = 0

    int timeToX (te::TimePosition t) const
    {
        return juce::roundToInt ((t.inSeconds() - startSeconds) * pixelsPerSecond);
    }

    te::TimePosition xToTime (int x) const
    {
        return te::TimePosition::fromSeconds (startSeconds + x / pixelsPerSecond);
    }

    /** Zooms by factor (2 = twice as wide) keeping the time at x where it is. */
    void zoomAround (int x, double factor)
    {
        auto anchor = xToTime (x).inSeconds();
        pixelsPerSecond = juce::jlimit (minPixelsPerSecond, maxPixelsPerSecond, pixelsPerSecond * factor);
        startSeconds = juce::jmax (0.0, anchor - x / pixelsPerSecond);
    }

    void scrollBySeconds (double delta)
    {
        startSeconds = juce::jmax (0.0, startSeconds + delta);
    }
};
}
