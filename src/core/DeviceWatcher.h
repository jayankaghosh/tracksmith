#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Notices when the audio interface in use disappears (e.g. unplugged) as opposed to the
    user switching devices on purpose. */
class DeviceWatcher : private juce::ChangeListener
{
public:
    /** The devices in use for input and output (the same one for most interfaces). */
    struct Roles
    {
        juce::String input, output;
        bool operator== (const Roles& o) const { return input == o.input && output == o.output; }
        bool operator!= (const Roles& o) const { return ! operator== (o); }
    };

    /** onLost gets the missing device's name; onReturned gets the input and output to switch back to;
        onSwitched is told when the input or output moved to another device (see needsSettledReopen). */
    DeviceWatcher (juce::AudioDeviceManager&, std::function<void (const juce::String& lostDevice)> onLost,
                   std::function<void (const Roles& switchBackTo)> onReturned = {},
                   std::function<void()> onSwitched = {});
    ~DeviceWatcher() override;

    /** The devices in `before` that are no longer connected. */
    static juce::StringArray lostFrom (const Roles& before, const juce::StringArray& stillConnected);

    /** When `returned` comes back: each role it had before it was lost goes back to it, the other stays as now. */
    static Roles rolesAfterReturn (const Roles& beforeLoss, const Roles& now, const juce::String& returned);

    /** True if `previous` was in use, is no longer current, and is not among the devices still connected. */
    static bool wasDeviceLost (const juce::String& previous, const juce::String& current,
                               const juce::StringArray& stillConnected);

    /** True if the interface we lost is connected again and isn't the one in use. */
    static bool shouldSwitchBack (const juce::String& lost, const juce::String& current,
                                  const juce::StringArray& stillConnected);

    /** True when the input or output moved from one device to another (chosen, or plugged in), which
        deserves a clean reopen once macOS has settled. Not for the first open or a reopen (from no
        device), nor when no device is left. */
    static bool needsSettledReopen (const Roles& before, const Roles& now);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    Roles currentRoles() const;
    juce::StringArray connectedNames() const;

    juce::AudioDeviceManager& manager;
    std::function<void (const juce::String&)> onLost;
    std::function<void (const Roles&)> onReturned;
    std::function<void()> onSwitched;
    Roles lastRoles, rolesBeforeLoss;
    juce::StringArray lostNames;
};
}
