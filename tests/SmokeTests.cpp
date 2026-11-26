#include "TestHelpers.h"

namespace te = tracktion;

namespace ts
{
struct SmokeTests : juce::UnitTest
{
    SmokeTests() : juce::UnitTest ("Smoke", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("Engine starts");
        auto& engine = test::engine();
        expect (engine.getDeviceManager().getNumWaveOutDevices() >= 0);
    }
};

static SmokeTests smokeTests;
}
