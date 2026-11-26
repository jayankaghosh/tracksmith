#pragma once

#include "Processor.h"

namespace ts
{
namespace te = tracktion;

/** One control of an effect. Choice parameters have `choices` and step through whole numbers. */
struct ParamSpec
{
    juce::String id, name, unit;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float skewCentre = 0.0f;           // value at the middle of the knob (0 = linear)
    juce::StringArray choices;         // non-empty for switches and selectors

    juce::NormalisableRange<float> range() const
    {
        if (! choices.isEmpty())
            return { 0.0f, (float) choices.size() - 1.0f, 1.0f };

        juce::NormalisableRange<float> r (min, max);

        if (skewCentre > min && skewCentre < max)
            r.setSkewForCentre (skewCentre);

        return r;
    }
};

struct Preset
{
    juce::String name;
    std::vector<std::pair<juce::String, float>> values;
};

struct EffectInfo
{
    juce::String id, name, category, description;
    std::vector<ParamSpec> params;
    std::vector<Preset> presets;
    std::function<std::unique_ptr<Processor>()> create;

    int indexOf (const juce::String& paramId) const
    {
        for (size_t i = 0; i < params.size(); ++i)
            if (params[i].id == paramId)
                return (int) i;

        return -1;
    }
};

/** A ready-made chain of effects with presets (e.g. "Vocal"). */
struct ChainPreset
{
    juce::String name, description;
    std::vector<std::pair<juce::String, juce::String>> steps; // effect id, preset name
};

namespace effects
{
    /** Every built-in effect, in browser order. */
    const std::vector<EffectInfo>& catalogue();
    const EffectInfo* find (const juce::String& id);

    /** Ready-made chains. */
    const std::vector<ChainPreset>& chains();

    /** Category names in browser order. */
    juce::StringArray categories();

    /** The Tracktion plugin type name for an effect id ("tracksmith.reverb"). */
    juce::String pluginTypeFor (const juce::String& effectId);

    /** Registers every effect with Tracktion so songs can create and load them. */
    void registerAll (te::Engine&);
}
}
