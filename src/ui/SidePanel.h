#pragma once

#include "Widgets.h"

namespace ts
{
/** Right-hand browser with tabs. Effects, plugins and drum styles arrive in later milestones;
    until then each tab says what will live there. */
class SidePanel : public juce::Component
{
public:
    SidePanel();

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int width = 240;

private:
    juce::Rectangle<int> tabBounds (int index) const;

    juce::StringArray tabs { "Effects", "Plugins", "Drums", "Files" };
    int current = 0;
};
}
