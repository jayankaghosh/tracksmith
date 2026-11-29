#pragma once

#include "Stage.h"

namespace ts
{
/** Setup: everything Tracksmith needs beyond itself, each checked and, when missing, installed with
    one click (from its official source, checked where the source publishes a checksum). Shown on
    first launch when something is missing, and any time from the menu. */
class SetupPanel : public juce::Component,
                   private juce::Timer
{
public:
    SetupPanel();
    ~SetupPanel() override;

    /** True when everything needed is in place. */
    static bool everythingReady();

    std::function<void()> onDone;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Item;
    void timerCallback() override;
    void refresh();

    stage::StageLook look;
    juce::OwnedArray<Item> items;
    juce::TextButton doneButton { "Done" };
};

class SetupWindow : public juce::DocumentWindow
{
public:
    SetupWindow();
    void closeButtonPressed() override;
    std::function<void()> onClosed;
};
}
