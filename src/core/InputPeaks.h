#pragma once

#include <JuceHeader.h>

namespace ts
{
/** The loudest raw sample on each interface input channel since it was last read: the level as it
    arrives, before any effect, which is where clipping happens. The audio callback only compares and
    stores atomics: no locks, no allocation, nothing that could add latency. */
class InputPeaks : public juce::AudioIODeviceCallback
{
public:
    explicit InputPeaks (juce::AudioDeviceManager&);
    ~InputPeaks() override;

    /** The peak (0 to 1 and above) on a device input channel since the last call, which starts it again. */
    float takePeak (int deviceChannel);

    /** Which device channels are active (the callback receives only those, packed in order). */
    void setActiveChannels (const juce::BigInteger& active);

    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}

private:
    static constexpr int maxChannels = 64;
    juce::AudioDeviceManager& manager;
    std::array<std::atomic<int>, maxChannels> positionOfChannel {};
    std::array<std::atomic<float>, maxChannels> peaks {};
};

/** How the input light shows a peak level, like the ring around a preamp's gain knob. */
enum class InputLight { off, good, hot, clipping };
InputLight inputLightFor (float peak);
}
