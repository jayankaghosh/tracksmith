#include "DirectMonitor.h"

namespace ts
{
void DirectMonitor::setHeardInputs (const juce::BigInteger& inputs)
{
    juce::uint64 bits = 0;

    for (int ch = 0; ch < maxChannels; ++ch)
        if (inputs[ch])
            bits |= (juce::uint64) 1 << ch;

    heard.store (bits);
}

void DirectMonitor::setActiveChannels (const juce::BigInteger& activeInputs, const juce::BigInteger&)
{
    int position = 0;

    for (int ch = 0; ch < maxChannels; ++ch)
        positionOfInput[(size_t) ch].store (activeInputs[ch] ? position++ : -1);
}

void DirectMonitor::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    setActiveChannels (device->getActiveInputChannels(), device->getActiveOutputChannels());
}

void DirectMonitor::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                                      int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int i = 0; i < numOutputs; ++i)
        if (outputs[i] != nullptr)
            juce::FloatVectorOperations::clear (outputs[i], numSamples);

    auto bits = heard.load();

    if (bits == 0)
        return;

    for (int ch = 0; ch < maxChannels; ++ch)
    {
        if ((bits & ((juce::uint64) 1 << ch)) == 0)
            continue;

        auto pos = positionOfInput[(size_t) ch].load();

        if (! juce::isPositiveAndBelow (pos, numInputs) || inputs[pos] == nullptr)
            continue;

        // A mono input sits in the middle: the same signal in the first two outputs.
        for (int o = 0; o < juce::jmin (2, numOutputs); ++o)
            if (outputs[o] != nullptr)
                juce::FloatVectorOperations::add (outputs[o], inputs[pos], numSamples);
    }
}
}
