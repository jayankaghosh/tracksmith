#include "TestHelpers.h"
#include "karaoke/Lyrics.h"

namespace ts
{
struct LyricsTests : juce::UnitTest
{
    LyricsTests() : juce::UnitTest ("Lyrics", "Tracksmith") {}

    static constexpr double rate = 44100.0;

    /** A vocal that sings a 1.5 s phrase starting at each of `starts`, silent otherwise. */
    static juce::AudioBuffer<float> vocalWithPhrasesAt (const std::vector<double>& starts, double seconds)
    {
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        b.clear();

        for (auto s : starts)
            for (int i = (int) (s * rate); i < juce::jmin (b.getNumSamples(), (int) ((s + 1.5) * rate)); ++i)
                b.setSample (0, i, 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / rate));

        return b;
    }

    void runTest() override
    {
        beginTest ("synced lyrics files are read, with their offset tag");
        {
            auto lines = parseLrc ("[ar: Someone]\n[offset:+500]\n[00:12.50]First line\n[00:15.00] Second line \n[00:17.25][00:40.00]Chorus\n\n[01:02.3]Last\nnot a line\n");
            expectEquals ((int) lines.size(), 5);
            expectWithinAbsoluteError (lines[0].time, 12.0, 1.0e-6, "the offset tag moves lines earlier");
            expectEquals (lines[1].text, juce::String ("Second line"));
            expectWithinAbsoluteError (lines[3].time, 39.5, 1.0e-6, "a line with two times appears twice, in order");
            expectWithinAbsoluteError (lines[4].time, 61.8, 1.0e-6);
        }

        beginTest ("which line is sung now, and how far through it");
        {
            std::vector<LyricLine> lines { { 10.0, "a" }, { 14.0, "b" }, { 20.0, "c" } };
            expectEquals (lineAt (lines, 5.0), -1);
            expectEquals (lineAt (lines, 10.0), 0);
            expectEquals (lineAt (lines, 19.9), 1);
            expectEquals (lineAt (lines, 99.0), 2);
            expectWithinAbsoluteError (progressThrough (lines, 1, 17.0), 0.5f, 1.0e-4f);
            expectWithinAbsoluteError (progressThrough (lines, 2, 22.0), 0.5f, 1.0e-4f, "the last line counts as 4 s long");
        }

        beginTest ("a song's file name becomes a sensible search");
        {
            expectEquals (searchTextFor ("Dont-Cry-SnapYT.App"), juce::String ("Dont Cry"));
            expectEquals (searchTextFor ("Guns N' Roses - Don't Cry (Official Music Video)"), juce::String ("Guns N' Roses Don't Cry"));
            expectEquals (searchTextFor ("01 Tum Hi Ho [Lyrical Video] HD"), juce::String ("Tum Hi Ho"));
            expectEquals (searchTextFor ("song_name_with_underscores (Audio)"), juce::String ("song name with underscores"));
        }

        beginTest ("the search result that fits the song is picked: synced, and the same length");
        {
            auto results = parseSearchResults (R"json([
                { "trackName": "Don't Cry", "artistName": "Somebody Else", "duration": 201.0, "syncedLyrics": "[00:01.00]x", "plainLyrics": "x" },
                { "trackName": "Don't Cry", "artistName": "Guns N' Roses", "duration": 284.0, "syncedLyrics": null, "plainLyrics": "Talk to me softly" },
                { "trackName": "Don't Cry (Original)", "artistName": "Guns N' Roses", "duration": 286.0, "syncedLyrics": "[00:20.00]Talk to me softly", "plainLyrics": "Talk to me softly" }
            ])json");
            expectEquals ((int) results.size(), 3);
            auto best = bestMatch (results, 280.0);
            expect (best != nullptr && best->artist == "Guns N' Roses" && best->synced.isNotEmpty());

            expect (bestMatch (results, 600.0) == nullptr, "nothing near the song's length");
            expect (parseSearchResults ("not json").empty());
        }

        beginTest ("lyrics are lined up with the singing in this recording (an intro shifts them)");
        {
            std::vector<LyricLine> lines;
            for (double t : { 10.0, 14.0, 18.5, 23.0, 30.0, 34.0, 41.0, 45.5 })
                lines.push_back ({ t, "line" });

            std::vector<double> sung;
            for (auto& l : lines) sung.push_back (l.time + 7.3);   // this download has a 7.3 s longer intro
            sung.push_back (60.0);                                 // and an ad-lib the lyrics don't have

            auto offset = lineUpWithSinging (lines, vocalWithPhrasesAt (sung, 70.0), rate);
            expectWithinAbsoluteError (offset, 7.3, 0.1, juce::String (offset));

            std::vector<double> early;
            for (auto& l : lines) early.push_back (l.time - 3.0);
            expectWithinAbsoluteError (lineUpWithSinging (lines, vocalWithPhrasesAt (early, 70.0), rate), -3.0, 0.1);
        }

