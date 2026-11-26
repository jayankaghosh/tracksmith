#pragma once

#include "core/Session.h"

namespace ts
{
/** The controls on the left of each track: name, arm, monitor, input, solo, mute, volume. */
class TrackHeader : public juce::Component
{
public:
    TrackHeader (Session&, int trackIndex);

    /** Re-reads the track's state (called regularly by the arrange view). */
    void refresh();

    std::function<void (int trackIndex)> onDeleteRequested;
    std::function<void (int trackIndex)> onArmWithoutInput;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int width = 260;

private:
    void rebuildInputList();
    te::AudioTrack* track() const { return session.track (index); }

    Session& session;
    const int index;

    juce::Label nameLabel;
    juce::TextButton armButton { "R" }, monitorButton { "Auto" }, soloButton { "S" }, muteButton { "M" }, deleteButton { "x" };
    juce::ComboBox inputBox;
    juce::Slider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::StringArray listedInputs;
};
}
