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

        beginTest ("a device lost from either role is noticed, input or output");
        {
            DeviceWatcher::Roles split { "Scarlett Solo USB", "External Headphones" };
            juce::StringArray headphonesGone { "Scarlett Solo USB", "MacBook Pro Speakers", "MacBook Pro Microphone" };
            juce::StringArray scarlettGone { "External Headphones", "MacBook Pro Speakers", "MacBook Pro Microphone" };
            expect (DeviceWatcher::lostFrom (split, headphonesGone) == juce::StringArray ("External Headphones"));
            expect (DeviceWatcher::lostFrom (split, scarlettGone) == juce::StringArray ("Scarlett Solo USB"));
            expect (DeviceWatcher::lostFrom (split, { "Scarlett Solo USB", "External Headphones" }).isEmpty());
            expect (DeviceWatcher::lostFrom ({ "Scarlett Solo USB", "Scarlett Solo USB" }, headphonesGone).isEmpty());
            expect (DeviceWatcher::lostFrom ({}, {}).isEmpty());
        }

        beginTest ("a device that comes back gets back only the roles it had");
        {
            // Headphones unplugged: the Mac moved the output to its speakers, the Scarlett stayed the input.
            DeviceWatcher::Roles before { "Scarlett Solo USB", "External Headphones" };
            DeviceWatcher::Roles now { "Scarlett Solo USB", "MacBook Pro Speakers" };
            auto back = DeviceWatcher::rolesAfterReturn (before, now, "External Headphones");
            expectEquals (back.input, juce::String ("Scarlett Solo USB"), "headphones never become the input");
            expectEquals (back.output, juce::String ("External Headphones"));

            // An interface used for both comes back as both.
            back = DeviceWatcher::rolesAfterReturn ({ "Scarlett 2i2 USB", "Scarlett 2i2 USB" },
                                                    { "MacBook Pro Microphone", "MacBook Pro Speakers" }, "Scarlett 2i2 USB");
            expectEquals (back.input, juce::String ("Scarlett 2i2 USB"));
            expectEquals (back.output, juce::String ("Scarlett 2i2 USB"));

            // Only the input was the lost one.
            back = DeviceWatcher::rolesAfterReturn ({ "Scarlett Solo USB", "MacBook Pro Speakers" },
                                                    { "MacBook Pro Microphone", "MacBook Pro Speakers" }, "Scarlett Solo USB");
            expectEquals (back.input, juce::String ("Scarlett Solo USB"));
            expectEquals (back.output, juce::String ("MacBook Pro Speakers"));
        }

        beginTest ("device closing entirely counts as lost when it is gone");
        expect (DeviceWatcher::wasDeviceLost ("Scarlett 2i2 USB", {}, builtInOnly));

        beginTest ("switching to another mic or output gets a clean reopen once things settle; reopening itself doesn't");
        {
            using R = DeviceWatcher::Roles;
            const R builtIn { "MacBook Pro Microphone", "MacBook Pro Speakers" };
            expect (DeviceWatcher::needsSettledReopen (builtIn, { "Scarlett Solo USB", "MacBook Pro Speakers" }), "a new mic");
            expect (DeviceWatcher::needsSettledReopen (builtIn, { "MacBook Pro Microphone", "AirPods Pro" }), "a new output");
            expect (! DeviceWatcher::needsSettledReopen (builtIn, builtIn), "nothing changed");
            expect (! DeviceWatcher::needsSettledReopen ({}, builtIn), "the first open, or the reopen itself");
            expect (! DeviceWatcher::needsSettledReopen (builtIn, {}), "no device left: nothing to reopen");
        }
    }
};

static DeviceWatcherTests deviceWatcherTests;
}
