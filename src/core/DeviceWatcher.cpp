#include "DeviceWatcher.h"

namespace ts
{
DeviceWatcher::DeviceWatcher (juce::AudioDeviceManager& m, std::function<void (const juce::String&)> lost,
                              std::function<void (const Roles&)> returned, std::function<void()> switched)
    : manager (m), onLost (std::move (lost)), onReturned (std::move (returned)), onSwitched (std::move (switched)),
      lastRoles (currentRoles())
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

DeviceWatcher::Roles DeviceWatcher::currentRoles() const
{
    if (manager.getCurrentAudioDevice() == nullptr)
        return {};

    auto setup = manager.getAudioDeviceSetup();
    return { setup.inputDeviceName, setup.outputDeviceName };
}

juce::StringArray DeviceWatcher::lostFrom (const Roles& before, const juce::StringArray& stillConnected)
{
    juce::StringArray lost;

    for (auto& name : { before.input, before.output })
        if (name.isNotEmpty() && ! stillConnected.contains (name))
            lost.addIfNotAlreadyThere (name);

    return lost;
}

DeviceWatcher::Roles DeviceWatcher::rolesAfterReturn (const Roles& beforeLoss, const Roles& now, const juce::String& returned)
{
    return { beforeLoss.input == returned ? returned : now.input,
             beforeLoss.output == returned ? returned : now.output };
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

bool DeviceWatcher::needsSettledReopen (const Roles& before, const Roles& now)
{
    auto hasDevice = [] (const Roles& r) { return r.input.isNotEmpty() || r.output.isNotEmpty(); };
    return hasDevice (before) && hasDevice (now) && before != now;
}

void DeviceWatcher::changeListenerCallback (juce::ChangeBroadcaster*)
{
    auto now = currentRoles();

    // Scanning is only needed when the devices changed or we're waiting for one to come back.
    if (now == lastRoles && lostNames.isEmpty())
        return;

    auto connected = connectedNames();

    auto before = lastRoles;

    if (auto lost = lostFrom (lastRoles, connected); ! lost.isEmpty())
    {
        rolesBeforeLoss = lastRoles;
        lostNames = lost;

        if (onLost)
            onLost (lost.joinIntoString (" and "));
    }
    else if (! lostNames.isEmpty())
    {
        auto back = now;
        juce::StringArray stillMissing;

        for (auto& name : lostNames)
        {
            if (! connected.contains (name))
                stillMissing.add (name);
            else if (now.input != name && now.output != name)
                back = rolesAfterReturn (rolesBeforeLoss, back, name);
        }

        lostNames = stillMissing;

        if (back != now && onReturned)
            onReturned (back);
        else if (needsSettledReopen (before, now) && onSwitched)
            onSwitched();
    }
    else if (needsSettledReopen (before, now) && onSwitched)
    {
        onSwitched();   // a mic or output chosen, or plugged in and picked up
    }

    lastRoles = now;
}
}
