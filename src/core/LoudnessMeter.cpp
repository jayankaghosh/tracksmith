#include "LoudnessMeter.h"

namespace ts
{
const char* LoudnessMeterPlugin::xmlTypeName = "tracksmith.loudnessmeter";

namespace
{
    double toLufs (double meanSquare)
    {
        return meanSquare > 0.0 ? -0.691 + 10.0 * std::log10 (meanSquare) : -std::numeric_limits<double>::infinity();
    }
}

LoudnessMeterPlugin::LoudnessMeterPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}

LoudnessMeterPlugin::~LoudnessMeterPlugin()
{
    notifyListenersOfDeletion();
}

void LoudnessMeterPlugin::initialise (const te::PluginInitialisationInfo& info)
{
    weighting.prepare (info.sampleRate);
    blockLength = juce::jmax (1, (int) std::lround (info.sampleRate * 0.1));
    blockSum = 0.0;
    blockCount = 0;
}

void LoudnessMeterPlugin::reset()
{
    weighting.reset();
    blockSum = 0.0;
    blockCount = 0;
}

void LoudnessMeterPlugin::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0)
        return;

    auto& buffer = *fc.destBuffer;
    auto channels = juce::jmin (2, buffer.getNumChannels());

    for (int i = 0; i < fc.bufferNumSamples; ++i)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            auto y = (double) weighting.process (buffer.getSample (ch, fc.bufferStartSample + i), ch);
            blockSum += y * y;
        }

        if (++blockCount >= blockLength)
        {
            // One mean-square value per 100 ms; dropped (not waited for) if the reader is behind.
            auto scope = fifo.write (1);
            if (scope.blockSize1 > 0) energies[(size_t) scope.startIndex1] = (float) (blockSum / blockLength);
            blockSum = 0.0;
            blockCount = 0;
        }
    }
}

void LoudnessMeterPlugin::resetIntegrated()
{
    resetPending = true;
}

LiveLoudness LoudnessMeterPlugin::collect()
{
    if (resetPending.exchange (false))
        gatingBlocks.clear();

    auto ready = fifo.getNumReady();
    auto scope = fifo.read (ready);

    auto take = [this] (int start, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            recent.push_back ((double) energies[(size_t) (start + i)]);

            if (recent.size() > 30)
                recent.pop_front();

            // Each new 100 ms step closes a 400 ms gating block (75% overlap, as BS.1770 specifies).
            if (recent.size() >= 4)
            {
                double sum = 0.0;
                for (auto it = recent.end() - 4; it != recent.end(); ++it)
                    sum += *it;
                gatingBlocks.push_back (sum / 4.0);
            }
        }
    };

    take (scope.startIndex1, scope.blockSize1);
    take (scope.startIndex2, scope.blockSize2);

    LiveLoudness out;

    if (recent.size() >= 4)
    {
        double sum = 0.0;
        for (auto it = recent.end() - 4; it != recent.end(); ++it)
            sum += *it;
        out.momentary = toLufs (sum / 4.0);
    }

    if (! recent.empty())
    {
        double sum = 0.0;
        for (auto e : recent)
            sum += e;
        out.shortTerm = toLufs (sum / (double) recent.size());
    }

    // Integrated: drop blocks under -70 LUFS, then those more than 10 LU below the average of the rest.
    double sum = 0.0;
    int count = 0;
    for (auto e : gatingBlocks)
        if (toLufs (e) > -70.0) { sum += e; ++count; }

    if (count > 0)
    {
        auto relativeGate = toLufs (sum / count) - 10.0;
        double gatedSum = 0.0;
        int gatedCount = 0;

        for (auto e : gatingBlocks)
            if (toLufs (e) > -70.0 && toLufs (e) > relativeGate) { gatedSum += e; ++gatedCount; }

        if (gatedCount > 0)
            out.integrated = toLufs (gatedSum / gatedCount);
    }

    return out;
}
}
