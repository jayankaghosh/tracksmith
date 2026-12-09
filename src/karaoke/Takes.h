#pragma once

#include "core/Session.h"

namespace ts
{
/** A karaoke song's recordings: each take is a track of its own ("Your vocal", or "Your vocal - <name>"),
    with its own vocal chain, so takes are never recorded over and several singers can share a song. */
struct Take
{
    int track = -1;
    juce::String name;
    double start = 0.0, end = 0.0;   // where the singing sits in the song, in seconds
    bool on = true;                  // heard on playback and in the export
    float volumeDb = 0.0f;
    int effects = 0;                 // how many effects its chain has
    bool effectsOn = true;           // false when its effects are switched off (bypassed)

    bool recorded() const { return end > start; }
};

/** The song's takes, in the order they were made. */
std::vector<Take> karaokeTakes (Session&);

/** A take ready to record: the last take if it has nothing on it yet, otherwise a new one on the
    same mic. Its effects and volume are copied from soundOf (the chosen take, whose sound you hear as
    you sing), or Studio's Vocal chain without one. Only it is armed. Returns its track, or -1. */
int startNewTake (Session&, int soundOf = -1);

/** Names a take (for its singer). Refuses an empty name. */
bool renameTake (Session&, int track, const juce::String& name);

/** Switches all of a take's effects off (the plain voice) or back on. */
void setTakeEffectsOn (Session&, int track, bool on);

/** A song made before karaoke used Studio's chain: if this take still has the old karaoke chain,
    untouched, it gets Studio's Vocal chain at 0 dB. Returns true if it changed. */
bool useStudioVoiceIfUntouched (Session&, int track);

/** A take's level, in dB. */
void setTakeVolume (Session&, int track, float db);

/** Heard on playback and in the export, or not. */
void setTakeOn (Session&, int track, bool on);
}
