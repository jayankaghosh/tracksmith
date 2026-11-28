#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** Pick the audio interface, sample rate, buffer size and channels; shows the resulting delay. */
class AudioSettingsPanel : public juce::Component,
                           private juce::ChangeListener
{
public:
    explicit AudioSettingsPanel (te::Engine&);
    ~AudioSettingsPanel() override;

    void resized() override;

    std::function<void()> onMeasureLatency;
    std::function<double()> getOffsetMs;
    std::function<void (double)> setOffsetMs;

    void visibilityChanged() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void updateLatency();
    void updateMicLevel();

    te::Engine& engine;
    juce::AudioDeviceSelectorComponent selector;
    juce::Label latencyLabel;
    juce::TextButton measureButton { "Measure latency..." };
    juce::Label offsetCaption, offsetValue, offsetUnit;
    juce::Label micCaption, micNote;
    juce::Slider micLevel { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    juce::String micDevice;
};
}
