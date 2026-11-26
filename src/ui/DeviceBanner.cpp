#include "DeviceBanner.h"

namespace ts
{
DeviceBanner::DeviceBanner()
{
    setVisible (false);
}

void DeviceBanner::show (const juce::String& message)
{
    text = message;
    setVisible (true);
    toFront (false);
    repaint();
    startTimer (8000);
}

void DeviceBanner::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xffb8862b));
    g.setColour (juce::Colours::black);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (text, getLocalBounds().reduced (12, 0), juce::Justification::centredLeft);
}

void DeviceBanner::mouseUp (const juce::MouseEvent&)
{
    timerCallback();
}

void DeviceBanner::timerCallback()
{
    stopTimer();
    setVisible (false);
}
}
