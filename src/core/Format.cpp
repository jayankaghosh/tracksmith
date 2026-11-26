#include "Format.h"

namespace ts
{
juce::String formatLatency (int samples, double sampleRate)
{
    if (sampleRate <= 0.0)
        return "-";

    return juce::String (1000.0 * samples / sampleRate, 1) + " ms";
}

int roundTripLatencySamples (int inputLatency, int outputLatency, int bufferSize)
{
    return juce::jmax (inputLatency, bufferSize) + juce::jmax (outputLatency, bufferSize);
}

int chooseLowLatencyBufferSize (const juce::Array<int>& available)
{
    constexpr int target = 128;

    if (available.isEmpty())
        return target;

    int best = -1;

    for (auto size : available)
        if (size <= target)
            best = juce::jmax (best, size);

    if (best > 0)
        return best;

    auto smallest = available.getFirst();

    for (auto size : available)
        smallest = juce::jmin (smallest, size);

    return smallest;
}

bool isLikelyBluetooth (const juce::String& name)
{
    for (auto* word : { "airpods", "bluetooth", "beats", "buds", "wh-1000", "wf-1000", "bose", "jabra", "powerbeats" })
        if (name.containsIgnoreCase (word))
            return true;

    return false;
}

juce::String formatBarsBeats (te::TimePosition t, double bpm, int beatsPerBar)
{
    constexpr int ticksPerBeat = 960;

    auto totalTicks = (juce::int64) std::llround (juce::jmax (0.0, t.inSeconds()) * bpm / 60.0 * ticksPerBeat);
    auto totalBeats = totalTicks / ticksPerBeat;
    auto ticks = (int) (totalTicks % ticksPerBeat);
    auto bar = totalBeats / juce::jmax (1, beatsPerBar) + 1;
    auto beat = totalBeats % juce::jmax (1, beatsPerBar) + 1;

    return juce::String (bar) + "." + juce::String (beat) + "." + juce::String (ticks).paddedLeft ('0', 3);
}

juce::String formatClock (te::TimePosition t)
{
    auto ms = (juce::int64) std::llround (juce::jmax (0.0, t.inSeconds()) * 1000.0);
    auto minutes = ms / 60000;
    auto seconds = (ms / 1000) % 60;
    auto millis = ms % 1000;

    return juce::String (minutes) + ":" + juce::String (seconds).paddedLeft ('0', 2)
           + "." + juce::String (millis).paddedLeft ('0', 3);
}
}
