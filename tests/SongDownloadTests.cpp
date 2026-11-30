#include "TestHelpers.h"
#include "karaoke/SongDownload.h"

namespace ts
{
struct SongDownloadTests : juce::UnitTest
{
    SongDownloadTests() : juce::UnitTest ("SongDownload", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("song links are recognised by what they link to, and made into one clean link");
        {
            auto song = [&] (const juce::String& pasted) { auto l = recogniseLink (pasted); return l ? l->source + " " + l->url : juce::String ("none"); };
            const juce::String stairway = "YouTube https://www.youtube.com/watch?v=QkF3oxziUI4";

            // Both kinds YouTube shares, and the other places its videos live.
            expectEquals (song ("https://youtu.be/QkF3oxziUI4?si=3mZXiGU-hVcjQIBH"), stairway);
            expectEquals (song ("https://www.youtube.com/watch?v=QkF3oxziUI4&list=RDQkF3oxziUI4&start_radio=1"), stairway, "one song, not its mix");
            expectEquals (song ("  https://music.youtube.com/watch?v=QkF3oxziUI4&feature=share  "), stairway);
            expectEquals (song ("https://m.youtube.com/watch?app=desktop&v=QkF3oxziUI4"), stairway);
            expectEquals (song ("https://www.youtube.com/shorts/QkF3oxziUI4"), stairway);
            expectEquals (song ("https://www.youtube.com/embed/QkF3oxziUI4?start=30"), stairway);
            expectEquals (song ("youtube.com/watch?v=QkF3oxziUI4"), stairway, "without the https");
            expect (isVideoLink ("https://youtu.be/QkF3oxziUI4"));

            // Anything else isn't a song link.
            expectEquals (song ("Don't Cry"), juce::String ("none"));
            expectEquals (song ("file:///Users/me/song.mp3"), juce::String ("none"));
            expectEquals (song ("https://www.youtube.com/playlist?list=RDQkF3oxziUI4"), juce::String ("none"), "a playlist names no one song");
            expectEquals (song ("https://youtube.com.evil.example/watch?v=QkF3oxziUI4"), juce::String ("none"), "only YouTube itself");
            expectEquals (song ("https://www.youtube.com/watch?v=abc; rm -rf ~"), juce::String ("none"), "nothing that could be read as a command");
            expectEquals (song ("https://www.youtube.com/watch?v=-oQkF3oxzi"), juce::String ("none"), "not a video id");
        }

        beginTest ("the downloader is asked for audio only, one song, into the folder given");
        {
            // A real absolute path on every OS ("/tmp" becomes C:\tmp on Windows).
            auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("songs");
            auto args = downloadArguments ("https://youtu.be/abc", folder);
            expect (args.contains ("--no-playlist"));
           #if ! JUCE_LINUX   // Linux converts to FLAC instead (LinuxTests)
            expect (args.contains ("bestaudio[ext=m4a]/bestaudio[ext=mp4]/bestaudio"), "a format macOS can read without converting");
           #endif
            expect (args[args.size() - 1] == "https://youtu.be/abc", "the link goes last, as its own argument");
            expect (args.contains (folder.getFullPathName() + "/%(title)s.%(ext)s"));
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

        beginTest ("the downloader is looked for where package managers and Tracksmith's setup put it");
        {
            auto places = downloaderPlaces();
           #if JUCE_WINDOWS
            expect (installedDownloader() == toolsDir().getChildFile ("yt-dlp.exe"));
            expect (places.contains (juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Microsoft/WinGet/Links/yt-dlp.exe")));
           #else
            expect (installedDownloader() == toolsDir().getChildFile ("yt-dlp"));
           #if ! JUCE_LINUX
            expect (places.contains (juce::File ("/opt/homebrew/bin/yt-dlp")));
           #endif
            expect (places.contains (juce::File ("/usr/local/bin/yt-dlp")));
           #endif
            expect (places.contains (installedDownloader()));
        }
    }
};

static SongDownloadTests songDownloadTests;
}
