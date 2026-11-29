#pragma once

#include <JuceHeader.h>
#include <optional>

namespace ts
{
struct LyricLine
{
    double time = 0.0;      // seconds into the song when the line starts
    juce::String text;
};

/** Reads synced lyrics (LRC: "[mm:ss.xx] text", with an optional [offset:±ms] tag), in time order. */
std::vector<LyricLine> parseLrc (const juce::String&);
juce::String toLrc (const std::vector<LyricLine>&);

/** The line being sung at `seconds` (-1 before the first), and how far through it (0..1). */
int lineAt (const std::vector<LyricLine>&, double seconds);
float progressThrough (const std::vector<LyricLine>&, int line, double seconds);

/** A search for a song's lyrics from its file name: no site names, "(Official Video)", track numbers... */
juce::String searchTextFor (const juce::String& fileNameWithoutExtension);

struct LyricsResult
{
    juce::String title, artist, synced, plain;
    double duration = 0.0;
};

/** LRCLIB's search answer (JSON). */
std::vector<LyricsResult> parseSearchResults (const juce::String& json);

/** The result for a song this long: synced lyrics preferred, within 10 seconds of its length. */
const LyricsResult* bestMatch (const std::vector<LyricsResult>&, double songSeconds);

/** Asks LRCLIB (a free, community library of synced lyrics). Blocks: call from a background thread. */
std::vector<LyricsResult> searchLyricsOnline (const juce::String& query);

/** Seconds to add to every line so the lyrics start where the singing in this recording does
    (downloads often have a longer or shorter intro). `vocal` is the separated vocal, mono. */
double lineUpWithSinging (const std::vector<LyricLine>&, const juce::AudioBuffer<float>& vocal, double rate);

struct ChosenLyrics
{
    juce::String title, artist;
    std::vector<LyricLine> lines;   // already lined up with this recording
    float fit = 0.0f;               // 0..1: how well the lines land on the sung phrases
    bool timedToPhrases = false;    // the lyrics had no times; they were given the phrases' starts
};

/** Of the search results near the song's length, the lyrics that fit the singing in this recording best
    (downloads are often named only by the artist, so several songs can come back). Nothing if none fits. */
std::optional<ChosenLyrics> chooseLyrics (const std::vector<LyricsResult>&, double songSeconds,
                                          const juce::AudioBuffer<float>& vocal, double rate);

/** Moves each line's start to where the voice really starts singing, within `within` seconds after
    it (transcribed lines start early, often from the silence before the phrase). */
void snapToSinging (std::vector<LyricLine>&, const juce::AudioBuffer<float>& vocal, double rate, double within = 4.0);

/** After the lyrics as a whole are lined up, each line is pulled onto the sung phrase nearest to it
    (within `window` seconds), so a recording that differs here and there from the release stays in time. */
void refineToSinging (std::vector<LyricLine>&, const juce::AudioBuffer<float>& vocal, double rate, double window = 1.5);

/** Lines heard by listening, without the ones nobody sings (the vocal is silent there), Whisper's
    usual inventions ("Thank you.", "Thanks for watching") and a line repeated more than twice in a row. */
std::vector<LyricLine> keepSungLines (const std::vector<LyricLine>&, const juce::AudioBuffer<float>& vocal, double rate);

/** Lines without times (pasted from a lyrics site), each given the start of a sung phrase in turn. */
std::vector<LyricLine> timeToPhrases (const juce::StringArray& lines, const juce::AudioBuffer<float>& vocal, double rate);
}
