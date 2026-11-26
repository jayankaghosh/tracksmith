#include <JuceHeader.h>

namespace te = tracktion;

namespace ts
{
struct SmokeTests : juce::UnitTest
{
    SmokeTests() : juce::UnitTest ("Smoke", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("Engine starts");
        te::Engine engine { "TracksmithTests" };
        expect (engine.getDeviceManager().getNumWaveOutDevices() >= 0);
    }
};

static SmokeTests smokeTests;
}
