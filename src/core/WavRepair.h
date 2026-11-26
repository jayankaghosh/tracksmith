#pragma once

#include <JuceHeader.h>

namespace ts
{
enum class WavRepairResult { ok, repaired, notWav, failed };

/** Fixes a WAV whose header sizes don't match the audio on disk, as happens when recording is
    interrupted by a crash or power loss. Keeps every whole frame that was written. */
WavRepairResult repairWavHeader (const juce::File&);
}
