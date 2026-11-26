#pragma once

#include <JuceHeader.h>

namespace ts
{
/** A message strip across the top of the window that hides itself after a few seconds. */
class DeviceBanner : public juce::Component,
                     private juce::Timer
{
public:
    DeviceBanner();

    void show (const juce::String& message);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int height = 30;

private:
    void timerCallback() override;

    juce::String text;
};
}
