#pragma once

#include "core/Session.h"
#include "VocalMatch.h"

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

    bool recorded() const { return end > start; }
};

/** The song's takes, in the order they were made. */
std::vector<Take> karaokeTakes (Session&);

/** A take ready to record: the last take if it has nothing on it yet, otherwise a new one on the
    same mic with the Karaoke Voice chain. Only it is armed. With a voice (the settings a take was last
    matched with), the take starts from that sound, so you hear it as you sing. Returns its track, or -1. */
int startNewTake (Session&, const VocalSettings* voice = nullptr);

/** Names a take (for its singer). Refuses an empty name. */
bool renameTake (Session&, int track, const juce::String& name);

/** Heard on playback and in the export, or not. */
void setTakeOn (Session&, int track, bool on);
}
