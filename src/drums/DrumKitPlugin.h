#pragma once

#include "DrumKit.h"

namespace ts
{
namespace te = tracktion;

/** The drum instrument: first on a drum track, it turns the pattern clips' notes into sound.
    One-shot playback of the kit's sounds with velocity, stereo placement, and the open hat cut
    short by the closed hat, like a real hi-hat. No latency. The kit is rebuilt on the message
    thread and handed to the audio thread without locks. */
class DrumKitPlugin : public te::Plugin
{
public:
    explicit DrumKitPlugin (te::PluginCreationInfo);
    ~DrumKitPlugin() override;

    static const char* getPluginName()  { return "Drum Kit"; }
    static const char* xmlTypeName;

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    bool isSynth() override                             { return true; }
    bool takesMidiInput() override                      { return true; }
    bool takesAudioInput() override                     { return true; }
    bool producesAudioWhenNoAudioInput() override       { return true; }
    int getNumOutputChannelsGivenInputs (int) override  { return 2; }
    BusLayout getBusses() const override                { return BusLayout::singleStereoInOut(); }
    double getTailLength() const override               { return 3.0; }
    bool needsConstantBufferSize() override             { return false; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;

    /** "classic", "electronic", "studio" or "folder:<path>" (undoable). */
    juce::String getKit() const                         { return kitId.get(); }
    void setKit (const juce::String&);

    /** Plays one sound now (message thread), for trying sounds in the editor. */
    void audition (DrumVoice, int velocity = 100);

    /** The kit the audio thread will use next (for tests and the interface). */
    std::shared_ptr<const KitSamples> currentKit() const;

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void rebuildKit();
    void startVoice (int voice, float gain, int offset);
    void renderVoices (float* left, float* right, int start, int num);

    juce::CachedValue<juce::String> kitId;
    double sampleRate = 48000.0;

    // Handover: the message thread puts a new kit in `pending`; the audio thread takes it with a
    // try-lock and parks the old one in `retired`, which the message thread frees later.
    juce::SpinLock handoverLock;
    std::shared_ptr<const KitSamples> pending, retired, latest;
    std::shared_ptr<const KitSamples> active;   // audio thread only

    struct Playing
    {
        int voice = -1, position = 0, delay = 0, fadeLeft = -1;
        float gainL = 0.0f, gainR = 0.0f;
    };

    static constexpr int maxPlaying = 32, fadeSamples = 96;
    std::array<Playing, maxPlaying> playing;
    std::atomic<bool> clearVoices { false };   // set by reset() on the message thread
    juce::AbstractFifo auditionFifo { 32 };
    std::array<std::pair<int, int>, 32> auditions;
};
}
