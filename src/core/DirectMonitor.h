#pragma once

#include <JuceHeader.h>

namespace ts
{
/** "Hear yourself" for inputs that no armed track is listening to: copies the chosen interface
    inputs straight to the first two outputs inside the audio callback, so you hear yourself with
    nothing but the interface's own delay, even in an empty song.
    The callback reads two atomics and adds samples: no locks, no allocation. */
class DirectMonitor : public juce::AudioIODeviceCallback
{
public:
    /** True for a computer's own speakers: an input straight into them would howl, so it's never sent there.
        Windows names every output "Speakers (<device>)", interfaces too, so there the device decides. */
    static bool isBuiltInSpeaker (const juce::String& outputDeviceName);

    /** Which device input channels to hear (bit n = input n). */
    void setHeardInputs (const juce::BigInteger& inputs);

    /** Which device channels are active (the callback receives only those, packed in order). */
    void setActiveChannels (const juce::BigInteger& activeInputs, const juce::BigInteger& activeOutputs);

    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}

private:
    static constexpr int maxChannels = 64;

    std::atomic<juce::uint64> heard { 0 };
    std::array<std::atomic<int>, maxChannels> positionOfInput {};
};
}
