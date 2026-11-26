#pragma once

#include "Widgets.h"
#include "core/Session.h"
#include "effects/Effect.h"

namespace ts
{
/** One effect control: a rotary knob (or a selector for choices) with its name and value.
    A drag is one undo step; Cmd-drag is fine; double-click resets to the default. */
class ParamKnob : public juce::Component,
                  public juce::SettableTooltipClient,
                  private juce::Timer
{
public:
    ParamKnob (Session&, te::Plugin&, const ParamSpec&);

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int width = 64, height = 86;
    /** Selectors need room for their text. */
    int preferredWidth() const { return spec.choices.isEmpty() ? width : 112; }

private:
    void timerCallback() override;
    void sendValue (float);

    Session& session;
    te::AutomatableParameter::Ptr param;
    ParamSpec spec;
    juce::Slider knob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::ComboBox choice;
};

/** Every control of one effect plus its preset menu. */
class EffectPanel : public juce::Component
{
public:
    EffectPanel (Session&, te::Plugin&);

    void paint (juce::Graphics&) override;
    void resized() override;

    te::Plugin& plugin() { return effect; }

private:
    void refreshPresetBox();

    Session& session;
    te::Plugin& effect;
    juce::ComboBox presetBox;
    juce::OwnedArray<ParamKnob> knobs;
    juce::Viewport viewport;
    juce::Component knobHolder;
};
}
