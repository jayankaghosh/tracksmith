#include "SidePanel.h"

namespace ts
{
SidePanel::SidePanel() = default;

juce::Rectangle<int> SidePanel::tabBounds (int index) const
{
    auto w = getWidth() / tabs.size();
    return { index * w, 0, w, 34 };
}

void SidePanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    g.setColour (colours::line);
    g.drawVerticalLine (0, 0.0f, (float) getHeight());
    g.drawHorizontalLine (34, 0.0f, (float) getWidth());

    for (int i = 0; i < tabs.size(); ++i)
    {
        auto r = tabBounds (i);
        g.setColour (i == current ? colours::text : colours::dim);
        g.setFont (fonts::ui (11.0f, fonts::Weight::semibold));
        g.drawText (tabs[i], r, juce::Justification::centred);

        if (i == current)
        {
            g.setColour (colours::accent);
            g.fillRect (r.getX() + 8, r.getBottom() - 2, r.getWidth() - 16, 2);
        }
    }

    static const char* titles[] = { "Effects library", "Your plugins", "Drum styles", "Song files" };
    static const char* lines[] = { "Reverb, echo, EQ, compression, amp sims and 60+ ready-made effects arrive with the mixer milestone.",
                                   "Your VST3 and Audio Unit plugins will be scanned and listed here.",
                                   "Ready-made beats (rock, pop, funk, hip-hop and more) you drag onto a drum track.",
                                   "Audio files in this song. Drag them onto a track." };

    auto body = getLocalBounds().withTrimmedTop (35).reduced (20, 0);
    auto block = body.withSizeKeepingCentre (body.getWidth(), 120).translated (0, -40);

    // The logo's waveform bars as a quiet empty-state mark
    auto bars = block.removeFromTop (34).withSizeKeepingCentre (44, 30);
    const float heights[] = { 0.35f, 0.65f, 1.0f, 0.65f, 0.35f };

    for (int i = 0; i < 5; ++i)
    {
        auto h = bars.getHeight() * heights[i];
        g.setColour (colours::line2);
        g.fillRoundedRectangle ((float) bars.getX() + i * 9.0f, bars.getCentreY() - h / 2, 5.0f, h, 2.5f);
    }

    block.removeFromTop (12);
    g.setColour (colours::text);
    g.setFont (fonts::ui (13.0f, fonts::Weight::semibold));
    g.drawText (titles[current], block.removeFromTop (20), juce::Justification::centred);
    g.setColour (colours::dim);
    g.setFont (fonts::ui (11.5f));
    g.drawFittedText (lines[current], block.removeFromTop (54), juce::Justification::centredTop, 4, 1.0f);
}

void SidePanel::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < tabs.size(); ++i)
        if (tabBounds (i).contains (e.getPosition()))
            current = i;

    repaint();
}
}
