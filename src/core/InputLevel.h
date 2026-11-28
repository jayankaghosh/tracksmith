#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
/** How many separate moments in a recording hit full scale (clipped), which sounds like crackling.
    Moments closer together than a tenth of a second count as one. 0 if the file can't be read. */
int countClippedMoments (const juce::File& take);

/** What to tell the singer after a take that clipped this many times; empty when it didn't. */
juce::String clippingAdvice (int clippedMoments);

/** The input level macOS applies to an audio device before it reaches any app (0 to 1),
    or nothing if the device has no level control. */
std::optional<float> deviceInputVolume (const juce::String& deviceName);
bool setDeviceInputVolume (const juce::String& deviceName, float level);
}
