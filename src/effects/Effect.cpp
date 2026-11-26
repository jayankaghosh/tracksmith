#include "Effect.h"

namespace ts
{
const juce::Identifier Effect::presetId ("tracksmithPreset");

Effect::Effect (te::PluginCreationInfo pci, const juce::String& id)
    : te::Plugin (pci), effectInfo (effects::find (id))
{
    jassert (effectInfo != nullptr);
    processor = effectInfo->create();

    auto* um = getUndoManager();

    for (auto& spec : effectInfo->params)
    {
        auto v = std::make_unique<juce::CachedValue<float>> (state, juce::Identifier (spec.id), um, spec.def);
        auto* p = addParam (spec.id, spec.name, spec.range(),
                            [unit = spec.unit, choices = spec.choices] (float x)
                            {
                                if (! choices.isEmpty())
                                    return choices[juce::jlimit (0, choices.size() - 1, juce::roundToInt (x))];

                                auto text = std::abs (x) >= 100.0f ? juce::String (juce::roundToInt (x)) : juce::String (x, 1);
                                return unit.isEmpty() ? text : text + " " + unit;
                            },
                            [] (const juce::String& s) { return s.getFloatValue(); });
        p->attachToCurrentValue (*v);
        parameters.push_back (p);
        values.push_back (std::move (v));
    }

    current.resize (parameters.size());
}

Effect::~Effect()
{
    notifyListenersOfDeletion();

    for (auto* p : parameters)
        p->detachFromCurrentValue();
}

void Effect::setPresetName (const juce::String& name, juce::UndoManager* um)
{
    state.setProperty (presetId, name, um);
}

void Effect::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    processor->prepare (info.sampleRate, info.blockSizeSamples, 2);
    dry.setSize (2, juce::jmax (info.blockSizeSamples, 64), false, false, true);
    wet.reset (info.sampleRate, 0.005);
    wet.setCurrentAndTargetValue (isEnabled() ? 1.0f : 0.0f);
    prepared = true;
}

void Effect::reset()
{
    processor->reset();
}

double Effect::getLatencySeconds()
{
    return processor->latencySeconds();
}

void Effect::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (! prepared || fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    wet.setTargetValue (isEnabled() ? 1.0f : 0.0f);

    if (! wet.isSmoothing() && wet.getTargetValue() == 0.0f)
        return; // fully bypassed

    for (size_t i = 0; i < parameters.size(); ++i)
        current[i] = parameters[i]->getCurrentValue();

    auto& buffer = *fc.destBuffer;
    auto start = fc.bufferStartSample;
    auto n = fc.bufferNumSamples;
    auto channels = juce::jmin (buffer.getNumChannels(), dry.getNumChannels());
    auto crossfading = wet.isSmoothing() && n <= dry.getNumSamples();

    if (crossfading)
        for (int ch = 0; ch < channels; ++ch)
            dry.copyFrom (ch, 0, buffer, ch, start, n);

    processor->process (buffer, start, n, current.data(), { sampleRate, currentBpm.load() });

    if (crossfading)
    {
        // 5 ms crossfade between dry and processed when switching the effect on or off.
        for (int i = 0; i < n; ++i)
        {
            auto w = wet.getNextValue();

            for (int ch = 0; ch < channels; ++ch)
            {
                auto* d = buffer.getWritePointer (ch, start);
                d[i] = w * d[i] + (1.0f - w) * dry.getSample (ch, i);
            }
        }
    }
    else
    {
        wet.skip (n);
    }
}

void Effect::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (size_t i = 0; i < values.size(); ++i)
    {
        auto id = juce::Identifier (effectInfo->params[i].id);

        if (v.hasProperty (id))
            values[i]->setValue ((float) v[id], nullptr);
    }

    for (auto* p : getAutomatableParameters())
        p->updateFromAttachedValue();
}
}
