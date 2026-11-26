#include "TestHelpers.h"
#include "core/Session.h"

namespace te = tracktion;

namespace ts
{
/** Not part of the normal run: `TracksmithTests Fixtures` writes a small demo song to
    the folder named by TRACKSMITH_DEMO_DIR, for checking the UI by eye. */
struct DemoSongFixture : juce::UnitTest
{
    DemoSongFixture() : juce::UnitTest ("Demo song", "Fixtures") {}

    void runTest() override
    {
        beginTest ("write demo song");

        auto dir = juce::File (juce::SystemStats::getEnvironmentVariable ("TRACKSMITH_DEMO_DIR", {}));

        if (! dir.isDirectory())
        {
            logMessage ("Set TRACKSMITH_DEMO_DIR to an existing folder.");
            return;
        }

        ProjectFolder f;
        expect (ProjectFolder::create (dir, ProjectFolder::firstFreeName (dir, "Demo"), f).wasOk());
        auto s = Session::open (test::engine(), f);
        auto src = test::tempDir();

        s->addTrack ("Guitar")->setColour (juce::Colour (0xffff7a3d));
        s->addTrack ("Vocal")->setColour (juce::Colour (0xff4aa3ff));
        s->importAudio (0, test::writeSineWav (src.getChildFile ("riff.wav"), 6.0, 110.0, 48000.0, 0.8f), te::TimePosition::fromSeconds (2.0));
        s->importAudio (1, test::writeSineWav (src.getChildFile ("hum.wav"), 4.0, 3.0, 48000.0, 0.6f), te::TimePosition::fromSeconds (6.0));
        if (auto* amp = s->addEffect (0, "amp")) s->applyPreset (*amp, "Crunch");
        if (auto* d = s->addEffect (0, "delay")) s->applyPreset (*d, "Dotted Eighth");
        s->addEffect (0, "eq");
        s->setSendLevel (1, 0, -8.0f);
        expect (s->save());
        logMessage ("Demo song: " + f.root.getFullPathName());
    }
};

static DemoSongFixture demoSongFixture;
}
