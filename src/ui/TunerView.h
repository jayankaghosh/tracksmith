#pragma once

#include "Widgets.h"
#include "core/InputTap.h"
#include "core/PitchDetector.h"

namespace ts
{
/** Guitar/voice tuner for one interface input: note name, cents needle, frequency. */
class TunerView : public juce::Component,
                  private juce::Timer
{
public:
    TunerView (juce::AudioDeviceManager&, int deviceChannel, const juce::String& inputName);

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    InputTap tap;
    juce::String inputName;
    std::vector<float> buffer = std::vector<float> (4096);
    PitchReading reading;
    float smoothedCents = 0.0f;
    int framesSinceNote = 100;
};
}
