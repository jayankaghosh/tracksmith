#include "DeviceWatcher.h"

namespace ts
{
DeviceWatcher::DeviceWatcher (juce::AudioDeviceManager& m, std::function<void (const juce::String&)> lost,
                              std::function<void (const juce::String&)> returned)
    : manager (m), onLost (std::move (lost)), onReturned (std::move (returned)), lastName (currentName())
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

bool DeviceWatcher::shouldSwitchBack (const juce::String& lost, const juce::String& current,
                                      const juce::StringArray& stillConnected)
{
    return lost.isNotEmpty() && lost != current && stillConnected.contains (lost);
}

void DeviceWatcher::changeListenerCallback (juce::ChangeBroadcaster*)
{
    auto now = currentName();

    // Scanning is only needed when the device changed or we're waiting for one to come back.
    if (now == lastName && lostName.isEmpty())
        return;

    auto connected = connectedNames();

    if (wasDeviceLost (lastName, now, connected))
    {
        lostName = lastName;

        if (onLost)
            onLost (lostName);
    }
    else if (shouldSwitchBack (lostName, now, connected))
    {
        auto returned = std::exchange (lostName, {});

        if (onReturned)
            onReturned (returned);
    }
    else if (now == lostName)
    {
        lostName = {};
    }

    lastName = now;
}
}
