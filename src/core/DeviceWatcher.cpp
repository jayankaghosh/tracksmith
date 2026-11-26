#include "DeviceWatcher.h"

namespace ts
{
DeviceWatcher::DeviceWatcher (juce::AudioDeviceManager& m, std::function<void (const juce::String&)> cb)
    : manager (m), onLost (std::move (cb)), lastName (currentName())
{
    manager.addChangeListener (this);
}

DeviceWatcher::~DeviceWatcher()
{
    manager.removeChangeListener (this);
}

bool DeviceWatcher::wasDeviceLost (const juce::String& previous, const juce::String& current,
                                   const juce::StringArray& stillConnected)
{
    return previous.isNotEmpty() && previous != current && ! stillConnected.contains (previous);
}

juce::String DeviceWatcher::currentName() const
{
    if (auto* d = manager.getCurrentAudioDevice())
        return d->getName();

    return {};
}

juce::StringArray DeviceWatcher::connectedNames() const
{
    juce::StringArray names;

    if (auto* type = manager.getCurrentDeviceTypeObject())
    {
        type->scanForDevices();
        names.addArray (type->getDeviceNames (true));
        names.addArray (type->getDeviceNames (false));
    }

    return names;
}

void DeviceWatcher::changeListenerCallback (juce::ChangeBroadcaster*)
{
    auto now = currentName();

    if (wasDeviceLost (lastName, now, connectedNames()) && onLost)
        onLost (lastName);

    lastName = now;
}
}
