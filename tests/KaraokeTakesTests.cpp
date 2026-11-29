#include "TestHelpers.h"
#include "core/Session.h"
#include "karaoke/Takes.h"
#include "karaoke/VocalMatch.h"
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace te = tracktion;

namespace ts
{
/** Several people can sing the same song: each recording is a take of its own, listed, named,
    switched on or off for playback, and never recorded over. */
struct KaraokeTakesTests : juce::UnitTest
{
    KaraokeTakesTests() : juce::UnitTest ("KaraokeTakes", "Tracksmith") {}

    void runTest() override
    {
        auto& engine = test::engine();
        te::test_utilities::EnginePlayer player (engine, { .sampleRate = 48000.0, .blockSize = 256,
                                                           .inputChannels = 2, .outputChannels = 2,
                                                           .inputNames = {}, .outputNames = {} });

        auto dir = test::tempDir();
        auto backing = test::writeSineWav (dir.getChildFile ("backing.wav"), 6.0, 220.0, 44100.0, 0.4f, 2);
        auto vocals = test::writeSineWav (dir.getChildFile ("vocals.wav"), 6.0, 440.0, 44100.0, 0.4f, 2);
        auto sung = test::writeSineWav (dir.getChildFile ("sung.wav"), 2.0, 330.0, 44100.0, 0.4f, 1);

        ProjectFolder f;
        ProjectFolder::create (test::tempDir(), "Duet", f);
        auto s = Session::open (engine, f);
        auto first = s->setUpKaraoke (backing, vocals, "Duet");

        beginTest ("a new song has one empty take, and a new take while it is empty is that same one");
        {
            auto takes = karaokeTakes (*s);
            expectEquals ((int) takes.size(), 1);
            expectEquals (takes[0].name, juce::String ("Take 1"));
            expect (! takes[0].recorded());
            expectEquals (startNewTake (*s), first);
            expectEquals ((int) karaokeTakes (*s).size(), 1);
        }

        beginTest ("once a take has singing, a new take is a new track: same mic, its own vocal chain, the only one armed");
        {
            s->importAudio (first, sung, te::TimePosition::fromSeconds (1.0));
            auto takes = karaokeTakes (*s);
            expect (takes[0].recorded());
            expectWithinAbsoluteError (takes[0].start, 1.0, 0.01);
            expectWithinAbsoluteError (takes[0].end, 3.0, 0.05);

            auto second = startNewTake (*s);
            expect (second >= 0 && second != first);
            takes = karaokeTakes (*s);
            expectEquals ((int) takes.size(), 2);
            expectEquals (takes[1].track, second);
            expectEquals (takes[1].name, juce::String ("Take 2"));
            expect (! s->effectsOn (second).isEmpty(), "the Vocal chain");
            expectEquals (s->trackInput (second), s->trackInput (first));
            expect (s->isArmed (second));
            expect (! s->isArmed (first), "the first take is never recorded over");
            expect (takes[0].on && takes[1].on, "both play: a duet");
        }

        beginTest ("takes are renamed for their singer, switched off and on, and remembered with the song");
        {
            auto second = karaokeTakes (*s)[1].track;
            expect (renameTake (*s, first, "Riya"));
            expect (renameTake (*s, second, "Joy"));
            expect (! renameTake (*s, second, "   "), "a name can't be empty");
            setTakeOn (*s, first, false);
            s->save();

            s = nullptr;
            s = Session::open (engine, f);
            auto takes = karaokeTakes (*s);
            expectEquals ((int) takes.size(), 2);
            expectEquals (takes[0].name, juce::String ("Riya"));
            expectEquals (takes[1].name, juce::String ("Joy"));
            expect (! takes[0].on);
            expect (takes[1].on);
        }

        beginTest ("a third take is numbered after the takes already there");
        {
            s->importAudio (karaokeTakes (*s)[1].track, sung, te::TimePosition::fromSeconds (2.0));   // Joy sang too
            auto third = startNewTake (*s);
            expectEquals (karaokeTakes (*s).back().track, third);
            expectEquals (karaokeTakes (*s).back().name, juce::String ("Take 3"));
        }

        beginTest ("a take sounds good live from the start: levelled and lifted, with reverb and echo, and no added delay");
        {
            ProjectFolder g;
            ProjectFolder::create (test::tempDir(), "Live", g);
            auto live = Session::open (engine, g);
            auto take = live->setUpKaraoke (backing, vocals, "Live");
            auto param = [&] (const juce::String& type, const juce::String& id) -> float
            {
                for (auto* p : live->effectsOn (take))
                    if (p->getPluginType() == "tracksmith." + type)
                        return p->getAutomatableParameterByID (id)->getCurrentValue();
                return -1000.0f;
            };

            expect (param ("compressor", "makeup") >= 8.0f, "lifted: quiet voices come up");
            expect (param ("compressor", "ratio") >= 3.5f, "levelled");
            expect (param ("reverb", "mix") >= 18.0f, "a reverb you can hear");
            expect (param ("delay", "mix") > 0.0f, "a soft echo");
            expectEquals (param ("limiter", "ceiling"), -1000.0f, "nothing with look-ahead: you'd hear yourself late");

            // Once a take has been matched to the record, new takes start from that sound.
            VocalSettings matched;
            matched.effects = { { "compressor", { { "ratio", 6.0f } } }, { "reverb", { { "mix", 31.0f } } } };
            matched.volumeDb = -2.0f;
            live->importAudio (take, sung, te::TimePosition::fromSeconds (0.5));
            auto next = startNewTake (*live, &matched);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            take = next;
            expectWithinAbsoluteError (param ("compressor", "ratio"), 6.0f, 0.01f);
            expectWithinAbsoluteError (param ("reverb", "mix"), 31.0f, 0.01f);
            expectWithinAbsoluteError (live->track (next)->getVolumePlugin()->getVolumeDb(), -2.0f, 0.05f);
        }

        beginTest ("matched settings are kept with the song and read back the same");
        {
            VocalSettings m;
            m.effects = { { "eq", { { "b3gain", 4.5f }, { "highcut", 9000.0f } } }, { "delay", { { "mix", 12.0f } } } };
            m.volumeDb = -3.5f;
            auto back = vocalSettingsFrom (toVar (m));
            expect (back.has_value());
            expectEquals ((int) back->effects.size(), 2);
            expectEquals (back->effects[0].first, juce::String ("eq"));
            expectWithinAbsoluteError (back->effects[0].second[1].second, 9000.0f, 0.01f);
            expectWithinAbsoluteError (back->volumeDb, -3.5f, 0.001f);
            expect (! vocalSettingsFrom (juce::var()).has_value());
        }

        beginTest ("with every take deleted, a new one is made to sing on");
        {
            for (auto t = karaokeTakes (*s); ! t.empty(); t = karaokeTakes (*s))
                s->deleteTrack (t.back().track);

            auto fresh = startNewTake (*s);
            expect (fresh >= 0);
            expectEquals ((int) karaokeTakes (*s).size(), 1);
            expectEquals (karaokeTakes (*s)[0].name, juce::String ("Take 1"));
            expect (! s->effectsOn (fresh).isEmpty(), "the Vocal chain");
            expect (s->isArmed (fresh));
        }
    }
};

static KaraokeTakesTests karaokeTakesTests;
}
