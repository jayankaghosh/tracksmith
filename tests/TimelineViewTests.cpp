#include "TestHelpers.h"
#include "core/TimelineView.h"

namespace te = tracktion;

namespace ts
{
struct TimelineViewTests : juce::UnitTest
{
    TimelineViewTests() : juce::UnitTest ("TimelineView", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("reveal scrolls only when the time is off screen");
        {
            TimelineView v;                       // 40 px/s, 800 px wide shows 0..20 s
            v.reveal (te::TimePosition::fromSeconds (10.0), 800);
            expectEquals (v.startSeconds, 0.0, "already visible: no scroll");

            v.reveal (te::TimePosition::fromSeconds (95.0), 800);
            auto x = v.timeToX (te::TimePosition::fromSeconds (95.0));
            expect (x > 0 && x < 800, "now on screen at " + juce::String (x));
            expect (x >= 600, "with most of the screen before it, showing what led up to it");

            v.reveal (te::TimePosition::fromSeconds (0.0), 800);
            expectEquals (v.startSeconds, 0.0, "back to the start");
        }

        beginTest ("time and x round-trip");
        {
            TimelineView v;
            v.pixelsPerSecond = 100.0;
            v.startSeconds = 2.0;
            expectEquals (v.timeToX (te::TimePosition::fromSeconds (3.0)), 100);
            expectWithinAbsoluteError (v.xToTime (250).inSeconds(), 4.5, 1e-9);
        }

        beginTest ("zoom keeps the time under the mouse fixed");
        {
            TimelineView v;
            v.pixelsPerSecond = 100.0;
            auto before = v.xToTime (300);
            v.zoomAround (300, 2.0);
            expectWithinAbsoluteError (v.pixelsPerSecond, 200.0, 1e-9);
            expectWithinAbsoluteError (v.xToTime (300).inSeconds(), before.inSeconds(), 1e-9);
        }

        beginTest ("zoom is limited and never scrolls before zero");
        {
            TimelineView v;
            v.zoomAround (0, 1.0e6);
            expectEquals (v.pixelsPerSecond, TimelineView::maxPixelsPerSecond);
            v.zoomAround (0, 1.0e-9);
            expectEquals (v.pixelsPerSecond, TimelineView::minPixelsPerSecond);
            v.scrollBySeconds (-100.0);
            expectEquals (v.startSeconds, 0.0);
        }
    }
};

static TimelineViewTests timelineViewTests;
}
