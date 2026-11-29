#pragma once

#include "EffectsRack.h"
#include "Stage.h"

namespace ts
{
/** Studio's effects rack for one voice, over the karaoke window: every effect and chain, presets,
    reorder, bypass, remove, and each effect's controls. Changes are heard straight away, live too. */
class EffectsSheet : public juce::Component
{
public:
    std::function<void()> onClose;

    EffectsSheet (Session& s, int track, const juce::String& title, const juce::String& subtitle)
        : heading (title), note (subtitle)
    {
        selection.selectTrack (track);
        rack = std::make_unique<EffectsRack> (s, selection);
        addAndMakeVisible (*rack);
        stage::style (closeButton, "primary", "check");
        closeButton.onClick = [this] { if (onClose) onClose(); };
        addAndMakeVisible (closeButton);
        setWantsKeyboardFocus (true);
    }

    EffectsRack& getRack() { return *rack; }

    void parentHierarchyChanged() override
    {
        if (auto* p = getParentComponent())
        {
            setBounds (p->getLocalBounds());
            grabKeyboardFocus();
        }
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey && onClose) onClose();
        return true;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! card().contains (e.getPosition()) && onClose) onClose();   // a click outside closes it
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.45f));
        auto c = card().toFloat();
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 40, { 0, 12 }).drawForRectangle (g, c.toNearestInt());
        g.setColour (juce::Colour (0xff1b1240));
        g.fillRoundedRectangle (c, 22.0f);
        stage::paintGlass (g, c, 22.0f);

        auto head = card().reduced (28, 20).removeFromTop (44);
        auto badge = head.removeFromLeft (40).withSizeKeepingCentre (40, 40).toFloat();
        g.setGradientFill (stage::brandGradient (badge));
        g.fillRoundedRectangle (badge, 12.0f);
        stage::drawIcon (g, "sparkle", badge.reduced (11.0f), juce::Colours::white);
        head.removeFromLeft (14);
        g.setColour (colours::text);
        g.setFont (fonts::ui (19.0f, fonts::Weight::bold));
        g.drawText (heading, head.removeFromTop (24), juce::Justification::bottomLeft);
        g.setColour (colours::dim);
        g.setFont (fonts::ui (12.5f));
        g.drawText (note, head, juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto r = card().reduced (28, 20);
        auto head = r.removeFromTop (44);
        closeButton.setBounds (head.removeFromRight (110).withSizeKeepingCentre (110, 38));
        r.removeFromTop (14);
        rack->setBounds (r);
    }

private:
    juce::Rectangle<int> card() const
    {
        auto w = juce::jmin (1040, getWidth() - 40);
        auto h = juce::jmin (440, getHeight() - 60);
        return juce::Rectangle<int> (w, h).withCentre ({ getWidth() / 2, getHeight() - h / 2 - 24 });
    }

    Selection selection;
    std::unique_ptr<EffectsRack> rack;
    juce::TextButton closeButton { "Done" };
    juce::String heading, note;
};
}
