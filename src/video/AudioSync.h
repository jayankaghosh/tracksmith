#pragma once

#include <JuceHeader.h>
#include <functional>
#include <optional>

namespace ts
{
/** Where the song sits against the camera's sound. */
struct SyncResult
{
    double offset = 0.0;        // seconds, as VideoProject::songOffset: song time 0 plays at this video time
    float confidence = 0.0f;    // how far the match stands out from the rest (a z-score)
};

/** The sound's loudness at 100 Hz: log energy per 10 ms, weighted towards onsets (where it gets louder). */
std::vector<float> loudnessEnvelope (const juce::AudioBuffer<float>&, double sampleRate);

/** Lines up two envelopes from loudnessEnvelope. Nothing when no shift within the limit stands out. */
std::optional<SyncResult> findOffset (const std::vector<float>& camera, const std::vector<float>& song, double maxShiftSeconds = 120);

/** Lines `song` up with `video`'s own sound (read with ffmpeg). Nothing when the files can't be read,
    there is no confident match, or `shouldStop` returns true. */
std::optional<SyncResult> syncSongToVideo (const juce::File& video, const juce::File& song, std::function<bool()> shouldStop);
}
