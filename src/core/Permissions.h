#pragma once

#include <functional>

namespace ts
{
/** True when the OS lets the app read audio inputs (always true outside macOS). */
bool hasMicrophonePermission();

/** Asks the OS for audio input access; the callback runs on the message thread. */
void requestMicrophonePermission (std::function<void (bool granted)>);
}
