#pragma once

#include <JuceHeader.h>
#include "karaoke/Lyrics.h"
#include "karaoke/VocalMatch.h"

namespace ts::mobile
{
/** One effect in a voice's chain: the built-in effect's id and its control values, in the order its
    ParamSpecs list them. */
struct ChainStep
{
    juce::String effectId, presetName;
    std::vector<float> values;
    bool bypassed = false;
};

using Chain = std::vector<ChainStep>;

/** A chain step at an effect's preset (its defaults when the preset isn't found). Empty id if the
    effect doesn't exist. */
ChainStep makeStep (const juce::String& effectId, const juce::String& presetName = {});
/** A ready-made chain from the desktop's list ("Karaoke Voice", "Vocal"...). */
Chain makeChain (const juce::String& chainName);
/** Whether a voice's effects are on: false only when every step is switched off. */
bool effectsOn (const Chain&);
/** The FX switch: every step on, or every step off. */
void setEffectsOn (Chain&, bool on);

/** For the offline renderer and the voice matcher (bypassed steps left out). */
VocalSettings toSettings (const Chain&, float volumeDb);
Chain fromSettings (const VocalSettings&);

/** A recording: one mono WAV in the song's Takes folder, placed in the song. */
struct Track
{
    juce::String file;           // name inside Takes/
    juce::String name;
    double start = 0.0;          // seconds into the song where the recording's first sample sits
    float volumeDb = 0.0f;
    bool on = true;
    Chain chain;
};

/** A song on the phone: a folder in the app's storage holding song.xml, the music (backing.wav),
    for karaoke the original singer (vocals.wav), and every take in Takes/. All audio is at one rate. */
struct Song
{
    enum class Kind { karaoke, studio };

    juce::File folder;
    juce::String name;
    Kind kind = Kind::karaoke;
    double sampleRate = 48000.0;
    double lengthSeconds = 0.0;

    float musicDb = 0.0f;
    float originalDb = -60.0f;   // the original singer; -60 is off
    float voiceDb = 0.0f;        // the live voice, for the next take
    Chain voiceChain;            // the live voice's sound; each new take starts with a copy
    double bpm = 100.0;          // studio: the click
    bool click = false;

    juce::String lyricsTitle, lyricsArtist;
    std::vector<LyricLine> lyrics;
    bool englishLetters = true;

    std::vector<Track> tracks;

    juce::File backingFile() const  { return folder.getChildFile ("backing.wav"); }
    juce::File vocalsFile() const   { return folder.getChildFile ("vocals.wav"); }
    juce::File takesFolder() const  { return folder.getChildFile ("Takes"); }
    juce::File fileOf (const Track& t) const { return takesFolder().getChildFile (t.file); }
    bool hasBacking() const         { return backingFile().existsAsFile(); }
    bool isKaraoke() const          { return kind == Kind::karaoke; }

    /** Writes song.xml (to a temporary file first, so a crash never leaves half of it). */
    bool save() const;
    /** Reads song.xml, then repairs any take cut short by a crash and adds takes recorded but never
        listed (the app was killed mid-take). Nothing if the folder has no song. */
    static std::optional<Song> load (const juce::File& folder);

    /** A new, unused take file name ("Take 3.wav"). */
    juce::String newTakeFileName() const;
    /** The longest of the music and the takes, in seconds. */
    double duration() const;
};

/** Where songs live: <app storage>/Songs. */
juce::File songsFolder();
/** Every song, newest first. */
std::vector<Song> allSongs();
/** A new empty song folder with a unique name made from `name`. */
/** Called once at start-up, before any song can be in the middle of being prepared. */
void removeUnfinishedSongs();
juce::File newSongFolder (const juce::String& name);
/** Length in seconds of an audio file (0 if it can't be read). */
double audioFileSeconds (const juce::File&);
}
