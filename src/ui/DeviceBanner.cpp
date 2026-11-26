#include "DeviceBanner.h"
#include "Theme.h"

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
    g.fillAll (colours::raised2);
    g.setColour (colours::accent);
    g.fillRect (0, 0, 3, getHeight());
    g.setColour (colours::line2);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
    g.setColour (colours::text);
    g.setFont (fonts::ui (12.5f, fonts::Weight::medium));
    g.drawText (text, getLocalBounds().reduced (16, 0), juce::Justification::centredLeft);
    g.setColour (colours::faint);
    g.setFont (fonts::ui (11.0f));
    g.drawText ("Click to dismiss", getLocalBounds().reduced (16, 0), juce::Justification::centredRight);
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
