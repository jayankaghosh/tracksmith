#include "TestHelpers.h"

namespace te = tracktion;

namespace ts
{
struct SmokeTests : juce::UnitTest
{
    SmokeTests() : juce::UnitTest ("Smoke", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("the tests never open the real audio interface (that would ask for the microphone)");
        {
            auto* device = test::engine().getDeviceManager().deviceManager.getCurrentAudioDevice();
            expect (device == nullptr || device->getTypeName() != "CoreAudio",
                    device != nullptr ? device->getTypeName() + ": " + device->getName() : juce::String());
        }

        beginTest ("Engine starts");
        auto& engine = test::engine();
        expect (engine.getDeviceManager().getNumWaveOutDevices() >= 0);
    }
};

static SmokeTests smokeTests;
}