        beginTest ("of several songs' lyrics, the one that fits the singing in this recording wins");
        {
            // Downloads are often named only by the artist, so several songs can come back.
            std::vector<double> sungAt { 12.0, 16.5, 21.0, 27.5, 33.0, 38.0, 44.5, 50.0 };
            auto vocal = vocalWithPhrasesAt (sungAt, 70.0);

            auto toLrcAt = [] (std::vector<double> times)
            {
                juce::String lrc;
                for (auto t : times) lrc << "[00:" << juce::String (t, 2).paddedLeft ('0', 5) << "]line\n";
                return lrc;
            };

            std::vector<LyricsResult> results (3);
            results[0].title = "Another Song";    results[0].duration = 65.0; results[0].synced = toLrcAt ({ 5.0, 9.0, 18.0, 30.0, 41.0, 55.0 });
            results[1].title = "This Song";       results[1].duration = 66.0; results[1].synced = toLrcAt ({ 10.0, 14.5, 19.0, 25.5, 31.0, 36.0, 42.5, 48.0 });
            results[2].title = "Plain Only";      results[2].duration = 65.0; results[2].plain = "a\nb";

            auto chosen = chooseLyrics (results, 66.0, vocal, rate);
            expect (chosen.has_value());
            expectEquals (chosen->title, juce::String ("This Song"));
            expectWithinAbsoluteError (chosen->lines.front().time, 12.0, 0.1, "and it comes lined up");
            expect (chosen->fit > 0.8f, juce::String (chosen->fit));

            expect (! chooseLyrics ({}, 66.0, vocal, rate).has_value());
        }

        beginTest ("lines that start too early are moved to where the singing starts");
        {
            std::vector<LyricLine> lines { { 0.0, "a" }, { 8.5, "b" }, { 12.0, "c" } };
            snapToSinging (lines, vocalWithPhrasesAt ({ 2.0, 9.0, 12.0 }, 20.0), rate);
            expectWithinAbsoluteError (lines[0].time, 2.0, 0.05);
            expectWithinAbsoluteError (lines[1].time, 9.0, 0.05);
            expectWithinAbsoluteError (lines[2].time, 12.0, 0.05, "a line already on time stays");
        }

        beginTest ("each line is pulled onto its own sung phrase, so the lyrics stay in time all the way through");
        {
            // This recording has an extra bar from the third line on: one shift can't fit both halves.
            std::vector<LyricLine> lines { { 10.0, "a" }, { 14.0, "b" }, { 18.0, "c" }, { 22.0, "d" } };
            refineToSinging (lines, vocalWithPhrasesAt ({ 10.0, 14.0, 19.2, 23.2 }, 30.0), rate);
            expectWithinAbsoluteError (lines[0].time, 10.0, 0.05);
            expectWithinAbsoluteError (lines[2].time, 19.2, 0.05);
            expectWithinAbsoluteError (lines[3].time, 23.2, 0.05);

            // A line with no phrase nearby stays where it was.
            std::vector<LyricLine> lone { { 5.0, "x" } };
            refineToSinging (lone, vocalWithPhrasesAt ({ 20.0 }, 30.0), rate);
            expectWithinAbsoluteError (lone[0].time, 5.0, 1.0e-9);
        }

        beginTest ("lines heard where nobody sings, or Whisper's usual inventions, are left out");
        {
            std::vector<LyricLine> heard { { 1.0, "Thank you." }, { 10.0, "Wise men say" }, { 14.0, "Only fools rush in" },
                                           { 40.0, "And then some words in silence" },
                                           { 18.0, "La la la" }, { 18.5, "La la la" }, { 19.0, "La la la" }, { 19.5, "La la la" } };
            std::sort (heard.begin(), heard.end(), [] (auto& a, auto& b) { return a.time < b.time; });
            auto kept = keepSungLines (heard, vocalWithPhrasesAt ({ 10.0, 14.0, 17.5 }, 45.0), rate);

            juce::StringArray texts;
            for (auto& l : kept) texts.add (l.text);
            expect (! texts.contains ("Thank you."), texts.joinIntoString (" | "));
            expect (texts.contains ("Wise men say") && texts.contains ("Only fools rush in"));
            expect (! texts.contains ("And then some words in silence"), "nothing is sung at 40 s");
            expectEquals ((int) std::count (texts.begin(), texts.end(), juce::String ("La la la")), 2, "a repeated line is kept at most twice in a row");
        }

        beginTest ("pasted lyrics without times are timed to the sung phrases");
        {
            auto lines = timeToPhrases ({ "one", "two", "three" }, vocalWithPhrasesAt ({ 5.0, 9.0, 13.0 }, 20.0), rate);
            expectEquals ((int) lines.size(), 3);
            expectWithinAbsoluteError (lines[1].time, 9.0, 0.1);
            expectEquals (lines[2].text, juce::String ("three"));

            auto more = timeToPhrases ({ "a", "b", "c", "d" }, vocalWithPhrasesAt ({ 5.0, 9.0 }, 20.0), rate);
            expectEquals ((int) more.size(), 4, "extra lines follow on after the last phrase");
            expect (more[3].time > more[2].time);
        }

        beginTest ("lyrics are saved with the song and read back");
        {
            std::vector<LyricLine> lines { { 1.5, "Hello" }, { 65.25, "World" } };
            auto back = parseLrc (toLrc (lines));
            expectEquals ((int) back.size(), 2);
            expectWithinAbsoluteError (back[1].time, 65.25, 0.01);
            expectEquals (back[0].text, juce::String ("Hello"));
        }
    }
};

static LyricsTests lyricsTests;
}
