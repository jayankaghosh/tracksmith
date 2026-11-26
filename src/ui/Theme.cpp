#include "Theme.h"

namespace ts
{
Theme::Theme()
{
    auto scheme = juce::LookAndFeel_V4::ColourScheme (colours::background, colours::panel, colours::panelLight,
                                                      colours::outline, colours::text, colours::accent,
                                                      juce::Colours::black, colours::accent, colours::text);
    setColourScheme (scheme);

    setColour (juce::ResizableWindow::backgroundColourId, colours::background);
    setColour (juce::TextButton::buttonColourId, colours::panelLight);
    setColour (juce::TextButton::buttonOnColourId, colours::accent);
    setColour (juce::TextButton::textColourOffId, colours::text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
    setColour (juce::ComboBox::backgroundColourId, colours::panelLight);
    setColour (juce::ComboBox::outlineColourId, colours::outline);
    setColour (juce::Slider::thumbColourId, colours::accent);
    setColour (juce::Slider::trackColourId, colours::accent.withAlpha (0.6f));
    setColour (juce::Slider::backgroundColourId, colours::outline);
    setColour (juce::Label::textColourId, colours::text);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent);
    setColour (juce::AlertWindow::backgroundColourId, colours::panel);
}

void Theme::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                  bool isMouseOver, bool isButtonDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto colour = backgroundColour;

    if (isButtonDown)       colour = colour.brighter (0.2f);
    else if (isMouseOver)   colour = colour.brighter (0.08f);

    g.setColour (colour);
    g.fillRoundedRectangle (bounds, 4.0f);
}
}
