#include "TestHelpers.h"
#include "karaoke/KaraokeLibrary.h"

namespace ts
{
struct KaraokeLibraryTests : juce::UnitTest
{
    KaraokeLibraryTests() : juce::UnitTest ("KaraokeLibrary", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("every prepared song is listed with its length, lyrics and when it was last sung, newest first");
        {
            auto dir = test::tempDir().getChildFile ("Karaoke");
            auto now = juce::Time::getCurrentTime();

            auto make = [&] (const juce::String& name, double seconds, bool lyrics, double hoursAgo, bool finished = true)
            {
                auto song = dir.getChildFile (name + ".tracksmith");
                song.getChildFile ("Audio").createDirectory();

                if (finished)
                {
                    test::writeSineWav (song.getChildFile ("Audio").getChildFile (name + " (backing).wav"), seconds, 220.0, 8000.0);
                    song.getChildFile ("Song.tracksmithedit").replaceWithText ("x");
                    song.getChildFile ("Song.tracksmithedit").setLastModificationTime (now - juce::RelativeTime::hours (hoursAgo));
                }

                if (lyrics)
                    song.getChildFile ("Lyrics.lrc").replaceWithText ("[00:01.00]hi");
            };

            make ("Dont Cry", 4.0, true, 30);
            make ("Tum Hi Ho", 3.0, false, 2);
            make ("Half Made", 1.0, false, 1, false);   // separation never finished: not a song yet

            auto songs = karaokeLibrary (dir);
            expectEquals ((int) songs.size(), 2);
            expectEquals (songs[0].title, juce::String ("Tum Hi Ho"));
            expectWithinAbsoluteError (songs[0].seconds, 3.0, 0.05);
            expect (! songs[0].hasLyrics);
            expect (songs[1].hasLyrics);
            expectEquals (songs[1].folder.getFileName(), juce::String ("Dont Cry.tracksmith"));

            expectEquals ((int) filterLibrary (songs, "cry").size(), 1, "search ignores case");
            expectEquals ((int) filterLibrary (songs, "").size(), 2);
            expect (karaokeLibrary (dir.getChildFile ("nowhere")).empty());
        }

        beginTest ("when a song was last sung reads naturally");
        {
            auto now = juce::Time::getCurrentTime();
            expectEquals (whenText (now - juce::RelativeTime::minutes (5), now), juce::String ("today"));
            expectEquals (whenText (now - juce::RelativeTime::hours (30), now), juce::String ("yesterday"));
            expectEquals (whenText (now - juce::RelativeTime::days (4), now), juce::String ("4 days ago"));
        }
    }
};

static KaraokeLibraryTests karaokeLibraryTests;
}
