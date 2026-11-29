#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
/** How a voice sits in a song, measured the way an engineer listens. Buffers are mono, one rate. */
struct VoiceProfile
{
    float levelVsMusic = 0.0f;      // dB: the voice against the music while singing
    float range = 0.0f;             // dB between quiet and loud moments (smaller = more compressed)
    float ringOut = -60.0f;         // dB: what is left 100-400 ms after a phrase ends (reverb and echo); -60 = dry
    std::array<float, 8> tone {};   // dB in each band, relative to the whole voice (bass to air)
};

/** The 20 ms frames in which a voice is singing (within 30 dB of its loudest). */
std::vector<bool> singingFrames (const juce::AudioBuffer<float>& voice, double rate);

VoiceProfile measureVoice (const juce::AudioBuffer<float>& voice, const juce::AudioBuffer<float>& music,
                           const std::vector<bool>& singing, double rate);

juce::String describe (const VoiceProfile&);

/** Settings for the vocal chain (effect id and its control values, in chain order) and the track volume. */
struct VocalSettings
{
    std::vector<std::pair<juce::String, std::vector<std::pair<juce::String, float>>>> effects;
    float volumeDb = 0.0f;
};

/** Matched settings as JSON-ready data, and back (nothing when it isn't valid). */
juce::var toVar (const VocalSettings&);
std::optional<VocalSettings> vocalSettingsFrom (const juce::var&);

/** Runs a mono take through the built-in effects with these settings (offline). */
juce::AudioBuffer<float> processWith (const VocalSettings&, const juce::AudioBuffer<float>& take, double rate);

/** The compressor, EQ, reverb, echo and volume that make `take` sound like `reference` (the original
    singer, separated from the song) against `music` (the song without vocals). All three line up in
    time. Tries settings on the take itself and keeps the closest. progress gets 0..1 and returns
    false to cancel; nothing when cancelled or when either voice is silent. */
std::optional<VocalSettings> matchVocal (const juce::AudioBuffer<float>& take, const juce::AudioBuffer<float>& reference,
                                         const juce::AudioBuffer<float>& music, double rate,
                                         const std::function<bool (float)>& progress);
}
