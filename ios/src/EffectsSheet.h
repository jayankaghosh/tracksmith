#pragma once

#include "MobileContext.h"

namespace ts::ios
{
/** The effects on one track, full screen: a card per effect (tap to open its controls, switch to bypass,
    x to remove), and the built-in effects, presets and ready-made chains to add. */
class EffectsSheet : public juce::Component
{
public:
    EffectsSheet (Session&, int track, const juce::String& title, const juce::String& subtitle);
    ~EffectsSheet() override;

    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Card;
    void rebuild();
    void addEffectMenu();
    void chainMenu();

    Session& session;
    int track;
    juce::String title, subtitle;
    juce::TextButton done { "Done" }, add { "Add effect" }, chains { "Ready chains" };
    juce::Viewport view;
    juce::Component list;
    juce::OwnedArray<Card> cards;
    juce::String expanded;   // the effect whose controls are open (its item id)
};
}
