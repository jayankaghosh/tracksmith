#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Delay in samples at which `sent` best matches inside `received` (normalised cross-correlation),
    or -1 if nothing matches convincingly. */
int findImpulseDelay (const float* sent, int sentLength, const float* received, int receivedLength);

/** Measures the real round-trip delay of an audio interface: plays a short chirp on one output
    a few times and finds it in one input (through a loopback cable, or headphones held to a mic).
    The audio callback only copies samples into pre-allocated buffers. */
class LatencyProbe : public juce::AudioIODeviceCallback,
                     private juce::Timer
{
public:
    /** Channel positions are indexes into the callback's (active-only) channel arrays. */
    LatencyProbe (juce::AudioDeviceManager&, int outputPosition, int inputPosition, double sampleRate);
    ~LatencyProbe() override;

    void start();

    /** Called on the message thread with the median round trip in samples, or nothing if the
        repeats didn't agree within 1 ms (no loopback, too noisy). */
    std::function<void (std::optional<int>)> onResult;

    static std::vector<float> makeChirp();

    // juce::AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}

private:
    void timerCallback() override;

    static constexpr int repeats = 5;

    juce::AudioDeviceManager& manager;
    const int outputPosition, inputPosition;
    const int spacing, totalLength;
    std::vector<float> chirp, received;
    std::atomic<int> position { -1 };
    bool registered = false;
};
}
