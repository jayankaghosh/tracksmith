#include "StartScreen.h"

namespace ts
{
StartScreen::Card::Card (const juce::String& t, const juce::String& body, juce::Colour c)
    : juce::Button (t), title (t), text (body), accent (c)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void StartScreen::Card::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (over ? colours::raised2 : colours::raised);
    g.fillRoundedRectangle (r, 14.0f);
    g.setColour (over || down ? accent : colours::line);
    g.drawRoundedRectangle (r, 14.0f, over ? 2.0f : 1.0f);

    auto area = getLocalBounds().reduced (28);
    auto stripe = area.removeFromTop (6).withWidth (48);
    g.setColour (accent);
    g.fillRoundedRectangle (stripe.toFloat(), 3.0f);
    area.removeFromTop (18);

    g.setColour (colours::text);
    g.setFont (fonts::ui (28.0f, fonts::Weight::bold));
    g.drawText (title, area.removeFromTop (38), juce::Justification::centredLeft);
    area.removeFromTop (8);

    g.setColour (colours::dim);
    g.setFont (fonts::ui (15.0f));
    g.drawFittedText (text, area.removeFromTop (130), juce::Justification::topLeft, 6, 1.0f);
}

StartScreen::StartScreen()
{
    studio.onClick = [this] { if (onChoose) onChoose (Mode::studio); };
    karaoke.onClick = [this] { if (onChoose) onChoose (Mode::karaoke); };
    video.onClick = [this] { if (onChoose) onChoose (Mode::video); };
    addAndMakeVisible (studio);
    addAndMakeVisible (karaoke);
    addAndMakeVisible (video);
    setupLink.setColour (juce::HyperlinkButton::textColourId, colours::dim);
    setupLink.onClick = [this] { if (onSetup) onSetup(); };
    addAndMakeVisible (setupLink);
    setSize (1080, 520);
}

void StartScreen::paint (juce::Graphics& g)
{
    g.fillAll (colours::base);
    auto top = getLocalBounds().removeFromTop (190).reduced (0, 40);
    auto logo = top.removeFromTop (64).withSizeKeepingCentre (64, 64);

    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (logo.toFloat(), 14.0f);
        g.reduceClipRegion (clip);
        g.drawImage (logoImage(), logo.toFloat(), juce::RectanglePlacement::fillDestination);
    }

    g.setColour (colours::text);
    g.setFont (fonts::ui (24.0f, fonts::Weight::semibold));
    g.drawText ("What would you like to do?", top.withTrimmedTop (14), juce::Justification::centredTop);
}

void StartScreen::resized()
{
    setupLink.setBounds (getLocalBounds().removeFromBottom (40).withSizeKeepingCentre (120, 24));
    auto r = getLocalBounds().withTrimmedTop (190).reduced (48, 0).withTrimmedBottom (48);
    auto gap = 24;
    auto w = (r.getWidth() - 2 * gap) / 3;
    studio.setBounds (r.removeFromLeft (w));
    r.removeFromLeft (gap);
    karaoke.setBounds (r.removeFromLeft (w));
    r.removeFromLeft (gap);
    video.setBounds (r);
}

StartWindow::StartWindow (std::function<void (StartScreen::Mode)> onChoose, std::function<void()> onSetup)
    : juce::DocumentWindow ("Tracksmith", colours::base, DocumentWindow::closeButton | DocumentWindow::minimiseButton)
{
    auto* screen = new StartScreen();
    screen->onChoose = std::move (onChoose);
    screen->onSetup = std::move (onSetup);
    setUsingNativeTitleBar (true);
    setContentOwned (screen, true);
    centreWithSize (getWidth(), getHeight());
    setResizable (false, false);
    setVisible (true);
}
}
