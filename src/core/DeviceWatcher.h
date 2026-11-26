#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Notices when the audio interface in use disappears (e.g. unplugged) as opposed to the
    user switching devices on purpose. */
class DeviceWatcher : private juce::ChangeListener
{
public:
    DeviceWatcher (juce::AudioDeviceManager&, std::function<void (const juce::String& lostDevice)> onLost);
    ~DeviceWatcher() override;

    /** True if `previous` was in use, is no longer current, and is not among the devices still connected. */
    static bool wasDeviceLost (const juce::String& previous, const juce::String& current,
                               const juce::StringArray& stillConnected);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    juce::String currentName() const;
    juce::StringArray connectedNames() const;

    juce::AudioDeviceManager& manager;
    std::function<void (const juce::String&)> onLost;
    juce::String lastName;
};
}
