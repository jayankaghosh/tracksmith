#pragma once

#include "Theme.h"
#include "video/VideoLook.h"

namespace ts
{
/** The Video window's look: preset chips (Natural, Studio, Moody, Warm, then Custom once a slider moved),
    eight sliders around the preset (double-click puts one back to 0) and Back to preset. */
class VideoLookPanel : public juce::Component
{
public:
    VideoLookPanel();

    /** Shows `look` (no onChange). */
    void setLook (const LookSettings&);
    std::function<void (const LookSettings&)> onChange;
    bool isDragging() const;

    /** The height the panel needs at its width. */
    int idealHeight() const { return 26 + chipsHeight + 8 + 8 * rowHeight + 8 + 22; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Chip : juce::Button
    {
        explicit Chip (const juce::String& text) : juce::Button (text) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        void paintButton (juce::Graphics&, bool over, bool down) override;
        bool base = false;   // the preset under a Custom look
    };

    static constexpr int chipsHeight = 26, rowHeight = 24;

    float* valueOf (LookSettings&, int index);
    void changed();
    void refresh();

    LookSettings look;
    juce::OwnedArray<Chip> chips;   // the presets, then Custom
    juce::OwnedArray<juce::Slider> sliders;
    juce::OwnedArray<juce::Label> names, values;
    juce::HyperlinkButton backToPreset { "Back to preset", {} };
};
}
