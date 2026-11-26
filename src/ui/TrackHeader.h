#pragma once

#include "Widgets.h"
#include "core/Session.h"
#include "core/Selection.h"

namespace ts
{
/** The controls on the left of each track: colour, name, R/S/M, delete, input and a live meter. */
class TrackHeader : public juce::Component
{
public:
    TrackHeader (Session&, Selection&, int trackIndex);

    /** Re-reads the track's state (called regularly by the arrange view). */
    void refresh();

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
    std::unique_ptr<juce::FileChooser> kitChooser;
    LevelMeter meter { LevelMeter::Orientation::horizontal, 1 };
    juce::StringArray listedInputs;
    juce::Rectangle<int> chipRow, volumeArea;
    juce::String volumeText;
    ChildEvents childEvents { *this };
};
}
