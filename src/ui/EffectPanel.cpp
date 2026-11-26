#include "EffectPanel.h"

namespace ts
{
ParamKnob::ParamKnob (Session& s, te::Plugin& plugin, const ParamSpec& p)
    : session (s), param (plugin.getAutomatableParameterByID (p.id)), spec (p)
{
    if (! spec.choices.isEmpty())
    {
        addAndMakeVisible (choice);
        choice.setWantsKeyboardFocus (false);

        for (int i = 0; i < spec.choices.size(); ++i)
            choice.addItem (spec.choices[i], i + 1);

        choice.onChange = [this]
        {
            session.beginGesture ("Change " + spec.name);
            sendValue ((float) (choice.getSelectedId() - 1));
            session.endGesture();
        };
    }
    else
    {
        addAndMakeVisible (knob);
        knob.setWantsKeyboardFocus (false);
        knob.setNormalisableRange ({ (double) spec.range().start, (double) spec.range().end, 0.0, (double) spec.range().skew });
        knob.setDoubleClickReturnValue (true, spec.def);
        knob.setVelocityModeParameters (0.4, 1, 0.05, true, juce::ModifierKeys::commandModifier);
        knob.onDragStart = [this] { session.beginGesture ("Change " + spec.name); };
        knob.onDragEnd = [this] { session.endGesture(); };
        knob.onValueChange = [this] { sendValue ((float) knob.getValue()); repaint(); };
    }

    setTooltip (spec.name);
    timerCallback();
    startTimerHz (10);
}

void ParamKnob::sendValue (float v)
{
    if (param != nullptr && ! session.isRecording())
        param->setParameter (v, juce::sendNotification);
}

void ParamKnob::timerCallback()
{
    if (param == nullptr)
        return;

    auto v = param->getCurrentValue();

    if (! spec.choices.isEmpty())
        choice.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification);
    else if (! knob.isMouseButtonDown() && std::abs (knob.getValue() - v) > 1.0e-6)
    {
        knob.setValue (v, juce::dontSendNotification);
        repaint();
    }
}

void ParamKnob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (colours::dim);
    g.setFont (fonts::ui (10.5f, fonts::Weight::medium));
    g.drawFittedText (spec.name, r.removeFromTop (16), juce::Justification::centred, 1, 0.8f);

    if (spec.choices.isEmpty() && param != nullptr)
    {
        g.setColour (colours::text);
        g.setFont (fonts::mono (10.5f, fonts::Weight::medium));
        g.drawText (param->valueToString (param->getCurrentValue()), r.removeFromBottom (16), juce::Justification::centred);
    }
}

void ParamKnob::resized()
{
    auto r = getLocalBounds().withTrimmedTop (16);

    if (! spec.choices.isEmpty())
        choice.setBounds (r.withSizeKeepingCentre (getWidth() - 2, 24));
    else
        knob.setBounds (r.withTrimmedBottom (16).withSizeKeepingCentre (48, 48));
}

//==============================================================================
EffectPanel::EffectPanel (Session& s, te::Plugin& p) : session (s), effect (p)
{
    addAndMakeVisible (presetBox);
    presetBox.setWantsKeyboardFocus (false);
    presetBox.setTooltip ("Presets");
    presetBox.onChange = [this]
    {
        auto* fx = dynamic_cast<Effect*> (&effect);

        if (fx != nullptr && presetBox.getSelectedId() > 1)
            session.applyPreset (effect, fx->info().presets[(size_t) presetBox.getSelectedId() - 2].name);
    };
    refreshPresetBox();

    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&knobHolder, false);
    viewport.setScrollBarsShown (false, true);
    viewport.setScrollBarThickness (6);

    if (auto* fx = dynamic_cast<Effect*> (&effect))
        for (auto& spec : fx->info().params)
            knobHolder.addAndMakeVisible (knobs.add (new ParamKnob (session, effect, spec)));
}

void EffectPanel::refreshPresetBox()
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addItem ("Presets", 1);

    if (auto* fx = dynamic_cast<Effect*> (&effect))
    {
        for (size_t i = 0; i < fx->info().presets.size(); ++i)
            presetBox.addItem (fx->info().presets[i].name, (int) i + 2);

        auto current = fx->presetName();
        auto selected = 1;

        for (size_t i = 0; i < fx->info().presets.size(); ++i)
            if (fx->info().presets[i].name == current)
                selected = (int) i + 2;

        presetBox.setSelectedId (selected, juce::dontSendNotification);
    }
}

void EffectPanel::paint (juce::Graphics& g)
{
    g.setColour (colours::text);
    g.setFont (fonts::ui (13.0f, fonts::Weight::semibold));
    g.drawText (effect.getName(), getLocalBounds().removeFromTop (26).withTrimmedLeft (2), juce::Justification::centredLeft);
}

void EffectPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (26);
    presetBox.setBounds (top.removeFromRight (180).reduced (0, 1));
    r.removeFromTop (4);
    viewport.setBounds (r);

    auto h = juce::jmin (r.getHeight(), ParamKnob::height);
    int x = 0;

    for (auto* k : knobs)
    {
        auto w = k->preferredWidth();
        k->setBounds (x, 0, w, h);
        x += w + 8;
    }

    knobHolder.setSize (juce::jmax (r.getWidth(), x), h);
}
}
