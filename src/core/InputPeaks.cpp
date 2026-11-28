#include "InputPeaks.h"

namespace ts
{
InputPeaks::InputPeaks (juce::AudioDeviceManager& m) : manager (m)
{
    for (auto& p : positionOfChannel) p.store (-1);
    for (auto& p : peaks)             p.store (0.0f);

    if (auto* device = manager.getCurrentAudioDevice())
        audioDeviceAboutToStart (device);

    manager.addAudioCallback (this);
}

InputPeaks::~InputPeaks()
{
    manager.removeAudioCallback (this);
}

void InputPeaks::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    setActiveChannels (device->getActiveInputChannels());
}

void InputPeaks::setActiveChannels (const juce::BigInteger& active)
{
    int position = 0;

    for (int ch = 0; ch < maxChannels; ++ch)
        positionOfChannel[(size_t) ch].store (active[ch] ? position++ : -1);
}

float InputPeaks::takePeak (int deviceChannel)
{
    if (! juce::isPositiveAndBelow (deviceChannel, maxChannels))
        return 0.0f;

    return peaks[(size_t) deviceChannel].exchange (0.0f);
}

void InputPeaks::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs,
                                                   int numSamples, const juce::AudioIODeviceCallbackContext&)
{
    for (int i = 0; i < numOutputs; ++i)
        if (outputs[i] != nullptr)
            juce::FloatVectorOperations::clear (outputs[i], numSamples);

    for (int ch = 0; ch < maxChannels; ++ch)
    {
        auto pos = positionOfChannel[(size_t) ch].load (std::memory_order_relaxed);

        if (! juce::isPositiveAndBelow (pos, numInputs) || inputs[pos] == nullptr)
            continue;

        auto range = juce::FloatVectorOperations::findMinAndMax (inputs[pos], numSamples);
        auto peak = juce::jmax (std::abs (range.getStart()), std::abs (range.getEnd()));
        auto& stored = peaks[(size_t) ch];
        auto old = stored.load (std::memory_order_relaxed);

        while (peak > old && ! stored.compare_exchange_weak (old, peak, std::memory_order_relaxed)) {}
    }
}

InputLight inputLightFor (float peak)
{
    if (peak >= 0.98f)  return InputLight::clipping;   // -0.2 dB: the converter has run out of room
    if (peak >= 0.5f)   return InputLight::hot;        // -6 dB: loud, little room left
    if (peak >= 0.003f) return InputLight::good;       // above room noise (-50 dB)
    return InputLight::off;
}
}
