#pragma once

#include <JuceHeader.h>

namespace ts
{
namespace te = tracktion;

/** "5.3 ms", or "-" when the sample rate is unknown. */
juce::String formatLatency (int samples, double sampleRate);

/** What you hear back when monitoring: CoreAudio's reported input and output latencies already
    include the buffer, so the buffer is only added when a device reports nothing. */
int roundTripLatencySamples (int inputLatency, int outputLatency, int bufferSize);

/** The buffer size Tracksmith prefers: the largest offered at or below 128 samples
    (about 3 ms per direction at 48 kHz), or the smallest offered if none are that low. */
int chooseLowLatencyBufferSize (const juce::Array<int>& available);

/** True for wireless headphones/speakers, which add 150+ ms of delay no software can remove. */
bool isLikelyBluetooth (const juce::String& deviceName);

/** "bar.beat.tick" with 960 ticks per beat, bars and beats counted from 1. */
juce::String formatBarsBeats (te::TimePosition, double bpm, int beatsPerBar);

/** "m:ss.mmm" */
juce::String formatClock (te::TimePosition);
}
