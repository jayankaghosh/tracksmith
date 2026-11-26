#include "TestHelpers.h"
#include "core/MeterDisplay.h"

namespace ts
{
struct MeterDisplayTests : juce::UnitTest
{
    MeterDisplayTests() : juce::UnitTest ("MeterDisplay", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("peak hold keeps the highest level for 1.5 s");
        {
            PeakHold hold;
            hold.push (-6.0f, 0.0);
            hold.push (-20.0f, 0.5);
            hold.push (-30.0f, 1.4);
            expectWithinAbsoluteError (hold.value(), -6.0f, 1e-4f);
        }

        beginTest ("then falls at 20 dB per second");
        {
            PeakHold hold;
            hold.push (-6.0f, 0.0);
            hold.push (-60.0f, 2.0);   // 0.5 s past the hold
            expectWithinAbsoluteError (hold.value(), -16.0f, 1e-3f);
            hold.push (-60.0f, 10.0);
            expectWithinAbsoluteError (hold.value(), -60.0f, 1e-3f);
        }

        beginTest ("a higher level replaces the held peak at once");
        {
            PeakHold hold;
            hold.push (-20.0f, 0.0);
            hold.push (-3.0f, 0.2);
            expectWithinAbsoluteError (hold.value(), -3.0f, 1e-4f);
            hold.push (-10.0f, 1.6);   // hold restarts at 0.2 s
            expectWithinAbsoluteError (hold.value(), -3.0f, 1e-4f);
        }

        beginTest ("each effect category has its own colour slot");
        {
            juce::StringArray cats { "Space", "Tone", "Dynamics", "Modulation", "Drive & Amp", "Pitch & Utility" };
            std::set<int> seen;

            for (auto& c : cats)
                seen.insert (categoryColourIndex (c));

            expectEquals ((int) seen.size(), cats.size());
            expectEquals (categoryColourIndex ("Space"), categoryColourIndex ("Space"));
            expectEquals (categoryColourIndex ("Something else"), 0);
        }
    }
};

static MeterDisplayTests meterDisplayTests;
}
