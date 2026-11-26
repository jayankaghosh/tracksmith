#pragma once

#include "Registry.h"

namespace ts
{
/** A Tracksmith effect inside Tracktion: its controls are Tracktion parameters (saved with the song,
    automatable later) and its sound comes from the Processor the registry provides. */
class Effect : public te::Plugin
{
public:
    Effect (te::PluginCreationInfo, const juce::String& effectId);
    ~Effect() override;

    const EffectInfo& info() const { return *effectInfo; }

    /** Name of the preset last applied (empty if the user changed things since). */
    juce::String presetName() const { return state[presetId].toString(); }
    void setPresetName (const juce::String& name, juce::UndoManager*);

    /** Song tempo for synced times; set from the message thread. */
    void setBpm (double bpm) { currentBpm.store (bpm); }

    // te::Plugin
    juce::String getName() const override                  { return effectInfo->name; }
    juce::String getPluginType() override                   { return effects::pluginTypeFor (effectInfo->id); }
    juce::String getSelectableDescription() override        { return effectInfo->name; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    BusLayout getBusses() const override                    { return BusLayout::singlePassThrough(); }
    double getLatencySeconds() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;
    bool needsConstantBufferSize() override                 { return false; }

    static const juce::Identifier presetId;

private:
    const EffectInfo* effectInfo;
    std::unique_ptr<Processor> processor;
    std::vector<std::unique_ptr<juce::CachedValue<float>>> values;
    std::vector<te::AutomatableParameter*> parameters;
    std::vector<float> current;                // parameter values for this block
    juce::AudioBuffer<float> dry;              // for the bypass crossfade
    juce::LinearSmoothedValue<float> wet;      // 1 = effect on, 0 = bypassed
    double sampleRate = 48000.0;
    std::atomic<double> currentBpm { 120.0 };
    bool prepared = false;
};
}
