#include "AppContext.h"
#include "core/Session.h"

namespace ts
{
void AppContext::watchDevices()
{
    // An interface unplugged or plugged back in matters to every open song, in either mode.
    deviceWatcher = std::make_unique<DeviceWatcher> (engine.getDeviceManager().deviceManager,
        [this] (const juce::String& lost)
        {
            // Any take in progress was already ended (and kept) when the device stopped.
            if (auto* live = activeSong.current())
                live->stop();

            auto* now = engine.getDeviceManager().deviceManager.getCurrentAudioDevice();

            if (notify)
                notify (lost + " was disconnected. "
                        + (now != nullptr ? "Now using " + now->getName() + "." : juce::String ("No audio device is available."))
                        + " Plug it back in and Tracksmith will switch back.");

            // The replacement is opened while macOS is still switching devices (headphones out, speakers in),
            // which can leave the sound garbled until the audio is opened again. So open it again once
            // things have settled, as restarting the app would.
            juce::Timer::callAfterDelay (1500, [this, alive = std::weak_ptr<bool> (alive)]
            {
                if (! alive.expired())
                    restartAudio();
            });
        },
        [this] (const DeviceWatcher::Roles& back)
        {
            if (auto* live = activeSong.current(); live != nullptr && live->isRecording())
                return;

            auto& dm = engine.getDeviceManager().deviceManager;
            auto setup = dm.getAudioDeviceSetup();
            setup.inputDeviceName = back.input;
            setup.outputDeviceName = back.output;

            if (dm.setAudioDeviceSetup (setup, true).isEmpty() && notify)
                notify ("Switched back to " + (back.input == back.output || back.input.isEmpty()
                                                   ? back.output : back.input + " and " + back.output) + ".");
        },
        [this]
        {
            // A mic or output chosen or plugged in: opened while macOS is still switching, it can hiss or
            // crackle until opened again. So open it again once things have settled (the last switch wins).
            auto ticket = ++reopenTicket;
            juce::Timer::callAfterDelay (1500, [this, ticket, alive = std::weak_ptr<bool> (alive)]
            {
                if (! alive.expired() && ticket == reopenTicket)
                    restartAudio();
            });
        });
}

void AppContext::restartAudio()
{
    if (auto* live = activeSong.current())
    {
        if (live->isRecording())
            return;   // never cut a take short; it's tried again from the menu

        live->stop();
    }

    // A fresh open, exactly as at launch: close the device, then open the same input and output again.
    auto& dm = engine.getDeviceManager().deviceManager;
    auto setup = dm.getAudioDeviceSetup();
    dm.closeAudioDevice();

    if (dm.setAudioDeviceSetup (setup, true).isNotEmpty())
        dm.restartLastAudioDevice();
}
}
