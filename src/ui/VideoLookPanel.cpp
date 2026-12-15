#include "VideoLookPanel.h"

namespace ts
{
namespace
{
    const char* const sliderNames[] = { "Brightness", "Contrast", "Highlights", "Shadows", "Saturation", "Warmth", "Tint", "Vignette" };

    bool isCustom (const LookSettings& s)
    {
        for (auto v : { s.brightness, s.contrast, s.highlights, s.shadows, s.saturation, s.warmth, s.tint, s.vignette })
            if (! juce::exactlyEqual (v, 0.0f))
                return true;

        return false;
    }

    juce::String readout (double v)
    {
        auto n = juce::roundToInt (v * 100.0);
        return (n > 0 ? "+" : "") + juce::String (n);
    }
}

void VideoLookPanel::Chip::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    auto on = getToggleState();
    g.setColour (on ? colours::accent.withAlpha (0.2f) : over ? colours::raised2 : juce::Colours::transparentBlack);
    g.fillRoundedRectangle (r, r.getHeight() / 2);
    g.setColour (on || base ? colours::accent : colours::line2);
    g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
    g.setColour (on ? juce::Colours::white : colours::dim);
    g.setFont (fonts::ui (12.0f, on ? fonts::Weight::semibold : fonts::Weight::regular));
    g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred);
}

VideoLookPanel::VideoLookPanel()
{
    auto names_ = presetNames();
    names_.add ("Custom");

    for (auto& name : names_)
    {
        auto* chip = chips.add (new Chip (name));
        chip->onClick = [this, name]
        {
            if (name != "Custom")
            {
                look = presetSettings (name);   // a preset is a fresh start: every slider back to 0
                changed();
            }
        };
        addAndMakeVisible (chip);
    }

    for (int i = 0; i < 8; ++i)
    {
        auto* s = sliders.add (new juce::Slider (juce::Slider::LinearHorizontal, juce::Slider::NoTextBox));
        s->setRange (-1.0, 1.0, 0.01);
        s->setDoubleClickReturnValue (true, 0.0);
        s->getProperties().set ("centred", true);
        s->setColour (juce::Slider::trackColourId, colours::accent);
        s->onValueChange = [this, i, s]
        {
            *valueOf (look, i) = (float) s->getValue();
            changed();
        };
        addAndMakeVisible (s);

        auto* name = names.add (new juce::Label ({}, sliderNames[i]));
        name->setFont (fonts::ui (12.0f));
        name->setColour (juce::Label::textColourId, colours::text);
        name->setBorderSize ({});
        addAndMakeVisible (name);

        auto* value = values.add (new juce::Label ({}, "0"));
        value->setFont (fonts::mono (11.0f, fonts::Weight::regular));
        value->setColour (juce::Label::textColourId, colours::dim);
        value->setJustificationType (juce::Justification::centredRight);
        value->setBorderSize ({});
        addAndMakeVisible (value);
    }

    backToPreset.setFont (fonts::ui (12.0f), false, juce::Justification::centredLeft);
    backToPreset.setColour (juce::HyperlinkButton::textColourId, colours::trackColour (0));
    backToPreset.onClick = [this]
    {
        look = presetSettings (look.preset);
        changed();
    };
    addAndMakeVisible (backToPreset);
    refresh();
}

float* VideoLookPanel::valueOf (LookSettings& s, int i)
{
    float* fields[] = { &s.brightness, &s.contrast, &s.highlights, &s.shadows, &s.saturation, &s.warmth, &s.tint, &s.vignette };
    return fields[i];
}

void VideoLookPanel::setLook (const LookSettings& s)
{
    look = s;
    refresh();
}

bool VideoLookPanel::isDragging() const
{
    for (auto* s : sliders)
        if (s->isMouseButtonDown())
            return true;

    return false;
}

void VideoLookPanel::changed()
{
    refresh();

    if (onChange)
        onChange (look);
}

void VideoLookPanel::refresh()
{
    auto custom = isCustom (look);
    auto presets = presetNames();

    for (int i = 0; i < chips.size(); ++i)
    {
        auto isPreset = i < presets.size() && presets[i] == look.preset;
        chips[i]->setToggleState (i == presets.size() ? custom : isPreset && ! custom, juce::dontSendNotification);
        chips[i]->base = isPreset && custom;
        chips[i]->repaint();
    }

    chips.getLast()->setVisible (custom);
    backToPreset.setEnabled (custom);
    backToPreset.setAlpha (custom ? 1.0f : 0.4f);

    for (int i = 0; i < sliders.size(); ++i)
    {
        auto v = (double) *valueOf (look, i);
        sliders[i]->setValue (v, juce::dontSendNotification);
        values[i]->setText (readout (v), juce::dontSendNotification);
    }
}

void VideoLookPanel::paint (juce::Graphics& g)
{
    g.setColour (colours::dim);
    g.setFont (fonts::caps (11.0f));
    g.drawText ("LOOK", getLocalBounds().removeFromTop (18), juce::Justification::centredLeft);
}

void VideoLookPanel::resized()
{
    auto r = getLocalBounds().withTrimmedTop (26);
    auto row = r.removeFromTop (chipsHeight);

    for (auto* chip : chips)
    {
        auto w = juce::GlyphArrangement::getStringWidthInt (fonts::ui (12.0f, fonts::Weight::semibold), chip->getButtonText()) + 22;
        chip->setBounds (row.removeFromLeft (w));
        row.removeFromLeft (6);
    }

    r.removeFromTop (8);

    for (int i = 0; i < sliders.size(); ++i)
    {
        auto line = r.removeFromTop (rowHeight);
        names[i]->setBounds (line.removeFromLeft (86));
        values[i]->setBounds (line.removeFromRight (38));
        sliders[i]->setBounds (line.reduced (0, 2));
    }

    r.removeFromTop (8);
    backToPreset.setBounds (r.removeFromTop (22).withWidth (110));
}
}
