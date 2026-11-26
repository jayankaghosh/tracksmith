#pragma once

#include <JuceHeader.h>

namespace ts
{
/** Copies one input channel of the audio interface into a ring buffer for the tuner.
    The audio callback only copies samples into a lock-free FIFO: no locks, no allocation,
    nothing that could add latency. Readers call readLatest() from the message thread. */
class InputTap : public juce::AudioIODeviceCallback
{
public:
    explicit InputTap (juce::AudioDeviceManager&);
    ~InputTap() override;

    /** Which device input channel to listen to (-1 for none). */
    void listenTo (int deviceChannel);

    /** Copies the most recent samples (up to n) into dest; returns how many were copied. */
    int readLatest (float* dest, int n);

    double getSampleRate() const { return sampleRate.load(); }

    /** Which device channels are active (the callback receives only those, packed in order). */
    void setActiveChannels (const juce::BigInteger& active, double sampleRate);

    // juce::AudioIODeviceCallback
    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                           int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}

private:
    static constexpr int capacity = 16384;
    static constexpr int maxChannels = 64;

    juce::AudioDeviceManager& manager;
    juce::AbstractFifo fifo { capacity };
    std::vector<float> ring = std::vector<float> (capacity, 0.0f);
    std::atomic<int> wantedChannel { -1 };
    std::array<std::atomic<int>, maxChannels> positionOfChannel {};  // device channel -> index in the callback's inputs
    std::atomic<double> sampleRate { 48000.0 };
};
}
