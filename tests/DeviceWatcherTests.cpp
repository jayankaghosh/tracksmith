#include "TestHelpers.h"
#include "core/DeviceWatcher.h"

namespace ts
{
struct DeviceWatcherTests : juce::UnitTest
{
    DeviceWatcherTests() : juce::UnitTest ("DeviceWatcher", "Tracksmith") {}

    void runTest() override
    {
        juce::StringArray builtInOnly { "MacBook Pro Speakers", "MacBook Pro Microphone" };
        juce::StringArray withFocusrite { "Scarlett 2i2 USB", "MacBook Pro Speakers" };

        beginTest ("unplugging the interface counts as lost");
        expect (DeviceWatcher::wasDeviceLost ("Scarlett 2i2 USB", "MacBook Pro Speakers", builtInOnly));

        beginTest ("switching devices by choice is not lost");
        expect (! DeviceWatcher::wasDeviceLost ("Scarlett 2i2 USB", "MacBook Pro Speakers", withFocusrite));

        beginTest ("no change is not lost");
        expect (! DeviceWatcher::wasDeviceLost ("Scarlett 2i2 USB", "Scarlett 2i2 USB", withFocusrite));

        beginTest ("first device is not lost");
        expect (! DeviceWatcher::wasDeviceLost ({}, "Scarlett 2i2 USB", withFocusrite));

        beginTest ("the lost interface coming back is noticed");
        expect (DeviceWatcher::shouldSwitchBack ("Scarlett 2i2 USB", "MacBook Pro Speakers", withFocusrite));
        expect (! DeviceWatcher::shouldSwitchBack ("Scarlett 2i2 USB", "MacBook Pro Speakers", builtInOnly));
        expect (! DeviceWatcher::shouldSwitchBack ("Scarlett 2i2 USB", "Scarlett 2i2 USB", withFocusrite));
        expect (! DeviceWatcher::shouldSwitchBack ({}, "MacBook Pro Speakers", withFocusrite));

        beginTest ("device closing entirely counts as lost when it is gone");
        expect (DeviceWatcher::wasDeviceLost ("Scarlett 2i2 USB", {}, builtInOnly));
    }
};

static DeviceWatcherTests deviceWatcherTests;
}
