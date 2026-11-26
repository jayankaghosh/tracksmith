#pragma once

#include "Registry.h"
#include "dsp/Biquad.h"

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

    /** Bypass is the effect's own switch (saved, undoable). Tracktion always sees the effect as on, so a
        bypassed effect still delays its dry signal by its latency and the track stays in time. */
    bool isBypassed() const { return bypassed.get(); }
    void setBypassed (bool, juce::UndoManager*);

    /** Low-latency recording: a paused effect passes audio straight through and reports no delay
        (the playback graph must be rebuilt after changing this). Never saved with the song. */
    void setPaused (bool p) { paused.store (p); }
    bool isPaused() const { return paused.load(); }

    /** Song tempo for synced times; set from the message thread. */
    void setBpm (double bpm) { currentBpm.store (bpm); }

    // te::Plugin
    juce::String getName() const override                  { return effectInfo->name; }
    juce::String getPluginType() override                   { return effects::pluginTypeFor (effectInfo->id); }
    juce::String getSelectableDescription() override        { return effectInfo->name; }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    /** Stereo in and out: Tracktion then feeds a mono recording to both sides, so a voice stays centred. */
    BusLayout getBusses() const override
    {
        return BusLayout::singleInOut (te::ChannelConfiguration::stereo(), te::ChannelConfiguration::stereo());
    }
    double getLatencySeconds() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;
    bool needsConstantBufferSize() override                 { return false; }

    static const juce::Identifier presetId, bypassedId;

private:
    const EffectInfo* effectInfo;
    std::unique_ptr<Processor> processor;
    std::vector<std::unique_ptr<juce::CachedValue<float>>> values;
    std::vector<te::AutomatableParameter::Ptr> parameters; // shared with Tracktion, which frees its own references first
    std::vector<float> current;                // parameter values for this block
    juce::CachedValue<bool> bypassed;
    std::atomic<bool> paused { false };
    juce::AudioBuffer<float> dry;              // dry signal, delayed to line up with the processed one
    std::array<dsp::DelayLine, 2> dryDelay;
    int latencySamples = 0;
    bool stale = false;                        // the processor sat out while bypassed; reset before it plays again
    juce::LinearSmoothedValue<float> wet;      // 1 = effect on, 0 = bypassed
    double sampleRate = 48000.0;
    std::atomic<double> currentBpm { 120.0 };
    bool prepared = false;
};
}
