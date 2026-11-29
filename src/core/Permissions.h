#pragma once

#include <JuceHeader.h>
#include <functional>

namespace ts
{
/** True when the OS lets the app read audio inputs: macOS's permission, Windows' privacy settings,
    always true elsewhere. */
bool hasMicrophonePermission();

/** Asks the OS for audio input access; the callback runs on the message thread. Windows never asks,
    so there it reports the privacy settings as they are. */
void requestMicrophonePermission (std::function<void (bool granted)>);

/** One sentence telling the user where to allow the microphone, for when it is blocked. */
juce::String microphoneAccessAdvice();

/** Opens the OS settings page where the microphone is allowed. */
void openMicrophoneSettings();
}
