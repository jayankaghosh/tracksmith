#include "TestHelpers.h"
#include "core/Session.h"

namespace ts
{
/** How much of the computer a busy song takes. Its own category so the everyday run stays quick:
    run it with `TracksmithTests Performance` on a Release build. */
struct PerformanceTests : juce::UnitTest
{
    PerformanceTests() : juce::UnitTest ("Performance", "Performance") {}

    void runTest() override
    {
        beginTest ("8 tracks of effects and sends render well under real time");

        auto& engine = test::engine();
        ProjectFolder folder;
        ProjectFolder::create (test::tempDir(), "Busy", folder);
        auto s = Session::open (engine, folder);
        auto source = test::writeSineWav (test::tempDir().getChildFile ("busy.wav"), 60.0, 220.0, 48000.0);

        for (int t = 0; t < 8; ++t)
        {
            s->addTrack ("Track " + juce::String (t + 1));
            s->importAudio (t, source, {});

            for (auto id : { "eq", "compressor", "amp", "reverb" })
                expect (s->addEffect (t, id) != nullptr, id);

            s->setSendLevel (t, 0, -12.0f);
            s->setSendLevel (t, 1, -18.0f);
        }

        auto out = test::tempDir().getChildFile ("busy-render.wav");
        auto started = juce::Time::getMillisecondCounterHiRes();
        expect (s->renderTo (out, 48000.0));
        auto seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
        auto factor = seconds / 60.0;

        logMessage ("Rendered 60 s in " + juce::String (seconds, 2) + " s: real-time factor " + juce::String (factor, 3));

       #if defined (NDEBUG)
        expect (factor < 0.25, "real-time factor " + juce::String (factor, 3));
       #endif
    }
};

static PerformanceTests performanceTests;
}
