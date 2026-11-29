#include "TestHelpers.h"
#include "karaoke/SongDownload.h"

namespace ts
{
struct SongDownloadTests : juce::UnitTest
{
    SongDownloadTests() : juce::UnitTest ("SongDownload", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("links to a video are recognised, anything else isn't");
        {
            expect (isVideoLink ("https://www.youtube.com/watch?v=dQw4w9WgXcQ"));
            expect (isVideoLink ("https://youtu.be/dQw4w9WgXcQ?si=abc"));
            expect (isVideoLink ("  https://music.youtube.com/watch?v=abc123  "));
            expect (isVideoLink ("youtube.com/watch?v=abc123"), "without the https");
            expect (! isVideoLink ("Don't Cry"));
            expect (! isVideoLink ("file:///Users/me/song.mp3"));
            expect (! isVideoLink ("https://youtube.com.evil.example/watch?v=1"), "only YouTube itself");
            expect (! isVideoLink ("https://www.youtube.com/watch?v=abc; rm -rf ~"), "nothing that could be read as a command");
        }

        beginTest ("the downloader is asked for audio only, one song, into the folder given");
        {
            auto args = downloadArguments ("https://youtu.be/abc", juce::File ("/tmp/songs"));
            expect (args.contains ("--no-playlist"));
            expect (args.contains ("bestaudio[ext=m4a]/bestaudio[ext=mp4]/bestaudio"), "a format macOS can read without converting");
            expect (args[args.size() - 1] == "https://youtu.be/abc", "the link goes last, as its own argument");
            expect (args.joinIntoString (" ").contains ("/tmp/songs/"));
        }

        beginTest ("progress and the finished file are read from what the downloader prints");
        {
            expectWithinAbsoluteError (downloadProgress ("[download]  42.3% of    3.21MiB at  1.20MiB/s ETA 00:01").value_or (-1.0f), 0.423f, 1.0e-4f);
            expectWithinAbsoluteError (downloadProgress ("[download] 100% of    3.21MiB in 00:00:02").value_or (-1.0f), 1.0f, 1.0e-4f);
            expect (! downloadProgress ("[youtube] abc: Downloading webpage").has_value());
            expectEquals (downloadedFile ("TRACKSMITH_FILE:/tmp/songs/Don't Cry.m4a"), juce::String ("/tmp/songs/Don't Cry.m4a"));
            expect (downloadedFile ("[download] Destination: x").isEmpty());
        }

        beginTest ("songs downloaded lately are offered, newest first, and old ones aren't");
        {
            auto dir = test::tempDir().getChildFile ("Downloads");
            dir.createDirectory();
            auto now = juce::Time::getCurrentTime();

            auto make = [&] (const juce::String& name, double hoursAgo)
            {
                auto f = dir.getChildFile (name);
                f.replaceWithText ("x");
                f.setLastModificationTime (now - juce::RelativeTime::hours (hoursAgo));
                return f;
            };

            make ("old.mp3", 24 * 10);
            make ("notes.pdf", 1);
            make ("Dont-Cry-SnapYT.App.mp3", 5);
            make ("Tum Hi Ho.m4a", 1);
            make (".hidden.mp3", 1);

            auto found = recentSongs (dir, now, juce::RelativeTime::days (3));
            expectEquals (found.size(), 2);
            expectEquals (found[0].getFileName(), juce::String ("Tum Hi Ho.m4a"));
            expectEquals (found[1].getFileName(), juce::String ("Dont-Cry-SnapYT.App.mp3"));
        }

        beginTest ("the downloader is looked for where Homebrew and Tracksmith's setup put it");
        {
            auto places = downloaderPlaces();
            expect (places.contains (juce::File ("/opt/homebrew/bin/yt-dlp")));
            expect (places.contains (juce::File ("/usr/local/bin/yt-dlp")));
            expect (places.contains (toolsDir().getChildFile ("yt-dlp")));
        }
    }
};

static SongDownloadTests songDownloadTests;
}
