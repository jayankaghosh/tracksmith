#pragma once

#include <JuceHeader.h>

namespace ts::ios
{
/** A song picked on the phone, copied into the app (so it stays readable after the picker closes). */
struct PickedSong
{
    juce::File file;               // empty when cancelled or it couldn't be read
    juce::String title, artist;    // from the music library, when it came from there
    juce::String problem;          // why nothing came back, in words for the user (empty when cancelled)
};

/** Files app (iCloud Drive, On My iPhone, other apps' folders): any audio file. */
void pickSongFromFiles (std::function<void (PickedSong)>);

/** The Music app's library. Only songs stored on the phone without DRM can be read (iOS gives apps no way
    into Apple Music downloads or cloud-only songs); those are refused with a reason. */
void pickSongFromMusicLibrary (std::function<void (PickedSong)>);

/** The share sheet for a file: AirDrop, Messages, WhatsApp, Save to Files... */
void shareFile (const juce::File&);

/** Keeps the screen on while singing or recording (the phone would otherwise lock mid-song). */
void keepScreenOn (bool);
}
