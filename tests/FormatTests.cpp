#include "TestHelpers.h"
#include "core/Format.h"

namespace te = tracktion;

namespace ts
{
struct FormatTests : juce::UnitTest
{
    FormatTests() : juce::UnitTest ("Format", "Tracksmith") {}

    static te::TimePosition secs (double s) { return te::TimePosition::fromSeconds (s); }

    void runTest() override
    {
        beginTest ("latency");
        expectEquals (formatLatency (256, 48000.0), juce::String ("5.3 ms"));
        expectEquals (formatLatency (0, 48000.0), juce::String ("0.0 ms"));
        expectEquals (formatLatency (128, 0.0), juce::String ("-"));

        beginTest ("bars and beats at 120 bpm 4/4");
        expectEquals (formatBarsBeats (secs (0.0), 120.0, 4), juce::String ("1.1.000"));
        expectEquals (formatBarsBeats (secs (2.5), 120.0, 4), juce::String ("2.2.000"));
        expectEquals (formatBarsBeats (secs (2.625), 120.0, 4), juce::String ("2.2.240"));

        beginTest ("bars and beats in 3/4");
        expectEquals (formatBarsBeats (secs (1.5), 120.0, 3), juce::String ("2.1.000"));

        beginTest ("clock");
        expectEquals (formatClock (secs (61.25)), juce::String ("1:01.250"));
        expectEquals (formatClock (secs (0.0)), juce::String ("0:00.000"));
        expectEquals (formatClock (secs (-1.0)), juce::String ("0:00.000"));
    }
};

static FormatTests formatTests;
}
