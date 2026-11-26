#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Notices when the audio interface in use disappears (e.g. unplugged) as opposed to the
    user switching devices on purpose. */
class DeviceWatcher : private juce::ChangeListener
{
public:
    DeviceWatcher (juce::AudioDeviceManager&, std::function<void (const juce::String& lostDevice)> onLost,
                   std::function<void (const juce::String& returnedDevice)> onReturned = {});
    ~DeviceWatcher() override;

    /** True if `previous` was in use, is no longer current, and is not among the devices still connected. */
    static bool wasDeviceLost (const juce::String& previous, const juce::String& current,
                               const juce::StringArray& stillConnected);

    /** True if the interface we lost is connected again and isn't the one in use. */
    static bool shouldSwitchBack (const juce::String& lost, const juce::String& current,
                                  const juce::StringArray& stillConnected);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::String currentName() const;
    juce::StringArray connectedNames() const;

    juce::AudioDeviceManager& manager;
    std::function<void (const juce::String&)> onLost, onReturned;
    juce::String lastName, lostName;
};
}
