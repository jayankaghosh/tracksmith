#pragma once

#include "Loudness.h"
#include <deque>

namespace ts
{
namespace te = tracktion;

/** Live loudness: momentary (400 ms), short-term (3 s) and integrated (since play started), in LUFS. */
struct LiveLoudness
{
    double momentary = -std::numeric_limits<double>::infinity();
    double shortTerm = -std::numeric_limits<double>::infinity();
    double integrated = -std::numeric_limits<double>::infinity();
};

/** Hidden plugin at the end of the master chain that measures what you hear. The audio thread only
    K-weights, sums and pushes one number per 100 ms into a lock-free FIFO; the maths runs in collect(). */
class LoudnessMeterPlugin : public te::Plugin
{
public:
    explicit LoudnessMeterPlugin (te::PluginCreationInfo);
    ~LoudnessMeterPlugin() override;

    static const char* getPluginName()  { return "Loudness Meter"; }
    static const char* xmlTypeName;

    juce::String getName() const override               { return getPluginName(); }
    juce::String getPluginType() override               { return xmlTypeName; }
    juce::String getSelectableDescription() override    { return getName(); }
    void initialise (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void applyToBuffer (const te::PluginRenderContext&) override;
    BusLayout getBusses() const override                { return BusLayout::singlePassThrough(); }
    bool needsConstantBufferSize() override             { return false; }

    /** Message thread: takes the blocks measured since last time and returns the readings. */
    LiveLoudness collect();
    void resetIntegrated();

private:
    static constexpr int fifoSize = 1024;
    juce::AbstractFifo fifo { fifoSize };
    std::array<float, fifoSize> energies {};

    // Audio thread
    KWeighting weighting;
    double blockSum = 0.0;
    int blockCount = 0, blockLength = 4800;

    // Message thread
    std::deque<double> recent;                 // last 30 blocks (3 s)
    std::vector<double> gatingBlocks;          // 400 ms energies since the last reset, for integrated
    std::atomic<bool> resetPending { false };
};
}
