#include "Permissions.h"

#if ! defined (__APPLE__)
namespace ts
{
#if JUCE_WINDOWS
namespace
{
    // Windows' privacy switches: the device-wide one, "Let apps access your microphone" and
    // "Let desktop apps access your microphone". Any of them off silences every input.
    bool microphoneBlockedByPrivacy()
    {
        const juce::String store ("\\Software\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\microphone\\");

        for (auto value : { "HKEY_LOCAL_MACHINE" + store + "Value", "HKEY_CURRENT_USER" + store + "Value",
                            "HKEY_CURRENT_USER" + store + "NonPackaged\\Value" })
            if (juce::WindowsRegistry::getValue (value).equalsIgnoreCase ("Deny"))
                return true;

        return false;
    }
}

bool hasMicrophonePermission() { return ! microphoneBlockedByPrivacy(); }

juce::String microphoneAccessAdvice()
{
    return "Turn on Microphone access and \"Let desktop apps access your microphone\" in Settings > Privacy & security > Microphone.";
}

void openMicrophoneSettings() { juce::URL ("ms-settings:privacy-microphone").launchInDefaultBrowser(); }
#else
bool hasMicrophonePermission() { return true; }
juce::String microphoneAccessAdvice() { return "Check that the system lets Tracksmith use the microphone."; }
void openMicrophoneSettings() {}
#endif

void requestMicrophonePermission (std::function<void (bool)> callback)
{
    if (callback)
        callback (hasMicrophonePermission());
}
}
#endif
