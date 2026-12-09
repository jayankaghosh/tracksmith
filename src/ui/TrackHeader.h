#pragma once

#include "Widgets.h"
#include "core/Session.h"
#include "core/Selection.h"
#include "core/InputPeaks.h"

namespace ts
{
/** The controls on the left of each track: colour, name, R/S/M, delete, input and a live meter. */
class TrackHeader : public juce::Component
{
public:
    TrackHeader (Session&, Selection&, int trackIndex);

    /** Re-reads the track's state (called regularly by the arrange view). */
    void refresh();

    /** Reads the input's raw level for the light next to the input (called every frame). */
    void updateInputLight();

    std::function<void (int trackIndex)> onDeleteRequested;
    std::function<void (int trackIndex)> onArmWithoutInput;
    std::function<void (int trackIndex)> onMenuRequested;
    std::function<void (int trackIndex, juce::Component& anchor)> onTunerRequested;
    std::function<void (int trackIndex)> onShowEffects;

    /** Opens the name for editing. */
    void startRename() { nameLabel.showEditor(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    /** A click on the header: chooses this track, or adds it (Cmd) or a run up to it (Shift). */
    void choose (const juce::ModifierKeys&);
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int width = 240;

private:
    void rebuildInputList();
    void updateHover();

    /** Hears mouse events on the child controls (the header's own events arrive directly). */
    struct ChildEvents : juce::MouseListener
    {
        explicit ChildEvents (TrackHeader& h) : header (h) {}
        void mouseEnter (const juce::MouseEvent& e) override;
        void mouseExit (const juce::MouseEvent& e) override;
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
        TrackHeader& header;
    };
    void layoutChips();
    te::AudioTrack* track() const { return session.track (index); }

    Session& session;
    Selection& selection;
    const int index;

    juce::Label nameLabel;
    Toggle armButton { "R", colours::record }, soloButton { "S", colours::solo, juce::Colours::black },
           muteButton { "M", colours::mute, juce::Colours::black };
    IconButton deleteButton { "Delete track", icons::cross() };
    juce::ComboBox inputBox;
    IconButton tunerButton { "Tuner", icons::tuningFork() };
    juce::TextButton fxBadge, kitChip;
    LevelMeter meter { LevelMeter::Orientation::horizontal, 1 };

    /** The input's level as it arrives, before any effect: green, amber when loud, red when it clips
        (red stays lit for a few seconds so it isn't missed). */
    struct InputLightDot : juce::Component, juce::SettableTooltipClient
    {
        InputLight state = InputLight::off;
        void paint (juce::Graphics&) override;
    } inputLight;
    double clipLitUntilMs = 0.0;
    juce::StringArray listedInputs;
    juce::Rectangle<int> chipRow, volumeArea;
    juce::String volumeText;
    ChildEvents childEvents { *this };
};
}
