#pragma once

#include "EffectPanel.h"
#include "core/Selection.h"

namespace ts
{
/** The selected track's effect chain (or the master's): cards to bypass, remove and drag into a new
    order, an "Add effect" card, and the controls of the chosen effect underneath.
    Effects and chains can be dragged in from the library to an exact spot, and a card dragged off
    the rack is removed (undoable). */
/** Runs `add` on the chain the user means: when part of a recording is dragged across, that part is
    split out into its own clip (which becomes the selection) and gets it; otherwise `fallback`. */
te::Plugin* addToChosenChain (Session&, Selection&, Session::ChainRef fallback,
                              const std::function<te::Plugin* (Session::ChainRef)>& add);

class EffectsRack : public juce::Component,
                    public juce::DragAndDropTarget,
                    private juce::ChangeListener,
                    private juce::Timer
{
public:
    EffectsRack (Session&, Selection&);
    ~EffectsRack() override;

    /** The chain shown: the master (-1), the selected track's, or a recording part's own. */
    Session::ChainRef target() const;

    std::function<void (const juce::String&)> onMessage;
    /** Finds an installed plugin by identifier (for drops from the Plugins tab). */
    std::function<std::unique_ptr<juce::PluginDescription> (const juce::String&)> findPlugin;
    /** Opens a third-party plugin's own window. */
    std::function<void (te::Plugin&)> onOpenPlugin;

    /** Opens the add-effect menu for the current target. */
    void showAddMenu();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // Effects dragged in from the library
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    static constexpr int cardWidth = 150, cardHeight = 46;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuild();
    juce::Rectangle<int> cardBounds (int index) const;
    int cardAt (juce::Point<int>) const;
    /** Gap (0 = before the first card, size = after the last) nearest to an x position. */
    int gapAt (int x) const;
    /** Pulled far enough off the cards to mean "remove". */
    bool isOutside (juce::Point<int>) const;
    void paintGap (juce::Graphics&, int gap) const;
    void openPanel (te::Plugin*);
    bool refuseWhileRecording();

    Session& session;
    Selection& selection;
    juce::Array<te::Plugin*> chain;
    juce::Array<te::Plugin::Ptr> held;              // keeps plugins alive while shown
    std::unique_ptr<EffectPanel> panel;
    te::Plugin* open = nullptr;
    juce::TextButton masterButton { "Master" }, openPluginButton { "Open plugin window" };
    bool showMaster = false;
    int dragFrom = -1, dragTo = -1, dropGap = -1;
    bool draggingCard = false, dragOutside = false;
    juce::Point<int> dragPos, grabOffset;
    juce::Rectangle<int> cardsArea, addCard;
    juce::String lastSignature;
};
}
