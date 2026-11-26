#include "Effect.h"

namespace ts
{
const juce::Identifier Effect::presetId ("tracksmithPreset");
const juce::Identifier Effect::bypassedId ("tracksmithBypassed");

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
    bypassed.referTo (state, bypassedId, um, false);

    // Songs saved before effects had their own bypass used Tracktion's switch; carry it over.
    if (! state.getProperty (te::IDs::enabled, true))
    {
        bypassed.setValue (true, nullptr);
        state.setProperty (te::IDs::enabled, true, nullptr);
    }
}

Effect::~Effect()
{
    notifyListenersOfDeletion();

    for (auto& p : parameters)
        p->detachFromCurrentValue();
}

void Effect::setBypassed (bool b, juce::UndoManager* um)
{
    bypassed.setValue (b, um);
}

void Effect::setPresetName (const juce::String& name, juce::UndoManager* um)
{
    state.setProperty (presetId, name, um);
}

void Effect::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    processor->prepare (info.sampleRate, info.blockSizeSamples, 2);
    latencySamples = (int) std::lround (processor->latencySeconds() * info.sampleRate);
    dry.setSize (2, juce::jmax (info.blockSizeSamples, 64), false, false, true);

    for (auto& d : dryDelay)
        d.prepare (latencySamples + 4);

    wet.reset (info.sampleRate, 0.005);
    wet.setCurrentAndTargetValue (isBypassed() ? 0.0f : 1.0f);
    stale = isBypassed();
    prepared = true;
}

void Effect::reset()
{
    processor->reset();

    for (auto& d : dryDelay)
        d.reset();
}

double Effect::getLatencySeconds()
{
    return isPaused() ? 0.0 : processor->latencySeconds();
}

void Effect::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (! prepared || fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    if (isPaused())
    {
        stale = true;  // straight through, no delay, while a take records
        return;
    }

    wet.setTargetValue (isBypassed() ? 0.0f : 1.0f);

    for (size_t i = 0; i < parameters.size(); ++i)
        current[i] = parameters[i]->getCurrentValue();

    auto& buffer = *fc.destBuffer;
    auto channels = juce::jmin (buffer.getNumChannels(), 2);

    for (int done = 0; done < fc.bufferNumSamples; done += dry.getNumSamples())
    {
        auto start = fc.bufferStartSample + done;
        auto n = juce::jmin (dry.getNumSamples(), fc.bufferNumSamples - done);

        // The dry signal, delayed by the effect's latency so both line up.
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* in = buffer.getReadPointer (ch, start);
            auto* d = dry.getWritePointer (ch);

            if (latencySamples == 0)
                juce::FloatVectorOperations::copy (d, in, n);
            else
                for (int i = 0; i < n; ++i)
                {
                    dryDelay[(size_t) ch].push (in[i]);
                    d[i] = dryDelay[(size_t) ch].read ((float) latencySamples);
                }
        }

        if (! wet.isSmoothing() && wet.getTargetValue() == 0.0f)
        {
            // Fully bypassed: the processor sits out and the delayed dry signal plays.
            for (int ch = 0; ch < channels; ++ch)
                buffer.copyFrom (ch, start, dry, ch, 0, n);

            stale = true;
            continue;
        }

        if (stale)
        {
            processor->reset();
            stale = false;
        }

        processor->process (buffer, start, n, current.data(), { sampleRate, currentBpm.load() });

        if (wet.isSmoothing())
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

    if (v.hasProperty (bypassedId))
        bypassed.setValue ((bool) v[bypassedId], nullptr);

    for (auto* p : getAutomatableParameters())
        p->updateFromAttachedValue();
}
}
