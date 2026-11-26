#pragma once

#include "Widgets.h"
#include "effects/Registry.h"

namespace ts
{
/** Right-hand browser with tabs. Effects, plugins and drum styles arrive in later milestones;
    until then each tab says what will live there. */
class SidePanel : public juce::Component
{
public:
    SidePanel();
    ~SidePanel() override;

    /** Double-clicking an effect (id) or a chain ("chain:<name>") asks to add it to the selected track. */
    std::function<void (const juce::String&)> onAdd;
    /** An effect or chain started being dragged out of the library. */
    std::function<void()> onDragStarted;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    /** A component that fills a tab (the Drums tab's library). Null clears it. Not owned. */
    void setTabContent (int tab, juce::Component*);
    void showTab (int tab) { current = juce::jlimit (0, tabs.size() - 1, tab); resized(); repaint(); }

    static constexpr int width = 240;

private:
    class EffectList;
    juce::Rectangle<int> tabBounds (int index) const;

    juce::StringArray tabs { "Effects", "Plugins", "Drums", "Files" };
    int current = 0;
    juce::TextEditor search;
    std::unique_ptr<EffectList> list;
    juce::Viewport viewport;
    std::map<int, juce::Component::SafePointer<juce::Component>> tabContent;
};
}
