#pragma once

#include "EffectPanel.h"
#include "core/Selection.h"

namespace ts
{
/** The selected track's effect chain (or the master's): cards to bypass, remove and drag into a new
    order, an "Add effect" card, and the controls of the chosen effect underneath. */
class EffectsRack : public juce::Component,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    EffectsRack (Session&, Selection&);
    ~EffectsRack() override;

    /** -1 = master. */
    int target() const;

    std::function<void (const juce::String&)> onMessage;

    /** Opens the add-effect menu for the current target. */
    void showAddMenu();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int cardWidth = 150, cardHeight = 46;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuild();
    juce::Rectangle<int> cardBounds (int index) const;
    int cardAt (juce::Point<int>) const;
    void openPanel (te::Plugin*);
    bool refuseWhileRecording();

    Session& session;
    Selection& selection;
    juce::Array<te::Plugin*> chain;
    juce::Array<te::Plugin::Ptr> held;              // keeps plugins alive while shown
    std::unique_ptr<EffectPanel> panel;
    te::Plugin* open = nullptr;
    juce::TextButton masterButton { "Master" };
    bool showMaster = false;
    int dragFrom = -1, dragTo = -1;
    juce::Rectangle<int> cardsArea, addCard;
    juce::String lastSignature;
};
}
