#include "InputTap.h"

namespace ts
{
InputTap::InputTap (juce::AudioDeviceManager& m) : manager (m)
{
    for (auto& p : positionOfChannel)
        p.store (-1);

    if (auto* device = manager.getCurrentAudioDevice())
        audioDeviceAboutToStart (device);

    manager.addAudioCallback (this);
}

InputTap::~InputTap()
{
    manager.removeAudioCallback (this);
}

void InputTap::listenTo (int deviceChannel)
{
    // No fifo reset here: the audio thread may be writing. Readers take only the newest samples anyway.
    wantedChannel.store (deviceChannel);
}

void InputTap::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    setActiveChannels (device->getActiveInputChannels(), device->getCurrentSampleRate());
}

void InputTap::setActiveChannels (const juce::BigInteger& active, double rate)
{
    int position = 0;

    for (int ch = 0; ch < maxChannels; ++ch)
        positionOfChannel[(size_t) ch].store (active[ch] ? position++ : -1);

    sampleRate.store (rate);
}

void InputTap::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                                 int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int i = 0; i < numOutputs; ++i)
        if (outputs[i] != nullptr)
            juce::FloatVectorOperations::clear (outputs[i], numSamples);

    auto ch = wantedChannel.load();

    if (! juce::isPositiveAndBelow (ch, maxChannels))
        return;

    auto pos = positionOfChannel[(size_t) ch].load();

    if (! juce::isPositiveAndBelow (pos, numInputs) || inputs[pos] == nullptr)
        return;

    // Drop the oldest samples when full so the buffer always holds the latest audio.
    if (fifo.getFreeSpace() < numSamples)
        fifo.finishedRead (juce::jmin (fifo.getNumReady(), numSamples - fifo.getFreeSpace()));

    auto scope = fifo.write (juce::jmin (numSamples, fifo.getFreeSpace()));

    if (scope.blockSize1 > 0) std::copy_n (inputs[pos], scope.blockSize1, ring.data() + scope.startIndex1);
    if (scope.blockSize2 > 0) std::copy_n (inputs[pos] + scope.blockSize1, scope.blockSize2, ring.data() + scope.startIndex2);
}

int InputTap::readLatest (float* dest, int n)
{
    auto ready = fifo.getNumReady();

    if (ready > n)
        fifo.finishedRead (ready - n); // skip to the newest n samples

    auto scope = fifo.read (juce::jmin (n, fifo.getNumReady()));

    if (scope.blockSize1 > 0) std::copy_n (ring.data() + scope.startIndex1, scope.blockSize1, dest);
    if (scope.blockSize2 > 0) std::copy_n (ring.data() + scope.startIndex2, scope.blockSize2, dest + scope.blockSize1);

    return scope.blockSize1 + scope.blockSize2;
}
}
