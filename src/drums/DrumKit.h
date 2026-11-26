#pragma once

#include "DrumPattern.h"

namespace ts
{
/** One kit ready to play at one sample rate: a mono one-shot per voice and where it sits in the
    stereo field (-1 left to 1 right). */
struct KitSamples
{
    juce::String kitId;
    double sampleRate = 48000.0;
    std::array<juce::AudioBuffer<float>, numDrumVoices> sounds;
    std::array<float, numDrumVoices> pan {};
};

/** The kits made in code: id and display name ("classic", "electronic", "studio"). */
std::vector<std::pair<juce::String, juce::String>> builtInKits();

/** Builds a kit: a built-in id, or "folder:<path>" for a folder of WAV/AIFF/FLAC files matched by
    name (kick, snare, rim, clap, closed and open hat, three toms, crash, ride). Anything missing or
    unreadable comes from the classic kit, so this always returns a playable kit. Message thread. */
std::shared_ptr<const KitSamples> buildKit (const juce::String& kitId, double sampleRate);

/** "Classic", or a custom kit's folder name. */
juce::String kitDisplayName (const juce::String& kitId);
}
