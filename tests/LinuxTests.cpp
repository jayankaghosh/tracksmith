#include "TestHelpers.h"

#if JUCE_LINUX
#include "core/DirectMonitor.h"
#include "core/LinuxAudio.h"
#include "karaoke/SongDownload.h"

namespace ts
{
struct LinuxTests : juce::UnitTest
{
    LinuxTests() : juce::UnitTest ("Linux", "Tracksmith") {}

    void runTest() override
    {
        beginTest ("a laptop's onboard sound is never sent a live input; an interface is");
        {
            expect (DirectMonitor::isBuiltInSpeaker ("HDA Intel PCH, ALC3246 Analog"));
            expect (DirectMonitor::isBuiltInSpeaker ("sof-hda-dsp, Speaker"));
            expect (DirectMonitor::isBuiltInSpeaker ("HD-Audio Generic, ALC257 Analog"));
            expect (DirectMonitor::isBuiltInSpeaker ("Built-in Audio Analog Stereo"));
            expect (! DirectMonitor::isBuiltInSpeaker ("Scarlett 2i2 USB, USB Audio"));
            expect (! DirectMonitor::isBuiltInSpeaker ("system"));   // JACK's own device
            expect (! DirectMonitor::isBuiltInSpeaker ("Focusrite Clarett+ 4Pre"));
        }

        beginTest ("real-time audio: the fix named matches what's missing");
        {
            expect (realtimeAudioProblem (true, true).isEmpty());
            expect (realtimeAudioProblem (false, true).isEmpty(), "real-time rights by another route are enough");
            expect (realtimeAudioProblem (false, false).contains ("usermod -aG audio"));
            expect (realtimeAudioProblem (true, false).contains ("jackd2"));
        }

        beginTest ("song links become FLAC, which Linux reads without a system decoder");
        {
            auto args = downloadArguments ("https://youtu.be/abc", juce::File ("/tmp/songs"));
            expect (args.contains ("-x"));
            expect (args[args.indexOf ("--audio-format") + 1] == "flac");
            expect (args[args.size() - 1] == "https://youtu.be/abc", "the link goes last, as its own argument");
        }

        beginTest ("tools live in the user's data folder; Tracksmith's own yt-dlp is tried first");
        {
            expect (toolsDir().getFullPathName().endsWith ("Tracksmith/Tools"));
            expect (! toolsDir().getFullPathName().contains ("Application Support"));
            auto places = downloaderPlaces();
            expect (places.getFirst() == toolsDir().getChildFile ("yt-dlp"));
            expect (places.contains (juce::File ("/usr/bin/yt-dlp")));
        }
    }
};

static LinuxTests linuxTests;
}
#endif
