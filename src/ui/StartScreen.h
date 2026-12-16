#pragma once

#include "Theme.h"

namespace ts
{
/** The first thing Tracksmith shows: Studio (record, edit and mix), Karaoke (sing along to a song) or Video (a song and a camera video together). */
class StartScreen : public juce::Component
{
public:
    enum class Mode { studio, karaoke, video };

    StartScreen();
    std::function<void (Mode)> onChoose;
    std::function<void()> onSetup;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Card : juce::Button
    {
        Card (const juce::String& title, const juce::String& text, juce::Colour accent);
        void paintButton (juce::Graphics&, bool over, bool down) override;
        juce::String title, text;
        juce::Colour accent;
    };

    Card studio { "Studio", "Record, edit and mix songs with tracks, effects, drums and plugins.", colours::accent },
         karaoke { "Karaoke", "Pick any song and sing along: the vocals are taken out, the lyrics scroll with the music, "
                              "and your voice is made to sound like the record.", colours::pink },
         video { "Video", "Put your song and your camera together: synced, trimmed, faded, vertical for Reels, and graded.", colours::teal };
    juce::HyperlinkButton setupLink { "Setup...", {} };
};

/** The window holding the start screen. */
class StartWindow : public juce::DocumentWindow
{
public:
    StartWindow (std::function<void (StartScreen::Mode)> onChoose, std::function<void()> onSetup);
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};
}
